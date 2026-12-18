#include "clinic/result.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <variant>

using clinic::Error;
using clinic::ErrorCode;
using clinic::Result;

TEST_CASE("Result holding a value") {
    Result<int> r = 42;
    REQUIRE(r.has_value());
    REQUIRE(r);
    REQUIRE(r.value() == 42);
    REQUIRE(r.value_or(7) == 42);
}

TEST_CASE("Result holding an error") {
    Result<int> r = Error{ErrorCode::NotFound, "missing"};
    REQUIRE_FALSE(r.has_value());
    REQUIRE(r.error().code == ErrorCode::NotFound);
    REQUIRE(r.error().message == "missing");
    REQUIRE(r.value_or(7) == 7);
    REQUIRE_THROWS_AS(r.value(), std::bad_variant_access);
}

TEST_CASE("Result moves its value out of an rvalue") {
    Result<std::string> r = std::string(100, 'x');
    const std::string s = std::move(r).value();
    REQUIRE(s.size() == 100);
}

TEST_CASE("Result<void> reports success or error") {
    Result<void> ok;
    REQUIRE(ok);
    Result<void> bad = Error{ErrorCode::IoError, "disk"};
    REQUIRE_FALSE(bad);
    REQUIRE(bad.error().code == ErrorCode::IoError);
}
