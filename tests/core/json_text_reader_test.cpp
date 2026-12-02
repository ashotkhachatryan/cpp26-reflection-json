// M1.2: JsonTextReader, structure and literals (strict mode).
//
// Expected messages and positions are Newtonsoft's where Newtonsoft has the
// same behaviour (its JsonTextReaderTests/ExceptionHandlingTests.cs).
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <string>
#include <string_view>
#include <vector>

using namespace reflect_json;
using T = JsonToken;

namespace {

struct Token {
    JsonToken type;
    TokenValue value{};
    std::string path{};
    bool operator==(const Token&) const = default;
};

std::vector<Token> read_all(JsonTextReader& reader) {
    std::vector<Token> tokens;
    while (reader.Read()) {
        tokens.push_back({reader.TokenType(), reader.Value(), reader.Path()});
    }
    return tokens;
}

std::vector<Token> read_all(std::string_view json) {
    JsonTextReader reader(json);
    return read_all(reader);
}

// The message of the JsonReaderException that reading all of `json` throws.
std::string error_of(std::string_view json, bool multiple_content = false) {
    JsonTextReader reader(json);
    reader.SupportMultipleContent(multiple_content);
    try {
        while (reader.Read()) {
        }
    } catch (const JsonReaderException& e) {
        return e.what();
    }
    return "(no error)";
}

} // namespace

TEST_CASE("empty object and array", "[json_text_reader]") {
    CHECK(read_all("{}") == std::vector<Token>{{T::StartObject}, {T::EndObject}});
    CHECK(read_all("[]") == std::vector<Token>{{T::StartArray}, {T::EndArray}});
}

TEST_CASE("nested objects, arrays, strings and literals", "[json_text_reader]") {
    CHECK(read_all(R"({"a":[true,false,null],"b":{"c":"text"}})") ==
          std::vector<Token>{
              {T::StartObject},
              {T::PropertyName, "a", "a"},
              {T::StartArray, {}, "a"},
              {T::Boolean, true, "a[0]"},
              {T::Boolean, false, "a[1]"},
              {T::Null, {}, "a[2]"},
              {T::EndArray, {}, "a"},
              {T::PropertyName, "b", "b"},
              {T::StartObject, {}, "b"},
              {T::PropertyName, "c", "b.c"},
              {T::String, "text", "b.c"},
              {T::EndObject, {}, "b"},
              {T::EndObject},
          });
}

TEST_CASE("whitespace between tokens is skipped", "[json_text_reader]") {
    CHECK(read_all(" \t\r\n[ true ,\r\n\tnull\n]\t ") ==
          std::vector<Token>{{T::StartArray}, {T::Boolean, true, "[0]"}, {T::Null, {}, "[1]"},
                             {T::EndArray}});
}

TEST_CASE("a value at the root", "[json_text_reader]") {
    CHECK(read_all("true") == std::vector<Token>{{T::Boolean, true}});
    CHECK(read_all(" null ") == std::vector<Token>{{T::Null}});
    CHECK(read_all(R"("s")") == std::vector<Token>{{T::String, "s"}});
}

TEST_CASE("empty strings and names", "[json_text_reader]") {
    CHECK(read_all(R"({"":""})") ==
          std::vector<Token>{{T::StartObject}, {T::PropertyName, "", ""}, {T::String, "", ""},
                             {T::EndObject}});
}

TEST_CASE("non-ASCII text in strings is kept as UTF-8", "[json_text_reader]") {
    CHECK(read_all("[\"caf\xC3\xA9\"]") ==
          std::vector<Token>{{T::StartArray}, {T::String, "caf\xC3\xA9", "[0]"}, {T::EndArray}});
}

TEST_CASE("after the end Read keeps returning false with no token", "[json_text_reader]") {
    JsonTextReader reader("[]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK_FALSE(reader.Read());
    CHECK(reader.TokenType() == T::None);
    CHECK_FALSE(reader.Read());
}

TEST_CASE("QuoteChar is the quote of the last string or name", "[json_text_reader]") {
    JsonTextReader reader(R"({"a":"b"})");
    CHECK(reader.QuoteChar() == '\0');
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.QuoteChar() == '"');
    REQUIRE(reader.Read());
    CHECK(reader.QuoteChar() == '"');
}

