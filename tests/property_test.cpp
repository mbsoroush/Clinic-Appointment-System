// Randomized tests: thousands of generated operations, checked against simple
// invariants and a brute-force oracle. Everything is seeded, so a failure can be
// reproduced from the seed that Catch2 prints.
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <random>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include "clinic/cli.hpp"
#include "clinic/file_repository.hpp"
#include "clinic/schedule.hpp"
#include "json_line.hpp"

using namespace clinic;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

// mt19937_64 is fully specified by the standard and we avoid std::*_distribution,
// so the same seed gives the same sequence on every compiler and standard library.
class Rng {
public:
    explicit Rng(std::uint64_t seed) : engine_(seed) {}
    std::size_t below(std::size_t n) { return static_cast<std::size_t>(engine_() % n); }
    bool chance(std::size_t percent) { return below(100) < percent; }

private:
    std::mt19937_64 engine_;
};

NationalId nid(const std::string& text) { return NationalId::create(text).value(); }

const std::vector<NationalId>& doctor_ids() {
    static const std::vector<NationalId> ids{nid("1000000001"), nid("1000000002"),
                                             nid("1000000003")};
    return ids;
}

const std::vector<NationalId>& patient_ids() {
    static const std::vector<NationalId> ids{nid("2000000001"), nid("2000000002"),
                                             nid("2000000003"), nid("2000000004")};
    return ids;
}

std::chrono::year_month_day test_day(std::size_t index) {
    return std::chrono::year_month_day{std::chrono::year{2030}, std::chrono::December,
                                       std::chrono::day{static_cast<unsigned>(10 + index)}};
}

// 07:00 to 18:00 in 15-minute steps: some start or end outside working hours on purpose.
TimePoint random_start(Rng& rng) {
    const std::chrono::sys_days day{test_day(rng.below(2))};
    return day + std::chrono::minutes(7 * 60 + 15 * static_cast<int>(rng.below(45)));
}

std::chrono::minutes random_length(Rng& rng) {
    static constexpr std::array<int, 5> kLengths{15, 30, 45, 60, 90};
    return std::chrono::minutes(kLengths[rng.below(kLengths.size())]);
}

bool within_hours(TimePoint start, TimePoint end) {
    const auto day = std::chrono::floor<std::chrono::days>(start);
    return start >= day + 9h && end <= day + 17h;
}

// The oracle: written independently of the BookingRule classes.
bool expected_accepts(std::span<const Appointment> existing, const NationalId& doctor,
                      const NationalId& patient, TimePoint start, std::chrono::minutes length) {
    const TimePoint end = start + length;
    if (!within_hours(start, end)) {
        return false;
    }
    return std::ranges::none_of(existing, [&](const Appointment& a) {
        return a.occupies_slot() && (a.doctor_id() == doctor || a.patient_id() == patient) &&
               a.start() < end && start < a.end();
    });
}

// Returns a description of the first broken invariant, or an empty string.
std::string first_violation(const Schedule& schedule) {
    const auto all = schedule.appointments();
    std::ostringstream problem;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Appointment& a = all[i];
        if (static_cast<std::size_t>(a.id().value) != i + 1) {
            problem << "ids are not 1, 2, 3, ... at index " << i;
            return problem.str();
        }
        if ((a.status() == AppointmentStatus::Completed) == a.note().empty()) {
            problem << "note and status disagree for #" << a.id().value;
            return problem.str();
        }
        if (!a.occupies_slot()) {
            continue;
        }
        if (!within_hours(a.start(), a.end())) {
            problem << "#" << a.id().value << " is outside working hours";
            return problem.str();
        }
        for (std::size_t j = i + 1; j < all.size(); ++j) {
            const Appointment& b = all[j];
            if (!b.occupies_slot() || !a.overlaps(b.start(), b.end())) {
                continue;
            }
            if (a.doctor_id() == b.doctor_id() || a.patient_id() == b.patient_id()) {
                problem << "#" << a.id().value << " and #" << b.id().value << " overlap";
                return problem.str();
            }
        }
    }
    return {};
}

bool is_blank(const std::string& text) {
    return text.find_first_not_of(" \t") == std::string::npos;
}

