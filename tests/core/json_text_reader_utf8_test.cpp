// M1.3: raw bytes in strings and property names must be valid UTF-8
// (the well-formed sequences of Unicode Table 3-7).
#include <reflect_json/core/exceptions.hpp>
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

using namespace reflect_json;

namespace {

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

// The error for `["<bytes>"]`, or "(no error)".
std::string string_error(std::string_view bytes) {
    return error_of("[\"" + std::string(bytes) + "\"]");
}

} // namespace

TEST_CASE("valid UTF-8 at the edges of each length is accepted", "[json_text_reader][utf8]") {
    for (std::string_view bytes : {
             "\x7F",             // U+007F
             "\xC2\x80",         // U+0080
             "\xDF\xBF",         // U+07FF
             "\xE0\xA0\x80",     // U+0800
             "\xED\x9F\xBF",     // U+D7FF, just below the surrogates
             "\xEE\x80\x80",     // U+E000, just above them
             "\xEF\xBF\xBF",     // U+FFFF
             "\xF0\x90\x80\x80", // U+10000
             "\xF4\x8F\xBF\xBF", // U+10FFFF
         }) {
        INFO(std::string(bytes));
        CHECK(string_error(bytes) == "(no error)");
    }
}

TEST_CASE("invalid UTF-8 in a string throws", "[json_text_reader][utf8]") {
    // A continuation byte with no lead byte.
    CHECK(string_error("\x80") == "Invalid UTF-8 sequence in string: 0x80. Path '', line 1, position 2.");
    // Overlong 2-byte forms: C0 and C1 are never valid.
    CHECK(string_error("\xC0\x80") == "Invalid UTF-8 sequence in string: 0xC0. Path '', line 1, position 2.");
    CHECK(string_error("\xC1\xBF") == "Invalid UTF-8 sequence in string: 0xC1. Path '', line 1, position 2.");
    // Overlong 3- and 4-byte forms.
    CHECK(string_error("\xE0\x80\x80") == "Invalid UTF-8 sequence in string: 0xE0. Path '', line 1, position 2.");
    CHECK(string_error("\xF0\x80\x80\x80") == "Invalid UTF-8 sequence in string: 0xF0. Path '', line 1, position 2.");
    // An encoded surrogate, U+D800.
    CHECK(string_error("\xED\xA0\x80") == "Invalid UTF-8 sequence in string: 0xED. Path '', line 1, position 2.");
    // Above U+10FFFF, and lead bytes that can't start any sequence.
    CHECK(string_error("\xF4\x90\x80\x80") == "Invalid UTF-8 sequence in string: 0xF4. Path '', line 1, position 2.");
    CHECK(string_error("\xF5\x80\x80\x80") == "Invalid UTF-8 sequence in string: 0xF5. Path '', line 1, position 2.");
    CHECK(string_error("\xFF") == "Invalid UTF-8 sequence in string: 0xFF. Path '', line 1, position 2.");
}

TEST_CASE("a cut-off sequence lists the bytes up to the break", "[json_text_reader][utf8]") {
    CHECK(string_error("\xC3") == "Invalid UTF-8 sequence in string: 0xC3. Path '', line 1, position 2.");
    CHECK(string_error("\xE2\x82") == "Invalid UTF-8 sequence in string: 0xE2 0x82. Path '', line 1, position 2.");
    CHECK(string_error("\xF0\x9F\x98") ==
          "Invalid UTF-8 sequence in string: 0xF0 0x9F 0x98. Path '', line 1, position 2.");
    // A lead byte followed by an ASCII character.
    CHECK(string_error("\xC3(") == "Invalid UTF-8 sequence in string: 0xC3. Path '', line 1, position 2.");
    // A cut-off sequence at the very end of the input.
    CHECK(error_of("\"\xE2\x82") == "Invalid UTF-8 sequence in string: 0xE2 0x82. Path '', line 1, position 1.");
}

TEST_CASE("the position is where the bad sequence starts", "[json_text_reader][utf8]") {
    // Two valid characters (caf, U+00E9) come first: position 6 = [" + 4.
    CHECK(string_error("caf\xC3\xA9\x80") ==
          "Invalid UTF-8 sequence in string: 0x80. Path '', line 1, position 6.");
}

TEST_CASE("property names are checked too", "[json_text_reader][utf8]") {
    CHECK(error_of("{\"a\xFF\":1}") == "Invalid UTF-8 sequence in string: 0xFF. Path '', line 1, position 3.");
}

TEST_CASE("an invalid byte outside a string is shown as \\x", "[json_text_reader][utf8]") {
    CHECK(error_of("[\x80]") ==
          R"(Unexpected character encountered while parsing value: \x80. Path '', line 1, position 1.)");
    CHECK(error_of("[\xC3(]") ==
          R"(Unexpected character encountered while parsing value: \xC3. Path '', line 1, position 1.)");
}
