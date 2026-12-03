// M7.1-M7.3: the lenient reader.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

JsonTextReader lenient(std::string_view json) {
    JsonTextReader reader(json);
    return reader;
}

std::vector<JsonToken> tokens(std::string_view json) {
    JsonTextReader reader = lenient(json);
    std::vector<JsonToken> out;
    while (reader.Read()) {
        out.push_back(reader.TokenType());
    }
    return out;
}

/// The first token's value.
TokenValue value(std::string_view json) {
    JsonTextReader reader = lenient(json);
    REQUIRE(reader.Read());
    return reader.Value();
}

void read_all(std::string_view json) {
    JsonTextReader reader = lenient(json);
    while (reader.Read()) {
    }
}

using enum JsonToken;

} // namespace

TEST_CASE("strict mode accepts none of this", "[lenient]") {
    JsonTextReader reader("/**/1");
    CHECK_FALSE(reader.StrictMode());
    reader.StrictMode(true);
    CHECK(reader.StrictMode());
    CHECK_THROWS_AS(reader.Read(), JsonReaderException);
    for (const char* json : {"'a'", "[1,]", "NaN", "undefined", "0x1", "\v1", "new Date()", "{a:1}"}) {
        INFO(json);
        JsonTextReader strict(json);
        strict.StrictMode(true);
        CHECK_THROWS_AS([&] {
            while (strict.Read()) {
            }
        }(), JsonReaderException);
    }
}

TEST_CASE("comments are tokens", "[lenient]") {
    CHECK_THROWS_WITH(read_all("{\"p\"/**/:1}"),
                      StartsWith("Invalid character after parsing property name. Expected ':' but got: /."));
    CHECK(tokens("//x\n[1,//y\r\n2]/*z*/") ==
          std::vector<JsonToken>{Comment, StartArray, Integer, Comment, Integer, EndArray, Comment});
    CHECK(tokens("{/*a*/\"p\":/*b*/1/*c*/,/*d*/}") ==
          std::vector<JsonToken>{StartObject, Comment, PropertyName, Comment, Integer, Comment, Comment, EndObject});
    CHECK(std::get<std::string>(value("/* a * / b **/")) == " a * / b *");
    CHECK(std::get<std::string>(value("// to the end")) == " to the end");
    CHECK(std::get<std::string>(value("//x\r\n1")) == "x");
    CHECK(std::get<std::string>(value("/*\xE2\x82\xAC*/")) == "\xE2\x82\xAC");
    CHECK(tokens("1/**/") == std::vector<JsonToken>{Integer, Comment});
    CHECK(tokens("true//x") == std::vector<JsonToken>{Boolean, Comment});
}

TEST_CASE("comments move the position", "[lenient]") {
    JsonTextReader reader = lenient("/*\n\n*/1");
    reader.Read();
    CHECK(reader.TokenType() == Comment);
    CHECK(reader.LineNumber() == 3);
    CHECK(reader.LinePosition() == 2);
    reader.Read();
    CHECK(reader.LinePosition() == 3);
}

TEST_CASE("bad comments throw", "[lenient]") {
    CHECK_THROWS_WITH(read_all("/"), StartsWith("Unexpected end while parsing comment."));
    CHECK_THROWS_WITH(read_all("/x"), StartsWith("Error parsing comment. Expected: *, got x."));
    CHECK_THROWS_WITH(read_all("/* a *"), StartsWith("Unexpected end while parsing comment."));
    CHECK_THROWS_WITH(read_all("1/x"), StartsWith("Error parsing comment. Expected: *, got x."));
}

TEST_CASE("typed reads skip comments", "[lenient]") {
    JsonTextReader reader = lenient("/*a*/[/*b*/1/*c*/,//d\n'2',/*e*/true]");
    while (reader.TokenType() != StartArray) {
        reader.Read();
    }
    CHECK(reader.ReadAsInt32() == 1);
    CHECK(reader.ReadAsString() == "2");
    CHECK(reader.ReadAsBoolean() == true);
    CHECK(reader.ReadAsInt32() == std::nullopt);
    CHECK(reader.TokenType() == EndArray);
}

