#pragma once

#include <vector>

#include "clinic/appointment.hpp"
#include "clinic/person.hpp"
#include "clinic/result.hpp"

namespace clinic {

// Everything the clinic knows, as plain data. Logic works on this, never on files.
struct ClinicData {
    std::vector<Patient> patients;
    std::vector<Doctor> doctors;
    std::vector<Appointment> appointments;
};

[[nodiscard]] const Patient* find_patient(const ClinicData& data, const NationalId& id) noexcept;
[[nodiscard]] const Doctor* find_doctor(const ClinicData& data, const NationalId& id) noexcept;

// Rejects duplicate ids and appointments that point at an unknown doctor or patient.
[[nodiscard]] Result<void> check_integrity(const ClinicData& data);

// Abstract storage interface: the rest of the program depends only on this,
// so how data is kept (file, memory, later a database) can change freely.
class Repository {
public:
    virtual ~Repository() = default;

    [[nodiscard]] virtual Result<ClinicData> load() const = 0;
    [[nodiscard]] virtual Result<void> save(const ClinicData& data) = 0;

protected:
    Repository() = default;
    Repository(const Repository&) = default;
    Repository(Repository&&) noexcept = default;
    Repository& operator=(const Repository&) = default;
    Repository& operator=(Repository&&) noexcept = default;
};

// Keeps data in memory. Useful for tests and as a second implementation of the interface.
class InMemoryRepository final : public Repository {
public:
    [[nodiscard]] Result<ClinicData> load() const override { return data_; }
    [[nodiscard]] Result<void> save(const ClinicData& data) override;

private:
    ClinicData data_;
};

}  // namespace clinic
