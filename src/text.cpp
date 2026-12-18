#include "text.hpp"

namespace clinic::detail {

Result<std::string> clean_text(std::string_view text, std::string_view field,
                               std::size_t max_length) {
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return Error{ErrorCode::InvalidArgument, std::string{field} + " must not be empty"};
    }
    const auto last = text.find_last_not_of(" \t");
    const auto trimmed = text.substr(first, last - first + 1);
    if (trimmed.size() > max_length) {
        return Error{ErrorCode::InvalidArgument, std::string{field} + " is too long"};
    }
    return std::string{trimmed};
}

}  // namespace clinic::detail
