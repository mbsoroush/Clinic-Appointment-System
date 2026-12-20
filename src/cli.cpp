#include "clinic/cli.hpp"

#include <istream>
#include <ostream>

#include "clinic/report.hpp"
#include "clinic/schedule.hpp"
#include "clinic/version.hpp"
#include "format.hpp"

namespace clinic {

namespace {

using Args = std::span<const std::string_view>;

constexpr std::size_t kDefaultTop = 3;

constexpr std::string_view kHelp =
    "Clinic-Appointment-System\n"
    "\n"
    "Usage: clinic [--data FILE] <command> [arguments]\n"
    "\n"
    "Commands:\n"
    "  add-patient <national-id> <name> <phone> <YYYY-MM-DD>\n"
    "  add-doctor  <national-id> <name> <phone> <specialty>\n"
    "  book        <doctor-id> <patient-id> <YYYY-MM-DDTHH:MM> <minutes>\n"
    "  cancel      <appointment-id>\n"
    "  complete    <appointment-id> <note>\n"
    "  day         <doctor-id> <YYYY-MM-DD>\n"
    "  history     <patient-id>\n"
    "  free-slots  <doctor-id> <YYYY-MM-DD> <minutes>\n"
    "  busiest     [top-n]\n"
    "  shell       interactive mode: same commands, type 'exit' to quit\n"
    "  help | --version\n"
    "\n"
    "Times are UTC. The data file defaults to clinic-data.jsonl in the current folder.\n";

Error usage(std::string text) { return Error{ErrorCode::InvalidArgument, std::move(text)}; }

// ---- parsing ------------------------------------------------------------------

Result<Command> parse_add_patient(Args a) {
    if (a.size() != 4) {
        return usage("add-patient needs: <national-id> <name> <phone> <YYYY-MM-DD>");
    }
    auto id = NationalId::create(a[0]);
    auto phone = PhoneNumber::create(a[2]);
    const auto birth = detail::parse_date(a[3]);
    if (!id) {
        return id.error();
    }
    if (!phone) {
        return phone.error();
    }
    if (!birth) {
        return usage("birth date must look like YYYY-MM-DD");
    }
    return Command{
        AddPatient{std::move(id).value(), std::string{a[1]}, std::move(phone).value(), *birth}};
}

Result<Command> parse_add_doctor(Args a) {
    if (a.size() != 4) {
        return usage("add-doctor needs: <national-id> <name> <phone> <specialty>");
    }
    auto id = NationalId::create(a[0]);
    auto phone = PhoneNumber::create(a[2]);
    if (!id) {
        return id.error();
    }
    if (!phone) {
        return phone.error();
    }
    return Command{AddDoctor{std::move(id).value(), std::string{a[1]}, std::move(phone).value(),
                             std::string{a[3]}}};
}

Result<Command> parse_book(Args a) {
    if (a.size() != 4) {
        return usage("book needs: <doctor-id> <patient-id> <YYYY-MM-DDTHH:MM> <minutes>");
    }
    auto doctor = NationalId::create(a[0]);
    auto patient = NationalId::create(a[1]);
    const auto start = detail::parse_time(a[2]);
    const auto minutes = detail::parse_int(a[3]);
    if (!doctor) {
        return doctor.error();
    }
    if (!patient) {
        return patient.error();
    }
    if (!start) {
        return usage("start time must look like YYYY-MM-DDTHH:MM");
    }
    if (!minutes) {
        return usage("minutes must be a whole number");
    }
    return Command{Book{std::move(doctor).value(), std::move(patient).value(), *start,
                        std::chrono::minutes{*minutes}}};
}

Result<AppointmentId> parse_appointment_id(std::string_view text) {
    const auto value = detail::parse_int(text);
    if (!value || *value < 1) {
        return usage("appointment id must be a positive whole number");
    }
    return AppointmentId{static_cast<std::uint32_t>(*value)};
}

Result<Command> parse_cancel(Args a) {
    if (a.size() != 1) {
        return usage("cancel needs: <appointment-id>");
    }
    auto id = parse_appointment_id(a[0]);
    if (!id) {
        return id.error();
    }
    return Command{Cancel{id.value()}};
}

Result<Command> parse_complete(Args a) {
    if (a.size() != 2) {
        return usage("complete needs: <appointment-id> <note>");
    }
    auto id = parse_appointment_id(a[0]);
    if (!id) {
        return id.error();
    }
    return Command{Complete{id.value(), std::string{a[1]}}};
}

Result<Command> parse_day(Args a) {
    if (a.size() != 2) {
        return usage("day needs: <doctor-id> <YYYY-MM-DD>");
    }
    auto doctor = NationalId::create(a[0]);
    const auto day = detail::parse_date(a[1]);
    if (!doctor) {
        return doctor.error();
    }
    if (!day || !day->ok()) {
        return usage("date must look like YYYY-MM-DD");
    }
    return Command{DoctorDay{std::move(doctor).value(), *day}};
}

Result<Command> parse_history(Args a) {
    if (a.size() != 1) {
        return usage("history needs: <patient-id>");
    }
    auto patient = NationalId::create(a[0]);
    if (!patient) {
        return patient.error();
    }
    return Command{History{std::move(patient).value()}};
}

Result<Command> parse_free_slots(Args a) {
    if (a.size() != 3) {
        return usage("free-slots needs: <doctor-id> <YYYY-MM-DD> <minutes>");
    }
    auto doctor = NationalId::create(a[0]);
    const auto day = detail::parse_date(a[1]);
    const auto minutes = detail::parse_int(a[2]);
    if (!doctor) {
        return doctor.error();
    }
    if (!day || !day->ok()) {
        return usage("date must look like YYYY-MM-DD");
    }
    if (!minutes || *minutes < 1 || *minutes > Appointment::kMaxDuration.count()) {
        return usage("minutes must be between 1 and 480");
    }
    return Command{FreeSlots{std::move(doctor).value(), *day, std::chrono::minutes{*minutes}}};
}

Result<Command> parse_busiest(Args a) {
    if (a.size() > 1) {
        return usage("busiest takes at most one argument: [top-n]");
    }
    std::size_t top = kDefaultTop;
    if (a.size() == 1) {
        const auto value = detail::parse_int(a[0]);
        if (!value || *value < 1) {
            return usage("top-n must be a positive whole number");
        }
        top = static_cast<std::size_t>(*value);
    }
    return Command{Busiest{top}};
}

// ---- executing ----------------------------------------------------------------

// Everything loaded from the repository, with the schedule rebuilt (and re-validated).
struct Session {
    ClinicData data;
    Schedule schedule;
};

Result<Session> open_session(const Repository& repo) {
    auto loaded = repo.load();
    if (!loaded) {
        return loaded.error();
    }
    auto schedule = Schedule::restore(loaded.value().appointments);
    if (!schedule) {
        return schedule.error();
    }
    return Result<Session>{Session{std::move(loaded).value(), std::move(schedule).value()}};
}

// One visitor, one overload per command: std::visit picks the right one at runtime.
class Executor {
public:
    Executor(Repository& repo, std::istream& in, std::ostream& out, std::ostream& err)
        : repo_(repo), in_(in), out_(out), err_(err) {}

