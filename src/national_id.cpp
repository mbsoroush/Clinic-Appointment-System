#include "clinic/national_id.hpp"

#include <algorithm>
#include <cctype>

namespace clinic {

Result<NationalId> NationalId::create(std::string_view text) {
    const bool all_digits = std::ranges::all_of(
        text, [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
    if (text.size() != 10 || !all_digits) {
        return Error{ErrorCode::InvalidArgument, "national id must be exactly 10 digits"};
    }
    return NationalId{std::string{text}};
}

}  // namespace clinic
