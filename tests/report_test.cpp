#include "clinic/report.hpp"

#include <catch2/catch_test_macros.hpp>
#include <chrono>

using namespace clinic;
using namespace std::chrono_literals;

namespace {

NationalId nid(const char* text) { return NationalId::create(text).value(); }

PhoneNumber phone() { return PhoneNumber::create("5550100199").value(); }

std::chrono::year_month_day day(unsigned d) {
    return std::chrono::year_month_day{std::chrono::year{2030}, std::chrono::December,
                                       std::chrono::day{d}};
}

TimePoint at(unsigned d, int hour) {
    return std::chrono::sys_days{day(d)} + std::chrono::hours{hour};
}

struct Fixture {
    ClinicData data;
    Schedule schedule;

    Fixture() {
        data.doctors.push_back(
            Doctor::create(nid("1111111111"), "Doctor A", phone(), "Cardiology").value());
        data.doctors.push_back(
            Doctor::create(nid("2222222222"), "Doctor B", phone(), "Surgery").value());
        data.doctors.push_back(
            Doctor::create(nid("5555555555"), "Doctor C", phone(), "Idle").value());
        data.patients.push_back(
            Patient::create(nid("3333333333"), "Patient X", phone(),
                            std::chrono::year_month_day{std::chrono::year{1990}, std::chrono::May,
                                                        std::chrono::day{17}})
                .value());
    }
};

}  // namespace

TEST_CASE("busiest_doctors ranks by count, ignores cancelled, breaks ties by id") {
    Fixture f;
    const auto a1 = f.schedule.book(nid("2222222222"), nid("3333333333"), at(10, 9), 30min).value();
    REQUIRE(f.schedule.book(nid("2222222222"), nid("3333333333"), at(10, 10), 30min));
    REQUIRE(f.schedule.book(nid("1111111111"), nid("3333333333"), at(11, 9), 30min));
    REQUIRE(f.schedule.book(nid("1111111111"), nid("3333333333"), at(11, 10), 30min));
    REQUIRE(f.schedule.book(nid("1111111111"), nid("3333333333"), at(11, 11), 30min));
    REQUIRE(f.schedule.cancel(a1));

    auto loads = busiest_doctors(f.data, f.schedule, 10);
    REQUIRE(loads.size() == 2);
    REQUIRE(loads[0].doctor == nid("1111111111"));
    REQUIRE(loads[0].appointments == 3);
    REQUIRE(loads[1].doctor == nid("2222222222"));
    REQUIRE(loads[1].appointments == 1);

    REQUIRE(busiest_doctors(f.data, f.schedule, 1).size() == 1);

    REQUIRE(f.schedule.book(nid("2222222222"), nid("3333333333"), at(12, 9), 30min));
    REQUIRE(f.schedule.book(nid("2222222222"), nid("3333333333"), at(12, 10), 30min));
    loads = busiest_doctors(f.data, f.schedule, 10);
    REQUIRE(loads[0].appointments == 3);
    REQUIRE(loads[0].doctor == nid("1111111111"));
}

TEST_CASE("Reports render readable text") {
    Fixture f;
    const auto id = f.schedule.book(nid("1111111111"), nid("3333333333"), at(10, 9), 30min).value();
    REQUIRE(f.schedule.complete(id, "All fine"));

    const auto schedule_text =
        doctor_day_report(f.data, f.schedule, nid("1111111111"), day(10)).value();
    REQUIRE(schedule_text.find("Doctor A (Cardiology) on 2030-12-10") != std::string::npos);
    REQUIRE(schedule_text.find("09:00-09:30  #1  Patient X  [completed]  All fine") !=
            std::string::npos);

    const auto empty_day =
        doctor_day_report(f.data, f.schedule, nid("1111111111"), day(11)).value();
    REQUIRE(empty_day.find("no appointments") != std::string::npos);

    const auto history = patient_history_report(f.data, f.schedule, nid("3333333333")).value();
    REQUIRE(history.find("2030-12-10T09:00  30 min  #1  Doctor A  [completed]  All fine") !=
            std::string::npos);

    REQUIRE(busiest_report(f.data, f.schedule, 3).find("1. Doctor A (Cardiology): 1") !=
            std::string::npos);
}

TEST_CASE("Reports fail clearly for unknown people") {
    Fixture f;
    auto doctor = doctor_day_report(f.data, f.schedule, nid("9999999999"), day(10));
    REQUIRE_FALSE(doctor);
    REQUIRE(doctor.error().code == ErrorCode::NotFound);
    REQUIRE_FALSE(patient_history_report(f.data, f.schedule, nid("9999999999")));
}

TEST_CASE("free_slots_report lists the open slots") {
    Fixture f;
    REQUIRE(f.schedule.book(nid("1111111111"), nid("3333333333"), at(10, 9), 60min));
    const auto text =
        free_slots_report(f.data, f.schedule, nid("1111111111"), day(10), 120min).value();
    REQUIRE(text.find("Free 120-minute slots for Doctor A on 2030-12-10") != std::string::npos);
    REQUIRE(text.find("09:00-11:00") == std::string::npos);
    REQUIRE(text.find("11:00-13:00") != std::string::npos);

    const auto none = free_slots_report(f.data, f.schedule, nid("1111111111"), day(10), 480min);
    REQUIRE(none.value().find("no free slots") != std::string::npos);
    REQUIRE_FALSE(free_slots_report(f.data, f.schedule, nid("9999999999"), day(10), 30min));
}
