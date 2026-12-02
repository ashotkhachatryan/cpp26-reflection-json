// M0.6: the JsonException hierarchy and its message format.
#include <reflect_json/core/exceptions.hpp>

#include <catch2/catch_test_macros.hpp>

#include <stdexcept>
#include <string>
#include <type_traits>

using namespace reflect_json;
using detail::LineInfo;

TEST_CASE("message format: path, line and position are appended", "[exceptions]") {
    auto e = JsonReaderException::Create("Unexpected character encountered while parsing value: }",
                                         "a.b", LineInfo{1, 5});
    CHECK(std::string(e.what()) ==
          "Unexpected character encountered while parsing value: }. Path 'a.b', line 1, position 5.");
}

TEST_CASE("message format: an existing full stop is not doubled", "[exceptions]") {
    auto e = JsonReaderException::Create("No JSON content found.", "", LineInfo{0, 0});
    CHECK(std::string(e.what()) == "No JSON content found. Path '', line 0, position 0.");
}

TEST_CASE("message format: surrounding whitespace is trimmed", "[exceptions]") {
    auto e = JsonReaderException::Create("  Bad value \t", "x", LineInfo{2, 3});
    CHECK(std::string(e.what()) == "Bad value. Path 'x', line 2, position 3.");
}

TEST_CASE("message format: a message of only whitespace becomes a lone full stop", "[exceptions]") {
    auto e = JsonReaderException::Create("   ", "x", std::nullopt);
    CHECK(std::string(e.what()) == ". Path 'x'.");
}

TEST_CASE("message format: a trailing newline is kept and nothing is added before the path",
          "[exceptions]") {
    auto e = JsonReaderException::Create("First line\n", "x", LineInfo{1, 1});
    CHECK(std::string(e.what()) == "First line\nPath 'x', line 1, position 1.");
}

TEST_CASE("message format: without line info only the path is appended", "[exceptions]") {
    auto e = JsonReaderException::Create("Unexpected end", "items[2]", std::nullopt);
    CHECK(std::string(e.what()) == "Unexpected end. Path 'items[2]'.");
}

TEST_CASE("JsonReaderException keeps path, line and position", "[exceptions]") {
    auto e = JsonReaderException::Create("Bad", "a[0]", LineInfo{3, 14});
    CHECK(e.Path() == "a[0]");
    CHECK(e.LineNumber() == 3);
    CHECK(e.LinePosition() == 14);
    CHECK(e.Message() == e.what());
}

TEST_CASE("JsonReaderException without line info reports line and position 0", "[exceptions]") {
    auto e = JsonReaderException::Create("Bad", "a", std::nullopt);
    CHECK(e.LineNumber() == 0);
    CHECK(e.LinePosition() == 0);
}

TEST_CASE("constructors take the message as given, without formatting", "[exceptions]") {
    JsonReaderException plain("Just a message");
    CHECK(std::string(plain.what()) == "Just a message");
    CHECK(plain.Path().empty());
    CHECK(plain.LineNumber() == 0);
    CHECK(plain.LinePosition() == 0);

    JsonReaderException full("Raw message", "p", 7, 8);
    CHECK(std::string(full.what()) == "Raw message");
    CHECK(full.Path() == "p");
    CHECK(full.LineNumber() == 7);
    CHECK(full.LinePosition() == 8);
}

TEST_CASE("writer and serialization constructors take the message as given", "[exceptions]") {
    JsonWriterException writer("Writer message");
    CHECK(std::string(writer.what()) == "Writer message");
    CHECK(writer.Path().empty());

    JsonWriterException writer_with_path("Raw", "a.b");
    CHECK(std::string(writer_with_path.what()) == "Raw");
    CHECK(writer_with_path.Path() == "a.b");

    JsonSerializationException serialization("Serialization message");
    CHECK(std::string(serialization.what()) == "Serialization message");
    CHECK(serialization.Path().empty());
    CHECK(serialization.LineNumber() == 0);
    CHECK(serialization.LinePosition() == 0);

    JsonSerializationException full("Raw", "p", 4, 9);
    CHECK(full.Path() == "p");
    CHECK(full.LineNumber() == 4);
    CHECK(full.LinePosition() == 9);
}

TEST_CASE("JsonWriterException keeps the path and never has line info", "[exceptions]") {
    auto e = JsonWriterException::Create("Token PropertyName in state Array would result in an invalid JSON object",
                                         "items");
    CHECK(std::string(e.what()) ==
          "Token PropertyName in state Array would result in an invalid JSON object. Path 'items'.");
    CHECK(e.Path() == "items");
}

TEST_CASE("JsonSerializationException keeps path, line and position", "[exceptions]") {
    auto e = JsonSerializationException::Create("Required property 'id' not found in JSON", "", LineInfo{1, 2});
    CHECK(std::string(e.what()) ==
          "Required property 'id' not found in JSON. Path '', line 1, position 2.");
    CHECK(e.Path().empty());
    CHECK(e.LineNumber() == 1);
    CHECK(e.LinePosition() == 2);
}

TEST_CASE("every exception can be caught as JsonException and std::runtime_error", "[exceptions]") {
    STATIC_REQUIRE(std::is_base_of_v<std::runtime_error, JsonException>);
    STATIC_REQUIRE(std::is_base_of_v<JsonException, JsonReaderException>);
    STATIC_REQUIRE(std::is_base_of_v<JsonException, JsonWriterException>);
    STATIC_REQUIRE(std::is_base_of_v<JsonException, JsonSerializationException>);

    CHECK_THROWS_AS(throw JsonReaderException::Create("r", "", std::nullopt), JsonException);
    CHECK_THROWS_AS(throw JsonWriterException::Create("w", ""), JsonException);
    CHECK_THROWS_AS(throw JsonSerializationException::Create("s", "", std::nullopt), std::runtime_error);
}

TEST_CASE("JsonException can be thrown directly with a plain message", "[exceptions]") {
    JsonException e("Something went wrong");
    CHECK(e.Message() == "Something went wrong");
}
