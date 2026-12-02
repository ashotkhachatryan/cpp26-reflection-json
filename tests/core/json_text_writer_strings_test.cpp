// M2.3: string escaping and quoting options of JsonTextWriter.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace reflect_json;

namespace {

std::string write_string(std::string_view value, StringEscapeHandling handling, char quote = '"') {
    std::string out;
    JsonTextWriter writer(out);
    writer.StringEscapeHandling(handling);
    writer.QuoteChar(quote);
    writer.WriteValue(value);
    return out;
}

} // namespace

TEST_CASE("the defaults", "[json_text_writer][strings]") {
    std::string out;
    JsonTextWriter writer(out);
    CHECK(writer.StringEscapeHandling() == StringEscapeHandling::Default);
    CHECK(writer.QuoteChar() == '"');
    CHECK(writer.QuoteName());
}

TEST_CASE("QuoteName false writes bare property names", "[json_text_writer][strings]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.QuoteName(false);
    writer.WriteStartObject();
    writer.WritePropertyName("name");
    writer.WriteValue("value");
    // Names are still escaped.
    writer.WritePropertyName("a\"b\n");
    writer.WriteValue(1);
    writer.WriteEndObject();
    CHECK(out == R"({name:"value",a\"b\n:1})");
}

TEST_CASE("QuoteChar single quote", "[json_text_writer][strings]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.QuoteChar('\'');
    writer.Formatting(Formatting::Indented);
    writer.WriteStartObject();
    writer.WritePropertyName("it's");
    writer.WriteStartArray();
    writer.WriteValue(R"(say "hi" and 'bye')");
    writer.WriteValue(std::vector<std::uint8_t>{1, 2, 3});
    writer.WriteValue(std::numeric_limits<double>::quiet_NaN());
    writer.WriteValue('\'');
    writer.WriteEndArray();
    writer.WriteEndObject();
    CHECK(out == R"({
  'it\'s': [
    'say "hi" and \'bye\'',
    'AQID',
    'NaN',
    '\''
  ]
})");

    // The reader reads single-quoted strings back once lenient reading
    // exists (M7); the double-quoted form reads back now.
    CHECK(write_string("'", StringEscapeHandling::Default) == R"("'")");
}

TEST_CASE("an invalid QuoteChar throws", "[json_text_writer][strings]") {
    std::string out;
    JsonTextWriter writer(out);
    CHECK_THROWS_WITH(writer.QuoteChar('*'),
                      R"(Invalid JavaScript string quote character. Valid quote characters are ' and ".)");
    CHECK(writer.QuoteChar() == '"');
}

TEST_CASE("EscapeHtml escapes HTML's special characters", "[json_text_writer][strings]") {
    const std::string script = R"(<script type="text/javascript">alert('hi');</script> & more)";
    const std::string json = write_string(script, StringEscapeHandling::EscapeHtml);
    CHECK(json == R"("\u003cscript type=\u0022text/javascript\u0022\u003ealert(\u0027hi\u0027);\u003c/script\u003e \u0026 more")");
    JsonTextReader reader(json);
    CHECK(reader.ReadAsString() == script);

    CHECK(write_string("'\"", StringEscapeHandling::EscapeHtml, '\'') == R"('\u0027\u0022')");
    // Non-ASCII text stays as it is.
    CHECK(write_string("张", StringEscapeHandling::EscapeHtml) == "\"张\"");
}

TEST_CASE("EscapeNonAscii escapes every non-ASCII character", "[json_text_writer][strings]") {
    CHECK(write_string("\u5f20", StringEscapeHandling::EscapeNonAscii) == R"("\u5f20")");
    CHECK(write_string("张", StringEscapeHandling::Default) == "\"张\"");
    // Outside the Basic Multilingual Plane a character becomes a surrogate pair.
    const std::string text = "café \U0001F600 \u0085 \x7f";
    const std::string json = write_string(text, StringEscapeHandling::EscapeNonAscii);
    CHECK(json == R"("caf\u00e9 \ud83d\ude00 \u0085 )" "\x7f\"");
    JsonTextReader reader(json);
    CHECK(reader.ReadAsString() == text);
    // Quotes and control characters keep their short escapes.
    CHECK(write_string("\"\t\x01", StringEscapeHandling::EscapeNonAscii) == R"("\"\t\u0001")");
}

TEST_CASE("escaping applies to property names", "[json_text_writer][strings]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.StringEscapeHandling(StringEscapeHandling::EscapeNonAscii);
    writer.WriteStartObject();
    writer.WritePropertyName("é<");
    writer.WriteValue(1);
    writer.WriteEndObject();
    CHECK(out == R"({"\u00e9<":1})");
}

TEST_CASE("escaped output reads back to the same text", "[json_text_writer][strings]") {
    std::string all;
    for (int c = 1; c < 0x80; ++c) {
        all += static_cast<char>(c);
    }
    all += "\u0080ÿĀ߿ࠀ ￿\U00010000\U0010FFFF";
    for (const auto handling :
         {StringEscapeHandling::Default, StringEscapeHandling::EscapeNonAscii, StringEscapeHandling::EscapeHtml}) {
        const std::string json = write_string(all, handling);
        JsonTextReader reader(json);
        CHECK(reader.ReadAsString() == all);
    }
}
