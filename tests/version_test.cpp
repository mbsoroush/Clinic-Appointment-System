#include "clinic/version.hpp"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("library reports its version") { REQUIRE(clinic::version() == "0.1.0"); }
