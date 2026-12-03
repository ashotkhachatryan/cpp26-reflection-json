// M7.5: decimals in trees and in the serializer.
#include <reflect_json/dom/jtoken_reader.hpp>
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Price {
    Decimal Amount;
    std::optional<Decimal> Discount;
};

const JsonSerializerSettings exact{.FloatParseHandling = FloatParseHandling::Decimal};

JValue value(const char* text) { return JValue(Decimal::Parse(text)); }

} // namespace

TEST_CASE("decimal members keep their digits", "[decimal]") {
    const auto price = JsonConvert::DeserializeObject<Price>(R"({"Amount":10.10,"Discount":"1.50"})");
    CHECK(price.Amount.ToString() == "10.10");
    CHECK(price.Discount->ToString() == "1.50");
    CHECK(JsonConvert::SerializeObject(price) == R"({"Amount":10.10,"Discount":1.50})");
    CHECK(JsonConvert::DeserializeObject<std::vector<Decimal>>("[1,2.5]").back() == Decimal::Parse("2.5"));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Decimal>("null"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Decimal>("true"), JsonException);
}

TEST_CASE("a tree keeps exact floats on request", "[decimal]") {
    const std::string json = "[1.10,12345678901234567890.5]";
    const auto tree = JsonConvert::DeserializeObject<std::unique_ptr<JToken>>(json, exact);
    CHECK(tree->ToString(Formatting::None) == json);
    CHECK((*tree)[0].Type() == JTokenType::Float);
    CHECK((*tree)[0].Value<Decimal>().ToString() == "1.10");

    // The reader's own setting comes back afterwards.
    JsonTextReader reader(json);
    JsonSerializer serializer = JsonSerializer::Create(exact);
    CHECK(serializer.FloatParseHandling() == FloatParseHandling::Decimal);
    CHECK(serializer.Deserialize<std::unique_ptr<JToken>>(reader) != nullptr);
    CHECK(reader.FloatParseHandling() == FloatParseHandling::Double);
    serializer.FloatParseHandling(std::nullopt);
    JsonTextReader again(json);
    const auto doubles = serializer.Deserialize<std::unique_ptr<JToken>>(again);
    CHECK(std::holds_alternative<double>(static_cast<JValue&>((*doubles)[0]).Value()));
}

TEST_CASE("decimal nodes are converted", "[decimal]") {
    CHECK(value("2.5").Value<int>() == 2);
    CHECK(value("3.5").Value<unsigned>() == 4);
    CHECK(value("-0.5").Value<unsigned>() == 0);
    CHECK_THROWS_AS(value("-1.5").Value<unsigned>(), std::overflow_error);
    CHECK_THROWS_AS(value("1e30").Value<std::int64_t>(), std::overflow_error);
    CHECK(value("2.5").Value<double>() == 2.5);
    CHECK(value("0.1").Value<bool>());
    CHECK_FALSE(value("0.0").Value<bool>());
    CHECK(value("-2.9").Value<BigInteger>() == BigInteger::Parse("-2"));
    CHECK(value("2.50").Value<std::string>() == "2.50");
    CHECK(JValue(7).Value<Decimal>().ToString() == "7");
    CHECK(JValue(0.1).Value<Decimal>().ToString() == "0.1");
    CHECK(JValue(true).Value<Decimal>().ToString() == "1");
    CHECK(JValue(" 1.20 ").Value<Decimal>().ToString() == "1.20");
    CHECK(JValue(BigInteger::Parse("123456789012345678901")).Value<Decimal>().ToString() == "123456789012345678901");
    CHECK_THROWS_AS(JValue("x").Value<Decimal>(), std::invalid_argument);
    CHECK_THROWS_AS(JValue("1e999").Value<Decimal>(), std::overflow_error);
    CHECK_THROWS_AS(JValue(std::numeric_limits<double>::infinity()).Value<Decimal>(), std::overflow_error);
    CHECK_THROWS_AS(JValue(std::vector<std::uint8_t>{1}).Value<Decimal>(), std::invalid_argument);
}

