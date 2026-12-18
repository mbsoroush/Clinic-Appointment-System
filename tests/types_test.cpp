#include <catch2/catch_test_macros.hpp>

#include "clinic/national_id.hpp"
#include "clinic/phone_number.hpp"

using clinic::NationalId;
using clinic::PhoneNumber;

TEST_CASE("NationalId accepts exactly 10 digits") {
    auto id = NationalId::create("1234567890");
    REQUIRE(id);
    REQUIRE(id.value().value() == "1234567890");
}

TEST_CASE("NationalId rejects bad input") {
    for (const char* bad : {"", "123456789", "12345678901", "12345abcde", "123 456 78"}) {
        INFO(bad);
        REQUIRE_FALSE(NationalId::create(bad));
    }
}

TEST_CASE("NationalId compares by value") {
    const auto a = NationalId::create("1111111111").value();
    const auto b = NationalId::create("1111111111").value();
    const auto c = NationalId::create("2222222222").value();
    REQUIRE(a == b);
    REQUIRE(a != c);
    REQUIRE(a < c);
}

TEST_CASE("PhoneNumber normalizes spaces and dashes") {
    auto phone = PhoneNumber::create("+1 555-010-0199");
    REQUIRE(phone);
    REQUIRE(phone.value().value() == "+15550100199");
}

TEST_CASE("PhoneNumber rejects bad input") {
    for (const char* bad : {"", "12345", "abc1234567", "12+34567890", "1234567890123456"}) {
        INFO(bad);
        REQUIRE_FALSE(PhoneNumber::create(bad));
    }
}
