// M1.8: typed reads on strict_text_reader (ReadAsString, ReadAsBoolean, ...).
#include <reflect_json/core/exceptions.hpp>
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace reflect_json;

namespace {

// Starts a reader and reads the opening '[' of an array.
strict_text_reader in_array(std::string_view json) {
    strict_text_reader reader(json);
    REQUIRE(reader.Read());
    REQUIRE(reader.TokenType() == JsonToken::StartArray);
    return reader;
}

} // namespace

TEST_CASE("ReadAsString reads strings", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array(R"(["three", "four", ""])");
    CHECK(reader.ReadAsString() == "three");
    CHECK(reader.TokenType() == JsonToken::String);
    CHECK(std::get<std::string>(reader.Value()) == "three");
    CHECK(reader.Path() == "[0]");
    CHECK(reader.ReadAsString() == "four");
    CHECK(reader.ReadAsString() == "");
}

TEST_CASE("ReadAsString keeps a number's text", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array(
        "[9223372036854775807, 1.7976931348623157E+308, 792281625142643375935439503.35, "
        "-0, 1.0, 1e5, 123456789012345678901234567890]");
    for (std::string_view expected : {"9223372036854775807", "1.7976931348623157E+308",
                                      "792281625142643375935439503.35", "-0", "1.0", "1e5",
                                      "123456789012345678901234567890"}) {
        CHECK(reader.ReadAsString() == expected);
        CHECK(reader.TokenType() == JsonToken::String);
        CHECK(std::get<std::string>(reader.Value()) == expected);
    }
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::EndArray);
}

TEST_CASE("ReadAsString turns true and false into text", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array("[true,false]");
    CHECK(reader.ReadAsString() == "true");
    CHECK(reader.TokenType() == JsonToken::String);
    CHECK(reader.ReadAsString() == "false");
}

TEST_CASE("ReadAsString gives no value for null and the end of a container", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array("[null]");
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::Null);
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::EndArray);
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::None);

    strict_text_reader empty = in_array("[]");
    CHECK(empty.ReadAsString() == std::nullopt);
    CHECK(empty.TokenType() == JsonToken::EndArray);

    strict_text_reader object(R"({"a":"x"})");
    REQUIRE(object.Read());
    REQUIRE(object.Read());
    CHECK(object.ReadAsString() == "x");
    CHECK(object.Path() == "a");
    CHECK(object.ReadAsString() == std::nullopt);
    CHECK(object.TokenType() == JsonToken::EndObject);
}

TEST_CASE("ReadAsString at the root", "[json_text_reader][read_as]") {
    strict_text_reader text(R"("hi")");
    CHECK(text.ReadAsString() == "hi");
    CHECK(text.ReadAsString() == std::nullopt);
    CHECK(text.TokenType() == JsonToken::None);

    strict_text_reader number("12");
    CHECK(number.ReadAsString() == "12");
}

TEST_CASE("ReadAsString rejects containers", "[json_text_reader][read_as]") {
    strict_text_reader object = in_array("[{}]");
    CHECK_THROWS_WITH(object.ReadAsString(),
                      "Unexpected character encountered while parsing value: {. Path '', line 1, position 2.");
    strict_text_reader array = in_array("[[]]");
    CHECK_THROWS_WITH(array.ReadAsString(),
                      "Unexpected character encountered while parsing value: [. Path '', line 1, position 2.");
}

TEST_CASE("ReadAsString on a property name is an error", "[json_text_reader][read_as]") {
    // Typed reads expect a value; inside an object the next token is a name.
    strict_text_reader reader(R"({"a":1})");
    REQUIRE(reader.Read());
    CHECK_THROWS_WITH(reader.ReadAsString(),
                      "Error reading string. Unexpected token: PropertyName. Path 'a', line 1, position 5.");
}

