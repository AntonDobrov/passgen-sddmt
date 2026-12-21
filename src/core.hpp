#pragma once

#include <cstddef>
#include <string>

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
 * The result has the requested length, contains only allowed
 * characters and includes every enabled character class.
 *
 * All passwords satisfying the policy are equally probable.
 *
 * @throws std::invalid_argument If the policy is invalid.
 * @throws std::runtime_error If secure generation cannot be initialized.
 */
[[nodiscard]] std::string generate_password(const PasswordPolicy& policy);

} // namespace passgen