TEST_CASE("line number and position after each token", "[json_text_reader]") {
    JsonTextReader reader("{\n  \"a\": true\n}");
    CHECK(reader.HasLineInfo());
    // Before reading, Newtonsoft reports line 0.
    CHECK(reader.LineNumber() == 0);
    CHECK(reader.LinePosition() == 0);

    REQUIRE(reader.Read());
    CHECK(reader.LineNumber() == 1);
    CHECK(reader.LinePosition() == 1);
    REQUIRE(reader.Read());
    CHECK(reader.LineNumber() == 2);
    CHECK(reader.LinePosition() == 6);
    REQUIRE(reader.Read());
    CHECK(reader.LineNumber() == 2);
    CHECK(reader.LinePosition() == 11);
    REQUIRE(reader.Read());
    CHECK(reader.LineNumber() == 3);
    CHECK(reader.LinePosition() == 1);
}

TEST_CASE("line breaks are counted wherever whitespace is allowed", "[json_text_reader]") {
    // Inside an empty object, before a colon and after a value.
    JsonTextReader reader("{\n\"a\"\r\n:\r[true\r\n,null\n]\r}");
    CHECK(read_all(reader) ==
          std::vector<Token>{{T::StartObject}, {T::PropertyName, "a", "a"}, {T::StartArray, {}, "a"},
                             {T::Boolean, true, "a[0]"}, {T::Null, {}, "a[1]"}, {T::EndArray, {}, "a"},
                             {T::EndObject}});
    CHECK(reader.LineNumber() == 7);
    CHECK(reader.LinePosition() == 1);

    JsonTextReader empty("{\n}");
    CHECK(read_all(empty) == std::vector<Token>{{T::StartObject}, {T::EndObject}});
}

TEST_CASE("Read after Close throws", "[json_text_reader]") {
    JsonTextReader reader("[]");
    REQUIRE(reader.Read());
    reader.Close();
    // As in Newtonsoft, Close() keeps the container stack, so the path still
    // names the open array before its first item.
    CHECK_THROWS_WITH(reader.Read(), "Unexpected state: Closed. Path '[-1]', line 1, position 1.");
}

