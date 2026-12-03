// M1.6: error messages, paths and positions for malformed input.
#include <reflect_json/core/exceptions.hpp>
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <string>
#include <string_view>

using namespace reflect_json;

namespace {

std::string error_of(std::string_view json, int max_depth = 64) {
    strict_text_reader reader(json);
    reader.MaxDepth(max_depth);
    try {
        while (reader.Read()) {
        }
    } catch (const JsonReaderException& e) {
        return e.what();
    }
    return "(no error)";
}

} // namespace

TEST_CASE("a missing comma between values", "[json_text_reader][errors]") {
    CHECK(error_of("[0 1 2]") ==
          "After parsing a value an unexpected character was encountered: 1. Path '[0]', line 1, position 3.");
}

TEST_CASE("a literal cut short or followed by other text", "[json_text_reader][errors]") {
    CHECK(error_of("n") == "Unexpected end when reading JSON. Path '', line 1, position 1.");
    CHECK(error_of("nu") == "Unexpected end when reading JSON. Path '', line 1, position 2.");
    CHECK(error_of("nul") == "Unexpected end when reading JSON. Path '', line 1, position 3.");
    CHECK(error_of("nulz") == "Error parsing null value. Path '', line 1, position 3.");
    CHECK(error_of("nullz") == "Error parsing null value. Path '', line 1, position 4.");
    CHECK(error_of("fals") == "Unexpected end when reading JSON. Path '', line 1, position 4.");
    CHECK(error_of("falsey") == "Error parsing boolean value. Path '', line 1, position 5.");
    // A '/' that doesn't start a comment doesn't end a literal.
    CHECK(error_of("true/") == "Error parsing boolean value. Path '', line 1, position 4.");
    CHECK(error_of("[true/]") == "Error parsing boolean value. Path '', line 1, position 5.");
}

TEST_CASE("text after the root value", "[json_text_reader][errors]") {
    CHECK(error_of("{}}") ==
          "Additional text encountered after finished reading JSON content: }. Path '', line 1, position 2.");
    CHECK(error_of("\"hi\" a") ==
          "Additional text encountered after finished reading JSON content: a. Path '', line 1, position 5.");
    CHECK(error_of("\"a\":1") ==
          "Additional text encountered after finished reading JSON content: :. Path '', line 1, position 3.");
}

TEST_CASE("a closing bracket where a value is expected", "[json_text_reader][errors]") {
    CHECK(error_of("[}") == "Unexpected character encountered while parsing value: }. Path '', line 1, position 1.");
}

TEST_CASE("an error on the first character is at line 0", "[json_text_reader][errors]") {
    // Before the first character is consumed the reader has no line yet.
    CHECK(error_of("x") == "Unexpected character encountered while parsing value: x. Path '', line 0, position 0.");
}

TEST_CASE("MaxDepth errors in text", "[json_text_reader][errors]") {
    CHECK(error_of("[[]]", 1) == "The reader's MaxDepth of 1 has been exceeded. Path '[0]', line 1, position 2.");

    // Each container that goes too deep throws once; reading goes on.
    strict_text_reader reader("[[[[]]],[[]]]");
    reader.MaxDepth(1);
    REQUIRE(reader.Read());
    CHECK(reader.Depth() == 0);
    CHECK_THROWS_WITH(reader.Read(),
                      "The reader's MaxDepth of 1 has been exceeded. Path '[0]', line 1, position 2.");
    CHECK(reader.Depth() == 1);
    for (int depth : {2, 3, 3, 2, 1}) {
        REQUIRE(reader.Read());
        CHECK(reader.Depth() == depth);
    }
    CHECK_THROWS_WITH(reader.Read(),
                      "The reader's MaxDepth of 1 has been exceeded. Path '[1]', line 1, position 9.");
    CHECK(reader.Depth() == 1);
    for (int depth : {2, 2, 1, 0}) {
        REQUIRE(reader.Read());
        CHECK(reader.Depth() == depth);
    }
    CHECK_FALSE(reader.Read());
}

TEST_CASE("strict mode rejects comments, constructors and unquoted text", "[json_text_reader][errors]") {
    CHECK(error_of("/* sdf") ==
          "Unexpected character encountered while parsing value: /. Path '', line 0, position 0.");
    CHECK(error_of("[1 /") ==
          "After parsing a value an unexpected character was encountered: /. Path '[0]', line 1, position 3.");
    CHECK(error_of("new Date()") ==
          "Unexpected character encountered while parsing value: n. Path '', line 0, position 0.");
    CHECK(error_of("{aww") == "Invalid property identifier character: a. Path '', line 1, position 1.");
    CHECK(error_of("{ \"u\":netanel }") ==
          "Unexpected character encountered while parsing value: n. Path 'u', line 1, position 6.");
    CHECK(error_of("undefined") ==
          "Unexpected character encountered while parsing value: u. Path '', line 0, position 0.");
}
