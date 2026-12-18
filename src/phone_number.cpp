#include "clinic/phone_number.hpp"

#include <cctype>

namespace clinic {

Result<PhoneNumber> PhoneNumber::create(std::string_view text) {
    std::string normalized;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == ' ' || c == '-') {
            continue;
        }
        const bool leading_plus = (c == '+' && i == 0);
        if (!leading_plus && std::isdigit(static_cast<unsigned char>(c)) == 0) {
            return Error{ErrorCode::InvalidArgument, "phone number has an invalid character"};
        }
        normalized.push_back(c);
    }
    const std::size_t digits = normalized.size() - (normalized.starts_with('+') ? 1U : 0U);
    if (digits < 7 || digits > 15) {
        return Error{ErrorCode::InvalidArgument, "phone number must have 7 to 15 digits"};
    }
    return PhoneNumber{std::move(normalized)};
}

}  // namespace clinic