TEST_CASE("strings may be in single quotes and hold control characters", "[lenient]") {
    JsonTextReader reader = lenient(R"('a"b\'c')");
    reader.Read();
    CHECK(std::get<std::string>(reader.Value()) == "a\"b'c");
    CHECK(reader.QuoteChar() == '\'');
    CHECK(std::get<std::string>(value("\"a'\\'b\"")) == "a''b");
    CHECK(std::get<std::string>(value("'a\tb\nc\r\nd'")) == "a\tb\nc\r\nd");
    JsonTextReader lines = lenient("'a\nb'");
    lines.Read();
    CHECK(lines.LineNumber() == 2);
    CHECK_THROWS_WITH(read_all("'abc"), StartsWith("Unterminated string. Expected delimiter: '."));
    CHECK_THROWS_WITH(read_all(R"('\q')"), StartsWith("Bad JSON escape sequence: \\q."));
}

TEST_CASE("property names may be unquoted", "[lenient]") {
    JsonTextReader reader = lenient("{a_$1 : 1, 'b c':2, \xC3\xA9t\xC3\xA9:3}");
    reader.Read();
    reader.Read();
    CHECK(std::get<std::string>(reader.Value()) == "a_$1");
    CHECK(reader.QuoteChar() == '\0');
    reader.Read();
    reader.Read();
    CHECK(std::get<std::string>(reader.Value()) == "b c");
    CHECK(reader.QuoteChar() == '\'');
    reader.Read();
    reader.Read();
    CHECK(std::get<std::string>(reader.Value()) == "\xC3\xA9t\xC3\xA9");
    CHECK(tokens("{1:2}") == std::vector<JsonToken>{StartObject, PropertyName, Integer, EndObject});
    CHECK_THROWS_WITH(read_all("{a-b:1}"), StartsWith("Invalid JavaScript property identifier character: -."));
    CHECK_THROWS_WITH(read_all("{-a:1}"), StartsWith("Invalid property identifier character: -."));
    CHECK_THROWS_WITH(read_all("{abc"), StartsWith("Unexpected end while parsing unquoted property name."));
    CHECK_THROWS_WITH(read_all("{a b:1}"),
                      StartsWith("Invalid character after parsing property name. Expected ':' but got: b."));
    CHECK_THROWS_AS(read_all("{a\xFF:1}"), JsonReaderException);
}

TEST_CASE("extra commas", "[lenient]") {
    CHECK(tokens("[1,]") == std::vector<JsonToken>{StartArray, Integer, EndArray});
    CHECK(tokens("{a:1,}") == std::vector<JsonToken>{StartObject, PropertyName, Integer, EndObject});
    CHECK(tokens("[1,,2]") == std::vector<JsonToken>{StartArray, Integer, Undefined, Integer, EndArray});
    CHECK(tokens("[,]") == std::vector<JsonToken>{StartArray, Undefined, EndArray});
    CHECK_THROWS_AS(read_all("{,}"), JsonReaderException);
    CHECK_THROWS_AS(read_all("{a:]"), JsonReaderException);
    JsonTextReader reader = lenient("[1,]");
    reader.Read();
    CHECK(reader.ReadAsInt32() == 1);
    CHECK(reader.ReadAsInt32() == std::nullopt);
    CHECK(reader.TokenType() == EndArray);
    JsonTextReader property = lenient("{a:]");
    property.Read();
    property.Read();
    CHECK_THROWS_WITH(property.ReadAsInt32(), StartsWith("Unexpected character encountered while parsing value: ]."));
}

TEST_CASE("undefined, NaN and the infinities", "[lenient]") {
    CHECK(tokens("[undefined,NaN,Infinity,-Infinity]") ==
          std::vector<JsonToken>{StartArray, Undefined, Float, Float, Float, EndArray});
    CHECK(std::isnan(std::get<double>(value("NaN"))));
    CHECK(std::get<double>(value("Infinity")) == std::numeric_limits<double>::infinity());
    CHECK(std::get<double>(value("-Infinity")) == -std::numeric_limits<double>::infinity());
    CHECK(lenient("NaN").ReadAsString() == "NaN");
    CHECK(lenient("-Infinity").ReadAsString() == "-Infinity");
    CHECK(lenient("Infinity").ReadAsDouble() == std::numeric_limits<double>::infinity());
    CHECK_THROWS_WITH(lenient("NaN").ReadAsInt32(), StartsWith("Cannot read NaN value."));
    CHECK_THROWS_WITH(lenient("NaN").ReadAsBoolean(),
                      StartsWith("Unexpected character encountered while parsing value: N."));
    CHECK_THROWS_WITH(lenient("Infinity").ReadAsBytes(),
                      StartsWith("Unexpected character encountered while parsing value: I."));
    CHECK_THROWS_WITH(lenient("undefined").ReadAsString(),
                      StartsWith("Unexpected character encountered while parsing value: u."));
    CHECK_THROWS_WITH(read_all("Nan!"), StartsWith("Unexpected end") || StartsWith("Error parsing NaN value."));
    CHECK_THROWS_WITH(read_all("NaNx"), StartsWith("Error parsing NaN value."));
    CHECK_THROWS_WITH(read_all("-Infinite "), StartsWith("Error parsing -Infinity value."));
    CHECK_THROWS_WITH(read_all("undefinet "), StartsWith("Error parsing undefined value."));
    CHECK_THROWS_WITH(read_all("Inf"), StartsWith("Unexpected end when reading JSON."));
}