TEST_CASE("ReadAsString errors", "[json_text_reader][read_as]") {
    auto error = [](std::string_view json) -> std::string {
        strict_text_reader reader(json);
        try {
            (void)reader.ReadAsString();
        } catch (const JsonReaderException& e) {
            return e.what();
        }
        return "(no error)";
    };
    CHECK(error("nullllll") == "Error parsing null value. Path '', line 1, position 4.");
    CHECK(error("falseeeee") == "Unexpected character encountered while parsing value: e. Path '', line 1, position 5.");
    CHECK(error("falsx") == "Unexpected character encountered while parsing value: x. Path '', line 1, position 4.");
    CHECK(error("pie") == "Unexpected character encountered while parsing value: p. Path '', line 1, position 1.");
    CHECK(error("tru") == "Unexpected end when reading JSON. Path '', line 1, position 3.");
    CHECK(error("nul") == "Unexpected end when reading JSON. Path '', line 1, position 3.");
    CHECK(error("1.") == "Input string '1.' is not a valid number. Path '', line 1, position 2.");
}

TEST_CASE("ReadAsString recovers after a bad literal", "[json_text_reader][read_as]") {
    strict_text_reader reader(R"({"Test1":false1})");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK_THROWS_WITH(reader.ReadAsString(),
                      "Unexpected character encountered while parsing value: 1. Path 'Test1', line 1, position 14.");
    CHECK(reader.Read());
    CHECK(reader.Read());
    CHECK_FALSE(reader.Read());
}

TEST_CASE("Read recovers after a bad literal", "[json_text_reader][read_as]") {
    strict_text_reader reader(R"({"Test1":false1})");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK_THROWS_WITH(reader.Read(), "Error parsing boolean value. Path 'Test1', line 1, position 14.");
    CHECK(reader.Read());
    CHECK(reader.Read());
    CHECK_FALSE(reader.Read());
}

TEST_CASE("ReadAsBoolean converts numbers, strings and booleans", "[json_text_reader][read_as]") {
    const std::string big(70, '9');
    // The reader doesn't copy its text, so the JSON must outlive it.
    const std::string json =
        "[\n  1,\n  0,\n  1.1,\n  0.0,\n  0.000000000001,\n  9999999999,\n  -9999999999,\n  " + big +
        ",\n  -" + big + ",\n  \"true\",\n  \"TRUE\",\n  \"false\",\n  \"FALSE\",\n  \"\",\n  null,\n  true,\n  false\n]";
    strict_text_reader reader = in_array(json);
    CHECK(reader.Path() == "");
    int index = 0;
    for (std::optional<bool> expected :
         {std::optional(true), std::optional(false), std::optional(true), std::optional(false),
          std::optional(true), std::optional(true), std::optional(true), std::optional(true),
          std::optional(true), std::optional(true), std::optional(true), std::optional(false),
          std::optional(false), std::optional<bool>(), std::optional<bool>(), std::optional(true),
          std::optional(false)}) {
        INFO("index " << index);
        CHECK(reader.ReadAsBoolean() == expected);
        CHECK(reader.Path() == "[" + std::to_string(index) + "]");
        CHECK(reader.TokenType() == (expected ? JsonToken::Boolean : JsonToken::Null));
        ++index;
    }
    CHECK(reader.ReadAsBoolean() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::EndArray);
    CHECK(reader.Path() == "");
    CHECK(reader.ReadAsBoolean() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::None);
}

TEST_CASE("ReadAsBoolean on an empty document throws in strict mode", "[json_text_reader][read_as]") {
    // As with Read(), an empty document is an unexpected end.
    strict_text_reader reader("");
    CHECK_THROWS_WITH(reader.ReadAsBoolean(), "Unexpected end when reading JSON. Path '', line 0, position 0.");
}

TEST_CASE("ReadAsBoolean accepts padded strings in any case", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array(R"([" True ", "\tfAlSe\n"])");
    CHECK(reader.ReadAsBoolean() == true);
    CHECK(reader.ReadAsBoolean() == false);
}

