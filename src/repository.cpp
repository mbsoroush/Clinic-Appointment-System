#include "clinic/repository.hpp"

#include <algorithm>

namespace clinic {

namespace {

template <typename Person>
bool has_duplicate_ids(const std::vector<Person>& people) {
    std::vector<NationalId> ids;
    ids.reserve(people.size());
    for (const auto& person : people) {
        ids.push_back(person.id());
    }
    std::ranges::sort(ids);
    return std::ranges::adjacent_find(ids) != ids.end();
}

}  // namespace

const Patient* find_patient(const ClinicData& data, const NationalId& id) noexcept {
    const auto it = std::ranges::find(data.patients, id, &Patient::id);
    return it == data.patients.end() ? nullptr : &*it;
}

const Doctor* find_doctor(const ClinicData& data, const NationalId& id) noexcept {
    const auto it = std::ranges::find(data.doctors, id, &Doctor::id);
    return it == data.doctors.end() ? nullptr : &*it;
}

Result<void> check_integrity(const ClinicData& data) {
    if (has_duplicate_ids(data.patients)) {
        return Error{ErrorCode::Conflict, "two patients share the same national id"};
    }
    if (has_duplicate_ids(data.doctors)) {
        return Error{ErrorCode::Conflict, "two doctors share the same national id"};
    }
    for (const auto& appointment : data.appointments) {
        const bool doctor_known = std::ranges::any_of(
            data.doctors, [&](const Doctor& d) { return d.id() == appointment.doctor_id(); });
        if (!doctor_known) {
            return Error{ErrorCode::NotFound, "an appointment refers to an unknown doctor"};
        }
        const bool patient_known = std::ranges::any_of(
            data.patients, [&](const Patient& p) { return p.id() == appointment.patient_id(); });
        if (!patient_known) {
            return Error{ErrorCode::NotFound, "an appointment refers to an unknown patient"};
        }
    }
    return {};
}

Result<void> InMemoryRepository::save(const ClinicData& data) {
    if (auto checked = check_integrity(data); !checked) {
        return checked.error();
    }
    data_ = data;
    return {};
}

}  // namespace clinic
