#include "clinic/report.hpp"

#include <algorithm>
#include <sstream>

#include "format.hpp"

namespace clinic {

namespace {

std::string clock_time(TimePoint time) {
    return detail::format_time(time).substr(11);  // "YYYY-MM-DDTHH:MM" -> "HH:MM"
}

}  // namespace

std::vector<DoctorLoad> busiest_doctors(const ClinicData& data, const Schedule& schedule,
                                        std::size_t top) {
    std::vector<DoctorLoad> loads;
    for (const auto& doctor : data.doctors) {
        const auto count =
            std::ranges::count_if(schedule.appointments(), [&](const Appointment& a) {
                return a.occupies_slot() && a.doctor_id() == doctor.id();
            });
        if (count > 0) {
            loads.push_back({doctor.id(), static_cast<std::size_t>(count)});
        }
    }
    std::ranges::sort(loads, [](const DoctorLoad& a, const DoctorLoad& b) {
        return a.appointments != b.appointments ? a.appointments > b.appointments
                                                : a.doctor < b.doctor;
    });
    if (loads.size() > top) {
        loads.erase(loads.begin() + static_cast<std::ptrdiff_t>(top), loads.end());
    }
    return loads;
}

Result<std::string> doctor_day_report(const ClinicData& data, const Schedule& schedule,
                                      const NationalId& doctor, std::chrono::year_month_day day) {
    const Doctor* found = find_doctor(data, doctor);
    if (found == nullptr) {
        return Error{ErrorCode::NotFound, "unknown doctor"};
    }
    std::ostringstream out;
    out << "Schedule for " << found->name() << " (" << found->specialty() << ") on "
        << detail::format_date(day) << '\n';
    const auto appointments = schedule.doctor_day(doctor, day);
    if (appointments.empty()) {
        out << "  no appointments\n";
    }
    for (const auto& a : appointments) {
        const Patient* patient = find_patient(data, a.patient_id());
        out << "  " << clock_time(a.start()) << '-' << clock_time(a.end()) << "  #" << a.id().value
            << "  " << (patient != nullptr ? patient->name() : "?") << "  ["
            << detail::to_text(a.status()) << ']';
        if (!a.note().empty()) {
            out << "  " << a.note();
        }
        out << '\n';
    }
    return out.str();
}

Result<std::string> patient_history_report(const ClinicData& data, const Schedule& schedule,
                                           const NationalId& patient) {
    const Patient* found = find_patient(data, patient);
    if (found == nullptr) {
        return Error{ErrorCode::NotFound, "unknown patient"};
    }
    std::ostringstream out;
    out << "History of " << found->name() << " (" << found->id().value() << ")\n";
    const auto appointments = schedule.patient_history(patient);
    if (appointments.empty()) {
        out << "  no appointments\n";
    }
    for (const auto& a : appointments) {
        const Doctor* doctor = find_doctor(data, a.doctor_id());
        out << "  " << detail::format_time(a.start()) << "  " << a.duration().count() << " min  #"
            << a.id().value << "  " << (doctor != nullptr ? doctor->name() : "?") << "  ["
            << detail::to_text(a.status()) << ']';
        if (!a.note().empty()) {
            out << "  " << a.note();
        }
        out << '\n';
    }
    return out.str();
}

Result<std::string> free_slots_report(const ClinicData& data, const Schedule& schedule,
                                      const NationalId& doctor, std::chrono::year_month_day day,
                                      std::chrono::minutes length) {
    const Doctor* found = find_doctor(data, doctor);
    if (found == nullptr) {
        return Error{ErrorCode::NotFound, "unknown doctor"};
    }
    std::ostringstream out;
    out << "Free " << length.count() << "-minute slots for " << found->name() << " on "
        << detail::format_date(day) << '\n';
    const auto slots = schedule.free_slots(doctor, day, length);
    if (slots.empty()) {
        out << "  no free slots\n";
    }
    for (const TimePoint start : slots) {
        out << "  " << clock_time(start) << '-' << clock_time(start + length) << '\n';
    }
    return out.str();
}

std::string busiest_report(const ClinicData& data, const Schedule& schedule, std::size_t top) {
    std::ostringstream out;
    out << "Busiest doctors\n";
    const auto loads = busiest_doctors(data, schedule, top);
    if (loads.empty()) {
        out << "  no appointments yet\n";
    }
    std::size_t rank = 1;
    for (const auto& load : loads) {
        const Doctor* doctor = find_doctor(data, load.doctor);
        out << "  " << rank++ << ". " << (doctor != nullptr ? doctor->name() : "?") << " ("
            << (doctor != nullptr ? doctor->specialty() : "?") << "): " << load.appointments
            << '\n';
    }
    return out.str();
}

}  // namespace clinic
