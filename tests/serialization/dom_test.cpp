// M6.7: converting between values and trees, and nodes as members.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace reflect_json;

namespace {

struct Point {
    int X = 0;
    int Y = 0;
};

struct Line {
    std::string Name;
    std::vector<Point> Points;
    std::optional<double> Width;
};

struct Document {
    JObject Object;
    JArray Array;
    JValue Value;
    std::unique_ptr<JToken> Any;
    std::shared_ptr<JObject> Maybe;
    std::optional<JArray> Optional;
};

struct WithRaw {
    JRaw Raw{"null"};
    int After = 0;
};

std::string compact(const JToken& token) { return token.ToString(Formatting::None); }

} // namespace

TEST_CASE("FromObject serializes to a tree", "[dom]") {
    const Line line{"l", {{1, 2}}, std::nullopt};
    CHECK(compact(*JToken::FromObject(line)) == R"({"Name":"l","Points":[{"X":1,"Y":2}],"Width":null})");
    CHECK(compact(JObject::FromObject(line)) == compact(*JToken::FromObject(line)));
    CHECK(compact(JArray::FromObject(line.Points)) == R"([{"X":1,"Y":2}])");
    CHECK(JToken::FromObject(5)->Type() == JTokenType::Integer);
    CHECK(JToken::FromObject(std::optional<int>())->Type() == JTokenType::Null);
    CHECK(JToken::FromObject(std::vector<std::uint8_t>{1})->Type() == JTokenType::Bytes);
    JsonSerializerSettings settings;
    settings.NullValueHandling = NullValueHandling::Ignore;
    const JsonSerializer serializer = JsonSerializer::Create(settings);
    CHECK(compact(JObject::FromObject(line, serializer)) == R"({"Name":"l","Points":[{"X":1,"Y":2}]})");
    CHECK_THROWS_WITH(JObject::FromObject(1), "Object serialized to Integer. JObject instance expected.");
    CHECK_THROWS_WITH(JArray::FromObject(line), "Object serialized to Object. JArray instance expected.");
    const JObject object = JObject::Parse(R"({"a":[1]})");
    CHECK(JToken::DeepEquals(JObject::FromObject(object), object));
}

TEST_CASE("ToObject deserializes a tree", "[dom]") {
    const JObject object = JObject::Parse(R"({"name":"l","points":[{"X":"1","Y":2}],"Width":1.5,"n":null})");
    const Line line = object.ToObject<Line>();
    CHECK(line.Name == "l");
    REQUIRE(line.Points.size() == 1);
    CHECK(line.Points[0].X == 1);
    CHECK(line.Width == 1.5);
    CHECK(object["points"][0].ToObject<Point>().Y == 2);
    CHECK(object["n"].ToObject<std::optional<int>>() == std::nullopt);
    CHECK(object.Property("Width")->ToObject<double>() == 1.5);
    CHECK(object["points"].ToObject<std::vector<std::map<std::string, int>>>()[0].at("X") == 1);
    JsonSerializerSettings settings;
    settings.MissingMemberHandling = MissingMemberHandling::Error;
    const JsonSerializer strict = JsonSerializer::Create(settings);
    CHECK_THROWS_WITH(object.ToObject<Line>(strict),
                      Catch::Matchers::StartsWith("Could not find member 'n' on object of type 'Line'. Path 'n'"));
    CHECK_THROWS_WITH(object["points"].ToObject<Point>(), Catch::Matchers::ContainsSubstring("Path 'points'"));
    CHECK(JToken::DeepEquals(object.ToObject<JObject>(), object));
}

TEST_CASE("values survive a tree unchanged", "[dom]") {
    const std::vector<std::uint8_t> bytes{1, 2, 3};
    CHECK(JToken::FromObject(bytes)->ToObject<std::vector<std::uint8_t>>() == bytes);
    const BigInteger big = BigInteger::Parse("99999999999999999999");
    CHECK(JToken::FromObject(big)->ToObject<BigInteger>() == big);
    CHECK(JToken::FromObject(UINT64_MAX)->ToObject<std::uint64_t>() == UINT64_MAX);
    CHECK(JToken::FromObject('x')->ToObject<char>() == 'x');
}

