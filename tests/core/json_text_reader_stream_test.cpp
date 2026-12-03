// M1.9: strict_text_reader over std::istream gives the same results as over
// a string.
#include <reflect_json/core/exceptions.hpp>
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <cstdint>
#include <format>
#include <sstream>
#include <streambuf>
#include <utility>
#include <string>
#include <string_view>
#include <vector>

using namespace reflect_json;

namespace {

// Everything a reader reports, token by token, ending with the error if
// there is one.
std::vector<std::string> trace(strict_text_reader& reader) {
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

// A stream buffer that hands out one byte at a time and never says more is
// available, like a slow connection. It counts the bytes taken.
class trickle_buffer : public std::streambuf {
public:
    explicit trickle_buffer(std::string data) : data_(std::move(data)) {}
    std::size_t taken() const { return next_; }

protected:
    int_type underflow() override {
        if (next_ == data_.size()) {
            return traits_type::eof();
        }
        current_ = data_[next_++];
        setg(&current_, &current_, &current_ + 1);
        return traits_type::to_int_type(current_);
    }
    std::streamsize showmanyc() override { return 0; }

private:
    std::string data_;
    std::size_t next_ = 0;
    char current_ = 0;
};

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
        strict_text_reader from_string(json);
        const auto expected = trace(from_string);

        std::istringstream stream{std::string(json)};
        strict_text_reader from_stream(stream);
        CHECK(trace(from_stream) == expected);

        trickle_buffer buffer{std::string(json)};
        std::istream trickle(&buffer);
        strict_text_reader one_byte_at_a_time(trickle);
        CHECK(trace(one_byte_at_a_time) == expected);
    }
}

TEST_CASE("values from a stream", "[json_text_reader][stream]") {
    std::istringstream stream(R"({"name":"x","n":[1,2]})");
    strict_text_reader reader(stream);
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
    strict_text_reader reader(stream);
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::StartArray);
    CHECK(reader.LinePosition() == 1);
    REQUIRE(reader.Read());
    CHECK(std::get<std::int64_t>(reader.Value()) == 1);

    // Only at the start: a byte order mark later is an unexpected character.
    std::istringstream later("[\xEF\xBB\xBF" "1]");
    strict_text_reader second(later);
    REQUIRE(second.Read());
    CHECK_THROWS_WITH(second.Read(),
                      "Unexpected character encountered while parsing value: \xEF\xBB\xBF. Path '', line 1, position 1.");
}

TEST_CASE("the reader takes only the text it needs", "[json_text_reader][stream]") {
    // Like a connection that stays open: each value can be read before the
    // next one arrives.
    trickle_buffer buffer("[1] {\"a\":true} 7 ");
    std::istream stream(&buffer);
    strict_text_reader reader(stream);
    reader.SupportMultipleContent(true);
    CHECK(buffer.taken() == 0);
    REQUIRE(reader.Read());
    CHECK(buffer.taken() == 1);
    REQUIRE(reader.Read());
    CHECK(buffer.taken() == 3); // the number ends at ']'
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::EndArray);
    CHECK(buffer.taken() == 3);
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::StartObject);
    CHECK(buffer.taken() == 5);
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::EndObject);
    CHECK(buffer.taken() == 14); // up to and including the closing brace
    REQUIRE(reader.Read());
    CHECK(std::get<std::int64_t>(reader.Value()) == 7);
    CHECK_FALSE(reader.Read());
}

TEST_CASE("a byte order mark split over reads is skipped", "[json_text_reader][stream]") {
    trickle_buffer buffer("\xEF\xBB\xBF\"x\"");
    std::istream stream(&buffer);
    strict_text_reader reader(stream);
    CHECK(reader.ReadAsString() == "x");

    trickle_buffer short_buffer("\xEF");
    std::istream short_stream(&short_buffer);
    strict_text_reader short_reader(short_stream);
    CHECK_THROWS_WITH(short_reader.Read(),
                      "Unexpected character encountered while parsing value: \\xEF. Path '', line 0, position 0.");
}

TEST_CASE("the stream must outlive the reader's reads", "[json_text_reader][stream]") {
    // The reader is move-only and keeps what it has read when moved.
    std::istringstream stream("[true]");
    strict_text_reader first(stream);
    REQUIRE(first.Read());
    strict_text_reader moved = std::move(first);
    REQUIRE(moved.Read());
    CHECK(std::get<bool>(moved.Value()));
}

TEST_CASE("several documents in one stream", "[json_text_reader][stream]") {
    std::istringstream stream("{\"a\":1} [2]\n\"three\"");
    strict_text_reader reader(stream);
    reader.SupportMultipleContent(true);
    std::vector<JsonToken> tokens;
    while (reader.Read()) {
        tokens.push_back(reader.TokenType());
    }
    CHECK(tokens == std::vector<JsonToken>{JsonToken::StartObject, JsonToken::PropertyName, JsonToken::Integer,
                                           JsonToken::EndObject, JsonToken::StartArray, JsonToken::Integer,
                                           JsonToken::EndArray, JsonToken::String});
}