    Result<void> operator()(const AddPatient& c) {
        auto patient = Patient::create(c.id, c.name, c.phone, c.birth_date);
        if (!patient) {
            return patient.error();
        }
        auto session = open_session(repo_);
        if (!session) {
            return session.error();
        }
        const std::string message = "Added " + patient.value().describe();
        session.value().data.patients.push_back(std::move(patient).value());
        return finish(session.value(), message);
    }

    Result<void> operator()(const AddDoctor& c) {
        auto doctor = Doctor::create(c.id, c.name, c.phone, c.specialty);
        if (!doctor) {
            return doctor.error();
        }
        auto session = open_session(repo_);
        if (!session) {
            return session.error();
        }
        const std::string message = "Added " + doctor.value().describe();
        session.value().data.doctors.push_back(std::move(doctor).value());
        return finish(session.value(), message);
    }

    Result<void> operator()(const Book& c) {
        auto session = open_session(repo_);
        if (!session) {
            return session.error();
        }
        Session& s = session.value();
        if (find_doctor(s.data, c.doctor) == nullptr) {
            return Error{ErrorCode::NotFound, "unknown doctor"};
        }
        if (find_patient(s.data, c.patient) == nullptr) {
            return Error{ErrorCode::NotFound, "unknown patient"};
        }
        const auto id = s.schedule.book(c.doctor, c.patient, c.start, c.duration);
        if (!id) {
            return id.error();
        }
        return finish(s, "Booked appointment #" + std::to_string(id.value().value) + " at " +
                             detail::format_time(c.start) + " (" +
                             std::to_string(c.duration.count()) + " min)");
    }

    Result<void> operator()(const Cancel& c) {
        auto session = open_session(repo_);
        if (!session) {
            return session.error();
        }
        if (auto cancelled = session.value().schedule.cancel(c.id); !cancelled) {
            return cancelled;
        }
        return finish(session.value(), "Cancelled appointment #" + std::to_string(c.id.value));
    }

    Result<void> operator()(const Complete& c) {
        auto session = open_session(repo_);
        if (!session) {
            return session.error();
        }
        if (auto completed = session.value().schedule.complete(c.id, c.note); !completed) {
            return completed;
        }
        return finish(session.value(), "Completed appointment #" + std::to_string(c.id.value));
    }

    Result<void> operator()(const DoctorDay& c) {
        auto session = open_session(repo_);
        if (!session) {
            return session.error();
        }
        auto report =
            doctor_day_report(session.value().data, session.value().schedule, c.doctor, c.day);
        if (!report) {
            return report.error();
        }
        out_ << report.value();
        return {};
    }

