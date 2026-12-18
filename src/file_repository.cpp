#include "clinic/file_repository.hpp"

#include <charconv>
#include <cstdint>
#include <fstream>
#include <limits>
#include <optional>

#include "json_line.hpp"

namespace clinic {

namespace {

using detail::JsonObject;

constexpr std::int64_t kFormatVersion = 1;

// ---- small formatting helpers -------------------------------------------------

std::string pad(std::int64_t value, std::size_t width) {
    std::string text = std::to_string(value);
    if (text.size() < width) {
        text.insert(0, width - text.size(), '0');
    }
    return text;
}

std::optional<int> parse_number(std::string_view text) {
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
    const auto year = parse_number(text.substr(0, 4));
    const auto month = parse_number(text.substr(5, 2));
    const auto day = parse_number(text.substr(8, 2));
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
    const auto hour = parse_number(text.substr(11, 2));
    const auto minute = parse_number(text.substr(14, 2));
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

// ---- encoding -----------------------------------------------------------------

JsonObject header_record() {
    JsonObject record;
    record.add_string("type", "header");
    record.add_int("format", kFormatVersion);
    return record;
}

JsonObject encode(const Patient& patient) {
    JsonObject record;
    record.add_string("type", "patient");
    record.add_string("id", patient.id().value());
    record.add_string("name", patient.name());
    record.add_string("phone", patient.phone().value());
    record.add_string("birth", format_date(patient.birth_date()));
    return record;
}

JsonObject encode(const Doctor& doctor) {
    JsonObject record;
    record.add_string("type", "doctor");
    record.add_string("id", doctor.id().value());
    record.add_string("name", doctor.name());
    record.add_string("phone", doctor.phone().value());
    record.add_string("specialty", doctor.specialty());
    return record;
}

JsonObject encode(const Appointment& appointment) {
    JsonObject record;
    record.add_string("type", "appointment");
    record.add_int("id", static_cast<std::int64_t>(appointment.id().value));
    record.add_string("doctor", appointment.doctor_id().value());
    record.add_string("patient", appointment.patient_id().value());
    record.add_string("start", format_time(appointment.start()));
    record.add_int("minutes", static_cast<std::int64_t>(appointment.duration().count()));
    record.add_string("status", std::string{to_text(appointment.status())});
    record.add_string("note", appointment.note());
    return record;
}

// ---- decoding -----------------------------------------------------------------

Result<NationalId> field_national_id(const JsonObject& record, std::string_view key) {
    auto text = record.get_string(key);
    if (!text) {
        return text.error();
    }
    return NationalId::create(text.value());
}

Result<PhoneNumber> field_phone(const JsonObject& record, std::string_view key) {
    auto text = record.get_string(key);
    if (!text) {
        return text.error();
    }
    return PhoneNumber::create(text.value());
}

Result<Patient> decode_patient(const JsonObject& record) {
    auto id = field_national_id(record, "id");
    auto name = record.get_string("name");
    auto phone = field_phone(record, "phone");
    auto birth_text = record.get_string("birth");
    if (!id) {
        return id.error();
    }
    if (!name) {
        return name.error();
    }
    if (!phone) {
        return phone.error();
    }
    if (!birth_text) {
        return birth_text.error();
    }
    const auto birth = parse_date(birth_text.value());
    if (!birth) {
        return Error{ErrorCode::ParseError, "birth must look like YYYY-MM-DD"};
    }
    return Patient::create(std::move(id).value(), name.value(), std::move(phone).value(), *birth);
}

Result<Doctor> decode_doctor(const JsonObject& record) {
    auto id = field_national_id(record, "id");
    auto name = record.get_string("name");
    auto phone = field_phone(record, "phone");
    auto specialty = record.get_string("specialty");
    if (!id) {
        return id.error();
    }
    if (!name) {
        return name.error();
    }
    if (!phone) {
        return phone.error();
    }
    if (!specialty) {
        return specialty.error();
    }
    return Doctor::create(std::move(id).value(), name.value(), std::move(phone).value(),
                          specialty.value());
}

Result<Appointment> decode_appointment(const JsonObject& record) {
    auto raw_id = record.get_int("id");
    auto doctor = field_national_id(record, "doctor");
    auto patient = field_national_id(record, "patient");
    auto start_text = record.get_string("start");
    auto minutes = record.get_int("minutes");
    auto status_text = record.get_string("status");
    auto note = record.get_string("note");
    if (!raw_id) {
        return raw_id.error();
    }
    if (!doctor) {
        return doctor.error();
    }
    if (!patient) {
        return patient.error();
    }
    if (!start_text) {
        return start_text.error();
    }
    if (!minutes) {
        return minutes.error();
    }
    if (!status_text) {
        return status_text.error();
    }
    if (!note) {
        return note.error();
    }
    constexpr auto kMaxId = static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max());
    if (raw_id.value() < 1 || raw_id.value() > kMaxId) {
        return Error{ErrorCode::InvalidArgument, "appointment id is out of range"};
    }
    const auto start = parse_time(start_text.value());
    if (!start) {
        return Error{ErrorCode::ParseError, "start must look like YYYY-MM-DDTHH:MM"};
    }
    const auto status = parse_status(status_text.value());
    if (!status) {
        return Error{ErrorCode::ParseError, "unknown appointment status"};
    }
    return Appointment::restore(AppointmentId{static_cast<std::uint32_t>(raw_id.value())},
                                std::move(doctor).value(), std::move(patient).value(), *start,
                                std::chrono::minutes{minutes.value()}, *status, note.value());
}

Error at_line(std::size_t line_number, const Error& error) {
    return Error{error.code, "line " + std::to_string(line_number) + ": " + error.message};
}

Error io_error(const std::string& what, const std::filesystem::path& path) {
    return Error{ErrorCode::IoError, what + ": " + path.string()};
}

// RAII: removes the temporary file unless release() says the rename succeeded.
class TempFileGuard {
public:
    explicit TempFileGuard(std::filesystem::path path) : path_(std::move(path)) {}
    ~TempFileGuard() {
        if (armed_) {
            std::error_code ignored;
            std::filesystem::remove(path_, ignored);
        }
    }
    TempFileGuard(const TempFileGuard&) = delete;
    TempFileGuard& operator=(const TempFileGuard&) = delete;

