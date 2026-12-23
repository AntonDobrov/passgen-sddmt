// Copyright 2026 Anton Dobrov
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
#include "http_server.hpp"
#include "core.hpp"

#include <microhttpd.h>
#include <nlohmann/json.hpp>
#include <sodium.h>

#include <pthread.h>
#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace passgen::http {
namespace {

using Json = nlohmann::json;

constexpr std::size_t max_body_size = 4096;
constexpr std::size_t max_token_size = 256;
constexpr std::uint16_t default_port = 8080;

bool ascii_digit(char character) { return character >= '0' && character <= '9'; }

bool token_character(char character) {
    return ascii_digit(character) || (character >= 'A' && character <= 'Z') ||
           (character >= 'a' && character <= 'z') ||
           std::string_view("._~-").find(character) != std::string_view::npos;
}

std::uint16_t read_port() {
    const auto* value = std::getenv("APP_PORT");
    if (value == nullptr) {
        return default_port;
    }

    const std::string_view text(value);
    unsigned int port = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), port);

    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || port == 0 ||
        port > 65535) {
        throw std::invalid_argument("APP_PORT must be an integer between 1 and 65535");
    }

    return static_cast<std::uint16_t>(port);
}

std::string_view read_token() {
    const auto* value = std::getenv("APP_API_TOKEN");
    if (value == nullptr) {
        throw std::invalid_argument("APP_API_TOKEN is required");
    }

    const std::string_view token(value);
    if (token.empty() || token.size() > max_token_size ||
        !std::all_of(token.begin(), token.end(), token_character)) {
        throw std::invalid_argument("Invalid APP_API_TOKEN");
    }

    return token;
}

struct ServerState {
    std::string_view token;
    std::atomic<bool> ready{true};
};

struct Request {
    std::array<char, max_body_size> body{};
    std::size_t size = 0;
    bool too_large = false;

    ~Request() { sodium_memzero(body.data(), body.size()); }
};

enum class Route { Health, Ready, Version, Generate, Assess, Unknown };

Route route_for(std::string_view path) {
    if (path == "/health") {
        return Route::Health;
    }
    if (path == "/ready") {
        return Route::Ready;
    }
    if (path == "/version") {
        return Route::Version;
    }
    if (path == "/api/v1/generate") {
        return Route::Generate;
    }
    if (path == "/api/v1/assess") {
        return Route::Assess;
    }
    return Route::Unknown;
}

bool is_application_route(Route route) {
    return route == Route::Generate || route == Route::Assess;
}

char ascii_lower(char character) {
    return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a')
                                                : character;
}

bool equals_ignore_case(std::string_view left, std::string_view right) {
    return left.size() == right.size() &&
           std::equal(left.begin(), left.end(), right.begin(),
                      [](char a, char b) { return ascii_lower(a) == ascii_lower(b); });
}

std::string_view trim_ows(std::string_view value) {
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}

struct Header {
    std::string_view name;
    std::string_view value{};
    std::size_t count = 0;
};

MHD_Result collect_header(void* context, MHD_ValueKind, const char* key,
                          const char* value) noexcept {
    auto& header = *static_cast<Header*>(context);
    if (key != nullptr && equals_ignore_case(key, header.name)) {
        ++header.count;
        header.value = value == nullptr ? std::string_view{} : std::string_view(value);
    }
    return MHD_YES;
}

Header get_header(MHD_Connection* connection, std::string_view name) {
    Header header{name};
    MHD_get_connection_values(connection, MHD_HEADER_KIND, collect_header, &header);
    return header;
}

bool authorized(MHD_Connection* connection, std::string_view expected) {
    const auto header = get_header(connection, "Authorization");
    if (header.count != 1) {
        return false;
    }

    auto value = trim_ows(header.value);
    const auto separator = value.find(' ');
    if (separator == std::string_view::npos ||
        !equals_ignore_case(value.substr(0, separator), "Bearer")) {
        return false;
    }

    value.remove_prefix(separator);
    const auto start = value.find_first_not_of(' ');
    if (start == std::string_view::npos) {
        return false;
    }

    value.remove_prefix(start);
    return value.size() == expected.size() &&
           sodium_memcmp(value.data(), expected.data(), expected.size()) == 0;
}