void run_random_operations(Schedule& schedule, Rng& rng, int steps) {
    static const std::vector<std::string> kNotes{
        "Routine check", "  padded note  ", "", "   ", "Said \"fine\"\nreview in 2 weeks", "سلام"};
    for (int step = 0; step < steps; ++step) {
        const std::size_t kind = rng.below(100);
        if (kind < 70) {
            const NationalId& doctor = doctor_ids()[rng.below(doctor_ids().size())];
            const NationalId& patient = patient_ids()[rng.below(patient_ids().size())];
            const TimePoint start = random_start(rng);
            const auto length = random_length(rng);
            const bool expected =
                expected_accepts(schedule.appointments(), doctor, patient, start, length);
            const std::size_t before = schedule.appointments().size();
            const auto booked = schedule.book(doctor, patient, start, length);
            REQUIRE(booked.has_value() == expected);
            if (expected) {
                REQUIRE(schedule.appointments().size() == before + 1);
                REQUIRE(schedule.find(booked.value())->status() == AppointmentStatus::Scheduled);
            } else {
                REQUIRE(schedule.appointments().size() == before);
                const ErrorCode code = booked.error().code;
                REQUIRE((code == ErrorCode::Conflict || code == ErrorCode::InvalidArgument));
            }
        } else {
            const AppointmentId id{
                static_cast<std::uint32_t>(1 + rng.below(schedule.appointments().size() + 2))};
            const Appointment* target = schedule.find(id);
            const bool scheduled =
                target != nullptr && target->status() == AppointmentStatus::Scheduled;
            if (kind < 85) {
                const auto cancelled = schedule.cancel(id);
                REQUIRE(cancelled.has_value() == scheduled);
                if (target == nullptr) {
                    REQUIRE(cancelled.error().code == ErrorCode::NotFound);
                } else if (scheduled) {
                    REQUIRE(target->status() == AppointmentStatus::Cancelled);
                }
            } else {
                const std::string& note = kNotes[rng.below(kNotes.size())];
                const auto completed = schedule.complete(id, note);
                REQUIRE(completed.has_value() == (scheduled && !is_blank(note)));
                if (target == nullptr) {
                    REQUIRE(completed.error().code == ErrorCode::NotFound);
                }
            }
        }
        const std::string problem = first_violation(schedule);
        INFO(problem);
        REQUIRE(problem.empty());
    }
}

std::string random_text(Rng& rng) {
    static const std::vector<std::string> kPieces{"a",  "B",  "7",    " ", "\"",   "\\", "/",
                                                  "\n", "\t", "\x01", "é", "سلام", "-"};
    std::string text = "N";  // never empty or blank, so the domain validation accepts it
    const std::size_t pieces = rng.below(12);
    for (std::size_t i = 0; i < pieces; ++i) {
        text += kPieces[rng.below(kPieces.size())];
    }
    return text;
}

ClinicData random_clinic(Rng& rng, Schedule& schedule) {
    const auto phone = PhoneNumber::create("5550100199").value();
    ClinicData data;
    for (const NationalId& id : patient_ids()) {
        const std::chrono::year_month_day birth{
            std::chrono::year{1950 + static_cast<int>(rng.below(60))},
            std::chrono::month{static_cast<unsigned>(1 + rng.below(12))},
            std::chrono::day{static_cast<unsigned>(1 + rng.below(28))}};
        data.patients.push_back(Patient::create(id, random_text(rng), phone, birth).value());
    }
    for (const NationalId& id : doctor_ids()) {
        data.doctors.push_back(
            Doctor::create(id, random_text(rng), phone, random_text(rng)).value());
    }
    run_random_operations(schedule, rng, 120);
    data.appointments.assign(schedule.appointments().begin(), schedule.appointments().end());
    return data;
}

bool same_data(const ClinicData& a, const ClinicData& b) {
    if (a.patients.size() != b.patients.size() || a.doctors.size() != b.doctors.size() ||
        a.appointments.size() != b.appointments.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.patients.size(); ++i) {
        const Patient& x = a.patients[i];
        const Patient& y = b.patients[i];
        if (x.id() != y.id() || x.name() != y.name() || x.phone() != y.phone() ||
            x.birth_date() != y.birth_date()) {
            return false;
        }
    }
    for (std::size_t i = 0; i < a.doctors.size(); ++i) {
        const Doctor& x = a.doctors[i];
        const Doctor& y = b.doctors[i];
        if (x.id() != y.id() || x.name() != y.name() || x.phone() != y.phone() ||
            x.specialty() != y.specialty()) {
            return false;
        }
    }
    for (std::size_t i = 0; i < a.appointments.size(); ++i) {
        const Appointment& x = a.appointments[i];
        const Appointment& y = b.appointments[i];
        if (x.id() != y.id() || x.doctor_id() != y.doctor_id() ||
            x.patient_id() != y.patient_id() || x.start() != y.start() ||
            x.duration() != y.duration() || x.status() != y.status() || x.note() != y.note()) {
            return false;
        }
    }
    return true;
}

