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

#include "../include/core.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

struct Rule {
    bool digits;
    bool lowercase;
    bool uppercase;
    bool special;
    std::string_view alphabet;
};

constexpr Rule rules[] = {
    // R1
    {true, true, true, true,
     "abcdefghijklmnopqrstuvwxyz"
     "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
     "0123456789!@#$%^&*()-_=+"},

    // R2
    {false, true, true, true,
     "abcdefghijklmnopqrstuvwxyz"
     "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
     "!@#$%^&*()-_=+"},

    // R3
    {true, false, true, true,
     "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
     "0123456789!@#$%^&*()-_=+"},

    // R4
    {false, false, true, true,
     "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
     "!@#$%^&*()-_=+"},

    // R5
    {true, true, false, true,
     "abcdefghijklmnopqrstuvwxyz"
     "0123456789!@#$%^&*()-_=+"},

    // R6
    {false, true, false, true, "abcdefghijklmnopqrstuvwxyz!@#$%^&*()-_=+"},

    // R7
    {true, false, false, true, "0123456789!@#$%^&*()-_=+"},

    // R8
    {false, false, false, true, "!@#$%^&*()-_=+"},

    // R9
    {true, true, true, false,
     "abcdefghijklmnopqrstuvwxyz"
     "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"},

    // R10
    {false, true, true, false,
     "abcdefghijklmnopqrstuvwxyz"
     "ABCDEFGHIJKLMNOPQRSTUVWXYZ"},

    // R11
    {true, false, true, false, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"},

    // R12
    {false, false, true, false, "ABCDEFGHIJKLMNOPQRSTUVWXYZ"},

    // R13
    {true, true, false, false, "abcdefghijklmnopqrstuvwxyz0123456789"},

    // R14
    {false, true, false, false, "abcdefghijklmnopqrstuvwxyz"},

    // R15
    {true, false, false, false, "0123456789"},

    // R16
    {false, false, false, false, ""}};

constexpr std::size_t valid_lengths[] = {1, 2, 3, 4, 24, 1023, 1024};

constexpr std::size_t invalid_lengths[] = {0, 1025, 2048, std::numeric_limits<std::size_t>::max()};

passgen::PasswordPolicy make_policy(const Rule& rule, std::size_t length) {
    passgen::PasswordPolicy policy;

    policy.length = length;
    policy.digits = rule.digits;
    policy.lowercase = rule.lowercase;
    policy.uppercase = rule.uppercase;
    policy.special = rule.special;

    return policy;
};

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void check_generated(const Rule& rule, std::size_t length) {
    const auto policy = make_policy(rule, length);

    const auto password = passgen::generate_password(policy);

    const auto context = "Length " + std::to_string(length) + ": ";

    require(password.size() == length, context + "Unexpected password length");

    require(password.find_first_not_of(rule.alphabet) == std::string::npos,
            context + "Password contains a forbidden character");
}

void check_invalid(const Rule& rule, std::size_t length) {
    const auto policy = make_policy(rule, length);

    try {
        (void)passgen::generate_password(policy);
    } catch (const std::invalid_argument&) {
        return;
    }

    throw std::runtime_error("Expected std::invalid_argument for length " + std::to_string(length));
}

void run_rule(int number) {
    require(number >= 1 && number <= 32, "Unknown decision table rule");

    const auto& rule = rules[(number - 1) % 16];

    if (number <= 15) {
        for (const auto length : valid_lengths) {
            check_generated(rule, length);
        }
    } else if (number == 16) {
        for (const auto length : valid_lengths) {
            check_invalid(rule, length);
        }
    } else {
        for (const auto length : invalid_lengths) {
            check_invalid(rule, length);
        }
    }
}

void test_alphabet_change() {
    check_generated(rules[14], 64); // R15: digits
    check_generated(rules[11], 64); // R12: uppercase
    check_generated(rules[13], 64); // R14: lowercase
    check_generated(rules[7], 64);  // R8: special
}

void test_length_change() {
    check_generated(rules[0], 1024);
    check_generated(rules[0], 1);
    check_generated(rules[0], 1024);
}

void test_recovery_after_error() {
    check_generated(rules[0], 24);

    check_invalid(rules[0], 0);
    check_invalid(rules[15], 24);

    check_generated(rules[0], 24);
}

void test_repeated_generation() {
    for (std::size_t i = 0; i < 30; ++i) {
        const auto& rule = rules[(i * 7) % 15];

        const std::size_t length = i % 2 == 0 ? 1 : 64;

        check_generated(rule, length);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        require(argc == 2, "Expected test identifier");

        const std::string test = argv[1];

        if (test == "E01") {
            test_alphabet_change();
        } else if (test == "E02") {
            test_length_change();
        } else if (test == "E03") {
            test_recovery_after_error();
        } else if (test == "E04") {
            test_repeated_generation();
        } else if (!test.empty() && test.front() == 'R') {
            run_rule(std::stoi(test.substr(1)));
        } else {
            throw std::invalid_argument("Unknown test identifier");
        }

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';

        return 1;
    }
}