bool supported_content(MHD_Connection* connection) {
    const auto type = get_header(connection, "Content-Type");
    const auto encoding = get_header(connection, "Content-Encoding");

    if (type.count != 1 || encoding.count > 1 ||
        (encoding.count == 1 && !equals_ignore_case(trim_ows(encoding.value), "identity"))) {
        return false;
    }

    const auto separator = type.value.find(';');
    if (!equals_ignore_case(trim_ows(type.value.substr(0, separator)), "application/json")) {
        return false;
    }

    if (separator == std::string_view::npos) {
        return true;
    }

    const auto parameter = trim_ows(type.value.substr(separator + 1));
    const auto equals = parameter.find('=');
    if (equals == std::string_view::npos ||
        !equals_ignore_case(trim_ows(parameter.substr(0, equals)), "charset")) {
        return false;
    }

    const auto charset = trim_ows(parameter.substr(equals + 1));
    return equals_ignore_case(charset, "utf-8") || equals_ignore_case(charset, "\"utf-8\"");
}

struct ApiError {
    unsigned int status;
    const char* title;
    const char* code;
    const char* detail;
};

constexpr ApiError invalid_json{400, "Bad Request", "INVALID_JSON", "Invalid JSON body"};
constexpr ApiError invalid_request{400, "Bad Request", "INVALID_REQUEST",
                                   "Invalid request structure"};
constexpr ApiError invalid_length{400, "Bad Request", "INVALID_LENGTH",
                                  "Length must be an integer between 1 and 1024"};
constexpr ApiError invalid_classes{400, "Bad Request", "INVALID_CLASSES",
                                   "Classes must contain distinct l, u, d or s codes"};
constexpr ApiError invalid_password{400, "Bad Request", "INVALID_PASSWORD",
                                    "Password must contain 1-100 printable ASCII characters"};
constexpr ApiError invalid_token{401, "Unauthorized", "INVALID_TOKEN",
                                 "Valid Bearer credentials are required"};
constexpr ApiError not_found{404, "Not Found", "NOT_FOUND", "Unknown path"};
constexpr ApiError method_not_allowed{405, "Method Not Allowed", "METHOD_NOT_ALLOWED",
                                      "Unsupported HTTP method"};
constexpr ApiError body_too_large{413, "Content Too Large", "BODY_TOO_LARGE",
                                  "Body exceeds 4096 bytes"};
constexpr ApiError unsupported_media_type{415, "Unsupported Media Type", "UNSUPPORTED_MEDIA_TYPE",
                                          "UTF-8 application/json is required"};
constexpr ApiError internal_error{500, "Internal Server Error", "INTERNAL_ERROR",
                                  "An internal error occurred"};
constexpr ApiError not_ready{503, "Service Unavailable", "NOT_READY", "Service is not ready"};

MHD_Result send_json(MHD_Connection* connection, unsigned int status, const Json& json,
                     const char* media_type = "application/json", const char* extra_name = nullptr,
                     const char* extra_value = nullptr) {
    auto body = json.dump();
    using Response = std::unique_ptr<MHD_Response, decltype(&MHD_destroy_response)>;
    Response response(
        MHD_create_response_from_buffer(body.size(), body.data(), MHD_RESPMEM_MUST_COPY),
        &MHD_destroy_response);
    sodium_memzero(body.data(), body.size());

    if (!response ||
        MHD_add_response_header(response.get(), "Content-Type", media_type) != MHD_YES ||
        MHD_add_response_header(response.get(), "Cache-Control", "no-store") != MHD_YES ||
        (extra_name != nullptr &&
         MHD_add_response_header(response.get(), extra_name, extra_value) != MHD_YES)) {
        return MHD_NO;
    }

    return MHD_queue_response(connection, status, response.get());
}

MHD_Result send_error(MHD_Connection* connection, const ApiError& error,
                      const char* extra_name = nullptr, const char* extra_value = nullptr) {
    const Json body = {
        {"type", "about:blank"}, {"title", error.title},   {"status", error.status},
        {"code", error.code},    {"detail", error.detail},
    };
    return send_json(connection, error.status, body, "application/problem+json", extra_name,
                     extra_value);
}

