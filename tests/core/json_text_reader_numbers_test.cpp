// M1.4: reading numbers.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

using namespace reflect_json;

namespace {

// Reads a document that is a single value and returns the reader on it.
TokenValue read_single(std::string_view json, JsonToken expected) {
    JsonTextReader reader(json);
    REQUIRE(reader.Read());
    REQUIRE(reader.TokenType() == expected);
    TokenValue value = reader.Value();
    CHECK_FALSE(reader.Read());
    return value;
}

std::int64_t read_int64(std::string_view json) {
    return std::get<std::int64_t>(read_single(json, JsonToken::Integer));
}

std::string error_of(std::string_view json) {
    JsonTextReader reader(json);
    try {
        while (reader.Read()) {
        }
    } catch (const JsonReaderException& e) {
        return e.what();
    }
    return "(no error)";
}

} // namespace

TEST_CASE("integers are read as int64", "[json_text_reader][numbers]") {
    CHECK(read_int64("0") == 0);
    CHECK(read_int64("7") == 7);
    CHECK(read_int64("123") == 123);
    CHECK(read_int64("-5") == -5);
    CHECK(read_int64("-0") == 0);
    CHECK(read_int64("9223372036854775807") == std::numeric_limits<std::int64_t>::max());
    CHECK(read_int64("-9223372036854775808") == std::numeric_limits<std::int64_t>::min());
}

TEST_CASE("integers above INT64_MAX are read as uint64", "[json_text_reader][numbers]") {
    const auto value = read_single("9223372036854775808", JsonToken::Integer);
    CHECK(std::get<std::uint64_t>(value) == 9223372036854775808u);
    CHECK(std::get<std::uint64_t>(read_single("18446744073709551615", JsonToken::Integer)) ==
          std::numeric_limits<std::uint64_t>::max());
}

TEST_CASE("ValueType tells int64 and uint64 apart", "[json_text_reader][numbers]") {
    JsonTextReader reader("[1,18446744073709551615]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.ValueType() == typeid(std::int64_t));
    REQUIRE(reader.Read());
    CHECK(reader.ValueType() == typeid(std::uint64_t));
}

TEST_CASE("numbers end at whitespace, commas and closing brackets", "[json_text_reader][numbers]") {
    JsonTextReader reader("{\"a\":[1,22 ,333\n],\"b\":-4}");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    for (std::int64_t expected : {1, 22, 333}) {
        REQUIRE(reader.Read());
        CHECK(std::get<std::int64_t>(reader.Value()) == expected);
    }
    CHECK(reader.Path() == "a[2]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(std::get<std::int64_t>(reader.Value()) == -4);
    CHECK(reader.Path() == "b");
    CHECK(reader.LinePosition() == 8);
}

TEST_CASE("a letter inside a number is an unexpected character", "[json_text_reader][numbers]") {
    CHECK(error_of("0aq2dun13.hod") ==
          "Unexpected character encountered while parsing number: q. Path '', line 1, position 2.");
    CHECK(error_of("[1)") ==
          "Unexpected character encountered while parsing number: ). Path '', line 1, position 2.");
}

TEST_CASE("text that isn't a number is reported with its position after it",
          "[json_text_reader][numbers]") {
    CHECK(error_of("-") == "Input string '-' is not a valid number. Path '', line 1, position 1.");
    CHECK(error_of("[1-2]") == "Input string '1-2' is not a valid number. Path '[0]', line 1, position 4.");
    CHECK(error_of("[--1]") == "Input string '--1' is not a valid number. Path '[0]', line 1, position 4.");
    CHECK(error_of("[1a]") == "Input string '1a' is not a valid number. Path '[0]', line 1, position 3.");
}

TEST_CASE("strict mode rejects leading zeros, hex, octal and a leading plus",
          "[json_text_reader][numbers]") {
    CHECK(error_of("01") == "Input string '01' is not a valid number. Path '', line 1, position 2.");
    CHECK(error_of("[-01]") == "Input string '-01' is not a valid number. Path '[0]', line 1, position 4.");
    CHECK(error_of("0x1F") == "Input string '0x1F' is not a valid number. Path '', line 1, position 4.");
    CHECK(error_of("[+1]") ==
          "Unexpected character encountered while parsing value: +. Path '', line 1, position 1.");
}

TEST_CASE("integers outside 64 bits are not read yet", "[json_text_reader][numbers]") {
    CHECK(error_of("18446744073709551616") ==
          "JSON integer 18446744073709551616 is too large or small for an Int64. Path '', line 1, position 20.");
    CHECK(error_of("-9223372036854775809") ==
          "JSON integer -9223372036854775809 is too large or small for an Int64. Path '', line 1, position 20.");
}

TEST_CASE("after a bad number the reader can go on", "[json_text_reader][numbers]") {
    JsonTextReader reader("[1-2, 3]");
    REQUIRE(reader.Read());
    CHECK_THROWS_AS(reader.Read(), JsonReaderException);
    CHECK(reader.TokenType() == JsonToken::Undefined);
    CHECK(reader.Path() == "[0]");
    REQUIRE(reader.Read());
    CHECK(std::get<std::int64_t>(reader.Value()) == 3);
    CHECK(reader.Path() == "[1]");
}
