#include "../include/core.hpp"

#include <charconv>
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
    passgen --help
    passgen --version

Commands:
    generate    Generate a random password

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

Examples:
    passgen generate
    passgen generate --length 32
    passgen generate --length 16 --classes lower,digits
    passgen generate --length 16 --classes ld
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

        throw std::invalid_argument("Unknown command or invalid arguments");

    } catch (const std::invalid_argument& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 2;

    } catch (const std::exception& error) {
        std::cerr << "Internal error: " << error.what() << '\n';
        return 1;
    }
}
