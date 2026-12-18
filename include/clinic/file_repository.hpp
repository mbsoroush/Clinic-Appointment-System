#pragma once

#include <filesystem>

#include "clinic/repository.hpp"

namespace clinic {

// Stores everything in one human-readable JSON-lines file (one record per line).
// save() writes a temporary file and renames it over the target, so a crash or a
// full disk can never leave a half-written data file behind.
class FileRepository final : public Repository {
public:
    explicit FileRepository(std::filesystem::path path) : path_(std::move(path)) {}

    // A missing file is not an error: it means "no data yet" and yields empty data.
    [[nodiscard]] Result<ClinicData> load() const override;
    [[nodiscard]] Result<void> save(const ClinicData& data) override;

private:
    std::filesystem::path path_;
};

}  // namespace clinic
