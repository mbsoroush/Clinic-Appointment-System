#include "clinic/appointment.hpp"

#include "text.hpp"

namespace clinic {

Appointment::Appointment(AppointmentId id, NationalId doctor, NationalId patient, TimePoint start,
                         std::chrono::minutes duration)
    : id_(id),
      doctor_(std::move(doctor)),
      patient_(std::move(patient)),
      start_(start),
      duration_(duration) {}

Result<Appointment> Appointment::create(AppointmentId id, NationalId doctor, NationalId patient,
                                        TimePoint start, std::chrono::minutes duration) {
    if (duration <= std::chrono::minutes::zero() || duration > kMaxDuration) {
        return Error{ErrorCode::InvalidArgument, "duration must be between 1 and 480 minutes"};
    }
    if (doctor == patient) {
        return Error{ErrorCode::InvalidArgument, "doctor and patient must be different people"};
    }
    return Appointment{id, std::move(doctor), std::move(patient), start, duration};
}

Result<Appointment> Appointment::restore(AppointmentId id, NationalId doctor, NationalId patient,
                                         TimePoint start, std::chrono::minutes duration,
                                         AppointmentStatus status, std::string_view visit_note) {
    auto appointment = create(id, std::move(doctor), std::move(patient), start, duration);
    if (!appointment) {
        return appointment.error();
    }
    if (status != AppointmentStatus::Completed && !visit_note.empty()) {
        return Error{ErrorCode::InvalidArgument, "only a completed appointment has a note"};
    }
    Result<void> transition;
    if (status == AppointmentStatus::Cancelled) {
        transition = appointment.value().cancel();
    } else if (status == AppointmentStatus::Completed) {
        transition = appointment.value().complete(visit_note);
    }
    if (!transition) {
        return transition.error();
    }
    return appointment;
}

Result<void> Appointment::cancel() {
    if (status_ != AppointmentStatus::Scheduled) {
        return Error{ErrorCode::Conflict, "only a scheduled appointment can be cancelled"};
    }
    status_ = AppointmentStatus::Cancelled;
    return {};
}

Result<void> Appointment::complete(std::string_view visit_note) {
    if (status_ != AppointmentStatus::Scheduled) {
        return Error{ErrorCode::Conflict, "only a scheduled appointment can be completed"};
    }
    auto clean = detail::clean_text(visit_note, "visit note", kMaxNoteLength);
    if (!clean) {
        return clean.error();
    }
    note_ = std::move(clean).value();
    status_ = AppointmentStatus::Completed;
    return {};
}

}  // namespace clinic