TEST_CASE("ReadAsBoolean errors", "[json_text_reader][read_as]") {
    auto error = [](std::string_view json) -> std::string {
        strict_text_reader reader(json);
        try {
            (void)reader.ReadAsBoolean();
        } catch (const JsonReaderException& e) {
            return e.what();
        }
        return "(no error)";
    };
    CHECK(error("falseeeee") == "Unexpected character encountered while parsing value: e. Path '', line 1, position 5.");
    CHECK(error("tru") == "Unexpected end when reading JSON. Path '', line 1, position 3.");
    CHECK(error("pie") == "Unexpected character encountered while parsing value: p. Path '', line 1, position 1.");
    CHECK(error("{}") == "Unexpected character encountered while parsing value: {. Path '', line 1, position 1.");
    CHECK(error(R"("yes")") == "Could not convert string to boolean: yes. Path '', line 1, position 5.");

    strict_text_reader not_bool(R"(["yes"])");
    REQUIRE(not_bool.Read());
    CHECK_THROWS_AS(not_bool.ReadAsBoolean(), JsonReaderException);
    CHECK(not_bool.TokenType() == JsonToken::String);

    strict_text_reader missing_comma("[true false true]");
    REQUIRE(missing_comma.Read());
    CHECK(missing_comma.ReadAsBoolean() == true);
    CHECK_THROWS_WITH(missing_comma.ReadAsBoolean(),
                      "After parsing a value an unexpected character was encountered: f. Path '[0]', line 1, position 6.");
}

namespace {

template <typename F>
std::string error_of(std::string_view json, F read) {
    strict_text_reader reader(json);
    try {
        (void)read(reader);
    } catch (const JsonReaderException& e) {
        return e.what();
    }
    return "(no error)";
}

const auto read_int32 = [](strict_text_reader& reader) { return reader.ReadAsInt32(); };
const auto read_int64 = [](strict_text_reader& reader) { return reader.ReadAsInt64(); };

} // namespace

TEST_CASE("ReadAsInt32 reads integers in range", "[json_text_reader][read_as]") {
    for (auto [json, expected] : {std::pair{"1", 1}, std::pair{"-1", -1}, std::pair{"0", 0}, std::pair{"-0", 0},
                                  std::pair{"2147483647", 2147483647}, std::pair{"-2147483648", -2147483647 - 1}}) {
        strict_text_reader reader(json);
        CHECK(reader.ReadAsInt32() == expected);
        CHECK(reader.TokenType() == JsonToken::Integer);
        CHECK(std::get<std::int64_t>(reader.Value()) == expected);
    }
}

TEST_CASE("ReadAsInt32 errors on numbers", "[json_text_reader][read_as]") {
    CHECK(error_of("9223372036854775807", read_int32) ==
          "JSON integer 9223372036854775807 is too large or small for an Int32. Path '', line 1, position 19.");
    CHECK(error_of("2147483648", read_int32) ==
          "JSON integer 2147483648 is too large or small for an Int32. Path '', line 1, position 10.");
    CHECK(error_of(std::string(76, '9') + "asdasdasd", read_int32) ==
          "Unexpected character encountered while parsing number: s. Path '', line 1, position 77.");
    CHECK(error_of("1E-06", read_int32) == "Input string '1E-06' is not a valid integer. Path '', line 1, position 5.");
    CHECK(error_of("1.1", read_int32) == "Input string '1.1' is not a valid integer. Path '', line 1, position 3.");
    CHECK(error_of("1.0", read_int32) == "Input string '1.0' is not a valid integer. Path '', line 1, position 3.");
    CHECK(error_of("-", read_int32) == "Input string '-' is not a valid integer. Path '', line 1, position 1.");
    CHECK(error_of("0aq2dun13.hod", read_int32) ==
          "Unexpected character encountered while parsing number: q. Path '', line 1, position 2.");
    CHECK(error_of("true", read_int32) ==
          "Unexpected character encountered while parsing value: t. Path '', line 1, position 1.");
    CHECK(error_of("]", read_int32) ==
          "Unexpected character encountered while parsing value: ]. Path '', line 1, position 1.");
}

