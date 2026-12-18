#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "clinic/file_repository.hpp"
#include "clinic/schedule.hpp"

using namespace clinic;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

NationalId nid(const char* text) { return NationalId::create(text).value(); }

PhoneNumber phone() { return PhoneNumber::create("5550100199").value(); }

std::chrono::year_month_day ymd(int y, unsigned m, unsigned d) {
    return std::chrono::year_month_day{std::chrono::year{y}, std::chrono::month{m},
                                       std::chrono::day{d}};
}

TimePoint at(unsigned day, int hour, int minute = 0) {
    return std::chrono::sys_days{ymd(2030, 12, day)} + std::chrono::hours{hour} +
           std::chrono::minutes{minute};
}

// Creates a unique directory and removes it again (RAII).
class TempDir {
public:
    TempDir() {
        static int counter = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("clinic-test-" + std::to_string(stamp) + "-" + std::to_string(counter++));
        fs::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    [[nodiscard]] const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

void write_text(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

const std::string kHeader = R"({"type":"header","format":1})"
                            "\n";
const std::string kPatient =
    R"({"type":"patient","id":"3333333333","name":"P","phone":"5550100199","birth":"1990-05-17"})"
    "\n";
const std::string kDoctor =
    R"({"type":"doctor","id":"1111111111","name":"D","phone":"5550100199","specialty":"Surgery"})"
    "\n";

ClinicData sample_data() {
    ClinicData data;
    data.patients.push_back(
        Patient::create(nid("3333333333"), "Test Patient", phone(), ymd(1990, 5, 17)).value());
    data.patients.push_back(
        Patient::create(nid("4444444444"), "مریض آزمایشی", phone(), ymd(2001, 1, 2)).value());
    data.doctors.push_back(
        Doctor::create(nid("1111111111"), "Test Doctor", phone(), "Cardiology").value());

    Schedule schedule;
    const auto done = schedule.book(nid("1111111111"), nid("3333333333"), at(10, 9), 30min).value();
    const auto dropped =
        schedule.book(nid("1111111111"), nid("4444444444"), at(10, 10), 45min).value();
    REQUIRE(schedule.book(nid("1111111111"), nid("3333333333"), at(11, 14, 15), 60min));
    REQUIRE(schedule.complete(done, "Said \"fine\"\nfollow up in سلام 2 weeks"));
    REQUIRE(schedule.cancel(dropped));
    data.appointments.assign(schedule.appointments().begin(), schedule.appointments().end());
    return data;
}

void require_same(const ClinicData& a, const ClinicData& b) {
    REQUIRE(a.patients.size() == b.patients.size());
    for (std::size_t i = 0; i < a.patients.size(); ++i) {
        REQUIRE(a.patients[i].id() == b.patients[i].id());
        REQUIRE(a.patients[i].name() == b.patients[i].name());
        REQUIRE(a.patients[i].phone() == b.patients[i].phone());
        REQUIRE(a.patients[i].birth_date() == b.patients[i].birth_date());
    }
    REQUIRE(a.doctors.size() == b.doctors.size());
    for (std::size_t i = 0; i < a.doctors.size(); ++i) {
        REQUIRE(a.doctors[i].id() == b.doctors[i].id());
        REQUIRE(a.doctors[i].name() == b.doctors[i].name());
        REQUIRE(a.doctors[i].specialty() == b.doctors[i].specialty());
    }
    REQUIRE(a.appointments.size() == b.appointments.size());
    for (std::size_t i = 0; i < a.appointments.size(); ++i) {
        const auto& x = a.appointments[i];
        const auto& y = b.appointments[i];
        REQUIRE(x.id() == y.id());
        REQUIRE(x.doctor_id() == y.doctor_id());
        REQUIRE(x.patient_id() == y.patient_id());
        REQUIRE(x.start() == y.start());
        REQUIRE(x.duration() == y.duration());
        REQUIRE(x.status() == y.status());
        REQUIRE(x.note() == y.note());
    }
}

}  // namespace

TEST_CASE("InMemoryRepository saves and loads") {
    InMemoryRepository repo;
    REQUIRE(repo.load().value().patients.empty());
    REQUIRE(repo.save(sample_data()));
    require_same(repo.load().value(), sample_data());
}

TEST_CASE("Repository implementations are interchangeable through the interface") {
    TempDir dir;
    InMemoryRepository memory;
    FileRepository file{dir.path() / "data.jsonl"};
    for (Repository* repo : {static_cast<Repository*>(&memory), static_cast<Repository*>(&file)}) {
        REQUIRE(repo->save(sample_data()));
        require_same(repo->load().value(), sample_data());
    }
}

TEST_CASE("FileRepository: a missing file loads as empty data") {
    TempDir dir;
    FileRepository repo{dir.path() / "none.jsonl"};
    auto loaded = repo.load();
    REQUIRE(loaded);
    REQUIRE(loaded.value().patients.empty());
    REQUIRE(loaded.value().appointments.empty());
}

TEST_CASE("FileRepository: save/load round trip keeps every field") {
    TempDir dir;
    const auto path = dir.path() / "data.jsonl";
    FileRepository repo{path};
    REQUIRE(repo.save(sample_data()));

    auto loaded = repo.load();
    REQUIRE(loaded);
    require_same(loaded.value(), sample_data());

    const std::string text = read_text(path);
    REQUIRE(text.starts_with(kHeader));
    REQUIRE(std::count(text.begin(), text.end(), '\n') == 7);
    REQUIRE(text.find(R"("status":"completed")") != std::string::npos);
}

TEST_CASE("FileRepository: atomic write leaves no temporary file and replaces old data") {
    TempDir dir;
    const auto path = dir.path() / "data.jsonl";
    FileRepository repo{path};
    REQUIRE(repo.save(sample_data()));
    REQUIRE(repo.save(ClinicData{}));
    REQUIRE_FALSE(fs::exists(fs::path{path.string() + ".tmp"}));
    REQUIRE(repo.load().value().patients.empty());
}

TEST_CASE("FileRepository: a failed save keeps the old file and cleans up") {
    TempDir dir;
    const auto path = dir.path() / "data.jsonl";
    FileRepository repo{path};
    REQUIRE(repo.save(sample_data()));
    const std::string before = read_text(path);

    SECTION("inconsistent data is refused before anything is written") {
        ClinicData bad = sample_data();
        bad.doctors.clear();
        auto saved = repo.save(bad);
        REQUIRE_FALSE(saved);
        REQUIRE(saved.error().code == ErrorCode::NotFound);
        REQUIRE(read_text(path) == before);
    }
    SECTION("a missing directory is an IoError") {
        FileRepository broken{dir.path() / "no-such-dir" / "data.jsonl"};
        auto saved = broken.save(sample_data());
        REQUIRE_FALSE(saved);
        REQUIRE(saved.error().code == ErrorCode::IoError);
    }
    SECTION("a rename failure removes the temporary file") {
        const auto blocked = dir.path() / "blocked";
        fs::create_directory(blocked);
        FileRepository broken{blocked};
        auto saved = broken.save(sample_data());
        REQUIRE_FALSE(saved);
        REQUIRE(saved.error().code == ErrorCode::IoError);
        REQUIRE_FALSE(fs::exists(fs::path{blocked.string() + ".tmp"}));
    }
}

TEST_CASE("FileRepository: corrupt files give precise errors") {
    TempDir dir;
    const auto path = dir.path() / "data.jsonl";
    FileRepository repo{path};

    const auto expect_error = [&](const std::string& content, ErrorCode code) {
        write_text(path, content);
        auto loaded = repo.load();
        REQUIRE_FALSE(loaded);
        REQUIRE(loaded.error().code == code);
        return loaded.error().message;
    };

    SECTION("garbage line reports its line number") {
        const auto message = expect_error(kHeader + "not json\n", ErrorCode::ParseError);
        REQUIRE(message.find("line 2") != std::string::npos);
    }
    SECTION("missing header") {
        expect_error(kPatient, ErrorCode::ParseError);
        expect_error("", ErrorCode::ParseError);
    }
    SECTION("unsupported format version") {
        expect_error(R"({"type":"header","format":2})"
                     "\n",
                     ErrorCode::ParseError);
    }
    SECTION("unknown record type") {
        expect_error(kHeader + R"({"type":"nurse"})"
                               "\n",
                     ErrorCode::ParseError);
    }
    SECTION("duplicate ids") { expect_error(kHeader + kPatient + kPatient, ErrorCode::Conflict); }
    SECTION("invalid values are rejected by the normal validation") {
        expect_error(
            kHeader +
                R"({"type":"patient","id":"123","name":"P","phone":"5550100199","birth":"1990-05-17"})"
                "\n",
            ErrorCode::InvalidArgument);
        expect_error(
            kHeader +
                R"({"type":"patient","id":"3333333333","name":"P","phone":"5550100199","birth":"1990-02-30"})"
                "\n",
            ErrorCode::InvalidArgument);
        expect_error(
            kHeader +
                R"({"type":"patient","id":"3333333333","name":"P","phone":"5550100199","birth":"May 1990"})"
                "\n",
            ErrorCode::ParseError);
    }
    SECTION("appointment problems") {
        const std::string appointment_prefix =
            R"({"type":"appointment","id":1,"doctor":"1111111111","patient":"3333333333","start":"2030-12-10T09:00","minutes":30,)";
        expect_error(kHeader + kPatient + appointment_prefix +
                         R"("status":"scheduled","note":""})"
                         "\n",
                     ErrorCode::NotFound);
        expect_error(kHeader + kPatient + kDoctor + appointment_prefix +
                         R"("status":"completed","note":""})"
                         "\n",
                     ErrorCode::InvalidArgument);
        expect_error(kHeader + kPatient + kDoctor + appointment_prefix +
                         R"("status":"maybe","note":""})"
                         "\n",
                     ErrorCode::ParseError);
    }
    SECTION("a valid hand-written file loads, including CRLF line endings") {
        write_text(path, "{\"type\":\"header\",\"format\":1}\r\n" +
                             kPatient.substr(0, kPatient.size() - 1) + "\r\n\r\n" + kDoctor);
        auto loaded = repo.load();
        REQUIRE(loaded);
        REQUIRE(loaded.value().patients.size() == 1);
        REQUIRE(loaded.value().doctors.size() == 1);
    }
}

TEST_CASE("FileRepository: a directory in place of the file is an IoError") {
    TempDir dir;
    FileRepository repo{dir.path()};
    auto loaded = repo.load();
    REQUIRE_FALSE(loaded);
    REQUIRE(loaded.error().code == ErrorCode::IoError);
}

TEST_CASE("Schedule::restore rebuilds a schedule from stored appointments") {
    const ClinicData data = sample_data();
    auto restored = Schedule::restore(data.appointments);
    REQUIRE(restored);
    Schedule schedule = std::move(restored).value();
    REQUIRE(schedule.appointments().size() == 3);
    REQUIRE(schedule.find(AppointmentId{1})->note().starts_with("Said"));

    auto next = schedule.book(nid("1111111111"), nid("3333333333"), at(12, 9), 30min);
    REQUIRE(next);
    REQUIRE(next.value() == AppointmentId{4});
    REQUIRE_FALSE(schedule.book(nid("1111111111"), nid("4444444444"), at(10, 9), 30min));
    REQUIRE(schedule.book(nid("1111111111"), nid("4444444444"), at(10, 10), 30min));
}

TEST_CASE("Schedule::restore rejects inconsistent stored data") {
    const auto make = [](std::uint32_t id, const char* doctor, unsigned day, int hour) {
        return Appointment::create(AppointmentId{id}, nid(doctor), nid("3333333333"), at(day, hour),
                                   30min)
            .value();
    };
    SECTION("duplicate ids") {
        auto restored =
            Schedule::restore({make(1, "1111111111", 10, 9), make(1, "2222222222", 10, 11)});
        REQUIRE_FALSE(restored);
        REQUIRE(restored.error().code == ErrorCode::Conflict);
    }
    SECTION("double-booked doctor") {
        auto restored =
            Schedule::restore({make(1, "1111111111", 10, 9), make(2, "1111111111", 10, 9)});
        REQUIRE_FALSE(restored);
        REQUIRE(restored.error().code == ErrorCode::Conflict);
    }
}
