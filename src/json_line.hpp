#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "clinic/result.hpp"

namespace clinic::detail {

using JsonValue = std::variant<std::string, std::int64_t>;

// Just enough JSON for one storage record per line: a flat object whose values are
// strings or integers. Written by hand so the project stays dependency-free.
class JsonObject {
public:
    void add_string(std::string key, std::string value);
    void add_int(std::string key, std::int64_t value);

    [[nodiscard]] std::string to_line() const;
    [[nodiscard]] static Result<JsonObject> parse(std::string_view line);

    [[nodiscard]] bool contains(std::string_view key) const noexcept {
        return find(key) != nullptr;
    }
    [[nodiscard]] Result<std::string> get_string(std::string_view key) const;
    [[nodiscard]] Result<std::int64_t> get_int(std::string_view key) const;

private:
    [[nodiscard]] const JsonValue* find(std::string_view key) const noexcept;

    std::vector<std::pair<std::string, JsonValue>> fields_;
};

}  // namespace clinic::detail
