#include "json_line.hpp"

#include <catch2/catch_test_macros.hpp>
#include <string>

using clinic::ErrorCode;
using clinic::detail::JsonObject;

TEST_CASE("JsonObject writes a compact single line") {
    JsonObject object;
    object.add_string("name", "Test");
    object.add_int("count", -42);
    REQUIRE(object.to_line() == R"({"name":"Test","count":-42})");
}

TEST_CASE("JsonObject round-trips tricky strings") {
    const std::string tricky = std::string("quote \" slash \\ line\nbreak\ttab ctrl\x01 ") + "سلام";
    JsonObject object;
    object.add_string("text", tricky);
    const std::string line = object.to_line();
    REQUIRE(line.find('\n') == std::string::npos);

    auto parsed = JsonObject::parse(line);
    REQUIRE(parsed);
    REQUIRE(parsed.value().get_string("text").value() == tricky);
}

TEST_CASE("JsonObject parses whitespace, empty objects and \\u escapes") {
    REQUIRE(JsonObject::parse("  { }  \r"));
    auto parsed = JsonObject::parse(R"( { "a" : "x\u0041\u00e9" , "n" : 7 } )");
    REQUIRE(parsed);
    REQUIRE(parsed.value().get_string("a").value() == "xA\xC3\xA9");
    REQUIRE(parsed.value().get_int("n").value() == 7);
}

TEST_CASE("JsonObject rejects malformed input") {
    for (const char* bad : {"", "not json", "{", R"({"a":})", R"({"a":"x")", R"({"a":"x"} extra)",
                            R"({"a":"x","a":"y"})", R"({"a":1.5})", R"({"a":"bad\q"})",
                            R"({"a":"\ud83d"})", R"({"a" "x"})", "{\"a\":\"raw\ttab\"}"}) {
        INFO(bad);
        auto parsed = JsonObject::parse(bad);
        REQUIRE_FALSE(parsed);
        REQUIRE(parsed.error().code == ErrorCode::ParseError);
    }
}

TEST_CASE("JsonObject getters report missing keys and wrong types") {
    auto parsed = JsonObject::parse(R"({"s":"x","n":1})").value();
    REQUIRE_FALSE(parsed.get_string("missing"));
    REQUIRE_FALSE(parsed.get_string("n"));
    REQUIRE_FALSE(parsed.get_int("s"));
    REQUIRE(parsed.contains("s"));
    REQUIRE_FALSE(parsed.contains("missing"));
}
