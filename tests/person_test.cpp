#include "clinic/person.hpp"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <memory>
#include <vector>

using namespace clinic;

namespace {

NationalId make_id(const char* text = "1234567890") { return NationalId::create(text).value(); }

PhoneNumber make_phone() { return PhoneNumber::create("5550100199").value(); }

std::chrono::year_month_day ymd(int y, unsigned m, unsigned d) {
    return std::chrono::year_month_day{std::chrono::year{y}, std::chrono::month{m},
                                       std::chrono::day{d}};
}

}  // namespace

TEST_CASE("Patient::create stores trimmed, validated data") {
    auto patient = Patient::create(make_id(), "  Test Patient  ", make_phone(), ymd(1990, 5, 17));
    REQUIRE(patient);
    REQUIRE(patient.value().name() == "Test Patient");
    REQUIRE(patient.value().role() == "patient");
    REQUIRE(patient.value().describe() == "Patient 1234567890 Test Patient (born 1990-05-17)");
}

TEST_CASE("Patient::create rejects invalid data") {
    SECTION("empty name") {
        REQUIRE_FALSE(Patient::create(make_id(), "   ", make_phone(), ymd(1990, 5, 17)));
    }
    SECTION("name too long") {
        REQUIRE_FALSE(
            Patient::create(make_id(), std::string(101, 'a'), make_phone(), ymd(1990, 5, 17)));
    }
    SECTION("impossible date") {
        REQUIRE_FALSE(Patient::create(make_id(), "A", make_phone(), ymd(2023, 2, 30)));
    }
    SECTION("implausibly old date") {
        REQUIRE_FALSE(Patient::create(make_id(), "A", make_phone(), ymd(1850, 1, 1)));
    }
}

TEST_CASE("Doctor::create validates name and specialty") {
    auto doctor = Doctor::create(make_id("2222222222"), "Test Doctor", make_phone(), "Cardiology");
    REQUIRE(doctor);
    REQUIRE(doctor.value().specialty() == "Cardiology");
    REQUIRE(doctor.value().describe() == "Doctor 2222222222 Test Doctor (Cardiology)");

    auto no_specialty = Doctor::create(make_id(), "Test Doctor", make_phone(), "");
    REQUIRE_FALSE(no_specialty);
    REQUIRE(no_specialty.error().code == ErrorCode::InvalidArgument);
}

TEST_CASE("People are used polymorphically through unique_ptr<Person>") {
    std::vector<std::unique_ptr<Person>> people;
    people.push_back(std::make_unique<Patient>(
        Patient::create(make_id("1111111111"), "P", make_phone(), ymd(2000, 1, 1)).value()));
    people.push_back(std::make_unique<Doctor>(
        Doctor::create(make_id("2222222222"), "D", make_phone(), "Surgery").value()));

    REQUIRE(people[0]->role() == "patient");
    REQUIRE(people[1]->role() == "doctor");
    REQUIRE(people[1]->describe() == "Doctor 2222222222 D (Surgery)");
}

TEST_CASE("Derived people copy and move correctly (rule of zero)") {
    auto original = Doctor::create(make_id(), "Test Doctor", make_phone(), "Neurology").value();
    const Doctor copy = original;
    REQUIRE(copy.id() == original.id());
    REQUIRE(copy.specialty() == "Neurology");

    const Doctor moved = std::move(original);
    REQUIRE(moved.name() == "Test Doctor");
}

TEST_CASE("Patient::create rejects birth dates in the future") {
    const auto today = ymd(2030, 6, 15);
    REQUIRE(Patient::create(make_id(), "A", make_phone(), ymd(2030, 6, 15), today));
    REQUIRE(Patient::create(make_id(), "A", make_phone(), ymd(2030, 6, 14), today));
    auto tomorrow = Patient::create(make_id(), "A", make_phone(), ymd(2030, 6, 16), today);
    REQUIRE_FALSE(tomorrow);
    REQUIRE(tomorrow.error().message == "birth date is in the future");
    REQUIRE_FALSE(Patient::create(make_id(), "A", make_phone(), ymd(2999, 1, 1)));
}
