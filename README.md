# Clinic-Appointment-System

A small, dependency-free C++20 clinic appointment manager: patients, doctors,
conflict-free booking, visit notes, reports and a command-line interface.

It is a rewrite of an old single-file console project, built to practice
modern C++ design. The domain is deliberately simple; the focus is the code.

## Build and test

Requires CMake 3.25+ and a C++20 compiler (developed with Apple Clang on macOS;
also built with GCC and Clang/libc++ on Linux). The first configure downloads
Catch2.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Builds use `-Wall -Wextra -Wpedantic -Werror` (and more) plus AddressSanitizer
and UBSan. Turn the sanitizers off with `-DCLINIC_SANITIZE=OFF`, and use
`-DCMAKE_BUILD_TYPE=Release` for speed.

## Usage

```sh
clinic add-doctor  1111111111 "Test Doctor" 5550100199 Cardiology
clinic add-patient 3333333333 "Test Patient" 5550100201 1990-05-17
clinic book        1111111111 3333333333 2030-12-10T09:00 30
clinic complete    1 "Routine check, all fine"
clinic day         1111111111 2030-12-10
clinic free-slots  1111111111 2030-12-10 30
clinic history     3333333333
clinic busiest
```

```
Schedule for Test Doctor (Cardiology) on 2030-12-10
  09:00-09:30  #1  Test Patient  [completed]  Routine check, all fine
```

Booking over an existing appointment fails with
`error: doctor already has an appointment at that time`.
Data lives in `clinic-data.jsonl` in the current folder (override with
`--data FILE`). Times are UTC. All names and numbers above are made up.

## Design

| Topic | Decision |
|---|---|
| Errors | No exceptions for expected failures: a small `Result<T>` (C++23's `std::expected` is not available everywhere yet). |
| Strong types | `NationalId` and `PhoneNumber` can only be created through validating `create()` functions, so invalid values cannot exist. |
| Polymorphism | Only where behavior varies: `Person` (Patient/Doctor), `BookingRule` (strategy objects held as `unique_ptr`), `Repository` (storage). |
| Value types | `Appointment`, commands and ids are plain values (rule of zero). `Schedule` owns polymorphic rules, so it is move-only with the five special members spelled out. |
| Scheduling | Pure in-memory logic with half-open time intervals; rules for working hours, doctor conflicts and patient conflicts. |
| Storage | `Repository` interface; `FileRepository` writes JSON lines to a temp file and renames it over the target (atomic replace, RAII cleanup). Loading re-validates everything with the normal rules. |
| CLI | Arguments are parsed into a `std::variant` of typed command structs and run with `std::visit`. `run_cli` takes streams, so it is tested without launching a process. |
| Dependencies | None besides Catch2 for tests. A tiny JSON reader/writer is included on purpose. |

## License

MIT, see `LICENSE`.

## Layout

- `include/clinic/` public headers, `src/` implementation (including internal helpers)
- `app/main.cpp` the executable, `tests/` Catch2 tests (53 test cases)

## Limitations

- Times are UTC with minute precision; there are no time zones.
- Working hours are one global setting (09:00-17:00), not per doctor.
- The file store is one file, not locked: two programs saving at once can overwrite each other.
- `std::filesystem::rename` is atomic, but the data is not `fsync`ed, so a power
  cut right after saving could still lose the latest write.
- Rejects `\u` surrogate pairs in the data file (UTF-8 written directly is fine).