class TempDir {
public:
    TempDir() {
        static int counter = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = fs::temp_directory_path() /
                ("clinic-prop-" + std::to_string(stamp) + "-" + std::to_string(counter++));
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

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

void write_text(const fs::path& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

std::string random_bytes(Rng& rng, std::size_t max_length) {
    static const std::string kInteresting = "{}[]\",:\\ \t\nntu0123456789-+.eEabcdef";
    std::string text;
    const std::size_t length = rng.below(max_length + 1);
    for (std::size_t i = 0; i < length; ++i) {
        text.push_back(rng.chance(70) ? kInteresting[rng.below(kInteresting.size())]
                                      : static_cast<char>(rng.below(256)));
    }
    return text;
}

}  // namespace

TEST_CASE("Random operations never break the schedule rules") {
    for (std::uint64_t seed = 1; seed <= 10; ++seed) {
        INFO("seed " << seed);
        Rng rng{seed};
        Schedule schedule;
        run_random_operations(schedule, rng, 300);
        REQUIRE(schedule.appointments().size() > 20);
    }
}

TEST_CASE("free_slots agrees with a brute-force check") {
    for (std::uint64_t seed = 100; seed <= 105; ++seed) {
        INFO("seed " << seed);
        Rng rng{seed};
        Schedule schedule;
        run_random_operations(schedule, rng, 150);
        for (const NationalId& doctor : doctor_ids()) {
            for (std::size_t d = 0; d < 2; ++d) {
                for (const auto length : {30min, 60min}) {
                    std::vector<TimePoint> expected;
                    const std::chrono::sys_days midnight{test_day(d)};
                    for (TimePoint t = midnight + 9h; t + length <= midnight + 17h; t += length) {
                        const bool taken =
                            std::ranges::any_of(schedule.appointments(), [&](const Appointment& a) {
                                return a.occupies_slot() && a.doctor_id() == doctor &&
                                       a.overlaps(t, t + length);
                            });
                        if (!taken) {
                            expected.push_back(t);
                        }
                    }
                    REQUIRE(schedule.free_slots(doctor, test_day(d), length) == expected);
                }
            }
        }
    }
}

TEST_CASE("Random clinics survive save, load and restore unchanged") {
    TempDir dir;
    for (std::uint64_t seed = 200; seed <= 205; ++seed) {
        INFO("seed " << seed);
        Rng rng{seed};
        Schedule schedule;
        const ClinicData data = random_clinic(rng, schedule);

        FileRepository repo{dir.path() / "data.jsonl"};
        REQUIRE(repo.save(data));
        const std::string first_file = read_text(dir.path() / "data.jsonl");

        auto loaded = repo.load();
        REQUIRE(loaded);
        REQUIRE(same_data(data, loaded.value()));

        auto restored = Schedule::restore(loaded.value().appointments);
        REQUIRE(restored);
        REQUIRE(restored.value().appointments().size() == schedule.appointments().size());

        REQUIRE(repo.save(loaded.value()));
        REQUIRE(read_text(dir.path() / "data.jsonl") == first_file);
    }
}

TEST_CASE("JSON values survive a write and parse round trip") {
    Rng rng{300};
    for (int i = 0; i < 500; ++i) {
        detail::JsonObject object;
        const std::size_t fields = rng.below(6);
        for (std::size_t f = 0; f < fields; ++f) {
            const std::string key = "k" + std::to_string(f);
            if (rng.chance(50)) {
                object.add_string(key, random_bytes(rng, 30));
            } else {
                const std::int64_t extreme = rng.chance(10)
                                                 ? std::numeric_limits<std::int64_t>::min()
                                                 : std::numeric_limits<std::int64_t>::max();
                object.add_int(key, rng.chance(20)
                                        ? extreme
                                        : static_cast<std::int64_t>(rng.below(2000001)) - 1000000);
            }
        }
        const std::string line = object.to_line();
        auto parsed = detail::JsonObject::parse(line);
        INFO(line);
        REQUIRE(parsed);
        REQUIRE(parsed.value().to_line() == line);
    }
}

TEST_CASE("Parsers never crash on random input") {
    Rng rng{400};
    for (int i = 0; i < 3000; ++i) {
        const std::string text = random_bytes(rng, 60);
        auto parsed = detail::JsonObject::parse(text);
        if (parsed) {
            REQUIRE(detail::JsonObject::parse(parsed.value().to_line()));
        }
        auto words = split_command_line(text);
        if (words) {
            const std::vector<std::string_view> args(words.value().begin(), words.value().end());
            const auto command = parse_command(args);
            REQUIRE((command.has_value() || !command.error().message.empty()));
        }
    }
}

TEST_CASE("Whatever the loader accepts can be saved and loaded again unchanged") {
    TempDir dir;
    Rng rng{500};
    Schedule schedule;
    const ClinicData original = random_clinic(rng, schedule);
    FileRepository source{dir.path() / "source.jsonl"};
    REQUIRE(source.save(original));
    const std::string good = read_text(dir.path() / "source.jsonl");

    int accepted = 0;
    for (int i = 0; i < 400; ++i) {
        std::string mutated = good;
        const std::size_t edits = 1 + rng.below(3);
        for (std::size_t e = 0; e < edits && !mutated.empty(); ++e) {
            const std::size_t position = rng.below(mutated.size());
            switch (rng.below(3)) {
                case 0:
                    mutated[position] = static_cast<char>(rng.below(256));
                    break;
                case 1:
                    mutated.erase(position, 1);
                    break;
                default:
                    mutated.insert(position, 1, static_cast<char>(rng.below(256)));
            }
        }
        write_text(dir.path() / "mutated.jsonl", mutated);
        FileRepository reader{dir.path() / "mutated.jsonl"};
        auto loaded = reader.load();
        if (!loaded) {
            REQUIRE_FALSE(loaded.error().message.empty());
            continue;
        }
        ++accepted;
        REQUIRE(check_integrity(loaded.value()));
        FileRepository writer{dir.path() / "again.jsonl"};
        REQUIRE(writer.save(loaded.value()));
        auto reloaded = writer.load();
        REQUIRE(reloaded);
        REQUIRE(same_data(loaded.value(), reloaded.value()));
    }
    INFO("accepted mutations: " << accepted);
    REQUIRE(accepted > 0);
}

TEST_CASE("Random command sequences keep the stored data consistent") {
    static const std::vector<std::string> kDoctors{"1000000001", "1000000002", "1000000003",
                                                   "12345"};
    static const std::vector<std::string> kPatients{"2000000001", "2000000002", "2000000003",
                                                    "2000000004", "abc"};
    static const std::vector<std::string> kMinutes{"15", "30", "45", "60", "90", "0", "481", "x"};
    static const std::vector<std::string> kBirths{"1990-05-17", "2999-01-01", "1990-13-01"};
    static const std::vector<std::string> kNotes{"Routine check", "", "Follow up"};

    for (std::uint64_t seed = 600; seed <= 603; ++seed) {
        INFO("seed " << seed);
        Rng rng{seed};
        InMemoryRepository repo;
        const auto pick = [&](const std::vector<std::string>& pool) {
            return pool[rng.below(pool.size())];
        };
        const auto date = [&] { return std::string{"2030-12-1"} + std::to_string(rng.below(2)); };
        const auto time = [&] {
            const std::size_t hour = 7 + rng.below(12);
            static const std::vector<std::string> kQuarters{"00", "15", "30", "45"};
            return date() + "T" + (hour < 10 ? "0" : "") + std::to_string(hour) + ":" +
                   pick(kQuarters);
        };

        std::vector<std::vector<std::string>> commands;
        for (const std::string id : {"1000000001", "1000000002", "1000000003"}) {
            commands.push_back({"add-doctor", id, "Dr " + id, "5550100199", "Cardiology"});
        }
        for (const std::string id : {"2000000001", "2000000002", "2000000003", "2000000004"}) {
            commands.push_back({"add-patient", id, "Patient " + id, "5550100201", "1990-05-17"});
        }
        for (int i = 0; i < 250; ++i) {
            switch (rng.below(11)) {
                case 0:
                    commands.push_back(
                        {"add-doctor", pick(kDoctors), "Dr X", "5550100199", "Surgery"});
                    break;
                case 1:
                    commands.push_back(
                        {"add-patient", pick(kPatients), "Patient X", "5550100201", pick(kBirths)});
                    break;
                case 2:
                case 3:
                case 4:
                case 5:
                    commands.push_back(
                        {"book", pick(kDoctors), pick(kPatients), time(), pick(kMinutes)});
                    break;
                case 6:
                    commands.push_back(
                        {"cancel", rng.chance(90) ? std::to_string(rng.below(12)) : "abc"});
                    break;
                case 7:
                    commands.push_back({"complete", std::to_string(rng.below(12)), pick(kNotes)});
                    break;
                case 8:
                    commands.push_back({"day", pick(kDoctors), date()});
                    break;
                case 9:
                    commands.push_back({"free-slots", pick(kDoctors), date(), pick(kMinutes)});
                    break;
                default:
                    commands.push_back(rng.chance(50)
                                           ? std::vector<std::string>{"history", pick(kPatients)}
                                           : std::vector<std::string>{"busiest"});
            }
        }

        std::size_t executed = 0;
        for (const auto& words : commands) {
            const std::vector<std::string_view> args(words.begin(), words.end());
            std::istringstream in;
            std::ostringstream out;
            std::ostringstream err;
            const int code = run_cli(args, repo, in, out, err);
            REQUIRE((code == 0 || code == 1 || code == 2));
            if (++executed % 5 == 0) {
                const auto data = repo.load();
                REQUIRE(data);
                REQUIRE(check_integrity(data.value()));
                REQUIRE(Schedule::restore(data.value().appointments));
            }
        }
        const auto data = repo.load();
        REQUIRE(data);
        REQUIRE(Schedule::restore(data.value().appointments));
        REQUIRE(data.value().appointments.size() > 5);
    }
}
