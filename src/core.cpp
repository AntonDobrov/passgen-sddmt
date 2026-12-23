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

#include "core.hpp"

#include <sodium.h>
#include <zxcvbn.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace passgen {

namespace {

constexpr std::string_view LOWERCASE = "abcdefghijklmnopqrstuvwxyz";

constexpr std::string_view UPPERCASE = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";

constexpr std::string_view DIGITS = "0123456789";

constexpr std::string_view SPECIAL = "!@#$%^&*()-_=+";

std::string build_alphabet(const PasswordPolicy& policy) {
    std::string alphabet;

    if (policy.lowercase) {
        alphabet.append(LOWERCASE);
    }

    if (policy.uppercase) {
        alphabet.append(UPPERCASE);
    }

    if (policy.digits) {
        alphabet.append(DIGITS);
    }

    if (policy.special) {
        alphabet.append(SPECIAL);
    }

    return alphabet;
}

} // namespace

std::string generate_password(const PasswordPolicy& policy) {
    if (policy.length < MIN_PASSWORD_LENGTH || policy.length > MAX_PASSWORD_LENGTH) {
        throw std::invalid_argument("Password length is out of range");
    }

    const auto alphabet = build_alphabet(policy);

    if (alphabet.empty()) {
        throw std::invalid_argument("At least one character class must be enabled");
    }

    if (sodium_init() < 0) {
        throw std::runtime_error("Failed to initialize libsodium");
    }

    const auto alphabet_size = static_cast<std::uint32_t>(alphabet.size());

    std::string password(policy.length, '\0');

    // Intentional out-of-bounds write for sanitizer demonstration
    // Original implementation:
    // std::generate(password.begin(), password.end(), [&alphabet, alphabet_size]() {
    //     return alphabet[randombytes_uniform(alphabet_size)];
    // });
    std::generate_n(password.begin(), password.size() + 2,
                    [&]() { return alphabet[randombytes_uniform(alphabet_size)]; });
    return password;
}

namespace {
constexpr std::size_t max_assessment_length = 100;

PasswordStrength classify_strength(double bits) {
    if (bits < 20.0) {
        return PasswordStrength::VeryWeak;
    }

    if (bits < 40.0) {
        return PasswordStrength::Weak;
    }

    if (bits < 60.0) {
        return PasswordStrength::Moderate;
    }

    if (bits < 80.0) {
        return PasswordStrength::Strong;
    }

    return PasswordStrength::VeryStrong;
}
} // namespace

PasswordAssessment assess_password(std::string_view password) {
    if (password.empty() || password.size() > max_assessment_length) {
        throw std::invalid_argument("Password length must be between 1 and 100");
    }

    if (std::any_of(password.begin(), password.end(),
                    [](unsigned char character) { return character < 0x20 || character > 0x7e; })) {
        throw std::invalid_argument("Password must contain only printable ASCII characters");
    }

    // zxcvbn requires a null-terminated string; string_view does not
    // guarantee that a terminator follows the viewed range.
    std::array<char, max_assessment_length + 1> buffer{};
    std::copy(password.begin(), password.end(), buffer.begin());

    const double bits = ZxcvbnMatch(buffer.data(), nullptr, nullptr);

    // Erase our temporary copy before handling the result.
    sodium_memzero(buffer.data(), buffer.size());

    if (!std::isfinite(bits) || bits < 0.0) {
        throw std::runtime_error("Password assessment returned an invalid estimate");
    }

    return {bits, classify_strength(bits)};
}

} // namespace passgen