TEST_CASE("ReadAsInt32 errors leave the reader able to go on", "[json_text_reader][read_as]") {
    const std::string json = "[\n  333333333333333333333333333333333333333,\n  3.3,\n  ,\n  0f\n]";
    strict_text_reader reader = in_array(json);
    CHECK_THROWS_WITH(reader.ReadAsInt32(), "JSON integer 333333333333333333333333333333333333333 is too large or "
                                            "small for an Int32. Path '[0]', line 2, position 41.");
    CHECK(reader.TokenType() == JsonToken::Undefined);
    CHECK_THROWS_WITH(reader.ReadAsInt32(), "Input string '3.3' is not a valid integer. Path '[1]', line 3, position 5.");
    CHECK_THROWS_WITH(reader.ReadAsInt32(),
                      "Unexpected character encountered while parsing value: ,. Path '[2]', line 4, position 3.");
    CHECK_THROWS_WITH(reader.ReadAsInt32(), "Input string '0f' is not a valid integer. Path '[3]', line 5, position 4.");
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::EndArray);
}

TEST_CASE("ReadAsInt32 recovers from an empty slot", "[json_text_reader][read_as]") {
    strict_text_reader leading = in_array("[,1]");
    CHECK_THROWS_WITH(leading.ReadAsInt32(),
                      "Unexpected character encountered while parsing value: ,. Path '[0]', line 1, position 2.");
    CHECK(leading.ReadAsInt32() == 1);

    strict_text_reader middle = in_array("[1,,1]");
    CHECK(middle.ReadAsInt32() == 1);
    CHECK_THROWS_WITH(middle.ReadAsInt32(),
                      "Unexpected character encountered while parsing value: ,. Path '[1]', line 1, position 4.");
    CHECK(middle.ReadAsInt32() == 1);
    CHECK(middle.ReadAsInt32() == std::nullopt);
    CHECK(middle.TokenType() == JsonToken::EndArray);
}

TEST_CASE("ReadAsInt32 parses strings", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array(R"(["12", " -7 ", "+3", "", null])");
    CHECK(reader.ReadAsInt32() == 12);
    CHECK(reader.TokenType() == JsonToken::Integer);
    CHECK(reader.ReadAsInt32() == -7);
    CHECK(reader.ReadAsInt32() == 3);
    CHECK(reader.ReadAsInt32() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::Null);
    CHECK(reader.ReadAsInt32() == std::nullopt);
    CHECK(reader.ReadAsInt32() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::EndArray);

    CHECK(error_of(R"("1.5")", read_int32) == "Could not convert string to integer: 1.5. Path '', line 1, position 5.");
    CHECK(error_of(R"("2147483648")", read_int32) ==
          "Could not convert string to integer: 2147483648. Path '', line 1, position 12.");
    CHECK(error_of(R"("1 2")", read_int32) == "Could not convert string to integer: 1 2. Path '', line 1, position 5.");
    CHECK(error_of(R"("+-1")", read_int32) == "Could not convert string to integer: +-1. Path '', line 1, position 5.");
}

TEST_CASE("ReadAsInt32 in an object", "[json_text_reader][read_as]") {
    strict_text_reader reader(R"({"Name": 1.1})");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK_THROWS_WITH(reader.ReadAsInt32(), "Input string '1.1' is not a valid integer. Path 'Name', line 1, position 12.");
}

TEST_CASE("ReadAsInt64 reads the full 64-bit range", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array(R"([9223372036854775807, -9223372036854775808, "-9223372036854775808", 5])");
    CHECK(reader.ReadAsInt64() == std::numeric_limits<std::int64_t>::max());
    CHECK(reader.ReadAsInt64() == std::numeric_limits<std::int64_t>::min());
    CHECK(reader.ReadAsInt64() == std::numeric_limits<std::int64_t>::min());
    CHECK(reader.ReadAsInt64() == 5);

    CHECK(error_of("9223372036854775808", read_int64) ==
          "JSON integer 9223372036854775808 is too large or small for an Int64. Path '', line 1, position 19.");
    CHECK(error_of("2.5", read_int64) == "Input string '2.5' is not a valid integer. Path '', line 1, position 3.");
    CHECK(error_of(R"("9223372036854775808")", read_int64) ==
          "Could not convert string to integer: 9223372036854775808. Path '', line 1, position 21.");
}