TEST_CASE("decimal nodes are compared by value", "[decimal]") {
    CHECK(JToken::DeepEquals(value("1.10"), value("1.1")));
    CHECK_FALSE(JToken::DeepEquals(value("1.10"), value("1.2")));
    CHECK(JToken::DeepEquals(value("1.5"), JValue(1.5)));
    CHECK_FALSE(JToken::DeepEquals(JValue(1.6), value("1.5")));
    const JTokenEqualityComparer hash;
    CHECK(hash(value("1.10")) == hash(value("1.1")));
    CHECK(hash(value("1.5")) == hash(JValue(1.5)));
    CHECK(hash(value("0.0")) == hash(JValue(0.0)));
}

TEST_CASE("decimal tokens are read as other types", "[decimal]") {
    JArray tree;
    for (int i = 0; i < 6; ++i) {
        tree.Add(Decimal::Parse("2.50"));
    }
    tree.Add(1);
    tree.Add(0.25);
    JTokenReader reader(tree);
    reader.Read();
    CHECK(reader.ReadAsInt32() == 2);
    CHECK(reader.ReadAsDouble() == 2.5);
    CHECK(reader.ReadAsString() == "2.50");
    CHECK(reader.ReadAsBoolean() == true);
    CHECK(reader.ReadAsDecimal()->ToString() == "2.50");
    reader.Read();
    CHECK(JsonSerializer::Create().Deserialize<double>(reader) == 2.5);
    CHECK(reader.ReadAsDecimal()->ToString() == "1");
    CHECK(reader.ReadAsDecimal()->ToString() == "0.25");

    JArray bad;
    bad.Add(std::numeric_limits<double>::quiet_NaN());
    JTokenReader bad_reader(bad);
    bad_reader.Read();
    CHECK_THROWS_WITH(bad_reader.ReadAsDecimal(), StartsWith("Could not convert to decimal: NaN."));
}

TEST_CASE("a decimal is read from the reader's current token", "[decimal]") {
    const auto read = [](const char* json) {
        JsonTextReader reader(json);
        reader.Read();
        return JsonSerializer::Create().Deserialize<Decimal>(reader).ToString();
    };
    CHECK(read("12") == "12");
    CHECK(read("0.5") == "0.5");
    CHECK(read("'1.50'") == "1.50");
    CHECK_THROWS_AS(read("'x'"), JsonSerializationException);
    CHECK_THROWS_AS(read("NaN"), JsonSerializationException);
    CHECK_THROWS_AS(read("true"), JsonSerializationException);
    const JValue node = value("2.50");
    JTokenReader tree(node);
    tree.Read();
    CHECK(JsonSerializer::Create().Deserialize<Decimal>(tree).ToString() == "2.50");
    JTokenReader number(node);
    number.Read();
    CHECK_THROWS_WITH(JsonSerializer::Create().Deserialize<int>(number), StartsWith("Error converting value 2.50 to type 'int'."));
}

TEST_CASE("a tree is built from decimals", "[decimal]") {
    const auto tree = JToken::FromObject(std::vector<Decimal>{Decimal::Parse("1.20")});
    CHECK(tree->ToString(Formatting::None) == "[1.20]");
    CHECK((*tree)[0].Value<Decimal>().ToString() == "1.20");
}

TEST_CASE("a decimal is a variant's number", "[decimal]") {
    using Number = std::variant<int, Decimal>;
    CHECK(std::get<int>(JsonConvert::DeserializeObject<Number>("3")) == 3);
    CHECK(std::get<Decimal>(JsonConvert::DeserializeObject<Number>("1.5")).ToDouble() == 1.5);
    using Text = std::variant<std::string, Decimal>;
    CHECK(std::get<Decimal>(JsonConvert::DeserializeObject<Text>("3")).ToString() == "3");
    CHECK(std::get<std::string>(JsonConvert::DeserializeObject<Text>("'3'")) == "3");
    CHECK(JsonConvert::SerializeObject(Text(Decimal::Parse("1.50"))) == "1.50");
}
