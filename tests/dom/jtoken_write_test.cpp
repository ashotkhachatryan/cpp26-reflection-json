// M6.3: writing nodes.
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>
#include <vector>

using namespace reflect_json;

TEST_CASE("ToString writes indented JSON by default", "[jtoken_write]") {
    JObject object;
    object.Add("name", "Apple");
    object.Add("sizes", JArray());
    static_cast<JArray&>(*object.GetValue("sizes")).Add("Small");
    static_cast<JArray&>(*object.GetValue("sizes")).Add(2);
    object.Add("empty", JObject());
    object.Add(JProperty("novalue"));
    CHECK(object.ToString() == "{\n"
                               "  \"name\": \"Apple\",\n"
                               "  \"sizes\": [\n"
                               "    \"Small\",\n"
                               "    2\n"
                               "  ],\n"
                               "  \"empty\": {},\n"
                               "  \"novalue\": null\n"
                               "}");
    CHECK(object.ToString(Formatting::None) ==
          R"({"name":"Apple","sizes":["Small",2],"empty":{},"novalue":null})");
}

TEST_CASE("every kind of value is written", "[jtoken_write]") {
    JArray array;
    array.Add(JValue());
    array.Add(JValue::CreateUndefined());
    array.Add(true);
    array.Add(-5);
    array.Add(UINT64_MAX);
    array.Add(BigInteger::Parse("123456789012345678901234567890"));
    array.Add(1.0);
    array.Add(0.1);
    array.Add("q\"uote");
    array.Add(std::vector<std::uint8_t>{1, 2, 3});
    array.Add(JRaw("{ \"raw\" : 1 }"));
    array.Add(JValue::CreateComment("note"));
    CHECK(array.ToString(Formatting::None) ==
          R"([null,undefined,true,-5,18446744073709551615,123456789012345678901234567890,1.0,0.1,"q\"uote",)"
          R"("AQID",{ "raw" : 1 }/*note*/])");
}

TEST_CASE("a property and a value on their own", "[jtoken_write]") {
    CHECK(JValue("text").ToString(Formatting::None) == R"("text")");
    CHECK(JValue(2.5).ToString(Formatting::Indented) == "2.5");
    JObject holder;
    holder.Add("p", 1);
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartObject();
    holder.Property("p")->WriteTo(writer);
    writer.WriteEndObject();
    writer.Close();
    CHECK(out == R"({"p":1})");
    CHECK(JRaw("[1]").Type() == JTokenType::Raw);
}

TEST_CASE("a value's ToString is its plain text", "[jtoken_write]") {
    CHECK(JValue("text").ToString() == "text");
    CHECK(JValue().ToString().empty());
    CHECK(JValue::CreateUndefined().ToString().empty());
    CHECK(JValue(true).ToString() == "True");
    CHECK(JValue(false).ToString() == "False");
    CHECK(JValue(-3).ToString() == "-3");
    CHECK(JValue(UINT64_MAX).ToString() == "18446744073709551615");
    CHECK(JValue(BigInteger::Parse("-99999999999999999999")).ToString() == "-99999999999999999999");
    CHECK(JValue(1.0).ToString() == "1");
    CHECK(JValue(1.5).ToString() == "1.5");
    CHECK(JValue(std::vector<std::uint8_t>{1, 2, 3}).ToString() == "AQID");
    CHECK(JValue::CreateComment("c").ToString() == "c");
    // Through the base class, too.
    const JToken& token = JValue("t");
    CHECK(token.ToString() == "t");
}

TEST_CASE("parse and write round trip", "[jtoken_write]") {
    const std::string json = R"({"a":[1,2.5,"x",true,null,{"b":{}}],"c":-1})";
    CHECK(JToken::Parse(json)->ToString(Formatting::None) == json);
    CHECK(JObject::Parse(json).ToString(Formatting::None) == json);
}