namespace {

const auto read_double = [](strict_text_reader& reader) { return reader.ReadAsDouble(); };

} // namespace

TEST_CASE("ReadAsDouble reads any number as a double", "[json_text_reader][read_as]") {
    const std::string json = "[12.34, 7, -0.5e2, 18446744073709551616, 1e400, " + std::string(300, '9') + "]";
    strict_text_reader reader = in_array(json);
    CHECK(reader.ReadAsDouble() == 12.34);
    CHECK(reader.TokenType() == JsonToken::Float);
    CHECK(reader.ValueType() == typeid(double));
    CHECK(reader.ReadAsDouble() == 7.0);
    CHECK(reader.TokenType() == JsonToken::Float);
    CHECK(reader.ReadAsDouble() == -50.0);
    CHECK(reader.ReadAsDouble() == 18446744073709551616.0);
    CHECK(reader.ReadAsDouble() == std::numeric_limits<double>::infinity());
    CHECK(reader.ReadAsDouble() == 1e300);
    CHECK(reader.ReadAsDouble() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::EndArray);
}

TEST_CASE("ReadAsDouble parses strings", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array(
        R"(["12.34", "1,112.34", " -3 ", "+.5", "5.", "1e3", "NaN", "Infinity", "-infinity", "1e999", "", null])");
    CHECK(reader.ReadAsDouble() == 12.34);
    CHECK(reader.TokenType() == JsonToken::Float);
    CHECK(reader.ReadAsDouble() == 1112.34);
    CHECK(reader.ReadAsDouble() == -3.0);
    CHECK(reader.ReadAsDouble() == 0.5);
    CHECK(reader.ReadAsDouble() == 5.0);
    CHECK(reader.ReadAsDouble() == 1000.0);
    const auto nan = reader.ReadAsDouble();
    REQUIRE(nan);
    CHECK(std::isnan(*nan));
    CHECK(reader.ReadAsDouble() == std::numeric_limits<double>::infinity());
    CHECK(reader.ReadAsDouble() == -std::numeric_limits<double>::infinity());
    CHECK(reader.ReadAsDouble() == std::numeric_limits<double>::infinity());
    CHECK(reader.ReadAsDouble() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::Null);
    CHECK(reader.ReadAsDouble() == std::nullopt);
}

TEST_CASE("ReadAsDouble errors", "[json_text_reader][read_as]") {
    CHECK(error_of("pie", read_double) ==
          "Unexpected character encountered while parsing value: p. Path '', line 1, position 1.");
    CHECK(error_of("true", read_double) ==
          "Unexpected character encountered while parsing value: t. Path '', line 1, position 1.");
    CHECK(error_of("1.", read_double) == "Input string '1.' is not a valid double. Path '', line 1, position 2.");
    for (std::string_view text : {R"("Trump")", R"("1.2.3")", R"("0x10")", R"("inf")", R"("nanx")", R"(",1")",
                                  R"("1e")", R"(" ")"}) {
        INFO(text);
        CHECK_THROWS_WITH(strict_text_reader(text).ReadAsDouble(),
                          Catch::Matchers::StartsWith("Could not convert string to double: "));
    }

}

TEST_CASE("ReadAsDouble goes on after a bad string", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array(R"(["Trump",1])");
    CHECK_THROWS_WITH(reader.ReadAsDouble(), "Could not convert string to double: Trump. Path '[0]', line 1, position 8.");
    CHECK(reader.TokenType() == JsonToken::String);
    CHECK(reader.ReadAsDouble() == 1.0);
}

namespace {

std::vector<std::uint8_t> bytes_of(std::string_view text) { return {text.begin(), text.end()}; }

const auto read_bytes = [](strict_text_reader& reader) { return reader.ReadAsBytes(); };

} // namespace

