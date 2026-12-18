#pragma once

#include <string>
#include <string_view>

#include "clinic/result.hpp"

namespace clinic::detail {

// Internal helper (not in include/, so not part of the public API):
// trims spaces/tabs, rejects empty or too-long text.
[[nodiscard]] Result<std::string> clean_text(std::string_view text, std::string_view field,
                                             std::size_t max_length);

}  // namespace clinic::detail
