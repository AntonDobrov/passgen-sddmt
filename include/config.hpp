#pragma once

#include "core.hpp"

#include <cstddef>
#include <string_view>

namespace passgen::cli {

/**
 * Parses a password length from its textual representation.
 *
 * The value must be an unsigned decimal integer
 * between 1 and 1024.
 *
 * @throws std::invalid_argument If the value is invalid.
 */
[[nodiscard]] std::size_t parse_length(std::string_view value);

/**
 * Replaces the enabled character classes in a password policy.
 *
 * Supports comma-separated full names, short identifiers
 * and combinations of both forms.
 *
 * Duplicate, unknown and empty character classes are rejected.
 * Other policy fields remain unchanged.
 * The policy remains unchanged if parsing fails.
 *
 * @param value The character class specification.
 * @param policy The policy to update.
 * @throws std::invalid_argument If the specification is invalid.
 */
void parse_classes(
    std::string_view value,
    PasswordPolicy& policy
);

/**
 * Loads the default password generation policy.
 *
 * Reads /etc/passgen/passgen.conf unless PASSGEN_CONFIG
 * specifies an alternative path.
 *
 * Missing configuration files and omitted settings are
 * resolved using the built-in policy defaults.
 *
 * Individual settings are validated, but compatibility
 * between policy fields is checked by the generator after
 * command-line overrides have been applied.
 *
 * @return The password generation defaults.
 *
 * @throws std::invalid_argument If the configuration path
 *         is empty or the configuration content is invalid.
 * @throws std::runtime_error If the configuration file
 *         cannot be inspected, opened or read.
 */
[[nodiscard]] PasswordPolicy load_generation_defaults();

} // namespace passgen::cli
