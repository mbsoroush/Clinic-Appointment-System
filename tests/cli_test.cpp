#include "clinic/cli.hpp"

#include <catch2/catch_test_macros.hpp>
#include <initializer_list>
#include <sstream>
#include <string>
#include <vector>

using namespace clinic;

namespace {

struct Outcome {
    int code;
    std::string out;
    std::string err;
};

Outcome run(Repository& repo, std::initializer_list<std::string_view> words,
            const std::string& input = "") {
    const std::vector<std::string_view> args{words};
    std::istringstream in{input};
    std::ostringstream out;
    std::ostringstream err;
    const int code = run_cli(args, repo, in, out, err);
    return {code, out.str(), err.str()};
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

}  // namespace

TEST_CASE("parse_command builds typed commands") {
    const std::vector<std::string_view> book{"book", "1111111111", "3333333333", "2030-12-10T09:00",
                                             "30"};
    auto parsed = parse_command(book);
    REQUIRE(parsed);
    REQUIRE(std::holds_alternative<Book>(parsed.value()));
    REQUIRE(std::get<Book>(parsed.value()).duration == std::chrono::minutes{30});

    const std::vector<std::string_view> busiest{"busiest"};
    REQUIRE(std::get<Busiest>(parse_command(busiest).value()).top == 3);
    const std::vector<std::string_view> busiest_five{"busiest", "5"};
    REQUIRE(std::get<Busiest>(parse_command(busiest_five).value()).top == 5);

    REQUIRE(std::holds_alternative<Help>(parse_command(std::vector<std::string_view>{}).value()));
}

TEST_CASE("parse_command rejects bad command lines") {
    const std::vector<std::vector<std::string_view>> bad{
        {"nonsense"},
        {"book", "1"},
        {"book", "123", "3333333333", "2030-12-10T09:00", "30"},
        {"book", "1111111111", "3333333333", "tomorrow", "30"},
        {"book", "1111111111", "3333333333", "2030-12-10T09:00", "half"},
        {"cancel", "0"},
        {"cancel", "abc"},
        {"day", "1111111111", "2030-13-40"},
        {"free-slots", "1111111111", "2030-12-10"},
        {"free-slots", "1111111111", "2030-12-10", "0"},
        {"free-slots", "1111111111", "2030-12-10", "481"},
        {"busiest", "0"},
        {"busiest", "1", "2"},
        {"add-patient", "3333333333", "P", "abc", "1990-05-17"},
    };
    for (const auto& args : bad) {
        INFO(std::string{args.front()});
        REQUIRE_FALSE(parse_command(args));
    }
}

TEST_CASE("A full session through the command line") {
    InMemoryRepository repo;

    REQUIRE(
        run(repo, {"add-doctor", "1111111111", "Test Doctor", "5550100199", "Cardiology"}).code ==
        0);
    REQUIRE(
        run(repo, {"add-patient", "3333333333", "Test Patient", "5550100199", "1990-05-17"}).code ==
        0);

    const auto booked = run(repo, {"book", "1111111111", "3333333333", "2030-12-10T09:00", "30"});
    REQUIRE(booked.code == 0);
    REQUIRE(contains(booked.out, "Booked appointment #1"));

    const auto conflict = run(repo, {"book", "1111111111", "3333333333", "2030-12-10T09:15", "30"});
    REQUIRE(conflict.code == 1);
    REQUIRE(contains(conflict.err, "already has an appointment"));

    const auto unknown = run(repo, {"book", "9999999999", "3333333333", "2030-12-10T10:00", "30"});
    REQUIRE(unknown.code == 1);
    REQUIRE(contains(unknown.err, "unknown doctor"));

    REQUIRE(run(repo, {"complete", "1", "All fine"}).code == 0);
    REQUIRE(run(repo, {"cancel", "1"}).code == 1);
    REQUIRE(run(repo, {"cancel", "99"}).code == 1);

    const auto day = run(repo, {"day", "1111111111", "2030-12-10"});
    REQUIRE(day.code == 0);
    REQUIRE(contains(day.out, "09:00-09:30  #1  Test Patient  [completed]  All fine"));

    const auto history = run(repo, {"history", "3333333333"});
    REQUIRE(history.code == 0);
    REQUIRE(contains(history.out, "All fine"));

    const auto slots = run(repo, {"free-slots", "1111111111", "2030-12-10", "30"});
    REQUIRE(slots.code == 0);
    REQUIRE(contains(slots.out, "Free 30-minute slots for Test Doctor on 2030-12-10"));
    REQUIRE_FALSE(contains(slots.out, "09:00-09:30"));
    REQUIRE(contains(slots.out, "09:30-10:00"));

    const auto busiest = run(repo, {"busiest"});
    REQUIRE(busiest.code == 0);
    REQUIRE(contains(busiest.out, "1. Test Doctor (Cardiology): 1"));

    REQUIRE(run(repo, {"book", "1111111111", "3333333333", "2030-12-10T10:00", "30"}).code == 0);
    REQUIRE(run(repo, {"cancel", "2"}).code == 0);
    REQUIRE(run(repo, {"book", "1111111111", "3333333333", "2030-12-10T10:00", "30"}).code == 0);
}

TEST_CASE("Duplicate people are refused and nothing is stored") {
    InMemoryRepository repo;
    REQUIRE(run(repo, {"add-patient", "3333333333", "P", "5550100199", "1990-05-17"}).code == 0);
    const auto again = run(repo, {"add-patient", "3333333333", "Q", "5550100199", "1991-01-01"});
    REQUIRE(again.code == 1);
    REQUIRE(contains(again.err, "share the same national id"));
    REQUIRE(repo.load().value().patients.size() == 1);
}

TEST_CASE("Help, version and usage errors") {
    InMemoryRepository repo;
    const auto help = run(repo, {});
    REQUIRE(help.code == 0);
    REQUIRE(contains(help.out, "Usage: clinic"));

    const auto version = run(repo, {"--version"});
    REQUIRE(version.code == 0);
    REQUIRE(contains(version.out, "Clinic-Appointment-System 0.1.0"));

    const auto usage = run(repo, {"book", "only-one-argument"});
    REQUIRE(usage.code == 2);
    REQUIRE(contains(usage.err, "Run 'clinic help'"));
}

TEST_CASE("split_command_line handles quotes and spacing") {
    const auto words = split_command_line("  book 1  \"Dr. Test\" \"\"  x\ty ").value();
    REQUIRE(words == std::vector<std::string>{"book", "1", "Dr. Test", "", "x", "y"});
    REQUIRE(split_command_line("   ").value().empty());
    REQUIRE(split_command_line("a\"b c\"d").value() == std::vector<std::string>{"ab cd"});
    auto broken = split_command_line("say \"unfinished");
    REQUIRE_FALSE(broken);
    REQUIRE(broken.error().code == ErrorCode::ParseError);
}

TEST_CASE("Interactive shell runs commands until exit") {
    InMemoryRepository repo;
    const std::string input =
        "add-doctor 1111111111 \"Dr. Test\" 5550100199 Cardiology\n"
        "add-patient 3333333333 \"Patient One\" 5550100201 1990-05-17\n"
        "\n"
        "book 1111111111 3333333333 2030-12-10T09:00 30\n"
        "book 1111111111 3333333333 2030-12-10T09:15 30\n"
        "nonsense\n"
        "shell\n"
        "say \"unfinished\n"
        "exit\n"
        "busiest\n";
    const auto outcome = run(repo, {"shell"}, input);
    REQUIRE(outcome.code == 0);
    REQUIRE(contains(outcome.out, "interactive mode"));
    REQUIRE(contains(outcome.out, "clinic> "));
    REQUIRE(contains(outcome.out, "Booked appointment #1"));
    REQUIRE(contains(outcome.err, "doctor already has an appointment"));
    REQUIRE(contains(outcome.err, "unknown command 'nonsense'"));
    REQUIRE(contains(outcome.err, "already in interactive mode"));
    REQUIRE(contains(outcome.err, "unterminated quote"));
    REQUIRE_FALSE(contains(outcome.out, "Busiest doctors"));
    REQUIRE(repo.load().value().appointments.size() == 1);
}

TEST_CASE("Interactive shell ends at end of input") {
    InMemoryRepository repo;
    const auto outcome = run(repo, {"shell"}, "help\n");
    REQUIRE(outcome.code == 0);
    REQUIRE(contains(outcome.out, "Usage: clinic"));
}
