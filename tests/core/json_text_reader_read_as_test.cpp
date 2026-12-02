// M1.8: typed reads on JsonTextReader (ReadAsString, ReadAsBoolean, ...).
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <optional>
#include <string>
#include <string_view>

using namespace reflect_json;

namespace {

// Starts a reader and reads the opening '[' of an array.
JsonTextReader in_array(std::string_view json) {
    JsonTextReader reader(json);
    REQUIRE(reader.Read());
    REQUIRE(reader.TokenType() == JsonToken::StartArray);
    return reader;
}

} // namespace

TEST_CASE("ReadAsString reads strings", "[json_text_reader][read_as]") {
    JsonTextReader reader = in_array(R"(["three", "four", ""])");
    CHECK(reader.ReadAsString() == "three");
    CHECK(reader.TokenType() == JsonToken::String);
    CHECK(std::get<std::string>(reader.Value()) == "three");
    CHECK(reader.Path() == "[0]");
    CHECK(reader.ReadAsString() == "four");
    CHECK(reader.ReadAsString() == "");
}

TEST_CASE("ReadAsString keeps a number's text", "[json_text_reader][read_as]") {
    JsonTextReader reader = in_array(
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
    JsonTextReader reader = in_array("[true,false]");
    CHECK(reader.ReadAsString() == "true");
    CHECK(reader.TokenType() == JsonToken::String);
    CHECK(reader.ReadAsString() == "false");
}

TEST_CASE("ReadAsString gives no value for null and the end of a container", "[json_text_reader][read_as]") {
    JsonTextReader reader = in_array("[null]");
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::Null);
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::EndArray);
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::None);

    JsonTextReader empty = in_array("[]");
    CHECK(empty.ReadAsString() == std::nullopt);
    CHECK(empty.TokenType() == JsonToken::EndArray);

    JsonTextReader object(R"({"a":"x"})");
    REQUIRE(object.Read());
    REQUIRE(object.Read());
    CHECK(object.ReadAsString() == "x");
    CHECK(object.Path() == "a");
    CHECK(object.ReadAsString() == std::nullopt);
    CHECK(object.TokenType() == JsonToken::EndObject);
}

TEST_CASE("ReadAsString at the root", "[json_text_reader][read_as]") {
    JsonTextReader text(R"("hi")");
    CHECK(text.ReadAsString() == "hi");
    CHECK(text.ReadAsString() == std::nullopt);
    CHECK(text.TokenType() == JsonToken::None);

    JsonTextReader number("12");
    CHECK(number.ReadAsString() == "12");
}

TEST_CASE("ReadAsString rejects containers", "[json_text_reader][read_as]") {
    JsonTextReader object = in_array("[{}]");
    CHECK_THROWS_WITH(object.ReadAsString(),
                      "Unexpected character encountered while parsing value: {. Path '', line 1, position 2.");
    JsonTextReader array = in_array("[[]]");
    CHECK_THROWS_WITH(array.ReadAsString(),
                      "Unexpected character encountered while parsing value: [. Path '', line 1, position 2.");
}

TEST_CASE("ReadAsString on a property name is an error", "[json_text_reader][read_as]") {
    // Typed reads expect a value; inside an object the next token is a name.
    JsonTextReader reader(R"({"a":1})");
    REQUIRE(reader.Read());
    CHECK_THROWS_WITH(reader.ReadAsString(),
                      "Error reading string. Unexpected token: PropertyName. Path 'a', line 1, position 5.");
}

TEST_CASE("ReadAsString errors", "[json_text_reader][read_as]") {
    auto error = [](std::string_view json) -> std::string {
        JsonTextReader reader(json);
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
    JsonTextReader reader(R"({"Test1":false1})");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK_THROWS_WITH(reader.ReadAsString(),
                      "Unexpected character encountered while parsing value: 1. Path 'Test1', line 1, position 14.");
    CHECK(reader.Read());
    CHECK(reader.Read());
    CHECK_FALSE(reader.Read());
}

TEST_CASE("Read recovers after a bad literal", "[json_text_reader][read_as]") {
    JsonTextReader reader(R"({"Test1":false1})");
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
    JsonTextReader reader = in_array(json);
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
    JsonTextReader reader("");
    CHECK_THROWS_WITH(reader.ReadAsBoolean(), "Unexpected end when reading JSON. Path '', line 0, position 0.");
}

TEST_CASE("ReadAsBoolean accepts padded strings in any case", "[json_text_reader][read_as]") {
    JsonTextReader reader = in_array(R"([" True ", "\tfAlSe\n"])");
    CHECK(reader.ReadAsBoolean() == true);
    CHECK(reader.ReadAsBoolean() == false);
}

TEST_CASE("ReadAsBoolean errors", "[json_text_reader][read_as]") {
    auto error = [](std::string_view json) -> std::string {
        JsonTextReader reader(json);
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

    JsonTextReader not_bool(R"(["yes"])");
    REQUIRE(not_bool.Read());
    CHECK_THROWS_AS(not_bool.ReadAsBoolean(), JsonReaderException);
    CHECK(not_bool.TokenType() == JsonToken::String);

    JsonTextReader missing_comma("[true false true]");
    REQUIRE(missing_comma.Read());
    CHECK(missing_comma.ReadAsBoolean() == true);
    CHECK_THROWS_WITH(missing_comma.ReadAsBoolean(),
                      "After parsing a value an unexpected character was encountered: f. Path '[0]', line 1, position 6.");
}
