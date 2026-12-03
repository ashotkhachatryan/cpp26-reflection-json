// M1.4: reading numbers.
#include <reflect_json/core/big_integer.hpp>
#include <reflect_json/core/exceptions.hpp>
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

using namespace reflect_json;

namespace {

// Reads a document that is a single value and returns the reader on it.
TokenValue read_single(std::string_view json, JsonToken expected) {
    strict_text_reader reader(json);
    REQUIRE(reader.Read());
    REQUIRE(reader.TokenType() == expected);
    TokenValue value = reader.Value();
    CHECK_FALSE(reader.Read());
    return value;
}

double read_double(std::string_view json) {
    return std::get<double>(read_single(json, JsonToken::Float));
}

std::int64_t read_int64(std::string_view json) {
    return std::get<std::int64_t>(read_single(json, JsonToken::Integer));
}

std::string error_of(std::string_view json) {
    strict_text_reader reader(json);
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
    strict_text_reader reader("[1,18446744073709551615]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.ValueType() == typeid(std::int64_t));
    REQUIRE(reader.Read());
    CHECK(reader.ValueType() == typeid(std::uint64_t));
}

TEST_CASE("numbers end at whitespace, commas and closing brackets", "[json_text_reader][numbers]") {
    strict_text_reader reader("{\"a\":[1,22 ,333\n],\"b\":-4}");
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
    CHECK(error_of("[1:") ==
          "Unexpected character encountered while parsing number: :. Path '', line 1, position 2.");
}

TEST_CASE("a number also ends at ')' and '/'", "[json_text_reader][numbers]") {
    // The character is then reported as text after a value.
    CHECK(error_of("[1)") ==
          "After parsing a value an unexpected character was encountered: ). Path '[0]', line 1, position 2.");
    CHECK(error_of("[1/") ==
          "After parsing a value an unexpected character was encountered: /. Path '[0]', line 1, position 2.");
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
    CHECK(error_of("00.5") == "Input string '00.5' is not a valid number. Path '', line 1, position 4.");
    CHECK(error_of("[+1]") ==
          "Unexpected character encountered while parsing value: +. Path '', line 1, position 1.");
}

TEST_CASE("integers outside 64 bits are read as BigInteger", "[json_text_reader][numbers]") {
    const auto big = read_single("18446744073709551616", JsonToken::Integer);
    CHECK(std::get<BigInteger>(big).ToString() == "18446744073709551616");
    CHECK(std::get<BigInteger>(read_single("-9223372036854775809", JsonToken::Integer)).ToString() ==
          "-9223372036854775809");

    strict_text_reader reader("[123456789012345678901234567890]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.ValueType() == typeid(BigInteger));
}

TEST_CASE("an integer longer than 380 characters is too large to parse", "[json_text_reader][numbers]") {
    const std::string longest(380, '9');
    CHECK(std::get<BigInteger>(read_single(longest, JsonToken::Integer)).ToString() == longest);
    const std::string negative = "-" + std::string(379, '9');
    CHECK(std::get<BigInteger>(read_single(negative, JsonToken::Integer)).ToString() == negative);

    const std::string too_long(381, '9');
    CHECK(error_of(too_long) == "JSON integer " + too_long + " is too large to parse. Path '', line 1, position 381.");
    const std::string negative_too_long = "-" + std::string(380, '9');
    CHECK(error_of(negative_too_long) ==
          "JSON integer " + negative_too_long + " is too large to parse. Path '', line 1, position 381.");
}

TEST_CASE("after a bad number the reader can go on", "[json_text_reader][numbers]") {
    strict_text_reader reader("[1-2, 3]");
    REQUIRE(reader.Read());
    CHECK_THROWS_AS(reader.Read(), JsonReaderException);
    CHECK(reader.TokenType() == JsonToken::Undefined);
    CHECK(reader.Path() == "[0]");
    REQUIRE(reader.Read());
    CHECK(std::get<std::int64_t>(reader.Value()) == 3);
    CHECK(reader.Path() == "[1]");
}

TEST_CASE("numbers with a fraction or exponent are read as double", "[json_text_reader][numbers]") {
    CHECK(read_double("1.5") == 1.5);
    CHECK(read_double("-0.25") == -0.25);
    CHECK(read_double("0.0") == 0.0);
    CHECK(read_double("1E-06") == 0.000001);
    CHECK(read_double("1E-23") == 1e-23);
    CHECK(read_double("2.5e-6") == 0.0000025);
    CHECK(read_double("3e9") == 3000000000.0);
    CHECK(read_double("6.0221418e23") == 602214180000000000000000.0);
    CHECK(read_double("1e+2") == 100.0);
    CHECK(read_double("10E2") == 1000.0);
    // A fraction makes a double even when the value is whole.
    CHECK(read_double("1.0") == 1.0);
}

TEST_CASE("ValueType of a float is double", "[json_text_reader][numbers]") {
    strict_text_reader reader("[1.5]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::Float);
    CHECK(reader.ValueType() == typeid(double));
}

TEST_CASE("negative zero keeps its sign", "[json_text_reader][numbers]") {
    const double value = read_double("-0.0");
    CHECK(value == 0.0);
    CHECK(std::signbit(value));
}

TEST_CASE("the largest doubles are read exactly", "[json_text_reader][numbers]") {
    CHECK(read_double("1.7976931348623157E+308") == std::numeric_limits<double>::max());
    CHECK(read_double("-1.7976931348623157E+308") == std::numeric_limits<double>::lowest());
    CHECK(read_double("4.9e-324") == std::numeric_limits<double>::denorm_min());
}

TEST_CASE("a double too large becomes infinity", "[json_text_reader][numbers]") {
    CHECK(read_double("1E+309") == std::numeric_limits<double>::infinity());
    CHECK(read_double("-1E+5000") == -std::numeric_limits<double>::infinity());
    CHECK(read_double("1.7976931348623159E+308") == std::numeric_limits<double>::infinity());
    CHECK(read_double("1e99999999999999999999") == std::numeric_limits<double>::infinity());
    CHECK(read_double("123456789.5e301") == std::numeric_limits<double>::infinity());
}

TEST_CASE("a double too small becomes zero with its sign", "[json_text_reader][numbers]") {
    CHECK(read_double("1e-400") == 0.0);
    const double negative = read_double("-1e-400");
    CHECK(negative == 0.0);
    CHECK(std::signbit(negative));
    CHECK(read_double("0.0000001e-320") == 0.0);
    CHECK(read_double("1e-99999999999999999999") == 0.0);
    CHECK(read_double("0e99999999999999999999") == 0.0);
}

TEST_CASE("strict mode follows the JSON number grammar for floats", "[json_text_reader][numbers]") {
    CHECK(error_of("5.1231231E") ==
          "Input string '5.1231231E' is not a valid number. Path '', line 1, position 10.");
    CHECK(error_of("[1e+]") == "Input string '1e+' is not a valid number. Path '[0]', line 1, position 4.");
    CHECK(error_of("[1.]") == "Input string '1.' is not a valid number. Path '[0]', line 1, position 3.");
    CHECK(error_of("[.5]") == "Input string '.5' is not a valid number. Path '[0]', line 1, position 3.");
    CHECK(error_of("[-.5]") == "Input string '-.5' is not a valid number. Path '[0]', line 1, position 4.");
    CHECK(error_of("[1.2.3]") == "Input string '1.2.3' is not a valid number. Path '[0]', line 1, position 6.");
    CHECK(error_of("[1e5e5]") == "Input string '1e5e5' is not a valid number. Path '[0]', line 1, position 6.");
    CHECK(error_of("[1.e5]") == "Input string '1.e5' is not a valid number. Path '[0]', line 1, position 5.");
}
