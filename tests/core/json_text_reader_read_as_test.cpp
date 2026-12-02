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
