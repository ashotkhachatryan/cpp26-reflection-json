// M1.7: JsonReader::Skip().
#include <reflect_json/core/exceptions.hpp>
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>

using namespace reflect_json;

TEST_CASE("Skip on a start token moves to its end token", "[json_reader][skip]") {
    strict_text_reader reader(R"([{"a":[1,{"b":2}],"c":3},4])");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    REQUIRE(reader.TokenType() == JsonToken::StartObject);
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::EndObject);
    CHECK(reader.Depth() == 1);
    CHECK(reader.Path() == "[0]");
    REQUIRE(reader.Read());
    CHECK(std::get<std::int64_t>(reader.Value()) == 4);
}

TEST_CASE("Skip on a property name skips its value", "[json_reader][skip]") {
    strict_text_reader reader(R"({"a":{"x":[1,2]},"b":true,"c":"next"})");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    REQUIRE(reader.TokenType() == JsonToken::PropertyName);
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::EndObject);
    CHECK(reader.Path() == "a");

    // A primitive value: Skip moves onto it and stops.
    REQUIRE(reader.Read());
    REQUIRE(reader.TokenType() == JsonToken::PropertyName);
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::Boolean);
    CHECK(reader.Path() == "b");

    REQUIRE(reader.Read());
    CHECK(std::get<std::string>(reader.Value()) == "c");
}

TEST_CASE("Skip on a primitive or end token does nothing", "[json_reader][skip]") {
    strict_text_reader reader("[1,[]]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::Integer);
    CHECK(reader.Path() == "[0]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    REQUIRE(reader.TokenType() == JsonToken::EndArray);
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::EndArray);
    CHECK(reader.Depth() == 1);
}

TEST_CASE("Skip before the first Read does nothing", "[json_reader][skip]") {
    strict_text_reader reader("[1]");
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::None);
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::StartArray);
}

TEST_CASE("Skip on the root container reads to the end", "[json_reader][skip]") {
    strict_text_reader reader(R"({"a":[[[]]]})");
    REQUIRE(reader.Read());
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::EndObject);
    CHECK(reader.Depth() == 0);
    CHECK_FALSE(reader.Read());
}

TEST_CASE("Skip on an empty container stops at its end", "[json_reader][skip]") {
    strict_text_reader reader("[[],{}]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::EndArray);
    CHECK(reader.Depth() == 1);
    REQUIRE(reader.Read());
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::EndObject);
    CHECK(reader.Depth() == 1);
}

TEST_CASE("errors inside a skipped value are still thrown", "[json_reader][skip]") {
    strict_text_reader truncated(R"({"a":[1,2)");
    REQUIRE(truncated.Read());
    REQUIRE(truncated.Read());
    CHECK_THROWS_AS(truncated.Skip(), JsonReaderException);

    strict_text_reader invalid(R"({"a":[1,x]})");
    REQUIRE(invalid.Read());
    REQUIRE(invalid.Read());
    CHECK_THROWS_AS(invalid.Skip(), JsonReaderException);
}
