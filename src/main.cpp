#include "../include/core.hpp"

#include <sodium.h>
#include <unistd.h>

#include <array>
#include <charconv>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace {

void print_help() {
    std::cout << R"(Passgen - password generation utility

Usage:
    passgen generate [options]
    passgen assess
    passgen --help
    passgen --version

Commands:
    generate    Generate a random password
    assess      Estimate password strength

Generate options:
    --length N         Password length (1-1024)
    --classes LIST     Allowed character classes:
                       lower   (l)
                       upper   (u)
                       digits  (d)
                       special (s)

                       Long and short forms can be combined.
                       Examples: lower,digits, ld, luds

    --help             Show help

Assess options:
    --help             Show help

Assess input:
    The password is read from redirected stdin.
    Supported length: 1-100 printable ASCII characters.
    Only the first input line is assessed.

Examples:
    passgen generate
    passgen generate --length 32
    passgen generate --length 16 --classes lower,digits
    passgen generate --length 16 --classes ld

    printf '%s\n' 'example123' | passgen assess
    passgen generate --length 32 | passgen assess
)";
}

std::size_t parse_length(std::string_view value) {
    std::size_t length = 0;

    const auto* begin = value.data();
    const auto* end = begin + value.size();

    const auto result = std::from_chars(begin, end, length);

    if (result.ec != std::errc{} || result.ptr != end) {
        throw std::invalid_argument("Length must be an unsigned integer");
    }

    return length;
}

void enable_class(bool& enabled) {
    if (enabled) {
        throw std::invalid_argument("Duplicate character class");
    }

    enabled = true;
}

void parse_classes(std::string_view value, passgen::PasswordPolicy& policy) {
    policy.lowercase = false;
    policy.uppercase = false;
    policy.digits = false;
    policy.special = false;

    if (value.empty()) {
        throw std::invalid_argument("Unknown or empty character class");
    }

    while (true) {
        const auto separator = value.find(',');
        const auto token = value.substr(0, separator);

        if (token.empty()) {
            throw std::invalid_argument("Unknown or empty character class");
        }

        if (token == "lower") {
            enable_class(policy.lowercase);
        } else if (token == "upper") {
            enable_class(policy.uppercase);
        } else if (token == "digits") {
            enable_class(policy.digits);
        } else if (token == "special") {
            enable_class(policy.special);
        } else {
            for (char c : token) {
                switch (c) {
                case 'l':
                    enable_class(policy.lowercase);
                    break;
                case 'u':
                    enable_class(policy.uppercase);
                    break;
                case 'd':
                    enable_class(policy.digits);
                    break;
                case 's':
                    enable_class(policy.special);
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
}

passgen::PasswordPolicy parse_generate_options(int argc, char* argv[]) {
    passgen::PasswordPolicy policy;

    bool length_seen = false;
    bool classes_seen = false;

    for (int i = 2; i < argc; ++i) {
        const std::string_view option = argv[i];

        if (option == "--length") {
            if (length_seen) {
                throw std::invalid_argument("Duplicate --length option");
            }

            if (i + 1 >= argc) {
                throw std::invalid_argument("--length requires a value");
            }

            policy.length = parse_length(argv[++i]);
            length_seen = true;

        } else if (option == "--classes") {
            if (classes_seen) {
                throw std::invalid_argument("Duplicate --classes option");
            }

            if (i + 1 >= argc) {
                throw std::invalid_argument("--classes requires a value");
            }

            parse_classes(argv[++i], policy);
            classes_seen = true;

        } else {
            throw std::invalid_argument("Unknown option: " + std::string(option));
        }
    }

    return policy;
}

constexpr std::size_t max_assessment_length = 100;

struct PasswordBuffer {
    std::array<char, max_assessment_length> bytes{};

    PasswordBuffer() = default;

    PasswordBuffer(const PasswordBuffer&) = delete;
    PasswordBuffer& operator=(const PasswordBuffer&) = delete;

    ~PasswordBuffer() { sodium_memzero(bytes.data(), bytes.size()); }
};

passgen::PasswordAssessment assess_stdin() {
    if (isatty(STDIN_FILENO)) {
        throw std::invalid_argument("Pass the password through redirected stdin (see --help)");
    }

    PasswordBuffer buffer;
    std::size_t length = 0;

    while (true) {
        const auto value = std::cin.get();

        if (value == std::char_traits<char>::eof()) {
            if (std::cin.bad() || !std::cin.eof()) {
                throw std::runtime_error("Failed to read password from stdin");
            }

            break;
        }

        if (value == '\n') {
            break;
        }

        if (length == buffer.bytes.size()) {
            throw std::invalid_argument("Password length must be between 1 and 100");
        }

        buffer.bytes[length++] = std::char_traits<char>::to_char_type(value);
    }

    return passgen::assess_password(std::string_view(buffer.bytes.data(), length));
}

std::string_view strength_name(passgen::PasswordStrength strength) {
    switch (strength) {
    case passgen::PasswordStrength::VeryWeak:
        return "Very weak";

    case passgen::PasswordStrength::Weak:
        return "Weak";

    case passgen::PasswordStrength::Moderate:
        return "Moderate";

    case passgen::PasswordStrength::Strong:
        return "Strong";

    case passgen::PasswordStrength::VeryStrong:
        return "Very strong";
    }

    throw std::runtime_error("Unknown password strength category");
}

void print_assessment() {
    const auto assessment = assess_stdin();
    const auto name = strength_name(assessment.strength);

    std::cout << "Estimated strength: " << name << '\n'
              << "Estimated bits: " << std::fixed << std::setprecision(2)
              << assessment.estimated_bits << '\n';
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc == 1) {
            print_help();
            return 0;
        }

        const std::string_view command = argv[1];

        if (command == "--help" && argc == 2) {
            print_help();
            return 0;
        }

        if (command == "--version" && argc == 2) {
            std::cout << "Passgen " << APP_VERSION << '\n';
            return 0;
        }

        if (command == "generate") {
            if (argc == 3 && std::string_view(argv[2]) == "--help") {
                print_help();
                return 0;
            }

            const auto policy = parse_generate_options(argc, argv);

            const auto password = passgen::generate_password(policy);

            std::cout << password << '\n';

            return 0;
        }

        if (command == "assess") {
            if (argc == 3 && std::string_view(argv[2]) == "--help") {
                print_help();
                return 0;
            }

            if (argc != 2) {
                throw std::invalid_argument("Unexpected arguments for assess");
            }

            print_assessment();

            return 0;
        }

        throw std::invalid_argument("Unknown command or invalid arguments");

    } catch (const std::invalid_argument& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 2;

    } catch (const std::exception& error) {
        std::cerr << "Internal error: " << error.what() << '\n';
        return 1;
    }
}
