#include "core.hpp"

#include <stdexcept>

namespace passgen {
std::string generate_password(const PasswordPolicy&) {
    throw std::logic_error("Password generator is not implemented");
}
} // namespace passgen
