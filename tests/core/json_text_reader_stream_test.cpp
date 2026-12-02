// M1.9: JsonTextReader over std::istream gives the same results as over
// a string.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <cstdint>
#include <format>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace reflect_json;

namespace {

// Everything a reader reports, token by token, ending with the error if
// there is one.
std::vector<std::string> trace(JsonTextReader& reader) {
    std::vector<std::string> lines;
    try {
        while (reader.Read()) {
            lines.push_back(std::format("{} {} {} {}:{} {}", reader.TokenType(), reader.Path(), reader.Depth(),
                                        reader.LineNumber(), reader.LinePosition(),
                                        reader.ValueType().name()));
        }
        lines.push_back("end");
    } catch (const JsonReaderException& e) {
        lines.push_back(e.what());
    }
    return lines;
}

} // namespace

TEST_CASE("a stream reads like the same text in a string", "[json_text_reader][stream]") {
    for (std::string_view json : {
             R"({"a":[1,2.5,-3e2,"xé😀",true,false,null],"b":{}})",
             "[\n  1,\r\n  \"two\"\r  ]",
             R"(["SGVsbG8=", 18446744073709551616, 123456789012345678901234567890])",
             "{\"caf\xC3\xA9\":\"\xF0\x9F\x98\x80\"}",
             "[1,2",
             "[1 2]",
             "{\"a\" 1}",
             "\"bad \\q escape\"",
             "[\"\xC3\"]",
             "nul",
             "[01]",
             "",
         }) {
        INFO(json);
        JsonTextReader from_string(json);
        std::istringstream stream{std::string(json)};
        JsonTextReader from_stream(stream);
        CHECK(trace(from_stream) == trace(from_string));
    }
}

TEST_CASE("values from a stream", "[json_text_reader][stream]") {
    std::istringstream stream(R"({"name":"x","n":[1,2]})");
    JsonTextReader reader(stream);
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(std::get<std::string>(reader.Value()) == "name");
    CHECK(reader.ReadAsString() == "x");
    REQUIRE(reader.Read());
    CHECK(reader.ReadAsBytes() == std::vector<std::uint8_t>{1, 2});
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::EndObject);
    CHECK_FALSE(reader.Read());
}

TEST_CASE("a UTF-8 byte order mark at the start of a stream is skipped", "[json_text_reader][stream]") {
    std::istringstream stream("\xEF\xBB\xBF[1]");
    JsonTextReader reader(stream);
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::StartArray);
    CHECK(reader.LinePosition() == 1);
    REQUIRE(reader.Read());
    CHECK(std::get<std::int64_t>(reader.Value()) == 1);

    // Only at the start: a byte order mark later is an unexpected character.
    std::istringstream later("[\xEF\xBB\xBF" "1]");
    JsonTextReader second(later);
    REQUIRE(second.Read());
    CHECK_THROWS_WITH(second.Read(),
                      "Unexpected character encountered while parsing value: \xEF\xBB\xBF. Path '', line 1, position 1.");
}

TEST_CASE("the stream can be destroyed after the reader is made", "[json_text_reader][stream]") {
    auto make = [] {
        std::istringstream stream("[true]");
        return JsonTextReader(stream);
    };
    JsonTextReader reader = make();
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(std::get<bool>(reader.Value()));
}

TEST_CASE("several documents in one stream", "[json_text_reader][stream]") {
    std::istringstream stream("{\"a\":1} [2]\n\"three\"");
    JsonTextReader reader(stream);
    reader.SupportMultipleContent(true);
    std::vector<JsonToken> tokens;
    while (reader.Read()) {
        tokens.push_back(reader.TokenType());
    }
    CHECK(tokens == std::vector<JsonToken>{JsonToken::StartObject, JsonToken::PropertyName, JsonToken::Integer,
                                           JsonToken::EndObject, JsonToken::StartArray, JsonToken::Integer,
                                           JsonToken::EndArray, JsonToken::String});
}
