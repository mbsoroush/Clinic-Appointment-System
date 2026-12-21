#pragma once

#include <chrono>
#include <iosfwd>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "clinic/appointment.hpp"
#include "clinic/national_id.hpp"
#include "clinic/phone_number.hpp"
#include "clinic/repository.hpp"
#include "clinic/result.hpp"

namespace clinic {

// One small struct per command: parsing turns text into these typed values,
// so executing a command never has to deal with raw strings again.
struct AddPatient {
    NationalId id;
    std::string name;
    PhoneNumber phone;
    std::chrono::year_month_day birth_date{};
};
struct AddDoctor {
    NationalId id;
    std::string name;
    PhoneNumber phone;
    std::string specialty;
};
struct Book {
    NationalId doctor;
    NationalId patient;
    TimePoint start;
    std::chrono::minutes duration;
};
struct Cancel {
    AppointmentId id;
};
struct Complete {
    AppointmentId id;
    std::string note;
};
struct DoctorDay {
    NationalId doctor;
    std::chrono::year_month_day day{};
};
struct History {
    NationalId patient;
};
struct FreeSlots {
    NationalId doctor;
    std::chrono::year_month_day day{};
    std::chrono::minutes length;
};
struct Busiest {
    std::size_t top;
};
struct Shell {};
struct Help {};
struct Version {};

using Command = std::variant<AddPatient, AddDoctor, Book, Cancel, Complete, DoctorDay, History,
                             FreeSlots, Busiest, Shell, Help, Version>;

// args exclude the program name, e.g. {"book", "1111111111", ...}.
[[nodiscard]] Result<Command> parse_command(std::span<const std::string_view> args);

// Splits a typed line into words. Double quotes group words ("Dr. Test"), and an empty
// pair of quotes gives an empty word. An unterminated quote is an error.
[[nodiscard]] Result<std::vector<std::string>> split_command_line(std::string_view line);

// Runs one command against a repository. Returns 0 on success, 1 when the command
// failed (e.g. a booking conflict) and 2 when the command line itself was wrong.
// The `shell` command reads further commands from `in` until "exit" or end of input.
int run_cli(std::span<const std::string_view> args, Repository& repo, std::istream& in,
            std::ostream& out, std::ostream& err);

}  // namespace clinic
