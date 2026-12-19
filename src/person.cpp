#include "clinic/person.hpp"

#include <iomanip>
#include <sstream>

#include "text.hpp"

namespace clinic {

namespace {

constexpr std::size_t kMaxTextLength = 100;

Result<std::string> clean_text(std::string_view text, std::string_view field) {
    return detail::clean_text(text, field, kMaxTextLength);
}

}  // namespace

Person::Person(NationalId id, std::string name, PhoneNumber phone)
    : id_(std::move(id)), name_(std::move(name)), phone_(std::move(phone)) {}

Patient::Patient(NationalId id, std::string name, PhoneNumber phone,
                 std::chrono::year_month_day birth_date)
    : Person(std::move(id), std::move(name), std::move(phone)), birth_date_(birth_date) {}

Result<Patient> Patient::create(NationalId id, std::string_view name, PhoneNumber phone,
                                std::chrono::year_month_day birth_date) {
    const std::chrono::year_month_day today{
        std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now())};
    return create(std::move(id), name, std::move(phone), birth_date, today);
}

Result<Patient> Patient::create(NationalId id, std::string_view name, PhoneNumber phone,
                                std::chrono::year_month_day birth_date,
                                std::chrono::year_month_day today) {
    auto clean_name = clean_text(name, "name");
    if (!clean_name) {
        return clean_name.error();
    }
    if (!birth_date.ok() || birth_date.year() < std::chrono::year{1900}) {
        return Error{ErrorCode::InvalidArgument, "birth date is not a valid date"};
    }
    if (birth_date > today) {
        return Error{ErrorCode::InvalidArgument, "birth date is in the future"};
    }
    return Patient{std::move(id), std::move(clean_name).value(), std::move(phone), birth_date};
}

std::string Patient::describe() const {
    std::ostringstream out;
    out << "Patient " << id().value() << " " << name() << " (born " << std::setfill('0')
        << std::setw(4) << static_cast<int>(birth_date_.year()) << '-' << std::setw(2)
        << static_cast<unsigned>(birth_date_.month()) << '-' << std::setw(2)
        << static_cast<unsigned>(birth_date_.day()) << ')';
    return out.str();
}

Doctor::Doctor(NationalId id, std::string name, PhoneNumber phone, std::string specialty)
    : Person(std::move(id), std::move(name), std::move(phone)), specialty_(std::move(specialty)) {}

Result<Doctor> Doctor::create(NationalId id, std::string_view name, PhoneNumber phone,
                              std::string_view specialty) {
    auto clean_name = clean_text(name, "name");
    if (!clean_name) {
        return clean_name.error();
    }
    auto clean_specialty = clean_text(specialty, "specialty");
    if (!clean_specialty) {
        return clean_specialty.error();
    }
    return Doctor{std::move(id), std::move(clean_name).value(), std::move(phone),
                  std::move(clean_specialty).value()};
}

std::string Doctor::describe() const {
    return "Doctor " + id().value() + " " + name() + " (" + specialty_ + ")";
}

}  // namespace clinic
