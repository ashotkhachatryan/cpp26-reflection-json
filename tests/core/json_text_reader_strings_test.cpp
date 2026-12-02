// M1.3: escape sequences in strings and property names.
//
// Surrogate cases are Newtonsoft's SurrogatePairReplacement test
// (JsonTextReaderTests/MiscTests.cs); U+FFFD is written as its UTF-8 bytes.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

using namespace reflect_json;

namespace {

constexpr std::string_view replacement = "\xEF\xBF\xBD"; // U+FFFD

// Reads `"<content>"` and returns the string value.
std::string read_string(std::string_view content) {
    const std::string json = "\"" + std::string(content) + "\"";
    JsonTextReader reader(json);
    REQUIRE(reader.Read());
    REQUIRE(reader.TokenType() == JsonToken::String);
    return std::get<std::string>(reader.Value());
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

std::string r(std::string_view a) { return std::string(a); }

} // namespace

TEST_CASE("the two-character escapes", "[json_text_reader][strings]") {
    CHECK(read_string(R"(\")") == "\"");
    CHECK(read_string(R"(\\)") == "\\");
    CHECK(read_string(R"(\/)") == "/");
    CHECK(read_string(R"(\b\f\n\r\t)") == "\b\f\n\r\t");
    CHECK(read_string(R"(a\"b\\c\/d)") == "a\"b\\c/d");
}

TEST_CASE("text before, between and after escapes is kept", "[json_text_reader][strings]") {
    CHECK(read_string(R"(line one\nline two)") == "line one\nline two");
    CHECK(read_string(R"(\tindented)") == "\tindented");
    CHECK(read_string(R"(end\n)") == "end\n");
    CHECK(read_string(R"(\n\n)") == "\n\n");
}

TEST_CASE("\\u escapes become UTF-8", "[json_text_reader][strings]") {
    CHECK(read_string(R"(\u0041)") == "A");
    CHECK(read_string(R"(\u00e9)") == "\xC3\xA9");     // 2 bytes
    CHECK(read_string(R"(\u00E9)") == "\xC3\xA9");     // upper-case hex
    CHECK(read_string(R"(\u20AC)") == "\xE2\x82\xAC"); // 3 bytes
    CHECK(read_string(R"(\uFFFF)") == "\xEF\xBF\xBF");
    CHECK(read_string(R"(x\u0041y)") == "xAy");
}

TEST_CASE("\\u0000 gives a NUL inside the string", "[json_text_reader][strings]") {
    CHECK(read_string(R"(a\u0000b)") == std::string("a\0b", 3));
}

TEST_CASE("a surrogate pair becomes one 4-byte character", "[json_text_reader][strings]") {
    // Newtonsoft's SurrogatePairValid: MATHEMATICAL ITALIC CAPITAL ALPHA, U+1D6E2.
    CHECK(read_string(R"(\uD835\uDEE2)") == "\xF0\x9D\x9B\xA2");
    CHECK(read_string(R"(\ud800\udc00)") == "\xF0\x90\x80\x80"); // U+10000
    CHECK(read_string(R"(\uDBFF\uDFFF)") == "\xF4\x8F\xBF\xBF"); // U+10FFFF
}

TEST_CASE("invalid surrogates are replaced with U+FFFD, as in Newtonsoft",
          "[json_text_reader][strings]") {
    const auto R = r(replacement);
    // existing good surrogate pair
    CHECK(read_string(R"(ABC \ud800\udc00 DEF)") == "ABC \xF0\x90\x80\x80 DEF");
    // two high back-to-back
    CHECK(read_string(R"(ABC \ud800\ud800 DEF)") == "ABC " + R + R + " DEF");
    CHECK(read_string(R"(ABC \ud800\ud800\u1234 DEF)") == "ABC " + R + R + "\xE1\x88\xB4 DEF");
    // three high back-to-back
    CHECK(read_string(R"(ABC \ud800\ud800\ud800 DEF)") == "ABC " + R + R + R + " DEF");
    // high followed by a good surrogate pair
    CHECK(read_string(R"(ABC \ud800\ud800\udc00 DEF)") == "ABC " + R + "\xF0\x90\x80\x80 DEF");
    // high surrogate at the end of the string
    CHECK(read_string(R"(ABC \ud800)") == "ABC " + R);
    // high surrogate not followed by a low surrogate
    CHECK(read_string(R"(ABC \ud800 DEF)") == "ABC " + R + " DEF");
    // low surrogate not preceded by a high surrogate
    CHECK(read_string(R"(ABC \udc00\ud800 DEF)") == "ABC " + R + R + " DEF");
    CHECK(read_string(R"(ABC \ud800\b)") == "ABC " + R + "\b");
    CHECK(read_string(R"(ABC \ud800 )") == "ABC " + R + " ");
    CHECK(read_string(R"(ABC \b\ud800)") == "ABC \b" + R);
}

TEST_CASE("escapes in property names", "[json_text_reader][strings]") {
    JsonTextReader reader(R"({"a\"b\u00e9":true})");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(std::get<std::string>(reader.Value()) == "a\"b\xC3\xA9");
    CHECK(reader.Path() == "['a\"b\xC3\xA9']");
}

TEST_CASE("positions count the escape text, not the decoded characters",
          "[json_text_reader][strings]") {
    // ["\u0041" x] fails at the x, 10 characters in.
    CHECK(error_of(R"(["\u0041" x])") ==
          "After parsing a value an unexpected character was encountered: x. Path '[0]', line 1, position 10.");
}

TEST_CASE("escape errors match Newtonsoft's messages and positions", "[json_text_reader][strings]") {
    CHECK(error_of(R"(["vvv\jvvv"])") == R"(Bad JSON escape sequence: \j. Path '', line 1, position 7.)");
    CHECK(error_of(R"({"prop":"\u123!"})") ==
          R"(Invalid Unicode escape sequence: \u123!. Path 'prop', line 1, position 11.)");
    CHECK(error_of(R"("h\u123)") ==
          "Unexpected end while parsing Unicode escape sequence. Path '', line 1, position 4.");
    CHECK(error_of(R"("h\)") == "Unterminated string. Expected delimiter: \". Path '', line 1, position 3.");
    // An invalid escape found while looking for a low surrogate.
    CHECK(error_of(R"("\ud800\uZZZZ")") ==
          R"(Invalid Unicode escape sequence: \uZZZZ. Path '', line 1, position 9.)");
}

TEST_CASE("control characters in an invalid \\u escape are shown escaped",
          "[json_text_reader][strings]") {
    CHECK(error_of("\"\\u12\n3\"") ==
          R"(Invalid Unicode escape sequence: \u12\u000a3. Path '', line 1, position 3.)");
}

TEST_CASE("strict mode rejects \\' which Newtonsoft accepts", "[json_text_reader][strings]") {
    CHECK(error_of(R"(["\'"])") == R"(Bad JSON escape sequence: \'. Path '', line 1, position 4.)");
}