TEST_CASE("nodes can be members", "[dom]") {
    const std::string json = R"({"Object":{"a":1},"Array":[1,"x"],"Value":2.5,"Any":[{}],)"
                             R"("Maybe":{"b":null},"Optional":[true]})";
    const auto document = JsonConvert::DeserializeObject<Document>(json);
    CHECK(document.Object["a"].Value<int>() == 1);
    CHECK(document.Array.Count() == 2);
    CHECK(document.Value.Value<double>() == 2.5);
    CHECK(document.Any->Type() == JTokenType::Array);
    CHECK(document.Maybe->ContainsKey("b"));
    CHECK(document.Optional->Count() == 1);
    CHECK(JsonConvert::SerializeObject(document) == json);
}

TEST_CASE("null and nodes", "[dom]") {
    const auto document =
        JsonConvert::DeserializeObject<Document>(R"({"Value":null,"Any":null,"Maybe":null,"Optional":null})");
    CHECK(document.Value.Type() == JTokenType::Null);
    REQUIRE(document.Any != nullptr);
    CHECK(document.Any->Type() == JTokenType::Null);
    CHECK(document.Maybe == nullptr);
    CHECK_FALSE(document.Optional.has_value());
    CHECK(JsonConvert::SerializeObject(Document()) ==
          R"({"Object":{},"Array":[],"Value":null,"Any":null,"Maybe":null,"Optional":null})");
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Document>(R"({"Object":null})"),
                      Catch::Matchers::ContainsSubstring("Error converting value {null} to type "));
}

TEST_CASE("a node of another type is an error", "[dom]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Document>(R"({"Object":[]})"),
                      Catch::Matchers::StartsWith(
                          "Deserialized JSON type 'JArray' is not compatible with expected type 'JObject'. Path"));
    CHECK_THROWS_WITH(
        JsonConvert::DeserializeObject<Document>(R"({"Array":1})"),
        Catch::Matchers::StartsWith("Deserialized JSON type 'JValue' is not compatible with expected type 'JArray'."));
    CHECK_THROWS_WITH(
        JsonConvert::DeserializeObject<Document>(R"({"Value":{}})"),
        Catch::Matchers::StartsWith("Deserialized JSON type 'JObject' is not compatible with expected type 'JValue'."));
}

TEST_CASE("nodes are read and written by themselves", "[dom]") {
    CHECK(compact(JsonConvert::DeserializeObject<JObject>(R"({"a":1})")) == R"({"a":1})");
    CHECK(compact(JsonConvert::DeserializeObject<JArray>("[1]")) == "[1]");
    CHECK(JsonConvert::DeserializeObject<JValue>("5").Value<int>() == 5);
    CHECK(JsonConvert::DeserializeObject<std::unique_ptr<JToken>>("\"x\"")->Value<std::string>() == "x");
    CHECK(JsonConvert::SerializeObject(JObject::Parse(R"({"a":[1]})")) == R"({"a":[1]})");
    const auto map = JsonConvert::DeserializeObject<std::map<std::string, std::unique_ptr<JToken>>>(R"({"a":1,"b":[]})");
    CHECK(map.at("b")->Type() == JTokenType::Array);
    const auto list = JsonConvert::DeserializeObject<std::vector<JValue>>(R"([1,"x",null])");
    CHECK(JsonConvert::SerializeObject(list) == R"([1,"x",null])");
}

TEST_CASE("a raw member keeps its JSON as text", "[dom]") {
    auto value = JsonConvert::DeserializeObject<WithRaw>(R"({"Raw": {"a" : [1, 2]}, "After":3})");
    CHECK(value.Raw.ToString() == R"({"a":[1,2]})");
    CHECK(value.After == 3);
    CHECK(JsonConvert::SerializeObject(value) == R"({"Raw":{"a":[1,2]},"After":3})");
    CHECK(JsonConvert::DeserializeObject<WithRaw>(R"({"Raw":null})").Raw.ToString() == "null");
}

TEST_CASE("nodes can be variant alternatives", "[dom]") {
    using V = std::variant<int, JObject, JArray>;
    CHECK(std::holds_alternative<JObject>(JsonConvert::DeserializeObject<V>("{}")));
    CHECK(std::get<JArray>(JsonConvert::DeserializeObject<V>("[1]")).Count() == 1);
    CHECK(JsonConvert::SerializeObject(V(JArray::Parse("[1]"))) == "[1]");
}

TEST_CASE("populating replaces a node member", "[dom]") {
    Document document;
    document.Object = JObject::Parse(R"({"a":1})");
    document.Any = std::make_unique<JValue>(1);
    JsonConvert::PopulateObject(R"({"Object":{"b":2},"Any":{"c":3}})", document);
    CHECK(compact(document.Object) == R"({"b":2})");
    CHECK(compact(*document.Any) == R"({"c":3})");
}