TEST_CASE("ReadAsBytes decodes base64 strings", "[json_text_reader][read_as]") {
    strict_text_reader reader(R"("SGVsbG8gd29ybGQu")");
    CHECK(reader.ReadAsBytes() == bytes_of("Hello world."));
    CHECK(reader.TokenType() == JsonToken::Bytes);
    CHECK(std::get<std::vector<std::uint8_t>>(reader.Value()) == bytes_of("Hello world."));

    strict_text_reader padded = in_array(R"(["SGVsbG8gd29ybGQ=", "SGVsbA==", "SGVs bG8=", ""])");
    CHECK(padded.ReadAsBytes() == bytes_of("Hello world"));
    CHECK(padded.ReadAsBytes() == bytes_of("Hell"));
    CHECK(padded.ReadAsBytes() == bytes_of("Hello")); // whitespace is ignored
    CHECK(padded.ReadAsBytes() == std::vector<std::uint8_t>{});
    CHECK(padded.TokenType() == JsonToken::Bytes);

    strict_text_reader zeros(R"("AAAAAAAAAAAAAAAAAAAAAAAAAAABAAAA")");
    std::vector<std::uint8_t> expected(24, 0);
    expected[20] = 1;
    CHECK(zeros.ReadAsBytes() == expected);
}

TEST_CASE("ReadAsBytes turns a GUID string into its 16 bytes", "[json_text_reader][read_as]") {
    // The first three groups are little-endian.
    strict_text_reader reader(R"("00112233-4455-6677-8899-AABBccddeeff")");
    CHECK(reader.ReadAsBytes() == std::vector<std::uint8_t>{0x33, 0x22, 0x11, 0x00, 0x55, 0x44, 0x77, 0x66, 0x88,
                                                            0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF});
}

TEST_CASE("ReadAsBytes reads an array of integers", "[json_text_reader][read_as]") {
    strict_text_reader reader("[1,2,255,0]");
    CHECK(reader.ReadAsBytes() == std::vector<std::uint8_t>{1, 2, 255, 0});
    CHECK(reader.TokenType() == JsonToken::Bytes);
    CHECK_FALSE(reader.Read());

    strict_text_reader empty("[]");
    CHECK(empty.ReadAsBytes() == std::vector<std::uint8_t>{});
}

TEST_CASE("ReadAsBytes unwraps a typed wrapper object", "[json_text_reader][read_as]") {
    strict_text_reader reader(R"({"$type":"System.Byte[], mscorlib","$value":"SGVsbG8="})");
    CHECK(reader.ReadAsBytes() == bytes_of("Hello"));
    CHECK(reader.TokenType() == JsonToken::Bytes);
    CHECK_FALSE(reader.Read());

    strict_text_reader null_value(R"({"$type":"System.Byte[]","$value":null})");
    CHECK(null_value.ReadAsBytes() == std::nullopt);
    CHECK(null_value.TokenType() == JsonToken::Bytes);
}

TEST_CASE("ReadAsBytes after other values", "[json_text_reader][read_as]") {
    strict_text_reader array(R"([1,"SGVsbG8gd29ybGQh"])");
    REQUIRE(array.Read());
    REQUIRE(array.Read());
    CHECK(array.ReadAsBytes() == bytes_of("Hello world!"));
    REQUIRE(array.Read());
    CHECK(array.TokenType() == JsonToken::EndArray);
    CHECK_FALSE(array.Read());

    strict_text_reader object(R"({"num":1,"data":"SGVsbG8gd29ybGQh"})");
    REQUIRE(object.Read());
    REQUIRE(object.Read());
    REQUIRE(object.Read());
    REQUIRE(object.Read());
    CHECK(object.ReadAsBytes() == bytes_of("Hello world!"));
    REQUIRE(object.Read());
    CHECK(object.TokenType() == JsonToken::EndObject);
}

TEST_CASE("ReadAsBytes gives no value for null and the end of an array", "[json_text_reader][read_as]") {
    strict_text_reader reader = in_array("[null]");
    CHECK(reader.ReadAsBytes() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::Null);
    CHECK(reader.ReadAsBytes() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::EndArray);
}

