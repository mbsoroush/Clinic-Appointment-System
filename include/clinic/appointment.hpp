#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

#include "clinic/national_id.hpp"
#include "clinic/result.hpp"

namespace clinic {

// Whole-minute precision, UTC. (No time zones: kept out of scope on purpose.)
using TimePoint = std::chrono::sys_time<std::chrono::minutes>;

struct AppointmentId {
    std::uint32_t value{};

    friend bool operator==(const AppointmentId&, const AppointmentId&) = default;
    friend auto operator<=>(const AppointmentId&, const AppointmentId&) = default;
};

enum class AppointmentStatus { Scheduled, Cancelled, Completed };

// A value type (rule of zero). Its state machine is the only way status changes:
// Scheduled -> Cancelled, or Scheduled -> Completed (with a visit note).
class Appointment {
public:
    static constexpr std::chrono::minutes kMaxDuration{480};
    static constexpr std::size_t kMaxNoteLength = 500;

    [[nodiscard]] static Result<Appointment> create(AppointmentId id, NationalId doctor,
                                                    NationalId patient, TimePoint start,
                                                    std::chrono::minutes duration);

    // Rebuilds a stored appointment by replaying its state machine, so loaded data is
    // validated by exactly the same rules as new data.
    [[nodiscard]] static Result<Appointment> restore(AppointmentId id, NationalId doctor,
                                                     NationalId patient, TimePoint start,
                                                     std::chrono::minutes duration,
                                                     AppointmentStatus status,
                                                     std::string_view visit_note);

    [[nodiscard]] AppointmentId id() const noexcept { return id_; }
    [[nodiscard]] const NationalId& doctor_id() const noexcept { return doctor_; }
    [[nodiscard]] const NationalId& patient_id() const noexcept { return patient_; }
    [[nodiscard]] TimePoint start() const noexcept { return start_; }
    [[nodiscard]] std::chrono::minutes duration() const noexcept { return duration_; }
    [[nodiscard]] TimePoint end() const noexcept { return start_ + duration_; }
    [[nodiscard]] AppointmentStatus status() const noexcept { return status_; }
    [[nodiscard]] const std::string& note() const noexcept { return note_; }

    // A cancelled appointment frees its slot; scheduled and completed ones do not.
    [[nodiscard]] bool occupies_slot() const noexcept {
        return status_ != AppointmentStatus::Cancelled;
    }

    // Intervals are half-open [start, end): back-to-back appointments do not overlap.
    [[nodiscard]] bool overlaps(TimePoint other_start, TimePoint other_end) const noexcept {
        return start_ < other_end && other_start < end();
    }

    [[nodiscard]] Result<void> cancel();
    [[nodiscard]] Result<void> complete(std::string_view visit_note);

private:
    Appointment(AppointmentId id, NationalId doctor, NationalId patient, TimePoint start,
                std::chrono::minutes duration);

    AppointmentId id_;
    NationalId doctor_;
    NationalId patient_;
    TimePoint start_;
    std::chrono::minutes duration_;
    AppointmentStatus status_{AppointmentStatus::Scheduled};
    std::string note_;
};

}  // namespace clinic
