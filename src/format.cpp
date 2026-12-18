#include "format.hpp"

#include <charconv>

namespace clinic::detail {

std::string pad(std::int64_t value, std::size_t width) {
    std::string text = std::to_string(value);
    if (text.size() < width) {
        text.insert(0, width - text.size(), '0');
    }
    return text;
}

std::optional<int> parse_int(std::string_view text) {
    int value = 0;
    if (text.empty() || text.front() < '0' || text.front() > '9') {
        return std::nullopt;
    }
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

std::string format_date(std::chrono::year_month_day date) {
    return pad(static_cast<int>(date.year()), 4) + "-" +
           pad(static_cast<std::int64_t>(static_cast<unsigned>(date.month())), 2) + "-" +
           pad(static_cast<std::int64_t>(static_cast<unsigned>(date.day())), 2);
}

std::optional<std::chrono::year_month_day> parse_date(std::string_view text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
        return std::nullopt;
    }
    const auto year = parse_int(text.substr(0, 4));
    const auto month = parse_int(text.substr(5, 2));
    const auto day = parse_int(text.substr(8, 2));
    if (!year || !month || !day) {
        return std::nullopt;
    }
    return std::chrono::year_month_day{std::chrono::year{*year},
                                       std::chrono::month{static_cast<unsigned>(*month)},
                                       std::chrono::day{static_cast<unsigned>(*day)}};
}

std::string format_time(TimePoint time) {
    const auto midnight = std::chrono::floor<std::chrono::days>(time);
    const auto minutes_of_day = static_cast<std::int64_t>((time - midnight).count());
    return format_date(std::chrono::year_month_day{midnight}) + "T" + pad(minutes_of_day / 60, 2) +
           ":" + pad(minutes_of_day % 60, 2);
}

std::optional<TimePoint> parse_time(std::string_view text) {
    if (text.size() != 16 || text[10] != 'T' || text[13] != ':') {
        return std::nullopt;
    }
    const auto date = parse_date(text.substr(0, 10));
    const auto hour = parse_int(text.substr(11, 2));
    const auto minute = parse_int(text.substr(14, 2));
    if (!date || !date->ok() || !hour || !minute || *hour > 23 || *minute > 59) {
        return std::nullopt;
    }
    return std::chrono::sys_days{*date} + std::chrono::hours{*hour} + std::chrono::minutes{*minute};
}

std::string_view to_text(AppointmentStatus status) {
    switch (status) {
        case AppointmentStatus::Scheduled:
            return "scheduled";
        case AppointmentStatus::Cancelled:
            return "cancelled";
        case AppointmentStatus::Completed:
            return "completed";
    }
    return "scheduled";
}

std::optional<AppointmentStatus> parse_status(std::string_view text) {
    if (text == "scheduled") {
        return AppointmentStatus::Scheduled;
    }
    if (text == "cancelled") {
        return AppointmentStatus::Cancelled;
    }
    if (text == "completed") {
        return AppointmentStatus::Completed;
    }
    return std::nullopt;
}

}  // namespace clinic::detail