Json parse_json(const Request& request) {
    bool duplicate = false;
    std::vector<std::set<std::string>> keys;

    const auto callback = [&keys, &duplicate](int, Json::parse_event_t event, Json& value) {
        switch (event) {
        case Json::parse_event_t::object_start:
            keys.emplace_back();
            break;
        case Json::parse_event_t::key:
            if (!keys.back().insert(value.get<std::string>()).second) {
                duplicate = true;
            }
            break;
        case Json::parse_event_t::object_end:
            keys.pop_back();
            break;
        default:
            break;
        }
        return true;
    };

    Json json;
    try {
        json = Json::parse(request.body.data(), request.body.data() + request.size, callback);
    } catch (const Json::parse_error&) {
        throw invalid_json;
    } catch (const Json::out_of_range&) {
        throw invalid_json;
    }

    if (!json.is_object() || duplicate) {
        throw invalid_request;
    }
    return json;
}

PasswordPolicy generation_policy(const Json& json) {
    if (json.size() != 2 || !json.contains("length") || !json.contains("classes")) {
        throw invalid_request;
    }

    const auto& length = json.at("length");

    if (!length.is_number_unsigned()) {
        throw invalid_length;
    }

    const auto number = length.get<std::uint64_t>();
    if (number < MIN_PASSWORD_LENGTH || number > MAX_PASSWORD_LENGTH) {
        throw invalid_length;
    }

    const auto& classes = json.at("classes");
    if (!classes.is_string()) {
        throw invalid_classes;
    }

    const auto& codes = classes.get_ref<const std::string&>();
    if (codes.empty() || codes.size() > 4) {
        throw invalid_classes;
    }

    PasswordPolicy policy{static_cast<std::size_t>(number), false, false, false, false};

    for (const char code : codes) {
        bool* enabled = nullptr;
        switch (code) {
        case 'l':
            enabled = &policy.lowercase;
            break;
        case 'u':
            enabled = &policy.uppercase;
            break;
        case 'd':
            enabled = &policy.digits;
            break;
        case 's':
            enabled = &policy.special;
            break;
        default:
            throw invalid_classes;
        }

        if (*enabled) {
            throw invalid_classes;
        }
        *enabled = true;
    }

    return policy;
}

const char* strength_name(PasswordStrength strength) {
    switch (strength) {
    case PasswordStrength::VeryWeak:
        return "Very weak";
    case PasswordStrength::Weak:
        return "Weak";
    case PasswordStrength::Moderate:
        return "Moderate";
    case PasswordStrength::Strong:
        return "Strong";
    case PasswordStrength::VeryStrong:
        return "Very strong";
    }
    throw std::runtime_error("Unknown password strength");
}

Json assess(const Json& json) {
    if (json.size() != 1 || !json.contains("password")) {
        throw invalid_request;
    }
    if (!json.at("password").is_string()) {
        throw invalid_password;
    }

    PasswordAssessment assessment{};
    try {
        assessment = assess_password(json.at("password").get_ref<const std::string&>());
    } catch (const std::invalid_argument&) {
        throw invalid_password;
    }

    return {{"estimated_bits", assessment.estimated_bits},
            {"strength", strength_name(assessment.strength)}};
}

std::string hostname() {
    std::array<char, 256> name{};
    if (gethostname(name.data(), name.size()) != 0 || name.back() != '\0' || name.front() == '\0') {
        throw std::runtime_error("Unable to read hostname");
    }
    return std::string(name.data());
}

MHD_Result handle_request(MHD_Connection* connection, const ServerState& state,
                          const Request& request, std::string_view path, std::string_view method) {
    const auto route = route_for(path);
    if (route == Route::Unknown) {
        return send_error(connection, not_found);
    }

    const bool application = is_application_route(route);
    const bool allowed = application ? method == "POST" : method == "GET" || method == "HEAD";
    if (!allowed) {
        return send_error(connection, method_not_allowed, "Allow",
                          application ? "POST" : "GET, HEAD");
    }

    if (application && !authorized(connection, state.token)) {
        return send_error(connection, invalid_token, "WWW-Authenticate",
                          "Bearer realm=\"passgen\"");
    }

    if (MHD_get_connection_values(connection, MHD_GET_ARGUMENT_KIND, nullptr, nullptr) > 0) {
        return send_error(connection, invalid_request);
    }

    if ((application || route == Route::Ready) && !state.ready.load()) {
        return send_error(connection, not_ready);
    }

    if (application && !supported_content(connection)) {
        return send_error(connection, unsupported_media_type);
    }

    if (request.too_large) {
        return send_error(connection, body_too_large);
    }

    if (!application && request.size != 0) {
        return send_error(connection, invalid_request);
    }

    switch (route) {
    case Route::Health:
        return send_json(connection, 200, {{"status", "ok"}});
    case Route::Ready:
        return send_json(connection, 200, {{"status", "ready"}});
    case Route::Version:
        return send_json(connection, 200, {{"version", APP_VERSION}, {"hostname", hostname()}});
    case Route::Generate:
        return send_json(connection, 200,
                         {{"password", generate_password(generation_policy(parse_json(request)))}});
    case Route::Assess:
        return send_json(connection, 200, assess(parse_json(request)));
    case Route::Unknown:
        break;
    }
    return send_error(connection, internal_error);
}

