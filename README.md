# 🏥 Clinic-Appointment-System

A small C++20 clinic appointment manager with no dependencies: patients and doctors, conflict-free
booking, visit notes, reports, and a command-line interface with an interactive mode.

It is a rewrite of an old single-file console project, built to practice modern C++ design
(strong types, RAII, interfaces, move semantics, ranges). The domain is deliberately simple; the focus is the code.

## What it does

* **People** with validated data: 10-digit national id, phone number, name, and a birth date that must exist and not be in the future.
* **Booking** that refuses double bookings of a doctor or a patient and anything outside working hours (09:00 to 17:00 UTC).
* **Visit notes**: completing an appointment stores a note in the patient's history.
* **Reports**: a doctor's day schedule, a patient's history, free slots, and the busiest doctors.
* **Storage** in one human-readable file (JSON lines), written atomically.

## Quick start

Requires CMake 3.25 or newer and a C++20 compiler (developed with Apple Clang on macOS; also built with GCC and
Clang with libc++ on Linux). The first configure downloads Catch2 for the tests.

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure   # 63 test cases
./build/clinic shell                         # interactive mode
```

`cmake --preset dev` and `cmake --preset release` do the same with ready-made settings (see Development).
The data is saved in `clinic-data.jsonl` in the current folder (use `--data FILE` to choose another file).

## Demo

**An interactive session** (`clinic shell`, made-up data only)

![Interactive clinic shell session: adding people, booking, rejected bookings, a visit note and reports](docs/screenshots/demo.png)

What the session shows, from top to bottom:

1. `add-doctor` and `add-patient` create validated records.
2. The first `book` succeeds (appointment #1, 09:00 to 09:30).
3. A second `book` at 09:15 is refused because the doctor is busy; a third at 08:00 is refused as outside working hours.
4. `complete` stores a visit note. The slot stays taken, so a completed appointment cannot be double booked later.
5. `day`, `free-slots` and `busiest` are the reports; `history` lists the patient's appointments with the note.
6. `cancel 1` is refused because only a scheduled appointment can be cancelled. `help` lists every command.

## Commands

The same commands work as one-off commands (`clinic book ...`) and inside `clinic shell` (without the `clinic` prefix).
Put text with spaces in double quotes. Times are UTC.

| Command | Purpose |
|---|---|
| `add-patient <national-id> <name> <phone> <YYYY-MM-DD>` | add a patient (birth date) |
| `add-doctor <national-id> <name> <phone> <specialty>` | add a doctor |
| `book <doctor-id> <patient-id> <YYYY-MM-DDTHH:MM> <minutes>` | book an appointment (1 to 480 minutes) |
| `cancel <appointment-id>` | cancel a scheduled appointment |
| `complete <appointment-id> <note>` | complete it and store the visit note |
| `day <doctor-id> <YYYY-MM-DD>` | a doctor's schedule for one day |
| `history <patient-id>` | all appointments of a patient |
| `free-slots <doctor-id> <YYYY-MM-DD> <minutes>` | open slots of a given length |
| `busiest [top-n]` | doctors ranked by number of appointments |
| `shell` | interactive mode (`exit` to quit) |

Exit codes: 0 success, 1 the command failed (for example a booking conflict), 2 the command line was wrong.

## How it works

1. **Parsing**: arguments become a typed command (a `std::variant` of small structs); invalid ids, dates and numbers are rejected here.
2. **Loading**: the data is read through the `Repository` interface and validated again with the same rules as new data.
3. **Rules**: the `Schedule` asks each `BookingRule` (working hours, doctor free, patient free) before it accepts a booking.
4. **Saving**: the file is written to a temporary file and renamed over the old one, so a crash never leaves half a file.

## Design decisions

| Topic | Decision |
|---|---|
| Errors | No exceptions for expected failures: a small `Result<T>` (C++23's `std::expected` is not available everywhere yet). |
| Strong types | `NationalId` and `PhoneNumber` can only be created through validating `create()` functions, so invalid values cannot exist. |
| Polymorphism | Only where behavior varies: `Person` (Patient/Doctor), `BookingRule` (strategy objects held as `unique_ptr`), `Repository` (storage). |
| Value types | `Appointment`, commands and ids are plain values (rule of zero). `Schedule` owns polymorphic rules, so it is move-only with the five special members spelled out. |
| Scheduling | Pure in-memory logic with half-open time intervals, so back-to-back appointments do not conflict. |
| Storage | `FileRepository` writes JSON lines to a temporary file and renames it (atomic replace, RAII cleanup). Loading re-validates everything. |
| CLI | `run_cli` takes input and output streams, so commands and the interactive shell are tested without launching a process. |
| Dependencies | None besides Catch2 for tests. A tiny JSON reader and writer is included on purpose. |

## Limitations and responsible use

* **Not for real patient data.** The data file is plain text with no encryption, no authentication and no access control. All examples here are made up.
* Times are UTC with minute precision; there are no time zones.
* Working hours are one global setting (09:00 to 17:00), not per doctor.
* The file store is one file and is not locked: two programs saving at the same time can overwrite each other.
* `std::filesystem::rename` is atomic, but the data is not `fsync`ed, so a power cut right after saving could still lose the latest write.
* The data file rejects `\u` surrogate pairs (UTF-8 written directly is fine).

## Development

Builds use `-Wall -Wextra -Wpedantic -Werror` (and more) plus AddressSanitizer and UBSan.
`CMakePresets.json` has two ready-made setups:

```bash
cmake --preset dev && cmake --build --preset dev && ctest --preset dev           # Debug, sanitizers, in build-dev/
cmake --preset release && cmake --build --preset release && ctest --preset release   # optimized, in build-release/
```

The tests include **randomized ones**: thousands of generated bookings, cancellations, completions, saves, loads,
command-line sequences and deliberately corrupted data files, checked against a brute-force oracle and simple
invariants (no double booking, nothing outside working hours, a saved file loads back unchanged). The seeds are fixed,
so a failure can be reproduced.

Static analysis is optional: `clang-tidy -p build-dev src/*.cpp app/main.cpp` (settings in `.clang-tidy`;
`pip install clang-tidy` if you do not have it).

```
include/clinic/  public headers: Result, strong types, Person, Appointment, Schedule, Repository, reports, CLI
src/             implementation and internal helpers (JSON lines, text and date formatting)
app/             the executable (main.cpp)
tests/           Catch2 tests (63 test cases, some randomized)
cmake/           compiler warning settings
CMakePresets.json, .clang-tidy   build presets and static-analysis settings
docs/            screenshots used in this README
```

## History

This repository was created in October 2024 for a single-file console program, a Doctor-Patient Management System.
In December 2026 it was rewritten from scratch as Clinic-Appointment-System. The early commits belong to the original
version; the rewrite starts on 18 December 2026 with "Add domain model".
[See everything that changed in the rewrite](https://github.com/mbsoroush/Clinic-Appointment-System/compare/rewrite-start...main).

The original was one `main()` with a menu loop and no tests. Among its known problems: unchecked `cin >> char[]` input
could overflow a buffer, editing a doctor who did not exist silently created one, doctors and patients shared one id
space so records could overwrite each other, and appointments were not linked to doctors. The rewrite replaces it with
validated types, conflict-free scheduling, safe atomic storage, and tests.

## License

This project is licensed under the MIT License. See the [LICENSE](LICENSE) file for details.
