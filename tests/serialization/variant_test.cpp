// M5.5: std::variant.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Circle {
    double Radius = 0;
};

enum class Mode { Off, On };

using Value = std::variant<std::monostate, bool, long long, double, std::string, std::vector<int>, Circle>;

struct Shape {
    std::variant<int, std::string> Id = 0;
    std::variant<std::monostate, Circle> Extra = {};
    std::optional<std::variant<double, std::vector<double>>> Size = {};
};

} // namespace

TEST_CASE("a variant is written as its active alternative", "[variant]") {
    CHECK(JsonConvert::SerializeObject(Value{}) == "null");
    CHECK(JsonConvert::SerializeObject(Value{true}) == "true");
    CHECK(JsonConvert::SerializeObject(Value{42LL}) == "42");
    CHECK(JsonConvert::SerializeObject(Value{1.5}) == "1.5");
    CHECK(JsonConvert::SerializeObject(Value{std::string("hi")}) == R"("hi")");
    CHECK(JsonConvert::SerializeObject(Value{std::vector<int>{1, 2}}) == "[1,2]");
    CHECK(JsonConvert::SerializeObject(Value{Circle{2}}) == R"({"Radius":2.0})");
}

TEST_CASE("reading picks the alternative by the JSON value's shape", "[variant]") {
    CHECK(JsonConvert::DeserializeObject<Value>("null").index() == 0);
    CHECK(std::get<bool>(JsonConvert::DeserializeObject<Value>("false")) == false);
    CHECK(std::get<long long>(JsonConvert::DeserializeObject<Value>("7")) == 7);
    CHECK(std::get<double>(JsonConvert::DeserializeObject<Value>("7.25")) == 7.25);
    CHECK(std::get<std::string>(JsonConvert::DeserializeObject<Value>(R"("x")")) == "x");
    CHECK(std::get<std::vector<int>>(JsonConvert::DeserializeObject<Value>("[3]")) == std::vector<int>{3});
    CHECK(std::get<Circle>(JsonConvert::DeserializeObject<Value>(R"({"Radius":4})")).Radius == 4);
}

TEST_CASE("integers and numbers go to the other kind when there is no match", "[variant]") {
    using Floating = std::variant<double, std::string>;
    CHECK(std::get<double>(JsonConvert::DeserializeObject<Floating>("3")) == 3);
    using Integral = std::variant<int, std::string>;
    CHECK(std::get<int>(JsonConvert::DeserializeObject<Integral>("3")) == 3);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Integral>("3.5"), JsonException);
    using Enumerated = std::variant<Mode, std::vector<Mode>>;
    CHECK(std::get<Mode>(JsonConvert::DeserializeObject<Enumerated>("1")) == Mode::On);
}

TEST_CASE("values no alternative takes are errors", "[variant]") {
    using Small = std::variant<int, std::string>;
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Small>("true"),
                      StartsWith("Error converting value True to type 'std::variant<int, std::string>'."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Small>("null"),
                      StartsWith("Error converting value {null} to type 'std::variant<int, std::string>'."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Small>("[1]"),
                      StartsWith("Cannot deserialize the current JSON array into type 'std::variant<int, "
                                 "std::string>' because none of its alternatives is read from a JSON array."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Small>("{}"),
                      StartsWith("Cannot deserialize the current JSON object into type"));
}

TEST_CASE("variant members", "[variant]") {
    const Shape shape{.Id = std::string("a"), .Extra = Circle{1}, .Size = std::variant<double, std::vector<double>>{2.5}};
    CHECK(JsonConvert::SerializeObject(shape) == R"({"Id":"a","Extra":{"Radius":1.0},"Size":2.5})");
    const auto read = JsonConvert::DeserializeObject<Shape>(R"({"Id":5,"Extra":null,"Size":[1,2]})");
    CHECK(std::get<int>(read.Id) == 5);
    CHECK(read.Extra.index() == 0);
    REQUIRE(read.Size);
    CHECK(std::get<std::vector<double>>(*read.Size).size() == 2);
    CHECK(JsonConvert::DeserializeObject<Shape>(R"({"Size":null})").Size == std::nullopt);
    // std::monostate counts as null.
    CHECK(JsonConvert::SerializeObject(Shape{}, JsonSerializerSettings{.NullValueHandling = NullValueHandling::Ignore}) ==
          R"({"Id":0})");
}

TEST_CASE("variants in containers", "[variant]") {
    using Item = std::variant<int, std::string>;
    const auto items = JsonConvert::DeserializeObject<std::vector<Item>>(R"([1,"two",3])");
    REQUIRE(items.size() == 3);
    CHECK(std::get<std::string>(items[1]) == "two");
    CHECK(JsonConvert::SerializeObject(items) == R"([1,"two",3])");
    const auto map = JsonConvert::DeserializeObject<std::map<std::string, Item>>(R"({"a":"x","b":2})");
    CHECK(std::get<int>(map.at("b")) == 2);
}
