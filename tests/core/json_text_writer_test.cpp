// M2.2: JsonTextWriter output.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace reflect_json;

TEST_CASE("an object with every kind of value", "[json_text_writer]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartObject();
    writer.WritePropertyName("null");
    writer.WriteNull();
    writer.WritePropertyName("undefined");
    writer.WriteUndefined();
    writer.WritePropertyName("true");
    writer.WriteValue(true);
    writer.WritePropertyName("false");
    writer.WriteValue(false);
    writer.WritePropertyName("int");
    writer.WriteValue(-42);
    writer.WritePropertyName("uint");
    writer.WriteValue(std::numeric_limits<std::uint64_t>::max());
    writer.WritePropertyName("min");
    writer.WriteValue(std::numeric_limits<std::int64_t>::min());
    writer.WritePropertyName("big");
    writer.WriteValue(BigInteger::Parse("-123456789012345678901234567890"));
    writer.WritePropertyName("string");
    writer.WriteValue("text");
    writer.WritePropertyName("char");
    writer.WriteValue('c');
    writer.WritePropertyName("array");
    writer.WriteStartArray();
    writer.WriteValue(0);
    writer.WriteValue(9);
    writer.WriteValue(10);
    writer.WriteEndArray();
    writer.WriteEndObject();
    CHECK(out == R"({"null":null,"undefined":undefined,"true":true,"false":false,"int":-42,)"
                 R"("uint":18446744073709551615,"min":-9223372036854775808,)"
                 R"("big":-123456789012345678901234567890,"string":"text","char":"c","array":[0,9,10]})");
}

TEST_CASE("the writer appends to the string it was given", "[json_text_writer]") {
    std::string out = "prefix ";
    JsonTextWriter writer(out);
    writer.WriteStartArray();
    writer.WriteEndArray();
    CHECK(out == "prefix []");
}

TEST_CASE("writing to a stream", "[json_text_writer]") {
    std::ostringstream stream;
    JsonTextWriter writer(stream);
    writer.WriteStartObject();
    writer.WritePropertyName("a");
    writer.WriteValue(1);
    writer.WriteEndObject();
    writer.Flush();
    CHECK(stream.str() == R"({"a":1})");
}

TEST_CASE("strings are escaped", "[json_text_writer][escaping]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartArray();
    writer.WriteValue(R"("These pretzels are making me thirsty!")");
    writer.WriteValue("Jeff's house was burninated.");
    writer.WriteValue("1. You don't talk about fight club.\r\n2. You don't talk about fight club.");
    writer.WriteValue("35% of\t statistics\n are made\r up.");
    writer.WriteValue("back\\slash \b \f / \x01 \x1f \x7f");
    writer.WriteEndArray();
    CHECK(out == R"(["\"These pretzels are making me thirsty!\"","Jeff's house was burninated.",)"
                 R"("1. You don't talk about fight club.\r\n2. You don't talk about fight club.",)"
                 R"("35% of\t statistics\n are made\r up.","back\\slash \b \f / \u0001 \u001f )"
                 "\x7f\"]");
}

TEST_CASE("non-ASCII text is written as it is, except the line separators", "[json_text_writer][escaping]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteValue("café € \U0001F600 \u0085     ‧");
    CHECK(out == "\"café € \U0001F600 \\u0085 \\u2028 \\u2029 ‧\"");
}

TEST_CASE("property names are escaped", "[json_text_writer][escaping]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartObject();
    writer.WritePropertyName("a\"b\n");
    writer.WriteValue(std::string_view("nul\0in", 6));
    writer.WriteEndObject();
    CHECK(out == R"({"a\"b\n":"nul\u0000in"})");
}

TEST_CASE("invalid UTF-8 in a string throws", "[json_text_writer][escaping]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartArray();
    CHECK_THROWS_WITH(writer.WriteValue("ab\xff"), "Invalid UTF-8 in string. Path '[0]'.");
    CHECK_THROWS_AS(writer.WriteValue("\xc3"), JsonWriterException);
    CHECK_THROWS_AS(writer.WriteValue("\xed\xa0\x80"), JsonWriterException); // a surrogate
    CHECK_THROWS_AS(writer.WriteValue('\xe9'), JsonWriterException);
}

TEST_CASE("a null C string or empty optional writes null", "[json_text_writer]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartArray();
    writer.WriteValue(static_cast<const char*>(nullptr));
    writer.WriteValue(std::optional<std::string>());
    writer.WriteValue(std::optional<std::string>("x"));
    writer.WriteEndArray();
    CHECK(out == R"([null,null,"x"])");
}

