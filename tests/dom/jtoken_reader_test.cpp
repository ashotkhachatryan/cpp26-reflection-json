// M6.7: reading the tokens of a tree.
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/dom/jtoken_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <string>
#include <vector>

using namespace reflect_json;

TEST_CASE("a tree is read token by token", "[jtoken_reader]") {
    const JObject object = JObject::Parse(R"({"a":[1,2.5,"s",true,null],"b":{},"c":[]})");
    JTokenReader reader(object);
    CHECK(reader.TokenType() == JsonToken::None);
    CHECK(reader.CurrentToken() == nullptr);
    std::vector<JsonToken> tokens;
    std::vector<std::string> paths;
    std::vector<int> depths;
    while (reader.Read()) {
        tokens.push_back(reader.TokenType());
        paths.push_back(reader.Path());
        depths.push_back(reader.Depth());
    }
    using enum JsonToken;
    CHECK(tokens == std::vector<JsonToken>{StartObject, PropertyName, StartArray, Integer, Float, String, Boolean,
                                           Null, EndArray, PropertyName, StartObject, EndObject, PropertyName,
                                           StartArray, EndArray, EndObject});
    CHECK(paths == std::vector<std::string>{"", "a", "a", "a[0]", "a[1]", "a[2]", "a[3]", "a[4]", "a", "b", "b", "b",
                                            "c", "c", "c", ""});
    CHECK(depths == std::vector<int>{0, 1, 1, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 0});
    CHECK(reader.TokenType() == JsonToken::None);
    CHECK(reader.CurrentToken() == nullptr);
    CHECK_FALSE(reader.Read());
}

TEST_CASE("values keep their types", "[jtoken_reader]") {
    JArray array;
    array.Add(std::vector<std::uint8_t>{1, 2});
    array.Add(JRaw("{}"));
    array.Add(JValue::CreateUndefined());
    array.Add(JValue::CreateComment("c"));
    array.Add(BigInteger::Parse("99999999999999999999"));
    JTokenReader reader(array);
    std::vector<JsonToken> tokens;
    while (reader.Read()) {
        tokens.push_back(reader.TokenType());
        if (reader.TokenType() == JsonToken::Comment) {
            CHECK(std::get<std::string>(reader.Value()) == "c");
        }
    }
    using enum JsonToken;
    CHECK(tokens == std::vector<JsonToken>{StartArray, Bytes, Raw, Undefined, Comment, Integer, EndArray});
}

TEST_CASE("typed reads work on a tree", "[jtoken_reader]") {
    const JArray array = JArray::Parse(R"(["12",1,"true",2,"AQI=",null])");
    JTokenReader reader(array);
    reader.Read();
    CHECK(reader.ReadAsInt32() == 12);
    CHECK(reader.ReadAsString() == "1");
    CHECK(reader.ReadAsBoolean() == true);
    CHECK(reader.ReadAsDouble() == 2.0);
    CHECK(reader.ReadAsBytes() == std::vector<std::uint8_t>{1, 2});
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.TokenType() == JsonToken::EndArray);
    CHECK_FALSE(reader.Read());
}

TEST_CASE("any node can be the root", "[jtoken_reader]") {
    const JObject object = JObject::Parse(R"({"a":[{"b":1}],"z":0})");
    JTokenReader reader(object["a"][0]);
    REQUIRE(reader.Read());
    CHECK(reader.Path() == "a[0]");
    REQUIRE(reader.Read());
    CHECK(reader.Path() == "a[0].b");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.CurrentToken() == &object["a"][0]);
    CHECK_FALSE(reader.Read());

    JTokenReader in_array(object["a"]);
    in_array.Read();
    in_array.Read();
    CHECK(in_array.Path() == "a[0]");

    JTokenReader named(object, "start");
    named.Read();
    CHECK(named.Path() == "start");
    named.Read();
    CHECK(named.Path() == "start.a");

    const JValue value("x");
    JTokenReader single(value);
    CHECK(single.ReadAsString() == "x");
    CHECK_FALSE(single.Read());
}

TEST_CASE("line information comes from the nodes", "[jtoken_reader]") {
    const JArray array = JArray::Parse("[\n  1]", {.LineInfoHandling = LineInfoHandling::Load});
    JTokenReader reader(array);
    CHECK_FALSE(reader.HasLineInfo());
    CHECK(reader.LineNumber() == 0);
    CHECK(reader.LinePosition() == 0);
    reader.Read();
    reader.Read();
    CHECK(reader.HasLineInfo());
    CHECK(reader.LineNumber() == 2);
    CHECK(reader.LinePosition() == 3);
    const JArray plain;
    JTokenReader without(plain);
    without.Read();
    CHECK_FALSE(without.HasLineInfo());
}

TEST_CASE("a tree can be copied to a writer and skipped over", "[jtoken_reader]") {
    const JObject object = JObject::Parse(R"({"a":[1,{"b":2}],"c":3})");
    JTokenReader reader(object);
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteToken(reader);
    writer.Close();
    CHECK(out == R"({"a":[1,{"b":2}],"c":3})");
    JTokenReader skipping(object);
    skipping.Read();
    skipping.Read();
    skipping.Skip();
    CHECK(skipping.TokenType() == JsonToken::EndArray);
    skipping.Read();
    CHECK(std::get<std::string>(skipping.Value()) == "c");
}

TEST_CASE("MaxDepth applies to trees", "[jtoken_reader]") {
    const JArray array = JArray::Parse("[[[]]]");
    JTokenReader reader(array);
    reader.MaxDepth(2);
    reader.Read();
    reader.Read();
    CHECK_THROWS_WITH(reader.Read(), Catch::Matchers::StartsWith("The reader's MaxDepth of 2 has been exceeded."));
}
