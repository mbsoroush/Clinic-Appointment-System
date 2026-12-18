#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <memory>
#include <span>
#include <type_traits>

#include "clinic/schedule.hpp"

using namespace clinic;
using namespace std::chrono_literals;

namespace {

NationalId nid(const char* text) { return NationalId::create(text).value(); }

const NationalId kDoctorA = nid("1111111111");
const NationalId kDoctorB = nid("2222222222");
const NationalId kPatientX = nid("3333333333");
const NationalId kPatientY = nid("4444444444");

std::chrono::year_month_day day(unsigned d) {
    return std::chrono::year_month_day{std::chrono::year{2030}, std::chrono::December,
                                       std::chrono::day{d}};
}

TimePoint at(unsigned d, int hour, int minute = 0) {
    return std::chrono::sys_days{day(d)} + std::chrono::hours{hour} + std::chrono::minutes{minute};
}

class RejectEverything final : public BookingRule {
public:
    [[nodiscard]] Result<void> check(const Appointment&,
                                     std::span<const Appointment>) const override {
        return Error{ErrorCode::Conflict, "closed for testing"};
    }
};

}  // namespace

static_assert(!std::is_copy_constructible_v<Schedule>);
static_assert(std::is_nothrow_move_constructible_v<Schedule>);

TEST_CASE("Appointment::create validates its input") {
    SECTION("valid") {
        auto a = Appointment::create(AppointmentId{1}, kDoctorA, kPatientX, at(10, 9), 30min);
        REQUIRE(a);
        REQUIRE(a.value().end() == at(10, 9, 30));
        REQUIRE(a.value().status() == AppointmentStatus::Scheduled);
    }
    SECTION("zero or too long duration") {
        REQUIRE_FALSE(Appointment::create(AppointmentId{1}, kDoctorA, kPatientX, at(10, 9), 0min));
        REQUIRE_FALSE(
            Appointment::create(AppointmentId{1}, kDoctorA, kPatientX, at(10, 9), 481min));
    }
    SECTION("doctor and patient must differ") {
        REQUIRE_FALSE(Appointment::create(AppointmentId{1}, kDoctorA, kDoctorA, at(10, 9), 30min));
    }
}

TEST_CASE("Appointment intervals are half-open") {
    const auto a =
        Appointment::create(AppointmentId{1}, kDoctorA, kPatientX, at(10, 10), 30min).value();
    REQUIRE(a.overlaps(at(10, 10, 15), at(10, 10, 45)));
    REQUIRE(a.overlaps(at(10, 9, 45), at(10, 10, 5)));
    REQUIRE_FALSE(a.overlaps(at(10, 10, 30), at(10, 11)));
    REQUIRE_FALSE(a.overlaps(at(10, 9, 30), at(10, 10)));
}

TEST_CASE("Appointment status transitions") {
    auto a = Appointment::create(AppointmentId{1}, kDoctorA, kPatientX, at(10, 10), 30min).value();
    REQUIRE_FALSE(a.complete("   "));
    REQUIRE(a.status() == AppointmentStatus::Scheduled);
    REQUIRE(a.complete("  Routine check, all fine  "));
    REQUIRE(a.status() == AppointmentStatus::Completed);
    REQUIRE(a.note() == "Routine check, all fine");
    REQUIRE_FALSE(a.cancel());
    REQUIRE_FALSE(a.complete("again"));
}

TEST_CASE("Schedule books and numbers appointments") {
    Schedule s;
    auto first = s.book(kDoctorA, kPatientX, at(10, 9), 30min);
    auto second = s.book(kDoctorA, kPatientY, at(10, 9, 30), 30min);
    REQUIRE(first);
    REQUIRE(second);
    REQUIRE(first.value() < second.value());
    REQUIRE(s.appointments().size() == 2);
    REQUIRE(s.find(first.value()) != nullptr);
    REQUIRE(s.find(AppointmentId{999}) == nullptr);
}

TEST_CASE("Schedule detects double booking") {
    Schedule s;
    REQUIRE(s.book(kDoctorA, kPatientX, at(10, 10), 60min));

    SECTION("same doctor, overlapping time") {
        auto r = s.book(kDoctorA, kPatientY, at(10, 10, 30), 30min);
        REQUIRE_FALSE(r);
        REQUIRE(r.error().code == ErrorCode::Conflict);
    }
    SECTION("same patient with another doctor, overlapping time") {
        auto r = s.book(kDoctorB, kPatientX, at(10, 10, 30), 30min);
        REQUIRE_FALSE(r);
        REQUIRE(r.error().code == ErrorCode::Conflict);
    }
    SECTION("different doctor and patient at the same time is fine") {
        REQUIRE(s.book(kDoctorB, kPatientY, at(10, 10), 60min));
    }
    SECTION("back-to-back is fine") { REQUIRE(s.book(kDoctorA, kPatientY, at(10, 11), 30min)); }
}