TEST_CASE("bytes are written as base64", "[json_text_writer]") {
    const std::string text = "Hello world.";
    const std::vector<std::uint8_t> data(text.begin(), text.end());
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartArray();
    writer.WriteValue(data);
    writer.WriteValue(std::vector<std::uint8_t>{});
    writer.WriteValue(std::vector<std::uint8_t>{0xff});
    writer.WriteValue(std::vector<std::uint8_t>{0xff, 0xfe});
    writer.WriteValue(std::vector<std::uint8_t>{0xfb, 0xff, 0xbf});
    writer.WriteEndArray();
    CHECK(out == R"(["SGVsbG8gd29ybGQu","","/w==","//4=","+/+/"])");

    // The base64 text reads back to the same bytes.
    JsonTextReader reader(out);
    REQUIRE(reader.Read());
    CHECK(reader.ReadAsBytes() == data);
}

TEST_CASE("constructors", "[json_text_writer]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartObject();
    writer.WritePropertyName("con");
    writer.WriteStartConstructor("Ext.data.JsonStore");
    writer.WriteStartObject();
    writer.WritePropertyName("aa");
    writer.WriteValue("aa");
    writer.WriteEndObject();
    writer.WriteValue(1);
    writer.WriteEndConstructor();
    writer.WriteEndObject();
    CHECK(out == R"({"con":new Ext.data.JsonStore({"aa":"aa"},1)})");
}

TEST_CASE("raw JSON", "[json_text_writer]") {
    SECTION("raw text doesn't change the state") {
        std::string out;
        JsonTextWriter writer(out);
        writer.WriteStartObject();
        writer.WriteRaw(R"("PropertyName":[1,2,3,4,5])");
        writer.WriteEnd();
        CHECK(out == R"({"PropertyName":[1,2,3,4,5]})");
    }
    SECTION("a raw value counts as a value") {
        std::string out;
        JsonTextWriter writer(out);
        writer.WriteStartObject();
        for (int i = 0; i < 3; ++i) {
            writer.WritePropertyName("d" + std::to_string(i));
            writer.WriteRawValue("[1,2]");
        }
        writer.WriteEndObject();
        CHECK(out == R"({"d0":[1,2],"d1":[1,2],"d2":[1,2]})");
    }
}

TEST_CASE("comments", "[json_text_writer]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartArray();
    writer.WriteValue(1);
    writer.WriteComment("note");
    writer.WriteValue(2);
    writer.WriteComment(std::nullopt);
    writer.WriteEndArray();
    CHECK(out == "[1/*note*/,2/**/]");
}

TEST_CASE("a comment containing */ is written as line comments", "[json_text_writer]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteComment("*/\nsomething else");
    CHECK(out == "//*/\n//something else\n");
}

TEST_CASE("whitespace", "[json_text_writer]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteRaw("[1,2,3,4,5]");
    writer.WriteWhitespace("  \t\r\n");
    writer.WriteStartArray();
    writer.WriteEndArray();
    CHECK(out == "[1,2,3,4,5]  \t\r\n[]");
    CHECK_THROWS_WITH(writer.WriteWhitespace(" x"), "Only white space characters should be used. Path ''.");
}

TEST_CASE("Close completes the open containers", "[json_text_writer]") {
    SECTION("a property without a value gets null") {
        std::string out;
        JsonTextWriter writer(out);
        writer.WriteStartObject();
        writer.WritePropertyName("Blah");
        writer.Close();
        CHECK(out == R"({"Blah":null})");
    }
    SECTION("nested containers") {
        std::string out;
        JsonTextWriter writer(out);
        writer.WriteStartArray();
        writer.WriteStartObject();
        writer.WritePropertyName("a");
        writer.WriteStartConstructor("Date");
        writer.Close();
        CHECK(out == R"([{"a":new Date()}])");
    }
    SECTION("without AutoCompleteOnClose") {
        std::string out;
        JsonTextWriter writer(out);
        writer.AutoCompleteOnClose(false);
        writer.WriteStartObject();
        writer.WritePropertyName("Blah");
        writer.Close();
        CHECK(out == R"({"Blah":)");
    }
}

TEST_CASE("the destructor closes the writer", "[json_text_writer]") {
    std::string out;
    {
        JsonTextWriter writer(out);
        writer.WriteStartObject();
        writer.WritePropertyName("Blah");
    }
    CHECK(out == R"({"Blah":null})");

    std::ostringstream stream;
    {
        JsonTextWriter writer(stream);
        writer.WriteStartArray();
    }
    CHECK(stream.str() == "[]");
}

TEST_CASE("the destructor leaves the output alone while an exception is thrown", "[json_text_writer]") {
    std::string out;
    try {
        JsonTextWriter writer(out);
        writer.WriteStartArray();
        throw std::runtime_error("stop");
    } catch (const std::runtime_error&) {
    }
    CHECK(out == "[");
}

TEST_CASE("WriteToken copies tokens from a reader", "[json_text_writer]") {
    JsonTextReader reader("[1,2,3,4,5]");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteToken(reader);
    CHECK(out == "1");

    const std::string json = R"({"a":[1,{"b":null}],"c":"d\n","e":true,"f":12345678901234567890123})";
    JsonTextReader whole(json);
    std::string copy;
    JsonTextWriter copier(copy);
    copier.WriteToken(whole);
    CHECK(copy == json);
}

TEST_CASE("the writer can be moved", "[json_text_writer]") {
    std::string out;
    JsonTextWriter first(out);
    first.WriteStartArray();
    JsonTextWriter second(std::move(first));
    second.WriteValue(1);
    second.WriteEndArray();
    CHECK(out == "[1]");
}

TEST_CASE("indented output", "[json_text_writer][indented]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.Formatting(Formatting::Indented);
    writer.WriteStartObject();
    writer.WritePropertyName("CPU");
    writer.WriteValue("Intel");
    writer.WritePropertyName("PSU");
    writer.WriteValue("500W");
    writer.WritePropertyName("Drives");
    writer.WriteStartArray();
    writer.WriteValue("DVD read/writer");
    writer.WriteComment("(broken)");
    writer.WriteValue("500 gigabyte hard drive");
    writer.WriteValue("200 gigabyte hard drive");
    writer.WriteEnd();
    writer.WritePropertyName("Empty");
    writer.WriteStartObject();
    writer.WriteEndObject();
    writer.WritePropertyName("Con");
    writer.WriteStartConstructor("Date");
    writer.WriteValue(1);
    writer.WriteEndConstructor();
    writer.WriteEndObject();
    CHECK(writer.WriteState() == WriteState::Start);
    CHECK(out == R"({
  "CPU": "Intel",
  "PSU": "500W",
  "Drives": [
    "DVD read/writer"
    /*(broken)*/,
    "500 gigabyte hard drive",
    "200 gigabyte hard drive"
  ],
  "Empty": {},
  "Con": new Date(
    1
  )
})");
}