TEST_CASE("hexadecimal and octal integers", "[lenient]") {
    CHECK(std::get<std::int64_t>(value("0x1F")) == 31);
    CHECK(std::get<std::int64_t>(value("0Xff")) == 255);
    CHECK(std::get<std::int64_t>(value("017")) == 15);
    CHECK(std::get<std::int64_t>(value("00")) == 0);
    CHECK(std::get<std::int64_t>(value("0xFFFFFFFFFFFFFFFF")) == -1);
    CHECK(lenient("0x10").ReadAsInt32() == 16);
    CHECK(lenient("0xFFFFFFFF").ReadAsInt32() == -1);
    CHECK(lenient("010").ReadAsInt64() == 8);
    CHECK(lenient("0x10").ReadAsDouble() == 16.0);
    CHECK(lenient("0x10").ReadAsString() == "0x10");
    CHECK(lenient("0x0").ReadAsBoolean() == false);
    CHECK_THROWS_WITH(read_all("09"), StartsWith("Input string '09' is not a valid number."));
    CHECK_THROWS_WITH(read_all("0x"), StartsWith("Input string '0x' is not a valid number."));
    CHECK_THROWS_WITH(read_all("-0x1"), StartsWith("Input string '-0x1' is not a valid number."));
    CHECK_THROWS_WITH(read_all("0x10000000000000000"), StartsWith("Input string"));
    CHECK_THROWS_WITH(lenient("0x100000000").ReadAsInt32(),
                      StartsWith("Input string '0x100000000' is not a valid integer."));
    CHECK_THROWS_WITH(lenient("08").ReadAsInt64(), StartsWith("Input string '08' is not a valid number."));
    CHECK_THROWS_WITH(lenient("08").ReadAsDouble(), StartsWith("Input string '08' is not a valid double."));
}

TEST_CASE("numbers may start or end with the decimal point", "[lenient]") {
    CHECK(std::get<double>(value(".5")) == 0.5);
    CHECK(std::get<double>(value("-.5")) == -0.5);
    CHECK(std::get<double>(value("5.")) == 5.0);
    CHECK(std::get<double>(value("1.e2")) == 100.0);
    CHECK(std::get<std::int64_t>(value("-01")) == -1);
    CHECK(std::get<double>(value("0.5")) == 0.5);
    CHECK(std::get<double>(value("0e1")) == 0.0);
    for (const char* json : {".", "-", "-.", "1e", "1e+", "1.2.3", "--1", "1-", ".e1"}) {
        INFO(json);
        CHECK_THROWS_WITH(read_all(json), StartsWith("Input string '" + std::string(json) + "' is not a valid number."));
    }
}

TEST_CASE("any whitespace separates tokens", "[lenient]") {
    CHECK(tokens("\v\f\xC2\xA0\xE2\x80\xA8[\xE3\x80\x80" "1\xC2\x85,\xE2\x80\x83true\xC2\xA0]") ==
          std::vector<JsonToken>{StartArray, Integer, Boolean, EndArray});
    CHECK(tokens(std::string_view("\0[\0]\0", 5)) == std::vector<JsonToken>{StartArray, EndArray});
    CHECK(tokens("{a\xC2\xA0:1,\v}") == std::vector<JsonToken>{StartObject, PropertyName, Integer, EndObject});
    CHECK(tokens("[true\f,null\v]") == std::vector<JsonToken>{StartArray, Boolean, Null, EndArray});
    CHECK_THROWS_AS(read_all("\xE2\x82\xAC"), JsonReaderException);
}

