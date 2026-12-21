include(FetchContent)
FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.8.1
  GIT_SHALLOW TRUE
  SYSTEM)
FetchContent_MakeAvailable(Catch2)

add_executable(clinic_tests
  version_test.cpp
  result_test.cpp
  types_test.cpp
  person_test.cpp
  scheduling_test.cpp
  json_line_test.cpp
  storage_test.cpp
  report_test.cpp
  cli_test.cpp
  property_test.cpp)
target_include_directories(clinic_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(clinic_tests PRIVATE clinic_core clinic_warnings Catch2::Catch2WithMain)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(clinic_tests)
