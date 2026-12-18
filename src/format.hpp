#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "clinic/appointment.hpp"

namespace clinic::detail {

// Text <-> value helpers shared by the file store, the CLI and the reports.
// Dates are YYYY-MM-DD, times are YYYY-MM-DDTHH:MM (UTC).
[[nodiscard]] std::string pad(std::int64_t value, std::size_t width);
[[nodiscard]] std::optional<int> parse_int(std::string_view text);

[[nodiscard]] std::string format_date(std::chrono::year_month_day date);
[[nodiscard]] std::optional<std::chrono::year_month_day> parse_date(std::string_view text);
[[nodiscard]] std::string format_time(TimePoint time);
[[nodiscard]] std::optional<TimePoint> parse_time(std::string_view text);

[[nodiscard]] std::string_view to_text(AppointmentStatus status);
[[nodiscard]] std::optional<AppointmentStatus> parse_status(std::string_view text);

}  // namespace clinic::detail
