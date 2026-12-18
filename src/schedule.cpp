#include "clinic/schedule.hpp"

#include <algorithm>
#include <iterator>

namespace clinic {

namespace {

std::chrono::year_month_day day_of(TimePoint t) {
    return std::chrono::year_month_day{std::chrono::floor<std::chrono::days>(t)};
}

}  // namespace

Schedule::Schedule(WorkingHours hours) : hours_(hours) {
    rules_.push_back(std::make_unique<WorkingHoursRule>(hours_));
    rules_.push_back(std::make_unique<DoctorAvailableRule>());
    rules_.push_back(std::make_unique<PatientAvailableRule>());
}

Result<Schedule> Schedule::restore(std::vector<Appointment> appointments, WorkingHours hours) {
    Schedule schedule{hours};
    for (auto& appointment : appointments) {
        if (schedule.find(appointment.id()) != nullptr) {
            return Error{ErrorCode::Conflict, "duplicate appointment id in stored data"};
        }
        if (appointment.occupies_slot()) {
            for (const auto& rule : schedule.rules_) {
                if (auto verdict = rule->check(appointment, schedule.appointments_); !verdict) {
                    return verdict.error();
                }
            }
        }
        schedule.next_id_ = std::max(schedule.next_id_, appointment.id().value + 1);
        schedule.appointments_.push_back(std::move(appointment));
    }
    return Result<Schedule>{std::move(schedule)};
}

void Schedule::add_rule(std::unique_ptr<BookingRule> rule) { rules_.push_back(std::move(rule)); }

Result<AppointmentId> Schedule::book(const NationalId& doctor, const NationalId& patient,
                                     TimePoint start, std::chrono::minutes duration) {
    auto candidate = Appointment::create(AppointmentId{next_id_}, doctor, patient, start, duration);
    if (!candidate) {
        return candidate.error();
    }
    for (const auto& rule : rules_) {
        if (auto verdict = rule->check(candidate.value(), appointments_); !verdict) {
            return verdict.error();
        }
    }
    appointments_.push_back(std::move(candidate).value());
    return AppointmentId{next_id_++};
}

Result<void> Schedule::cancel(AppointmentId id) {
    Appointment* appointment = find_mutable(id);
    if (appointment == nullptr) {
        return Error{ErrorCode::NotFound, "no such appointment"};
    }
    return appointment->cancel();
}

Result<void> Schedule::complete(AppointmentId id, std::string_view visit_note) {
    Appointment* appointment = find_mutable(id);
    if (appointment == nullptr) {
        return Error{ErrorCode::NotFound, "no such appointment"};
    }
    return appointment->complete(visit_note);
}

const Appointment* Schedule::find(AppointmentId id) const noexcept {
    const auto it = std::ranges::find(appointments_, id, &Appointment::id);
    return it == appointments_.end() ? nullptr : &*it;
}

Appointment* Schedule::find_mutable(AppointmentId id) noexcept {
    const auto it = std::ranges::find(appointments_, id, &Appointment::id);
    return it == appointments_.end() ? nullptr : &*it;
}

std::vector<Appointment> Schedule::doctor_day(const NationalId& doctor,
                                              std::chrono::year_month_day day) const {
    std::vector<Appointment> result;
    std::ranges::copy_if(appointments_, std::back_inserter(result), [&](const Appointment& a) {
        return a.occupies_slot() && a.doctor_id() == doctor && day_of(a.start()) == day;
    });
    std::ranges::sort(result, {}, &Appointment::start);
    return result;
}

std::vector<Appointment> Schedule::patient_history(const NationalId& patient) const {
    std::vector<Appointment> result;
    std::ranges::copy_if(appointments_, std::back_inserter(result),
                         [&](const Appointment& a) { return a.patient_id() == patient; });
    std::ranges::sort(result, {}, &Appointment::start);
    return result;
}

std::vector<TimePoint> Schedule::free_slots(const NationalId& doctor,
                                            std::chrono::year_month_day day,
                                            std::chrono::minutes length) const {
    std::vector<TimePoint> slots;
    if (!day.ok() || length <= std::chrono::minutes::zero()) {
        return slots;
    }
    const std::chrono::sys_days midnight{day};
    const TimePoint closing = midnight + hours_.close;
    for (TimePoint t = midnight + hours_.open; t + length <= closing; t += length) {
        const bool taken = std::ranges::any_of(appointments_, [&](const Appointment& a) {
            return a.occupies_slot() && a.doctor_id() == doctor && a.overlaps(t, t + length);
        });
        if (!taken) {
            slots.push_back(t);
        }
    }
    return slots;
}

}  // namespace clinic