TEST_CASE("Close completes indented output", "[json_text_writer][indented]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.Formatting(Formatting::Indented);
    writer.WriteStartObject();
    writer.WritePropertyName("Drives");
    writer.WriteStartArray();
    writer.WriteValue("DVD");
    writer.Close();
    CHECK(out == "{\n  \"Drives\": [\n    \"DVD\"\n  ]\n}");
}

TEST_CASE("Indentation and IndentChar", "[json_text_writer][indented]") {
    std::string out;
    JsonTextWriter writer(out);
    CHECK(writer.Indentation() == 2);
    CHECK(writer.IndentChar() == ' ');
    writer.Formatting(Formatting::Indented);
    writer.Indentation(5);
    writer.IndentChar('_');
    CHECK(writer.Indentation() == 5);
    CHECK(writer.IndentChar() == '_');
    writer.WriteStartObject();
    writer.WritePropertyName("propertyName");
    writer.WriteValue(1);
    // Changes apply from the next line.
    writer.IndentChar('?');
    writer.Indentation(6);
    writer.WritePropertyName("prop2");
    writer.WriteValue(123);
    writer.WriteEndObject();
    CHECK(out == "{\n_____\"propertyName\": 1,\n??????\"prop2\": 123\n}");

    CHECK_THROWS_AS(writer.Indentation(-1), std::invalid_argument);
}

TEST_CASE("deep indentation", "[json_text_writer][indented]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.Formatting(Formatting::Indented);
    writer.Indentation(10);
    writer.WriteStartArray();
    writer.WriteStartArray();
    writer.WriteValue(1);
    writer.WriteEndArray();
    writer.WriteEndArray();
    CHECK(out == "[\n" + std::string(10, ' ') + "[\n" + std::string(20, ' ') + "1\n" + std::string(10, ' ') + "]\n]");
}

TEST_CASE("NewLine", "[json_text_writer][indented]") {
    std::string out;
    JsonTextWriter writer(out);
    CHECK(writer.NewLine() == "\n");
    writer.NewLine("\r\n");
    writer.Formatting(Formatting::Indented);
    writer.WriteStartObject();
    writer.WritePropertyName("prop");
    writer.WriteValue(true);
    writer.WriteEndObject();
    CHECK(out == "{\r\n  \"prop\": true\r\n}");
}

TEST_CASE("a property name at the start is not indented", "[json_text_writer][indented]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.Formatting(Formatting::Indented);
    writer.WritePropertyName("a");
    writer.WriteValue(1);
    CHECK(out == R"("a": 1)");
}
