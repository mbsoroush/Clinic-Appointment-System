#pragma once

#include <string>
#include <string_view>

#include "clinic/result.hpp"

namespace clinic {

// Stored normalized: optional leading '+', then 7 to 15 digits.
class PhoneNumber {
public:
    [[nodiscard]] static Result<PhoneNumber> create(std::string_view text);

    [[nodiscard]] const std::string& value() const noexcept { return value_; }

    friend bool operator==(const PhoneNumber&, const PhoneNumber&) = default;

private:
    explicit PhoneNumber(std::string value) : value_(std::move(value)) {}

    std::string value_;
};

}  // namespace clinic
