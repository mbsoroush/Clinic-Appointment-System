#pragma once

#include <chrono>
#include <string>
#include <string_view>

#include "clinic/national_id.hpp"
#include "clinic/phone_number.hpp"
#include "clinic/result.hpp"

namespace clinic {

// Abstract base class: behavior that differs per kind of person is virtual.
class Person {
public:
    virtual ~Person() = default;

    [[nodiscard]] const NationalId& id() const noexcept { return id_; }
    [[nodiscard]] const std::string& name() const noexcept { return name_; }
    [[nodiscard]] const PhoneNumber& phone() const noexcept { return phone_; }

    [[nodiscard]] virtual std::string_view role() const noexcept = 0;
    [[nodiscard]] virtual std::string describe() const = 0;

protected:
    Person(NationalId id, std::string name, PhoneNumber phone);

    // Rule of five: declaring a destructor stops the compiler from generating
    // moves, so all five are spelled out. They are protected so that code cannot
    // copy through a Person& and "slice" off the derived part.
    Person(const Person&) = default;
    Person(Person&&) noexcept = default;
    Person& operator=(const Person&) = default;
    Person& operator=(Person&&) noexcept = default;

private:
    NationalId id_;
    std::string name_;
    PhoneNumber phone_;
};

// Derived classes add only values, so they follow the rule of zero:
// no special member functions written, the compiler's versions are correct.
class Patient final : public Person {
public:
    // Uses today's date (UTC, system clock) to reject birth dates in the future.
    [[nodiscard]] static Result<Patient> create(NationalId id, std::string_view name,
                                                PhoneNumber phone,
                                                std::chrono::year_month_day birth_date);
    // Same, with "today" passed in, which keeps the check testable.
    [[nodiscard]] static Result<Patient> create(NationalId id, std::string_view name,
                                                PhoneNumber phone,
                                                std::chrono::year_month_day birth_date,
                                                std::chrono::year_month_day today);

    [[nodiscard]] std::chrono::year_month_day birth_date() const noexcept { return birth_date_; }

    [[nodiscard]] std::string_view role() const noexcept override { return "patient"; }
    [[nodiscard]] std::string describe() const override;

private:
    Patient(NationalId id, std::string name, PhoneNumber phone,
            std::chrono::year_month_day birth_date);

    std::chrono::year_month_day birth_date_;
};

class Doctor final : public Person {
public:
    [[nodiscard]] static Result<Doctor> create(NationalId id, std::string_view name,
                                               PhoneNumber phone, std::string_view specialty);

    [[nodiscard]] const std::string& specialty() const noexcept { return specialty_; }

    [[nodiscard]] std::string_view role() const noexcept override { return "doctor"; }
    [[nodiscard]] std::string describe() const override;

private:
    Doctor(NationalId id, std::string name, PhoneNumber phone, std::string specialty);

    std::string specialty_;
};

}  // namespace clinic
