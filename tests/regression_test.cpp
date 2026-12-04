// M13.2: inputs and uses that have gone wrong in JSON libraries.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/dom/jtoken_writer.hpp>
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

enum class Status { Wish, Collect, OnHold [[=EnumMember{.Value = str("on_hold")}]] };

struct Item {
    std::string Value;
};
struct Items {
    [[=JsonProperty{.Required = Required::Always}]] std::vector<Item> Array;
};
struct Extended {
    int Foo = 0;
    [[=JsonExtensionData{}]] std::map<std::string, std::optional<int>> Extra;
};
struct Holder {
    std::unique_ptr<JToken> Foo = std::make_unique<JValue>();
};
struct Chain {
    std::unique_ptr<Chain> Next;
};

/// Reads one value as a list of one.
class OneOrMany : public JsonConverter<std::vector<int>> {
public:
    void WriteJson(JsonWriter& writer, const std::vector<int>& value, const JsonSerializer& serializer) const override {
        serializer.Serialize(writer, value);
    }
    std::vector<int> ReadJson(JsonReader& reader, const std::vector<int>*, const JsonSerializer& serializer) const override {
        if (reader.TokenType() == JsonToken::StartArray) {
            return serializer.Deserialize<std::vector<int>>(reader);
        }
        return {serializer.Deserialize<int>(reader)};
    }
};
struct WithOneOrMany {
    [[=JsonConverterAttribute<OneOrMany>{}]] std::vector<int> Items;
};

std::string nested(int depth) {
    std::string json;
    for (int i = 1; i < depth; ++i) {
        json += R"({"Next":)";
    }
    return json + "{}" + std::string(static_cast<std::size_t>(depth - 1), '}');
}

} // namespace

TEST_CASE("comments anywhere between values", "[regression]") {
    const auto items = JsonConvert::DeserializeObject<Items>(
        "{\"Array\": /* a */ [ /* b */ {\"Value\": /* c */ \"1\"}, /* d */ {\"Value\":\"2\"} /* e */ ] // f\n}");
    REQUIRE(items.Array.size() == 2);
    CHECK(items.Array[0].Value == "1");
    CHECK(items.Array[1].Value == "2");
    const auto grid = JsonConvert::DeserializeObject<std::vector<std::vector<int>>>("[/*0*/[1,2],/*1*/[/*2*/3,/*3*/4/*4*/]/*5*/]");
    CHECK(grid == std::vector<std::vector<int>>{{1, 2}, {3, 4}});
    CHECK(JToken::Parse("{ \"A\": //x\n{}}")->SelectToken("A")->Type() == JTokenType::Object);
    CHECK(JToken::Parse("{ \"A\": /*x*/ 1}")->SelectToken("A")->Type() == JTokenType::Integer);
}

TEST_CASE("a comment before the value", "[regression]") {
    const std::string json = "// comment\n[1, 2]";
    CHECK(JToken::Parse(json)->Type() == JTokenType::Array);
    const auto loaded = JToken::Parse(json, {.CommentHandling = CommentHandling::Load});
    CHECK(loaded->Type() == JTokenType::Comment);
}

TEST_CASE("line comments with */ in them survive writing", "[regression]") {
    const auto* const json = GENERATE("[//*/I33/\n91.0]", "[//*/{/\n,7]", "[//6*/)3333/\n,[]]", "[//*/{'33/\n,33]",
                                      "[//*//\n8 ,8 ]", "[2//***;****/,7*\n]", "[2//*/*\n]");
    CAPTURE(json);
    const auto token = JToken::Parse(json, {.CommentHandling = CommentHandling::Load});
    const std::string text = token->ToString(Formatting::None);
    CAPTURE(text);
    const auto again = JToken::Parse(text, {.CommentHandling = CommentHandling::Load});
    CHECK(again->ToString(Formatting::None) == text);
    CHECK(JToken::Parse(text)->ToString(Formatting::None) == JToken::Parse(json)->ToString(Formatting::None));
}

TEST_CASE("JSON that ends early is an error wherever it is read", "[regression]") {
    CHECK_THROWS_AS(JToken::Parse("[\"1\","), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<std::string>>("[\"1\","), JsonException);
    const int reads = GENERATE(0, 1, 2);
    JsonTextReader reader("[[\"1\",");
    for (int i = 0; i < reads; ++i) {
        CHECK(reader.Read());
    }
    JTokenWriter writer;
    CHECK_THROWS_AS(writer.WriteToken(reader), JsonException);
}

TEST_CASE("a comma alone is an undefined value", "[regression]") {
    JsonTextReader reader(",");
    reader.SupportMultipleContent(true);
    CHECK(reader.Read());
    CHECK(reader.TokenType() == JsonToken::Undefined);
    CHECK_FALSE(reader.Read());
}

