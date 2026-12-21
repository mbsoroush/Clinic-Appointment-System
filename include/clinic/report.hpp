#pragma once

#include <chrono>
#include <string>
#include <vector>

#include "clinic/repository.hpp"
#include "clinic/schedule.hpp"

namespace clinic {

struct DoctorLoad {
    NationalId doctor;
    std::size_t appointments{};
};

// Doctors ranked by non-cancelled appointments (ties: lower national id first).
// Doctors without appointments are left out.
[[nodiscard]] std::vector<DoctorLoad> busiest_doctors(const ClinicData& data,
                                                      const Schedule& schedule, std::size_t top);

// Reports are plain text so they are easy to print and to test.
[[nodiscard]] Result<std::string> doctor_day_report(const ClinicData& data,
                                                    const Schedule& schedule,
                                                    const NationalId& doctor,
                                                    std::chrono::year_month_day day);
[[nodiscard]] Result<std::string> patient_history_report(const ClinicData& data,
                                                         const Schedule& schedule,
                                                         const NationalId& patient);
[[nodiscard]] Result<std::string> free_slots_report(const ClinicData& data,
                                                    const Schedule& schedule,
                                                    const NationalId& doctor,
                                                    std::chrono::year_month_day day,
                                                    std::chrono::minutes length);
[[nodiscard]] std::string busiest_report(const ClinicData& data, const Schedule& schedule,
                                         std::size_t top);

}  // namespace clinic
