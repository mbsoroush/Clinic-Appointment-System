cmake_minimum_required(VERSION 3.25)
project(ClinicAppointmentSystem VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CLINIC_SANITIZE "Build with AddressSanitizer and UBSan" ON)
option(CLINIC_BUILD_TESTS "Build unit tests" ON)

# Global on purpose: dependencies must be instrumented too.
if(CLINIC_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all
                      -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

include(cmake/Warnings.cmake)

add_library(clinic_core
  src/version.cpp
  src/national_id.cpp
  src/phone_number.cpp
  src/text.cpp
  src/person.cpp
  src/appointment.cpp
  src/booking_rule.cpp
  src/schedule.cpp
  src/json_line.cpp
  src/repository.cpp
  src/file_repository.cpp
  src/format.cpp
  src/report.cpp
  src/cli.cpp)
target_include_directories(clinic_core PUBLIC include)
target_compile_definitions(clinic_core PRIVATE CLINIC_VERSION="${PROJECT_VERSION}")
target_link_libraries(clinic_core PRIVATE clinic_warnings)

add_executable(clinic app/main.cpp)
target_link_libraries(clinic PRIVATE clinic_core clinic_warnings)

if(CLINIC_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
