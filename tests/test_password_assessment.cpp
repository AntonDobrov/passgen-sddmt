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

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {

using passgen::PasswordAssessment;
using passgen::PasswordStrength;

void require(bool condition, std::string_view message) {
    if (!condition) {
        throw std::runtime_error(std::string(message));
    }
}

PasswordAssessment assess_checked(std::string_view password) {
    const auto result = passgen::assess_password(password);
    const double bits = result.estimated_bits;

    require(std::isfinite(bits), "Estimate must be finite");
    require(bits >= 0.0, "Estimate must be non-negative");

    switch (result.strength) {
    case PasswordStrength::VeryWeak:
        require(bits < 20.0, "Invalid VeryWeak category");
        break;

    case PasswordStrength::Weak:
        require(bits >= 20.0 && bits < 40.0, "Invalid Weak category");
        break;

    case PasswordStrength::Moderate:
        require(bits >= 40.0 && bits < 60.0, "Invalid Moderate category");
        break;

    case PasswordStrength::Strong:
        require(bits >= 60.0 && bits < 80.0, "Invalid Strong category");
        break;

    case PasswordStrength::VeryStrong:
        require(bits >= 80.0, "Invalid VeryStrong category");
        break;

    default:
        throw std::runtime_error("Unknown strength category");
    }

    return result;
}

void expect_invalid(std::string_view password) {
    try {
        (void)passgen::assess_password(password);
    } catch (const std::invalid_argument&) {
        return;
    }

    throw std::runtime_error("Expected std::invalid_argument");
}

void test_lengths() {
    expect_invalid("");
    expect_invalid(std::string_view{});

    for (int length : {1, 2, 50, 99, 100}) {
        assess_checked(std::string(length, 'a'));
    }

    for (int length : {101, 1024}) {
        expect_invalid(std::string(length, 'a'));
    }
}

void test_characters() {
    std::string printable_ascii;

    for (int value = 0; value <= 255; ++value) {
        const auto character = static_cast<char>(value);
        const std::string password(1, character);

        try {
            if (value >= 0x20 && value <= 0x7e) {
                assess_checked(password);
                printable_ascii.push_back(character);
            } else {
                expect_invalid(password);
            }
        } catch (const std::exception& error) {
            throw std::runtime_error("Byte " + std::to_string(value) + ": " + error.what());
        }
    }

    assess_checked(printable_ascii);
    assess_checked("hello world");
    assess_checked("   ");
    assess_checked("Ab1!");

    expect_invalid(std::string("abc\0def", 7));
    expect_invalid("abc\ndef");
    expect_invalid("abc\tdef");
    expect_invalid(u8"пароль");
    expect_invalid(u8"abc🔒");

    std::string boundary(100, 'a');
    boundary.back() = '\0';
    expect_invalid(boundary);

    boundary.push_back('a');
    expect_invalid(boundary);
}

void test_patterns() {
    const std::string_view passwords[] = {"password",         "123456",       "qwerty",
                                          "aaaaaaaaaaaaaaaa", "abcabcabcabc", "Password123!",
                                          "abcdefghijk",      "01.01.2000"};

    for (const auto password : passwords) {
        const auto result = assess_checked(password);

        require(result.estimated_bits < 40.0,
                std::string("Predictable fixture rated too high: ") + std::string(password));
    }
}

void test_comparison() {
    const std::pair<std::string_view, std::string_view> cases[] = {
        {"aaaaaaaaaaaa", "kqmxvrlzgtfn"},
        {"1234567890", "7294105836"},
        {"abcabcabcabc", "v7#mQ9!kL2@x"},
        {"Password123!", "g7#Kq9!m2Fv8@Lz4%Rt"}};

    for (const auto& [weak, stronger] : cases) {
        const auto low = assess_checked(weak);
        const auto high = assess_checked(stronger);

        require(high.estimated_bits > low.estimated_bits,
                std::string("Expected lower estimate for fixture: ") + std::string(weak));
    }

    const auto strong = assess_checked("m8!Fq4#zL7@V2r%J9^pK6&xT3*W5sB");

    require(strong.estimated_bits >= 80.0, "Complex fixture rated too low");
}

void test_properties() {
    std::string storage = "prefixpasswordZ9!n#";
    const auto original = storage;

    const std::string_view view(storage.data() + 6, 8);

    const auto first = assess_checked(view);
    const auto second = assess_checked(view);
    const auto standalone = assess_checked("password");

    require(first.estimated_bits == second.estimated_bits, "Estimate must be deterministic");

    require(first.strength == second.strength, "Category must be deterministic");

    require(first.estimated_bits == standalone.estimated_bits,
            "Assessment must respect the string_view length");

    require(first.strength == standalone.strength, "Category must respect the string_view length");

    require(storage == original, "Input must not be modified");
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Expected exactly one test suite name\n";
        return 1;
    }

    const std::string_view suite = argv[1];

    try {
        if (suite == "lengths") {
            test_lengths();

        } else if (suite == "characters") {
            test_characters();

        } else if (suite == "patterns") {
            test_patterns();

        } else if (suite == "comparison") {
            test_comparison();

        } else if (suite == "properties") {
            test_properties();

        } else {
            throw std::invalid_argument("Unknown test suite");
        }

        std::cout << "PASS: " << suite << '\n';
        return 0;

    } catch (const std::exception& error) {
        std::cerr << "FAIL [" << suite << "]: " << error.what() << '\n';

        return 1;
    }
}
