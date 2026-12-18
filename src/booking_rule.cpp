#include "clinic/booking_rule.hpp"

#include <algorithm>

namespace clinic {

Result<void> WorkingHoursRule::check(const Appointment& candidate,
                                     std::span<const Appointment> /*existing*/) const {
    const auto day = std::chrono::floor<std::chrono::days>(candidate.start());
    const TimePoint opening = day + hours_.open;
    const TimePoint closing = day + hours_.close;
    if (candidate.start() < opening || candidate.end() > closing) {
        return Error{ErrorCode::InvalidArgument, "appointment is outside working hours"};
    }
    return {};
}

Result<void> DoctorAvailableRule::check(const Appointment& candidate,
                                        std::span<const Appointment> existing) const {
    const bool busy = std::ranges::any_of(existing, [&](const Appointment& other) {
        return other.occupies_slot() && other.doctor_id() == candidate.doctor_id() &&
               other.overlaps(candidate.start(), candidate.end());
    });
    if (busy) {
        return Error{ErrorCode::Conflict, "doctor already has an appointment at that time"};
    }
    return {};
}

Result<void> PatientAvailableRule::check(const Appointment& candidate,
                                         std::span<const Appointment> existing) const {
    const bool busy = std::ranges::any_of(existing, [&](const Appointment& other) {
        return other.occupies_slot() && other.patient_id() == candidate.patient_id() &&
               other.overlaps(candidate.start(), candidate.end());
    });
    if (busy) {
        return Error{ErrorCode::Conflict, "patient already has an appointment at that time"};
    }
    return {};
}

}  // namespace clinic
