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

#include "../include/config.hpp"

#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace passgen::cli {
namespace {

constexpr char default_config_path[] = "/etc/passgen/passgen.conf";

std::filesystem::path configuration_path() {
    const char* value = std::getenv("PASSGEN_CONFIG");

    if (value == nullptr) {
        return default_config_path;
    }

    if (*value == '\0') {
        throw std::invalid_argument("PASSGEN_CONFIG must not be empty");
    }

    return value;
}

std::string_view trim(std::string_view value) {
    const auto first = value.find_first_not_of(" \t");

    if (first == std::string_view::npos) {
        return {};
    }

    const auto last = value.find_last_not_of(" \t");

    return value.substr(first, last - first + 1);
}

void enable_class(bool& enabled) {
    if (enabled) {
        throw std::invalid_argument("Duplicate character class");
    }

    enabled = true;
}

} // namespace

std::size_t parse_length(std::string_view value) {
    if (value.empty()) {
        throw std::invalid_argument("Length must be an unsigned integer");
    }

    std::size_t length = 0;

    const auto* begin = value.data();
    const auto* end = begin + value.size();

    const auto result = std::from_chars(begin, end, length);

    if (result.ec != std::errc{} || result.ptr != end) {
        throw std::invalid_argument("Length must be an unsigned integer");
    }

    if (length < 1 || length > 1024) {
        throw std::invalid_argument("Length must be between 1 and 1024");
    }

    return length;
}

void parse_classes(std::string_view value, PasswordPolicy& policy) {
    auto updated = policy;

    updated.lowercase = false;
    updated.uppercase = false;
    updated.digits = false;
    updated.special = false;

    while (true) {
        const auto separator = value.find(',');
        const auto token = value.substr(0, separator);

        if (token.empty()) {
            throw std::invalid_argument("Unknown or empty character class");
        }

        if (token == "lower") {
            enable_class(updated.lowercase);

        } else if (token == "upper") {
            enable_class(updated.uppercase);

        } else if (token == "digits") {
            enable_class(updated.digits);

        } else if (token == "special") {
            enable_class(updated.special);

        } else {
            for (char c : token) {
                switch (c) {
                case 'l':
                    enable_class(updated.lowercase);
                    break;

                case 'u':
                    enable_class(updated.uppercase);
                    break;

                case 'd':
                    enable_class(updated.digits);
                    break;

                case 's':
                    enable_class(updated.special);
                    break;

                default:
                    throw std::invalid_argument("Unknown or empty character class");
                }
            }
        }

        if (separator == std::string_view::npos) {
            break;
        }

        value.remove_prefix(separator + 1);
    }

    policy = updated;
}

PasswordPolicy load_generation_defaults() {
    PasswordPolicy policy;

    const auto path = configuration_path();

    std::error_code error;
    const auto status = std::filesystem::status(path, error);

    if (error == std::errc::no_such_file_or_directory ||
        (!error && status.type() == std::filesystem::file_type::not_found)) {
        return policy;
    }

    if (error) {
        throw std::runtime_error("Cannot inspect configuration file: " + error.message());
    }

    if (!std::filesystem::is_regular_file(status)) {
        throw std::runtime_error("Configuration path is not a regular file");
    }

    std::ifstream input(path);

    if (!input.is_open()) {
        throw std::runtime_error("Cannot open configuration file");
    }

    bool length_seen = false;
    bool classes_seen = false;

    std::size_t line_number = 0;
    std::string line;

    while (std::getline(input, line)) {
        ++line_number;

        // Support CRLF line endings.
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        try {
            if (line.find('\0') != std::string::npos) {
                throw std::invalid_argument("Unexpected null byte");
            }

            const auto content = trim(line);

            if (content.empty() || content.front() == '#') {
                continue;
            }

            const auto separator = content.find('=');

            if (separator == std::string_view::npos) {
                throw std::invalid_argument("Expected key=value");
            }

            const auto key = trim(content.substr(0, separator));

            const auto value = trim(content.substr(separator + 1));

            if (key.empty() || value.empty()) {
                throw std::invalid_argument("Empty key or value");
            }

            if (key == "length") {
                if (length_seen) {
                    throw std::invalid_argument("Duplicate length setting");
                }

                policy.length = parse_length(value);
                length_seen = true;

            } else if (key == "classes") {
                if (classes_seen) {
                    throw std::invalid_argument("Duplicate classes setting");
                }

                parse_classes(value, policy);
                classes_seen = true;

            } else {
                throw std::invalid_argument("Unknown configuration key");
            }

        } catch (const std::invalid_argument& exception) {
            throw std::invalid_argument("Invalid configuration at line " +
                                        std::to_string(line_number) + ": " + exception.what());
        }
    }

    if (input.bad() || !input.eof()) {
        throw std::runtime_error("Cannot read configuration file");
    }

    return policy;
}

} // namespace passgen::cli
