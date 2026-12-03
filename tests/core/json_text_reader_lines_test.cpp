// M1.5: line numbers and positions across line endings.
//
// After a token, LineNumber() is the line it ends on and LinePosition() the
// number of characters on that line up to and including its last one. A
// property name ends at its colon.
#include <reflect_json/core/exceptions.hpp>
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>

#include <format>
#include <string>
#include <string_view>
#include <vector>

using namespace reflect_json;

namespace {

struct token_at {
    JsonToken token;
    int line;
    int position;
    bool operator==(const token_at&) const = default;
};

std::vector<token_at> read_all(std::string_view json) {
    strict_text_reader reader(json);
    std::vector<token_at> tokens;
    while (reader.Read()) {
        tokens.push_back({reader.TokenType(), reader.LineNumber(), reader.LinePosition()});
    }
    return tokens;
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

// Replaces each "\n" in `text` with `newline`.
std::string with_newlines(std::string_view text, std::string_view newline) {
    std::string result;
    for (const char c : text) {
        if (c == '\n') {
            result += newline;
        } else {
            result += c;
        }
    }
    return result;
}

using T = JsonToken;

} // namespace

template <>
struct Catch::StringMaker<token_at> {
    static std::string convert(const token_at& t) {
        return std::format("{}@{}:{}", t.token, t.line, t.position);
    }
};

TEST_CASE("positions on a single line", "[json_text_reader][lines]") {
    CHECK(read_all("{}") == std::vector<token_at>{{T::StartObject, 1, 1}, {T::EndObject, 1, 2}});
    CHECK(read_all("{\"a\":\"bc\"}") == std::vector<token_at>{{T::StartObject, 1, 1},
                                                               {T::PropertyName, 1, 5},
                                                               {T::String, 1, 9},
                                                               {T::EndObject, 1, 10}});
}

TEST_CASE("each kind of line break starts a new line", "[json_text_reader][lines]") {
    for (std::string_view newline : {"\n", "\r\n", "\r"}) {
        INFO("newline size " << newline.size());
        CHECK(read_all(with_newlines("\n{\"a\":\"bc\"}", newline)) ==
              std::vector<token_at>{{T::StartObject, 2, 1},
                                    {T::PropertyName, 2, 5},
                                    {T::String, 2, 9},
                                    {T::EndObject, 2, 10}});
        CHECK(read_all(with_newlines("\n{\"a\":\n\"bc\",\"d\":true\n}", newline)) ==
              std::vector<token_at>{{T::StartObject, 2, 1},
                                    {T::PropertyName, 2, 5},
                                    {T::String, 3, 4},
                                    {T::PropertyName, 3, 9},
                                    {T::Boolean, 3, 13},
                                    {T::EndObject, 4, 1}});
    }
}

TEST_CASE("mixed line breaks between every token", "[json_text_reader][lines]") {
    // Six line breaks: \r, \r\n, \n, \r\n, a space, \r, \r\n.
    const std::string breaks = "\r\r\n\n\r\n \r\r\n";
    const std::vector<std::string_view> pieces = {"{", "\"name1\"", ":", "[",  "1",       ",", "null", ",",
                                                  "1.1111", "]", ",", "\"name2\"", ":", "{", "}", "}"};
    std::string json = breaks;
    std::vector<token_at> expected;
    int line = 1;
    for (const std::string_view piece : pieces) {
        json += piece;
        json += breaks;
        line += 6;
        if (piece == ":") {
            // A property name is read up to and including its colon.
            expected.back() = {T::PropertyName, line, 1};
            continue;
        }
        if (piece == ",") {
            continue;
        }
        const T token = piece == "{"          ? T::StartObject
                        : piece == "}"        ? T::EndObject
                        : piece == "["        ? T::StartArray
                        : piece == "]"        ? T::EndArray
                        : piece == "1"        ? T::Integer
                        : piece == "null"     ? T::Null
                        : piece == "1.1111"   ? T::Float
                                              : T::PropertyName;
        expected.push_back({token, line, static_cast<int>(piece.size())});
    }
    CHECK(read_all(json) == expected);
}

TEST_CASE("errors on later lines report that line", "[json_text_reader][lines]") {
    for (std::string_view newline : {"\n", "\r\n", "\r"}) {
        INFO("newline size " << newline.size());
        CHECK(error_of(with_newlines("{\n    \"A\" : true,\n    \"B\" \"", newline)) ==
              "Invalid character after parsing property name. Expected ':' but got: \". Path 'A', line 3, "
              "position 8.");
        CHECK(error_of(with_newlines("[\n\"Small\",\n\"Medium\",\n\"Large\"\n],", newline)) ==
              "Additional text encountered after finished reading JSON content: ,. Path '', line 5, position 1.");
        CHECK(error_of(with_newlines("[\n\"Small\",\n\"Medium\",\n\"Large\"\n]content", newline)) ==
              "Additional text encountered after finished reading JSON content: c. Path '', line 5, position 1.");
        CHECK(error_of(with_newlines(R"({
  "frameworks": {
    "dnxcore50": {
      "dependencies": {
        "System.Xml.ReaderWriter": {
          "source": !!! !!!
        }
      }
    }
  }
})",
                                     newline)) ==
              "Unexpected character encountered while parsing value: !. Path "
              "'frameworks.dnxcore50.dependencies['System.Xml.ReaderWriter'].source', line 6, position 20.");
        // An error at the start of a line is at position 0.
        CHECK(error_of(with_newlines("[\n1,\nx]", newline)) ==
              "Unexpected character encountered while parsing value: x. Path '[0]', line 3, position 0.");
    }
}

TEST_CASE("the line of each token in a multi-line document", "[json_text_reader][lines]") {
    strict_text_reader reader("[\n\"Small\",\n\"Medium\",\n\"Large\"\n]");
    for (int line = 1; line <= 5; ++line) {
        REQUIRE(reader.Read());
        CHECK(reader.LineNumber() == line);
    }
    CHECK_FALSE(reader.Read());
}

TEST_CASE("a value after trailing whitespace keeps its own line", "[json_text_reader][lines]") {
    // Whitespace and line breaks after the last token don't move its position.
    strict_text_reader reader("[1  \r\n\r\n]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.LineNumber() == 1);
    CHECK(reader.LinePosition() == 2);
    REQUIRE(reader.Read());
    CHECK(reader.LineNumber() == 3);
    CHECK(reader.LinePosition() == 1);
}
