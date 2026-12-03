// M7.4: lenient by default, strict on request.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace reflect_json;

namespace {

struct Point {
    int X = 0;
    int Y = 0;
};

constexpr const char* lenient_json = "/*c*/{X:0x10,'Y':2,/*d*/}//e";

} // namespace

TEST_CASE("deserializing is lenient by default", "[strict_mode]") {
    const auto point = JsonConvert::DeserializeObject<Point>(lenient_json);
    CHECK(point.X == 16);
    CHECK(point.Y == 2);
    CHECK(JsonConvert::DeserializeObject<std::vector<int>>("[1,2,]") == std::vector<int>{1, 2});
    CHECK(JsonConvert::DeserializeObject<std::map<std::string, double>>("{a:.5}").at("a") == 0.5);
    CHECK(JsonConvert::DeserializeObject<std::optional<Point>>("undefined") == std::nullopt);
    CHECK(JToken::Parse("[1,/*c*/2,]")->ToString(Formatting::None) == "[1,2]");
    CHECK(JObject::Parse("{a:1}").ContainsKey("a"));
}

TEST_CASE("strict mode is a setting", "[strict_mode]") {
    const JsonSerializerSettings strict{.StrictMode = true};
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>(lenient_json, strict), JsonReaderException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<int>>("[1,]", strict), JsonReaderException);
    CHECK(JsonConvert::DeserializeObject<std::vector<int>>("[1]", strict).size() == 1);
    Point point;
    CHECK_THROWS_AS(JsonConvert::PopulateObject("{X:1}", point, strict), JsonReaderException);
    JsonConvert::PopulateObject("{X:1}", point);
    CHECK(point.X == 1);
    JsonConvert::DefaultSettings([] { return JsonSerializerSettings{.StrictMode = true}; });
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>("{X:1}"), JsonReaderException);
    CHECK_THROWS_AS(JsonConvert::PopulateObject("{X:1}", point), JsonReaderException);
    JsonConvert::DefaultSettings({});
    const JsonLoadSettings load{.StrictMode = true};
    CHECK_THROWS_AS(JToken::Parse("[1,]", load), JsonReaderException);
    CHECK_THROWS_AS(JObject::Parse("{a:1}", load), JsonReaderException);
    CHECK_THROWS_AS(JArray::Parse("[,]", load), JsonReaderException);
}

TEST_CASE("empty text has no content", "[strict_mode]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Point>(""),
                      Catch::Matchers::StartsWith("No JSON content found and type 'Point' is not nullable."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<int>("  "),
                      Catch::Matchers::StartsWith("No JSON content found and type 'int' is not nullable."));
    CHECK(JsonConvert::DeserializeObject<std::unique_ptr<JToken>>("") == nullptr);
    CHECK(JsonConvert::DeserializeObject<std::optional<Point>>("//c") == std::nullopt);
    CHECK_THROWS_AS(JToken::Parse(""), JsonReaderException);
}

TEST_CASE("truncated text is an error", "[strict_mode]") {
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>("{X:"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>("{X:1"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>("{"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>("{Z:[1"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<int>>("[1,"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<std::string>>("["), JsonException);
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::map<std::string, int>>("{a:1")), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::unique_ptr<JToken>>("[1"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<std::uint8_t>>("[1"), JsonException);
    CHECK_THROWS_AS(JToken::Parse("{a:[1"), JsonException);
}

TEST_CASE("slots left empty are undefined", "[strict_mode]") {
    CHECK(JsonConvert::DeserializeObject<std::vector<std::optional<Point>>>("[{X:1},,{X:2}]").size() == 3);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<int>>("[1,,2]"), JsonException);
    CHECK(JArray::Parse("[1,,2]")[1].Type() == JTokenType::Undefined);
}

TEST_CASE("constructors are not values of other types", "[strict_mode]") {
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>("new Date(1)"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<int>("new Date(1)"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::string>("[new Date(1)]"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<std::string>>("new Date(1)"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<std::optional<float>>>("[new Date(1)]"),
                    JsonException);
    CHECK(JsonConvert::DeserializeObject<std::unique_ptr<JToken>>("new Date(1)")->Type() == JTokenType::Constructor);
}