    Result<void> operator()(const History& c) {
        auto session = open_session(repo_);
        if (!session) {
            return session.error();
        }
        auto report =
            patient_history_report(session.value().data, session.value().schedule, c.patient);
        if (!report) {
            return report.error();
        }
        out_ << report.value();
        return {};
    }

    Result<void> operator()(const FreeSlots& c) {
        auto session = open_session(repo_);
        if (!session) {
            return session.error();
        }
        auto report = free_slots_report(session.value().data, session.value().schedule, c.doctor,
                                        c.day, c.length);
        if (!report) {
            return report.error();
        }
        out_ << report.value();
        return {};
    }

    Result<void> operator()(const Busiest& c) {
        auto session = open_session(repo_);
        if (!session) {
            return session.error();
        }
        out_ << busiest_report(session.value().data, session.value().schedule, c.top);
        return {};
    }

    Result<void> operator()(const Shell&) {
        out_ << "Clinic-Appointment-System " << version()
             << " interactive mode. Type 'help' for commands, 'exit' to quit.\n";
        std::string line;
        while (true) {
            out_ << "clinic> " << std::flush;
            if (!std::getline(in_, line)) {
                out_ << '\n';
                break;
            }
            auto words = split_command_line(line);
            if (!words) {
                err_ << "error: " << words.error().message << '\n';
                continue;
            }
            if (words.value().empty()) {
                continue;
            }
            const std::string& first = words.value().front();
            if (first == "exit" || first == "quit") {
                break;
            }
            if (first == "shell") {
                err_ << "error: already in interactive mode\n";
                continue;
            }
            const std::vector<std::string_view> args(words.value().begin(), words.value().end());
            run_cli(args, repo_, in_, out_, err_);  // errors are printed, the session goes on
        }
        return {};
    }

    Result<void> operator()(const Help&) {
        out_ << kHelp;
        return {};
    }

    Result<void> operator()(const Version&) {
        out_ << "Clinic-Appointment-System " << version() << '\n';
        return {};
    }

private:
    // Saves the changed state, and only then reports success.
    Result<void> finish(Session& session, const std::string& message) {
        session.data.appointments.assign(session.schedule.appointments().begin(),
                                         session.schedule.appointments().end());
        if (auto saved = repo_.save(session.data); !saved) {
            return saved;
        }
        out_ << message << '\n';
        return {};
    }

    Repository& repo_;
    std::istream& in_;
    std::ostream& out_;
    std::ostream& err_;
};

}  // namespace

Result<Command> parse_command(Args args) {
    if (args.empty()) {
        return Command{Help{}};
    }
    const std::string_view name = args.front();
    const Args rest = args.subspan(1);
    if (name == "add-patient") {
        return parse_add_patient(rest);
    }
    if (name == "add-doctor") {
        return parse_add_doctor(rest);
    }
    if (name == "book") {
        return parse_book(rest);
    }
    if (name == "cancel") {
        return parse_cancel(rest);
    }
    if (name == "complete") {
        return parse_complete(rest);
    }
    if (name == "day") {
        return parse_day(rest);
    }
    if (name == "history") {
        return parse_history(rest);
    }
    if (name == "free-slots") {
        return parse_free_slots(rest);
    }
    if (name == "busiest") {
        return parse_busiest(rest);
    }
    if (name == "shell") {
        return Command{Shell{}};
    }
    if (name == "help" || name == "--help" || name == "-h") {
        return Command{Help{}};
    }
    if (name == "--version") {
        return Command{Version{}};
    }
    return usage("unknown command '" + std::string{name} + "'");
}

Result<std::vector<std::string>> split_command_line(std::string_view line) {
    std::vector<std::string> words;
    std::string current;
    bool in_word = false;
    bool in_quotes = false;
    for (const char ch : line) {
        if (in_quotes) {
            if (ch == '"') {
                in_quotes = false;
            } else {
                current.push_back(ch);
            }
        } else if (ch == '"') {
            in_quotes = true;
            in_word = true;
        } else if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            if (in_word) {
                words.push_back(std::move(current));
                current.clear();
                in_word = false;
            }
        } else {
            current.push_back(ch);
            in_word = true;
        }
    }
    if (in_quotes) {
        return Error{ErrorCode::ParseError, "unterminated quote"};
    }
    if (in_word) {
        words.push_back(std::move(current));
    }
    return words;
}

int run_cli(Args args, Repository& repo, std::istream& in, std::ostream& out, std::ostream& err) {
    auto command = parse_command(args);
    if (!command) {
        err << "error: " << command.error().message << "\nRun 'clinic help' for usage.\n";
        return 2;
    }
    Executor executor{repo, in, out, err};
    const Result<void> result = std::visit(executor, command.value());
    if (!result) {
        err << "error: " << result.error().message << '\n';
        return 1;
    }
    return 0;
}

}  // namespace clinic
