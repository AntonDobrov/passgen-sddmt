#include "../include/core.hpp"

#include <sodium.h>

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

    for (char& character : password) {
        character = alphabet[randombytes_uniform(alphabet_size)];
    }

    return password;
}

PasswordAssessment assess_password(std::string_view) {
    throw std::logic_error("Password assessment is not implemented");
}

} // namespace passgen
