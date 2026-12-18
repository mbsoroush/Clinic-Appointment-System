#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "clinic/appointment.hpp"
#include "clinic/booking_rule.hpp"
#include "clinic/national_id.hpp"
#include "clinic/result.hpp"

namespace clinic {

// The scheduling core: pure in-memory logic, no I/O, so it is easy to unit test.
// It is move-only because it owns polymorphic rules through unique_ptr.
class Schedule {
public:
    explicit Schedule(WorkingHours hours = {});

    ~Schedule() = default;
    Schedule(const Schedule&) = delete;
    Schedule& operator=(const Schedule&) = delete;
    Schedule(Schedule&&) noexcept = default;
    Schedule& operator=(Schedule&&) noexcept = default;

    // Rebuilds a schedule from stored appointments, re-checking ids and every booking rule.
    [[nodiscard]] static Result<Schedule> restore(std::vector<Appointment> appointments,
                                                  WorkingHours hours = {});

    void add_rule(std::unique_ptr<BookingRule> rule);

    [[nodiscard]] Result<AppointmentId> book(const NationalId& doctor, const NationalId& patient,
                                             TimePoint start, std::chrono::minutes duration);
    [[nodiscard]] Result<void> cancel(AppointmentId id);
    [[nodiscard]] Result<void> complete(AppointmentId id, std::string_view visit_note);

    [[nodiscard]] const Appointment* find(AppointmentId id) const noexcept;
    [[nodiscard]] std::span<const Appointment> appointments() const noexcept {
        return appointments_;
    }

    // Non-cancelled appointments of a doctor on one day, earliest first.
    [[nodiscard]] std::vector<Appointment> doctor_day(const NationalId& doctor,
                                                      std::chrono::year_month_day day) const;
    // Every appointment of a patient (any status), earliest first.
    [[nodiscard]] std::vector<Appointment> patient_history(const NationalId& patient) const;
    // Start times within working hours where a doctor is free for `length`, stepping by `length`.
    [[nodiscard]] std::vector<TimePoint> free_slots(const NationalId& doctor,
                                                    std::chrono::year_month_day day,
                                                    std::chrono::minutes length) const;

private:
    [[nodiscard]] Appointment* find_mutable(AppointmentId id) noexcept;

    WorkingHours hours_;
    std::vector<Appointment> appointments_;
    std::vector<std::unique_ptr<BookingRule>> rules_;
    std::uint32_t next_id_{1};
};

}  // namespace clinic
