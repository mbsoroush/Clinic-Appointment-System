#pragma once

#include <string>
#include <string_view>

#include "clinic/result.hpp"

namespace clinic {

// Strong type: a NationalId can only exist if it passed validation.
// The constructor is private, so the only way in is create().
class NationalId {
public:
    [[nodiscard]] static Result<NationalId> create(std::string_view text);

    [[nodiscard]] const std::string& value() const noexcept { return value_; }

    friend bool operator==(const NationalId&, const NationalId&) = default;
    friend auto operator<=>(const NationalId&, const NationalId&) = default;

private:
    explicit NationalId(std::string value) : value_(std::move(value)) {}

    std::string value_;
};

}  // namespace clinic