MHD_Result access_handler(void* context, MHD_Connection* connection, const char* url,
                          const char* method, const char*, const char* upload_data,
                          std::size_t* upload_size, void** request_context) noexcept {
    try {
        if (*request_context == nullptr) {
            *request_context = new Request{};
            return MHD_YES;
        }

        auto& request = *static_cast<Request*>(*request_context);

        if (*upload_size != 0) {
            if (*upload_size > max_body_size - request.size) {
                request.too_large = true;
            }
            if (!request.too_large) {
                std::copy_n(upload_data, *upload_size, request.body.data() + request.size);
                request.size += *upload_size;
            }

            *upload_size = 0;
            return MHD_YES;
        }

        return handle_request(connection, *static_cast<ServerState*>(context), request, url,
                              method);
    } catch (const ApiError& error) {
        try {
            return send_error(connection, error);
        } catch (...) {
            return MHD_NO;
        }
    } catch (...) {
        try {
            return send_error(connection, internal_error);
        } catch (...) {
            return MHD_NO;
        }
    }
}

void request_completed(void*, MHD_Connection*, void** request_context,
                       MHD_RequestTerminationCode) noexcept {
    delete static_cast<Request*>(*request_context);
    *request_context = nullptr;
}

class ShutdownSignals {
  public:
    ShutdownSignals() {
        sigemptyset(&signals_);
        sigaddset(&signals_, SIGINT);
        sigaddset(&signals_, SIGTERM);

        if (pthread_sigmask(SIG_BLOCK, &signals_, &previous_) != 0) {
            throw std::runtime_error("Unable to configure shutdown signals");
        }
    }

    ShutdownSignals(const ShutdownSignals&) = delete;
    ShutdownSignals& operator=(const ShutdownSignals&) = delete;

    ~ShutdownSignals() { pthread_sigmask(SIG_SETMASK, &previous_, nullptr); }

    void wait() const {
        int received = 0;
        if (sigwait(&signals_, &received) != 0) {
            throw std::runtime_error("Unable to wait for shutdown signal");
        }
    }

  private:
    sigset_t signals_{};
    sigset_t previous_{};
};

} // namespace

void serve() {
    const auto port = read_port();
    ServerState state{read_token()};

    if (sodium_init() < 0) {
        throw std::runtime_error("Unable to initialize libsodium");
    }

    const ShutdownSignals signals;
    using Daemon = std::unique_ptr<MHD_Daemon, decltype(&MHD_stop_daemon)>;
    Daemon daemon(MHD_start_daemon(MHD_USE_INTERNAL_POLLING_THREAD, port, nullptr, nullptr,
                                   access_handler, &state, MHD_OPTION_NOTIFY_COMPLETED,
                                   static_cast<MHD_RequestCompletedCallback>(request_completed),
                                   static_cast<void*>(nullptr), MHD_OPTION_CONNECTION_LIMIT, 64u,
                                   MHD_OPTION_CONNECTION_TIMEOUT, 10u,
                                   MHD_OPTION_CONNECTION_MEMORY_LIMIT, std::size_t{32768},
                                   MHD_OPTION_END),
                  &MHD_stop_daemon);

    if (!daemon) {
        throw std::runtime_error("Unable to start HTTP server");
    }

    signals.wait();
    state.ready.store(false);
    daemon.reset();
}

} // namespace passgen::http
