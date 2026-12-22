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
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace passgen {

inline constexpr std::size_t MIN_PASSWORD_LENGTH = 1;
inline constexpr std::size_t MAX_PASSWORD_LENGTH = 1024;
inline constexpr std::size_t DEFAULT_PASSWORD_LENGTH = 20;

struct PasswordPolicy {
    std::size_t length = DEFAULT_PASSWORD_LENGTH;

    bool lowercase = true;
    bool uppercase = true;
    bool digits = true;
    bool special = true;
};

/**
 * Generates a cryptographically secure random password.
 *
 * The result has the requested length and contains only allowed
 * characters.
 *
 * Individual enabled character classes are not guaranteed
 * to appear in the generated password.
 *
 * All passwords satisfying the policy are equally probable.
 *
 * @throws std::invalid_argument If the policy is invalid.
 * @throws std::runtime_error If secure generation cannot be initialized.
 */
[[nodiscard]] std::string generate_password(const PasswordPolicy& policy);

enum class PasswordStrength { VeryWeak, Weak, Moderate, Strong, VeryStrong };

struct PasswordAssessment {
    double estimated_bits;
    PasswordStrength strength;
};

/**
 * Estimates the strength of an existing password.
 *
 * The password must contain between 1 and 100 printable ASCII
 * characters (0x20-0x7E), including spaces.
 *
 * The result contains a finite, non-negative heuristic estimate
 * in bits and the corresponding strength category.
 *
 * Identical input produces identical results when using the same
 * version and configuration of the assessment algorithm.
 *
 * The function does not modify the input or perform I/O.
 *
 * @throws std::invalid_argument If the password is empty, exceeds
 *         the supported length, or contains unsupported characters.
 * @throws std::runtime_error If the assessment produces an invalid result.
 */
[[nodiscard]] PasswordAssessment assess_password(std::string_view password);
} // namespace passgen