TEST_CASE("CR LF and a lone CR each end one line", "[json_text_reader]") {
    JsonTextReader reader("[\r\ntrue,\rnull]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.LineNumber() == 2);
    CHECK(reader.LinePosition() == 4);
    REQUIRE(reader.Read());
    CHECK(reader.LineNumber() == 3);
    CHECK(reader.LinePosition() == 4);
}

TEST_CASE("positions count UTF-16 code units, as .NET does", "[json_text_reader]") {
    // U+00E9 is one unit, U+1F600 is two (a surrogate pair).
    CHECK(error_of("[\"\xC3\xA9\" x]") ==
          "After parsing a value an unexpected character was encountered: x. Path '[0]', line 1, position 5.");
    CHECK(error_of("[\"\xF0\x9F\x98\x80\" x]") ==
          "After parsing a value an unexpected character was encountered: x. Path '[0]', line 1, position 6.");
}

TEST_CASE("errors match Newtonsoft's messages and positions", "[json_text_reader]") {
    CHECK(error_of("[}") ==
          "Unexpected character encountered while parsing value: }. Path '', line 1, position 1.");
    CHECK(error_of("{}}") ==
          "Additional text encountered after finished reading JSON content: }. Path '', line 1, position 2.");
    CHECK(error_of("[true false true]") ==
          "After parsing a value an unexpected character was encountered: f. Path '[0]', line 1, position 6.");
    CHECK(error_of("n") == "Unexpected end when reading JSON. Path '', line 1, position 1.");
    CHECK(error_of("nu") == "Unexpected end when reading JSON. Path '', line 1, position 2.");
    CHECK(error_of("nul") == "Unexpected end when reading JSON. Path '', line 1, position 3.");
    CHECK(error_of("nulz") == "Error parsing null value. Path '', line 1, position 3.");
    CHECK(error_of("nullz") == "Error parsing null value. Path '', line 1, position 4.");
    CHECK(error_of("true/") == "Error parsing boolean value. Path '', line 1, position 4.");
    CHECK(error_of("falsy") == "Error parsing boolean value. Path '', line 1, position 4.");
    CHECK(error_of("tru") == "Unexpected end when reading JSON. Path '', line 1, position 3.");
    CHECK(error_of("\"abc") == "Unterminated string. Expected delimiter: \". Path '', line 1, position 4.");
    CHECK(error_of("true a") ==
          "Additional text encountered after finished reading JSON content: a. Path '', line 1, position 5.");
    CHECK(error_of("{\r\n    \"A\" : true,\r\n    \"B\" \"") ==
          "Invalid character after parsing property name. Expected ':' but got: \". Path 'A', line 3, position 8.");
}

TEST_CASE("MaxDepth errors carry the text position", "[json_text_reader]") {
    JsonTextReader reader("[[]]");
    reader.MaxDepth(1);
    REQUIRE(reader.Read());
    CHECK_THROWS_WITH(reader.Read(),
                      "The reader's MaxDepth of 1 has been exceeded. Path '[0]', line 1, position 2.");
}

TEST_CASE("strict mode rejects what Newtonsoft's lenient reader accepts", "[json_text_reader]") {
    // Trailing commas and empty slots.
    CHECK(error_of("[true,]") ==
          "Unexpected character encountered while parsing value: ]. Path '[0]', line 1, position 6.");
    CHECK(error_of(R"({"a":true,})") ==
          "Invalid property identifier character: }. Path 'a', line 1, position 10.");
    CHECK(error_of("[,]") ==
          "Unexpected character encountered while parsing value: ,. Path '', line 1, position 1.");
    // Single quotes and unquoted names.
    CHECK(error_of("['a']") ==
          "Unexpected character encountered while parsing value: '. Path '', line 1, position 1.");
    CHECK(error_of("{'a':true}") ==
          "Invalid property identifier character: '. Path '', line 1, position 1.");
    CHECK(error_of("{a:true}") ==
          "Invalid property identifier character: a. Path '', line 1, position 1.");
    // JavaScript values and constructors.
    CHECK(error_of("[undefined]") ==
          "Unexpected character encountered while parsing value: u. Path '', line 1, position 1.");
    CHECK(error_of("[new Date(1)]") ==
          "Unexpected character encountered while parsing value: n. Path '', line 1, position 1.");
    // Whitespace other than space, tab, LF and CR (here U+00A0) and NUL.
    CHECK(error_of("[\xC2\xA0]") ==
          "Unexpected character encountered while parsing value: \xC2\xA0. Path '', line 1, position 1.");
    // A control character is shown as an escape, since what() can't hold a NUL.
    CHECK(error_of(std::string_view("[\0]", 3)) ==
          "Unexpected character encountered while parsing value: \\u0000. Path '', line 1, position 1.");
    CHECK(error_of("[\x7F]") ==
          "Unexpected character encountered while parsing value: \\u007f. Path '', line 1, position 1.");
    // Unescaped control characters in strings.
    CHECK(error_of("[\"a\nb\"]") ==
          "Invalid control character in string: U+000A. Path '', line 1, position 3.");
    CHECK(error_of("{\"a\tb\":1}") ==
          "Invalid control character in string: U+0009. Path '', line 1, position 3.");
}

TEST_CASE("strict mode reports an unexpected end where Newtonsoft returns false",
          "[json_text_reader]") {
    CHECK(error_of("") == "Unexpected end when reading JSON. Path '', line 0, position 0.");
    CHECK(error_of("  ") == "Unexpected end when reading JSON. Path '', line 1, position 2.");
    CHECK(error_of("[") == "Unexpected end when reading JSON. Path '', line 1, position 1.");
    CHECK(error_of("[true") == "Unexpected end when reading JSON. Path '[0]', line 1, position 5.");
    CHECK(error_of("{") == "Unexpected end when reading JSON. Path '', line 1, position 1.");
    CHECK(error_of(R"({"a")") == "Unexpected end when reading JSON. Path '', line 1, position 4.");
    CHECK(error_of(R"({"a":)") == "Unexpected end when reading JSON. Path 'a', line 1, position 5.");
    CHECK(error_of(R"({"a":true)") == "Unexpected end when reading JSON. Path 'a', line 1, position 9.");
}

TEST_CASE("multiple root values with SupportMultipleContent", "[json_text_reader]") {
    JsonTextReader spaced("true {} [null]");
    spaced.SupportMultipleContent(true);
    CHECK(read_all(spaced) ==
          std::vector<Token>{{T::Boolean, true}, {T::StartObject}, {T::EndObject}, {T::StartArray},
                             {T::Null, {}, "[0]"}, {T::EndArray}});

    // Newtonsoft also accepts commas between root values.
    JsonTextReader commas("true,false");
    commas.SupportMultipleContent(true);
    CHECK(read_all(commas) == std::vector<Token>{{T::Boolean, true}, {T::Boolean, false}});

    // No values at all is fine.
    JsonTextReader empty("  ");
    empty.SupportMultipleContent(true);
    CHECK(read_all(empty).empty());

    CHECK(error_of("[true", true) == "Unexpected end when reading JSON. Path '[0]', line 1, position 5.");
}
