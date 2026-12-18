# Clinic-Appointment-System

A small C++20 clinic appointment manager. Work in progress.

## Build and test

Requires CMake 3.25+, a C++20 compiler and, for the first configure, internet access (Catch2).

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Sanitizers are on by default; disable with `-DCLINIC_SANITIZE=OFF`.

## Layout

- `include/`, `src/`: the `clinic_core` library
- `app/`: the command-line program
- `tests/`: Catch2 unit tests