TEST_CASE("the input may end anywhere between tokens", "[lenient]") {
    CHECK(tokens("").empty());
    CHECK(tokens("  ").empty());
    CHECK(tokens("[1") == std::vector<JsonToken>{StartArray, Integer});
    CHECK(tokens("[1,") == std::vector<JsonToken>{StartArray, Integer});
    CHECK(tokens("{") == std::vector<JsonToken>{StartObject});
    CHECK(tokens("{a:") == std::vector<JsonToken>{StartObject, PropertyName});
    CHECK_THROWS_WITH(read_all("1,"), StartsWith("Additional text encountered after finished reading JSON content: ,."));
    CHECK(lenient("").ReadAsString() == std::nullopt);
    CHECK_THROWS_WITH(read_all("{a"), StartsWith("Unexpected end"));
    CHECK_THROWS_WITH(read_all("{'a'"), StartsWith("Unexpected end"));
}

TEST_CASE("constructors", "[lenient]") {
    JsonTextReader reader = lenient("new Date ( 1, 'x' , [2])");
    reader.Read();
    CHECK(reader.TokenType() == StartConstructor);
    CHECK(std::get<std::string>(reader.Value()) == "Date");
    CHECK(reader.Depth() == 0);
    reader.Read();
    CHECK(reader.Path() == "[0]");
    CHECK(reader.Depth() == 1);
    CHECK(tokens("[new A(),new B(new C(true),NaN)]") ==
          std::vector<JsonToken>{StartArray, StartConstructor, EndConstructor, StartConstructor, StartConstructor,
                                 Boolean, EndConstructor, Float, EndConstructor, EndArray});
    CHECK(tokens("new\n\nDate\r\n(1)") == std::vector<JsonToken>{StartConstructor, Integer, EndConstructor});
    CHECK(tokens("new Date(/*a*/1/*b*/)") ==
          std::vector<JsonToken>{StartConstructor, Comment, Integer, Comment, EndConstructor});
    CHECK_THROWS_WITH(read_all("new ()"), StartsWith("Empty constructor name."));
    CHECK_THROWS_WITH(read_all("new Da_te()"), StartsWith("Unexpected character while parsing constructor: _."));
    CHECK_THROWS_WITH(read_all("new Date,"), StartsWith("Unexpected character while parsing constructor: ,."));
    CHECK_THROWS_WITH(read_all("new Date 1"), StartsWith("Unexpected character while parsing constructor: 1."));
    CHECK_THROWS_WITH(read_all("new Date"), StartsWith("Unexpected end while parsing constructor."));
    CHECK_THROWS_WITH(read_all("new Date "), StartsWith("Unexpected end while parsing constructor."));
    CHECK_THROWS_WITH(read_all("newDate()"), StartsWith("Unexpected content while parsing JSON."));
    CHECK_THROWS_WITH(read_all("new Date(1]"), StartsWith("JsonToken EndArray is not valid for closing JsonType Constructor."));
    CHECK_THROWS_WITH(read_all("[1)"), StartsWith("JsonToken EndConstructor is not valid for closing JsonType Array."));
    CHECK_THROWS_WITH(read_all("nul)"), StartsWith("Error parsing null value."));
}

TEST_CASE("the lenient reader works over streams", "[lenient]") {
    std::istringstream stream("/*c*/{a:'x',b:[0x1F,,],}//end");
    JsonTextReader reader(stream);
    std::vector<JsonToken> out;
    while (reader.Read()) {
        out.push_back(reader.TokenType());
    }
    CHECK(out == std::vector<JsonToken>{Comment, StartObject, PropertyName, String, PropertyName, StartArray, Integer,
                                        Undefined, EndArray, EndObject, Comment});
}

TEST_CASE("trees load from lenient JSON", "[lenient]") {
    JsonTextReader reader = lenient("/*a*/{b:[1,/*c*/2,],}");
    CHECK(JToken::Load(reader)->ToString(Formatting::None) == R"({"b":[1,2]})");
    JsonTextReader kept = lenient("[1,/*c*/2]");
    CHECK(JToken::Load(kept, {.CommentHandling = CommentHandling::Load})->ToString(Formatting::None) == "[1/*c*/,2]");
    JsonTextReader truncated = lenient("{a:[1");
    CHECK_THROWS_WITH(JToken::Load(truncated), StartsWith("Unexpected end of content while loading"));
}
