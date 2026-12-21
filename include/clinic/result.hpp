#pragma once

#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace clinic {

enum class ErrorCode { InvalidArgument, NotFound, Conflict, IoError, ParseError };

// False positive of the analyzer: it does not track which std::variant member is active.
// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign)
struct Error {
    ErrorCode code{ErrorCode::InvalidArgument};
    std::string message;

    friend bool operator==(const Error&, const Error&) = default;
};

// Holds either a T or an Error. Own implementation because std::expected needs C++23.
// [[nodiscard]] on the class makes the compiler warn when a Result is ignored.
template <typename T>
class [[nodiscard]] Result {
public:
    Result(T value) : data_(std::move(value)) {}
    Result(Error error) : data_(std::move(error)) {}

    [[nodiscard]] bool has_value() const noexcept { return data_.index() == 0; }
    explicit operator bool() const noexcept { return has_value(); }

    // value() throws std::bad_variant_access if there is an error: check first.
    [[nodiscard]] T& value() & { return std::get<0>(data_); }
    [[nodiscard]] const T& value() const& { return std::get<0>(data_); }
    [[nodiscard]] T&& value() && { return std::get<0>(std::move(data_)); }

    [[nodiscard]] const Error& error() const { return std::get<1>(data_); }

    template <typename U>
    [[nodiscard]] T value_or(U&& fallback) const& {
        return has_value() ? value() : static_cast<T>(std::forward<U>(fallback));
    }

private:
    std::variant<T, Error> data_;
};

// For operations that return nothing on success.
template <>
class [[nodiscard]] Result<void> {
public:
    Result() = default;
    Result(Error error) : error_(std::move(error)) {}

    [[nodiscard]] bool has_value() const noexcept { return !error_.has_value(); }
    explicit operator bool() const noexcept { return has_value(); }
    // value() throws std::bad_optional_access if there is no error: check first.
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
    [[nodiscard]] const Error& error() const { return error_.value(); }

private:
    std::optional<Error> error_;
};

}  // namespace clinic