TEST_CASE("ReadAsBytes errors", "[json_text_reader][read_as]") {
    CHECK(error_of("{", read_bytes) == "Unexpected end when reading JSON. Path '', line 1, position 1.");
    CHECK(error_of("{}", read_bytes) == "Error reading bytes. Unexpected token: StartObject. Path '', line 1, position 2.");
    CHECK(error_of(R"({"$type":"System.Byte[]","$value":"","x":1})", read_bytes) ==
          "Error reading bytes. Unexpected token: PropertyName. Path 'x', line 1, position 41.");
    CHECK(error_of("pie", read_bytes) == "Unexpected character encountered while parsing value: p. Path '', line 1, position 1.");
    CHECK(error_of("true", read_bytes) == "Unexpected character encountered while parsing value: t. Path '', line 1, position 1.");
    CHECK(error_of("1", read_bytes) == "Unexpected character encountered while parsing value: 1. Path '', line 1, position 1.");
    CHECK(error_of("new Date()", read_bytes) ==
          "Unexpected character encountered while parsing value: e. Path '', line 1, position 2.");
    CHECK(error_of("]", read_bytes) == "Unexpected character encountered while parsing value: ]. Path '', line 1, position 1.");
    CHECK(error_of("[1", read_bytes) == "Unexpected end when reading JSON. Path '[0]', line 1, position 2.");
    CHECK(error_of("[1.0]", read_bytes) == "Unexpected token when reading bytes: Float. Path '[0]', line 1, position 4.");
    CHECK(error_of("[256]", read_bytes) ==
          "Value was either too large or too small for an unsigned byte. Path '[0]', line 1, position 4.");
    CHECK(error_of("[-1]", read_bytes) ==
          "Value was either too large or too small for an unsigned byte. Path '[0]', line 1, position 3.");
    CHECK(error_of("\"SGVsbG8gd29ybGQh", read_bytes) ==
          "Unterminated string. Expected delimiter: \". Path '', line 1, position 17.");
    for (std::string_view text : {R"("123")", R"("SGVsbG8=x")", R"("SG=s")", R"("S===")", R"("SGV!")"}) {
        INFO(text);
        CHECK_THROWS_WITH(strict_text_reader(text).ReadAsBytes(),
                          Catch::Matchers::StartsWith("The input is not a valid Base-64 string"));
    }
}

TEST_CASE("ReadAsBytes goes on after errors", "[json_text_reader][read_as]") {
    strict_text_reader bad_string("{\n    \"ChildId\": \"123\"\n}");
    REQUIRE(bad_string.Read());
    REQUIRE(bad_string.Read());
    CHECK_THROWS_AS(bad_string.ReadAsBytes(), JsonReaderException);
    CHECK(bad_string.Read());
    CHECK(bad_string.TokenType() == JsonToken::EndObject);

    strict_text_reader leading = in_array(R"([,""])");
    CHECK_THROWS_WITH(leading.ReadAsBytes(),
                      "Unexpected character encountered while parsing value: ,. Path '[0]', line 1, position 2.");
    CHECK(leading.ReadAsBytes() == std::vector<std::uint8_t>{});
    CHECK(leading.Read());

    strict_text_reader middle = in_array(R"(["",,""])");
    CHECK(middle.ReadAsBytes() == std::vector<std::uint8_t>{});
    CHECK_THROWS_WITH(middle.ReadAsBytes(),
                      "Unexpected character encountered while parsing value: ,. Path '[1]', line 1, position 5.");
    CHECK(middle.ReadAsBytes() == std::vector<std::uint8_t>{});
    CHECK(middle.Read());

    const std::string json = R"(["SGVsbG8gd29ybGQ=" "SGVsbG8gd29ybGQ="])";
    strict_text_reader missing_comma = in_array(json);
    CHECK(missing_comma.ReadAsBytes() == bytes_of("Hello world"));
    CHECK_THROWS_WITH(missing_comma.ReadAsBytes(),
                      "After parsing a value an unexpected character was encountered: \". Path '[0]', line 1, position 20.");
}
