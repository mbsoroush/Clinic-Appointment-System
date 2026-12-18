#pragma once

#include <chrono>
#include <span>

#include "clinic/appointment.hpp"
#include "clinic/result.hpp"

namespace clinic {

struct WorkingHours {
    std::chrono::minutes open = std::chrono::hours{9};  // minutes after midnight, UTC
    std::chrono::minutes close = std::chrono::hours{17};
};

// Strategy pattern: each rule is a small polymorphic object that can veto a booking.
// Schedule holds them as std::unique_ptr<BookingRule>, so new rules need no change to Schedule.
class BookingRule {
public:
    virtual ~BookingRule() = default;

    [[nodiscard]] virtual Result<void> check(const Appointment& candidate,
                                             std::span<const Appointment> existing) const = 0;

protected:
    BookingRule() = default;
    BookingRule(const BookingRule&) = default;
    BookingRule(BookingRule&&) noexcept = default;
    BookingRule& operator=(const BookingRule&) = default;
    BookingRule& operator=(BookingRule&&) noexcept = default;
};

class WorkingHoursRule final : public BookingRule {
public:
    explicit WorkingHoursRule(WorkingHours hours) noexcept : hours_(hours) {}
    [[nodiscard]] Result<void> check(const Appointment& candidate,
                                     std::span<const Appointment> existing) const override;

private:
    WorkingHours hours_;
};

class DoctorAvailableRule final : public BookingRule {
public:
    [[nodiscard]] Result<void> check(const Appointment& candidate,
                                     std::span<const Appointment> existing) const override;
};

class PatientAvailableRule final : public BookingRule {
public:
    [[nodiscard]] Result<void> check(const Appointment& candidate,
                                     std::span<const Appointment> existing) const override;
};

}  // namespace clinic