TEST_CASE("text that looks like a date stays text", "[regression]") {
    const std::vector<std::pair<std::string, std::string>> values = {{"123", "2017-05-19T11:00:59"}};
    const std::string json = JsonConvert::SerializeObject(values);
    CHECK(JsonConvert::DeserializeObject<std::vector<std::pair<std::string, std::string>>>(json) == values);
}

TEST_CASE("decimals read to the nearest double", "[regression]") {
    const auto values = JsonConvert::DeserializeObject<std::vector<double>>("[2.8144,2.5504,2.535,96.014e-05]");
    CHECK(values == std::vector<double>{2.8144, 2.5504, 2.535, 96.014e-05});
    CHECK(JsonConvert::SerializeObject(values[1]) == "2.5504");
}

TEST_CASE("zeros of decimals", "[regression]") {
    CHECK(JsonConvert::DeserializeObject<Decimal>("0.00").ToString() == "0.00");
    CHECK(JsonConvert::DeserializeObject<Decimal>("0").ToString() == "0");
    JsonTextReader reader("0.0");
    reader.FloatParseHandling(FloatParseHandling::Decimal);
    CHECK(reader.Read());
    CHECK(std::get<Decimal>(reader.Value()).ToString() == "0.0");
}

TEST_CASE("a date read from a number", "[regression]") {
    JsonTextReader reader(R"({"enddate":-1})");
    CHECK(reader.Read());
    CHECK(reader.Read());
    CHECK_THROWS_AS(reader.ReadAsDateTime(), JsonReaderException);
}

TEST_CASE("a date read from text keeps its kind", "[regression]") {
    JsonTextReader reader("'2018-05-27T23:25:08Z'");
    reader.DateParseHandling(DateParseHandling::None);
    CHECK(reader.Read());
    CHECK(JsonSerializer().Deserialize<DateTime>(reader).Kind() == DateTimeKind::Utc);
}

TEST_CASE("quotes in names are escaped in paths", "[regression]") {
    JsonTextReader reader("{\"test customer's\": 1}");
    CHECK(reader.Read());
    CHECK(reader.Read());
    CHECK(reader.Path() == R"(['test customer\'s'])");
}

TEST_CASE("enums as keys", "[regression]") {
    using Counts = std::map<Status, int>;
    const Counts counts = {{Status::Wish, 1}, {Status::OnHold, 2}, {static_cast<Status>(99), 3}};
    CHECK(JsonConvert::SerializeObject(counts) == R"({"Wish":1,"on_hold":2,"99":3})");
    CHECK(JsonConvert::DeserializeObject<Counts>(R"({"wish":1,"on_hold":2,"99":3})") == counts);
}

TEST_CASE("null in extension data", "[regression]") {
    JsonSerializerSettings settings;
    settings.NullValueHandling = NullValueHandling::Ignore;
    CHECK_NOTHROW(JsonConvert::DeserializeObject<Extended>(R"({"E":null})", settings));
}

TEST_CASE("extension data is replaced when populated again", "[regression]") {
    Extended value;
    JsonConvert::PopulateObject(R"({"Foo":1,"Bar":2})", value);
    JsonConvert::PopulateObject(R"({"Foo":2,"Bar":3})", value);
    CHECK(value.Foo == 2);
    CHECK(value.Extra == std::map<std::string, std::optional<int>>{{"Bar", 3}});
}

TEST_CASE("a converter that calls the serializer", "[regression]") {
    CHECK(JsonConvert::DeserializeObject<WithOneOrMany>(R"({"Items":"11"})").Items == std::vector<int>{11});
    CHECK(JsonConvert::DeserializeObject<WithOneOrMany>(R"({"Items":[1,2]})").Items == std::vector<int>{1, 2});
}

TEST_CASE("a name after a recursive step", "[regression]") {
    const auto token = JToken::Parse(R"({"root":{"a":{"name":"John","b":{"name":"Sarah"}}}})");
    CHECK(token->SelectTokens("$..a.name").size() == 1);
    CHECK(token->SelectTokens("$..['a']['name']").size() == 1);
}

TEST_CASE("an array isn't an object", "[regression]") {
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<JObject>("[]"), JsonException);
}

TEST_CASE("a node member with a default is replaced", "[regression]") {
    CHECK(JsonConvert::DeserializeObject<Holder>(R"({"Foo":[]})").Foo->Type() == JTokenType::Array);
}

TEST_CASE("the depth limit is the one that was set", "[regression]") {
    JsonSerializerSettings settings;
    settings.MaxDepth = 150;
    const auto chain = JsonConvert::DeserializeObject<Chain>(nested(150), settings);
    CHECK(chain.Next != nullptr);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Chain>(nested(151), settings),
                      StartsWith("The reader's MaxDepth of 150 has been exceeded."));
    settings.MaxDepth = 10;
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Chain>(nested(20), settings),
                      StartsWith("The reader's MaxDepth of 10 has been exceeded."));
}

TEST_CASE("a null string is a null value", "[regression]") {
    const std::optional<std::string> none;
    CHECK(JToken::FromObject(none)->Type() == JTokenType::Null);
}