    void release() noexcept { armed_ = false; }

private:
    std::filesystem::path path_;
    bool armed_ = true;
};

}  // namespace

Result<ClinicData> FileRepository::load() const {
    std::error_code ec;
    if (!std::filesystem::exists(path_, ec)) {
        return ClinicData{};
    }
    if (!std::filesystem::is_regular_file(path_, ec)) {
        return io_error("not a regular file", path_);
    }
    std::ifstream in(path_, std::ios::binary);
    if (!in) {
        return io_error("cannot open", path_);
    }

    ClinicData data;
    bool seen_header = false;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(in, line)) {
        ++line_number;
        if (line.find_first_not_of(" \t\r") == std::string::npos) {
            continue;
        }
        auto record = JsonObject::parse(line);
        if (!record) {
            return at_line(line_number, record.error());
        }
        auto type = record.value().get_string("type");
        if (!type) {
            return at_line(line_number, type.error());
        }
        if (!seen_header) {
            auto version = record.value().get_int("format");
            if (type.value() != "header" || !version) {
                return at_line(line_number, Error{ErrorCode::ParseError, "missing header record"});
            }
            if (version.value() != kFormatVersion) {
                return at_line(line_number,
                               Error{ErrorCode::ParseError, "unsupported file format version"});
            }
            seen_header = true;
        } else if (type.value() == "patient") {
            auto patient = decode_patient(record.value());
            if (!patient) {
                return at_line(line_number, patient.error());
            }
            data.patients.push_back(std::move(patient).value());
        } else if (type.value() == "doctor") {
            auto doctor = decode_doctor(record.value());
            if (!doctor) {
                return at_line(line_number, doctor.error());
            }
            data.doctors.push_back(std::move(doctor).value());
        } else if (type.value() == "appointment") {
            auto appointment = decode_appointment(record.value());
            if (!appointment) {
                return at_line(line_number, appointment.error());
            }
            data.appointments.push_back(std::move(appointment).value());
        } else {
            return at_line(line_number, Error{ErrorCode::ParseError, "unknown record type"});
        }
    }
    if (in.bad()) {
        return io_error("read failed", path_);
    }
    if (!seen_header) {
        return Error{ErrorCode::ParseError, "data file has no header record"};
    }
    if (auto checked = check_integrity(data); !checked) {
        return checked.error();
    }
    return data;
}

Result<void> FileRepository::save(const ClinicData& data) {
    if (auto checked = check_integrity(data); !checked) {
        return checked.error();
    }
    std::filesystem::path temp_path = path_;
    temp_path += ".tmp";
    TempFileGuard guard{temp_path};
    {
        std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
        if (!out) {
            return io_error("cannot create temporary file", temp_path);
        }
        out << header_record().to_line() << '\n';
        for (const auto& patient : data.patients) {
            out << encode(patient).to_line() << '\n';
        }
        for (const auto& doctor : data.doctors) {
            out << encode(doctor).to_line() << '\n';
        }
        for (const auto& appointment : data.appointments) {
            out << encode(appointment).to_line() << '\n';
        }
        out.flush();
        if (!out) {
            return io_error("write failed", temp_path);
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp_path, path_, ec);
    if (ec) {
        return Error{ErrorCode::IoError, "cannot replace " + path_.string() + ": " + ec.message()};
    }
    guard.release();
    return {};
}

}  // namespace clinic