TEST_CASE("Schedule enforces working hours") {
    Schedule s;
    REQUIRE_FALSE(s.book(kDoctorA, kPatientX, at(10, 8, 30), 30min));
    REQUIRE_FALSE(s.book(kDoctorA, kPatientX, at(10, 16, 45), 30min));
    REQUIRE(s.book(kDoctorA, kPatientX, at(10, 16, 30), 30min));
    REQUIRE(s.book(kDoctorA, kPatientY, at(10, 9), 30min));
}

TEST_CASE("Cancelling frees the slot") {
    Schedule s;
    const auto id = s.book(kDoctorA, kPatientX, at(10, 10), 30min).value();
    REQUIRE_FALSE(s.book(kDoctorA, kPatientY, at(10, 10), 30min));
    REQUIRE(s.cancel(id));
    REQUIRE(s.find(id)->status() == AppointmentStatus::Cancelled);
    REQUIRE(s.book(kDoctorA, kPatientY, at(10, 10), 30min));

    REQUIRE_FALSE(s.cancel(id));
    auto missing = s.cancel(AppointmentId{999});
    REQUIRE_FALSE(missing);
    REQUIRE(missing.error().code == ErrorCode::NotFound);
}

TEST_CASE("Completed appointments keep their slot and store the note") {
    Schedule s;
    const auto id = s.book(kDoctorA, kPatientX, at(10, 10), 30min).value();
    REQUIRE(s.complete(id, "Prescribed rest"));
    REQUIRE(s.find(id)->note() == "Prescribed rest");
    REQUIRE_FALSE(s.book(kDoctorA, kPatientY, at(10, 10), 30min));
}

TEST_CASE("doctor_day lists one day, sorted, without cancelled") {
    Schedule s;
    REQUIRE(s.book(kDoctorA, kPatientX, at(10, 14), 30min));
    const auto cancelled = s.book(kDoctorA, kPatientY, at(10, 11), 30min).value();
    REQUIRE(s.book(kDoctorA, kPatientY, at(10, 9), 30min));
    REQUIRE(s.book(kDoctorA, kPatientX, at(11, 9), 30min));
    REQUIRE(s.book(kDoctorB, kPatientX, at(10, 10), 30min));
    REQUIRE(s.cancel(cancelled));

    const auto list = s.doctor_day(kDoctorA, day(10));
    REQUIRE(list.size() == 2);
    REQUIRE(list[0].start() == at(10, 9));
    REQUIRE(list[1].start() == at(10, 14));
}

TEST_CASE("patient_history includes every status, sorted") {
    Schedule s;
    const auto later = s.book(kDoctorA, kPatientX, at(12, 9), 30min).value();
    const auto done = s.book(kDoctorA, kPatientX, at(10, 9), 30min).value();
    const auto dropped = s.book(kDoctorB, kPatientX, at(11, 9), 30min).value();
    REQUIRE(s.book(kDoctorA, kPatientY, at(10, 11), 30min));
    REQUIRE(s.complete(done, "First visit"));
    REQUIRE(s.cancel(dropped));

    const auto history = s.patient_history(kPatientX);
    REQUIRE(history.size() == 3);
    REQUIRE(history[0].id() == done);
    REQUIRE(history[0].note() == "First visit");
    REQUIRE(history[1].id() == dropped);
    REQUIRE(history[2].id() == later);
}

TEST_CASE("free_slots reports availability within working hours") {
    Schedule s;
    REQUIRE(s.free_slots(kDoctorA, day(10), 30min).size() == 16);
    REQUIRE(s.book(kDoctorA, kPatientX, at(10, 9), 30min));
    REQUIRE(s.book(kDoctorA, kPatientY, at(10, 12), 60min));

    const auto slots = s.free_slots(kDoctorA, day(10), 30min);
    REQUIRE(slots.size() == 13);
    REQUIRE(slots.front() == at(10, 9, 30));
    REQUIRE(s.free_slots(kDoctorB, day(10), 30min).size() == 16);
    REQUIRE(s.free_slots(kDoctorA, day(10), 0min).empty());
}

TEST_CASE("Custom rules are consulted") {
    Schedule s;
    s.add_rule(std::make_unique<RejectEverything>());
    auto r = s.book(kDoctorA, kPatientX, at(10, 10), 30min);
    REQUIRE_FALSE(r);
    REQUIRE(r.error().message == "closed for testing");
    REQUIRE(s.appointments().empty());
}

TEST_CASE("Schedule can be moved") {
    Schedule s;
    REQUIRE(s.book(kDoctorA, kPatientX, at(10, 10), 30min));
    Schedule moved = std::move(s);
    REQUIRE(moved.appointments().size() == 1);
    REQUIRE_FALSE(moved.book(kDoctorA, kPatientY, at(10, 10), 30min));
}
