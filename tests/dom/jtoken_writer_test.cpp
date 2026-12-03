// M6.7: building a tree from tokens.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/dom/jtoken_writer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace reflect_json;

namespace {

std::string compact(const JToken* token) { return token == nullptr ? "none" : token->ToString(Formatting::None); }

} // namespace

TEST_CASE("a tree is built token by token", "[jtoken_writer]") {
    JTokenWriter writer;
    CHECK(writer.Token() == nullptr);
    CHECK(writer.CurrentToken() == nullptr);
    writer.WriteStartObject();
    const JToken* object = writer.CurrentToken();
    writer.WritePropertyName("a");
    CHECK(writer.CurrentToken()->Type() == JTokenType::Property);
    writer.WriteStartArray();
    writer.WriteValue(1);
    CHECK(writer.CurrentToken()->Type() == JTokenType::Integer);
    writer.WriteValue(std::uint64_t{2});
    writer.WriteValue(1.5);
    writer.WriteValue(2.5f);
    writer.WriteValue("s");
    writer.WriteValue('c');
    writer.WriteValue(true);
    writer.WriteNull();
    writer.WriteUndefined();
    writer.WriteValue(BigInteger::Parse("99999999999999999999"));
    writer.WriteValue(std::vector<std::uint8_t>{1, 2});
    writer.WriteRawValue("[0]");
    writer.WriteEndArray();
    CHECK(writer.CurrentToken()->Type() == JTokenType::Array);
    CHECK(writer.Path() == "a");
    writer.WritePropertyName("b");
    writer.WriteStartObject();
    writer.WriteEndObject();
    writer.WriteEndObject();
    writer.Flush();
    CHECK(writer.CurrentToken() == object);
    CHECK(writer.Token() == object);
    CHECK(compact(writer.Token()) ==
          R"({"a":[1,2,1.5,2.5,"s","c",true,null,undefined,99999999999999999999,"AQI=",[0]],"b":{}})");
    const auto taken = writer.TakeToken();
    CHECK(taken.get() == object);
    CHECK(writer.Token() == nullptr);
    CHECK(std::as_const(writer).Token() == nullptr);
    CHECK(std::as_const(writer).CurrentToken() == nullptr);
}

TEST_CASE("a single value is a tree", "[jtoken_writer]") {
    JTokenWriter writer;
    writer.WriteValue(std::optional<double>());
    CHECK(writer.Token()->Type() == JTokenType::Null);
    JTokenWriter number;
    number.WriteValue(std::optional<double>(1.5));
    CHECK(compact(number.Token()) == "1.5");
    JTokenWriter comment;
    comment.WriteComment("c");
    CHECK(comment.Token()->Type() == JTokenType::Comment);
    JTokenWriter raw;
    raw.WriteRaw("{}");
    CHECK(raw.Token()->Type() == JTokenType::Raw);
}

TEST_CASE("the last value of a repeated property wins, in the first's place", "[jtoken_writer]") {
    JTokenWriter writer;
    writer.WriteStartObject();
    writer.WritePropertyName("a");
    writer.WriteStartArray();
    writer.WriteEndArray();
    writer.WritePropertyName("b");
    writer.WriteValue(2);
    writer.WritePropertyName("a");
    writer.WriteValue(3);
    writer.WriteEndObject();
    CHECK(compact(writer.Token()) == R"({"a":3,"b":2})");
}

TEST_CASE("comments are kept in arrays", "[jtoken_writer]") {
    JTokenWriter writer;
    writer.WriteStartObject();
    writer.WriteComment("dropped");
    writer.WritePropertyName("a");
    writer.WriteComment("dropped");
    writer.WriteStartArray();
    writer.WriteComment("kept");
    writer.WriteComment(std::nullopt);
    writer.WriteEndArray();
    writer.WriteEndObject();
    writer.WriteComment("dropped");
    CHECK(compact(writer.Token()) == R"({"a":[/*kept*//**/]})");
}

TEST_CASE("tokens can be added to a container", "[jtoken_writer]") {
    JObject object = JObject::Parse(R"({"list":[1]})");
    auto& list = static_cast<JArray&>(object["list"]);
    JTokenWriter writer(list);
    CHECK(writer.Token() == &list);
    writer.WriteValue(2);
    writer.WriteStartArray();
    writer.WriteEndArray();
    CHECK(compact(&object) == R"({"list":[1,2,[]]})");
    CHECK(writer.TakeToken() == nullptr);
    CHECK(writer.Token() == &list);
}

TEST_CASE("closing ends the open containers", "[jtoken_writer]") {
    JTokenWriter writer;
    writer.WriteStartArray();
    writer.WriteStartObject();
    writer.WritePropertyName("a");
    writer.Close();
    CHECK(compact(writer.Token()) == R"([{"a":null}])");
}

TEST_CASE("invalid tokens throw and leave the tree alone", "[jtoken_writer]") {
    JTokenWriter writer;
    writer.WriteStartObject();
    CHECK_THROWS_AS(writer.WriteValue(1), JsonWriterException);
    CHECK(compact(writer.Token()) == "{}");
    JTokenWriter constructor;
    CHECK_THROWS_AS(constructor.WriteStartConstructor("Date"), JsonWriterException);
}

TEST_CASE("a reader can be copied into a tree", "[jtoken_writer]") {
    JsonTextReader reader(R"({"a":[1,null,{"b":"x"}],"a":2})");
    JTokenWriter writer;
    writer.WriteToken(reader);
    CHECK(compact(writer.Token()) == R"({"a":2})");
}
