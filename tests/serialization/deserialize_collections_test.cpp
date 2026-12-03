// M3.5: deserializing sequences, maps and tuples.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <array>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Product {
    std::string Name;
    std::vector<std::string> Sizes;
};

struct WithDefaults {
    std::vector<int> List = {1, 2};
    std::map<std::string, int> Map = {{"a", 1}, {"b", 2}};
    std::array<int, 2> Fixed = {7, 8};
    std::optional<Product> Existing = Product{.Name = "kept", .Sizes = {}};
    std::unique_ptr<Product> Pointer = std::make_unique<Product>(Product{.Name = "kept", .Sizes = {}});
};

enum class Color { Red, Green };

struct WithCArray {
    int Values[3] = {};
};

} // namespace

TEST_CASE("sequences", "[deserialize][collections]") {
    CHECK(JsonConvert::DeserializeObject<std::vector<int>>("[1,2,3]") == std::vector<int>{1, 2, 3});
    CHECK(JsonConvert::DeserializeObject<std::vector<int>>("[]").empty());
    CHECK(JsonConvert::DeserializeObject<std::list<std::string>>(R"(["a","b"])") == std::list<std::string>{"a", "b"});
    CHECK(JsonConvert::DeserializeObject<std::deque<double>>("[1,2.5]") == std::deque<double>{1.0, 2.5});
    CHECK(JsonConvert::DeserializeObject<std::set<int>>("[3,1,3,2]") == std::set<int>{1, 2, 3});
    CHECK(JsonConvert::DeserializeObject<std::unordered_set<std::string>>(R"(["x","y"])") ==
          std::unordered_set<std::string>{"x", "y"});
    CHECK(JsonConvert::DeserializeObject<std::vector<bool>>("[true,false]") == std::vector<bool>{true, false});
    CHECK(JsonConvert::DeserializeObject<std::vector<std::vector<int>>>("[[1],[],[2,3]]") ==
          std::vector<std::vector<int>>{{1}, {}, {2, 3}});
    CHECK(JsonConvert::DeserializeObject<std::vector<std::optional<int>>>("[1,null]") ==
          std::vector<std::optional<int>>{1, std::nullopt});
    // Elements use the typed reads.
    CHECK(JsonConvert::DeserializeObject<std::vector<int>>(R"(["4",5])") == std::vector<int>{4, 5});
    CHECK(JsonConvert::DeserializeObject<std::vector<std::string>>("[1,true]") == std::vector<std::string>{"1", "true"});
}

TEST_CASE("objects in sequences", "[deserialize][collections]") {
    const auto products =
        JsonConvert::DeserializeObject<std::vector<Product>>(R"([{"Name":"A","Sizes":["S","M"]},{"Name":"B"}])");
    REQUIRE(products.size() == 2);
    CHECK(products[0].Name == "A");
    CHECK(products[0].Sizes == std::vector<std::string>{"S", "M"});
    CHECK(products[1].Name == "B");
    CHECK(products[1].Sizes.empty());
}

TEST_CASE("fixed-size arrays need exactly their length", "[deserialize][collections]") {
    CHECK(JsonConvert::DeserializeObject<std::array<int, 3>>("[1,2,3]") == std::array<int, 3>{1, 2, 3});
    CHECK_THROWS_WITH((JsonConvert::DeserializeObject<std::array<int, 2>>("[1,2,3]")),
                      StartsWith("Too many values in a JSON array for type 'std::array<int, 2>', which holds 2. "
                                 "Path '[2]'"));
    CHECK_THROWS_WITH((JsonConvert::DeserializeObject<std::array<int, 3>>("[1]")),
                      StartsWith("Too few values in a JSON array for type 'std::array<int, 3>', which holds 3: 1."));
    const auto c_array = JsonConvert::DeserializeObject<WithCArray>(R"({"Values":[4,5,6]})");
    CHECK(c_array.Values[0] == 4);
    CHECK(c_array.Values[2] == 6);
}

TEST_CASE("a sequence needs a JSON array", "[deserialize][collections]") {
    CHECK_THROWS_WITH((JsonConvert::DeserializeObject<std::vector<int>>(R"({"a":1})")),
                      StartsWith(R"(Cannot deserialize the current JSON object (e.g. {"name":"value"}) into type ')"));
    CHECK_THROWS_WITH((JsonConvert::DeserializeObject<std::vector<int>>("5")), StartsWith("Error converting value 5 to type '"));
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::vector<int>>("null")), JsonSerializationException);
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::vector<int>>("[1,")), JsonSerializationException);
}

TEST_CASE("maps", "[deserialize][collections]") {
    CHECK(JsonConvert::DeserializeObject<std::map<std::string, int>>(R"({"b":2,"a":1})") ==
          std::map<std::string, int>{{"a", 1}, {"b", 2}});
    CHECK(JsonConvert::DeserializeObject<std::map<std::string, int>>("{}").empty());
    CHECK(JsonConvert::DeserializeObject<std::unordered_map<std::string, std::vector<int>>>(R"({"k":[1,2]})") ==
          std::unordered_map<std::string, std::vector<int>>{{"k", {1, 2}}});
    CHECK(JsonConvert::DeserializeObject<std::map<std::string, std::optional<int>>>(R"({"x":null})") ==
          std::map<std::string, std::optional<int>>{{"x", std::nullopt}});
    // A repeated key keeps the last value; a multimap keeps both.
    CHECK(JsonConvert::DeserializeObject<std::map<std::string, int>>(R"({"a":1,"a":2})") ==
          std::map<std::string, int>{{"a", 2}});
    CHECK(JsonConvert::DeserializeObject<std::multimap<std::string, int>>(R"({"a":1,"a":2})").size() == 2);
}

TEST_CASE("map keys from property names", "[deserialize][collections]") {
    CHECK(JsonConvert::DeserializeObject<std::map<int, std::string>>(R"({"-1":"a","2":"b"})") ==
          std::map<int, std::string>{{-1, "a"}, {2, "b"}});
    CHECK(JsonConvert::DeserializeObject<std::map<bool, int>>(R"({"True":1,"false":0})") ==
          std::map<bool, int>{{true, 1}, {false, 0}});
    CHECK(JsonConvert::DeserializeObject<std::map<double, int>>(R"({"1.5":1,"1E+20":2})") ==
          std::map<double, int>{{1.5, 1}, {1e20, 2}});
    CHECK(JsonConvert::DeserializeObject<std::map<char, int>>(R"({"c":1})") == std::map<char, int>{{'c', 1}});
    CHECK(JsonConvert::DeserializeObject<std::map<Color, int>>(R"({"Green":1,"red":2,"7":3})") ==
          std::map<Color, int>{{Color::Green, 1}, {Color::Red, 2}, {static_cast<Color>(7), 3}});
    // Keys written by the serializer read back.
    const std::map<double, int> doubles{{0.1, 1}, {-2.0, 2}};
    CHECK(JsonConvert::DeserializeObject<std::map<double, int>>(JsonConvert::SerializeObject(doubles)) == doubles);
}

TEST_CASE("map keys that don't convert", "[deserialize][collections]") {
    CHECK_THROWS_WITH((JsonConvert::DeserializeObject<std::map<int, int>>(R"({"x":1})")),
                      StartsWith("Could not convert string 'x' to dictionary key type 'int'. Path 'x'"));
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::map<int, int>>(R"({"":1})")), JsonSerializationException);
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::map<bool, int>>(R"({"yes":1})")), JsonSerializationException);
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::map<char, int>>(R"({"ab":1})")), JsonSerializationException);
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::map<Color, int>>(R"({"Blue":1})")), JsonSerializationException);
}

TEST_CASE("a map needs a JSON object", "[deserialize][collections]") {
    CHECK_THROWS_WITH((JsonConvert::DeserializeObject<std::map<std::string, int>>("[1]")),
                      StartsWith("Cannot deserialize the current JSON array (e.g. [1,2,3]) into type '"));
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::map<std::string, int>>("1")), JsonSerializationException);
}

TEST_CASE("tuples from Item properties", "[deserialize][collections]") {
    CHECK(JsonConvert::DeserializeObject<std::pair<int, std::string>>(R"({"Item1":500,"Item2":"x"})") ==
          std::pair<int, std::string>{500, "x"});
    CHECK(JsonConvert::DeserializeObject<std::tuple<int, bool, double>>(R"({"item3":2.5,"Item1":1,"Item2":true})") ==
          std::tuple<int, bool, double>{1, true, 2.5});
    // Other properties are skipped.
    CHECK(JsonConvert::DeserializeObject<std::pair<int, int>>(R"({"Item0":1,"Item3":2,"Itemx":3,"Rest":[1],"Item1":4})") ==
          std::pair<int, int>{4, 0});
    const std::tuple<int, std::string, std::vector<int>> original{1, "a", {2, 3}};
    CHECK(JsonConvert::DeserializeObject<std::remove_cvref_t<decltype(original)>>(JsonConvert::SerializeObject(original)) == original);
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::pair<int, int>>("[1,2]")), JsonSerializationException);
}

TEST_CASE("existing values are reused", "[deserialize][collections]") {
    const auto value = JsonConvert::DeserializeObject<WithDefaults>(
        R"({"List":[3],"Map":{"b":20,"c":3},"Fixed":[9,10],"Existing":{"Sizes":["S"]},"Pointer":{"Sizes":["M"]}})");
    // Growable collections get the new elements added.
    CHECK(value.List == std::vector<int>{1, 2, 3});
    CHECK(value.Map == std::map<std::string, int>{{"a", 1}, {"b", 20}, {"c", 3}});
    CHECK(value.Fixed == std::array<int, 2>{9, 10});
    // Objects that are already there are filled in.
    REQUIRE(value.Existing);
    CHECK(value.Existing->Name == "kept");
    CHECK(value.Existing->Sizes == std::vector<std::string>{"S"});
    REQUIRE(value.Pointer);
    CHECK(value.Pointer->Name == "kept");
    CHECK(value.Pointer->Sizes == std::vector<std::string>{"M"});
}

TEST_CASE("round trips through containers", "[deserialize][collections]") {
    const std::map<std::string, std::vector<std::pair<int, std::string>>> original{
        {"one", {{1, "a"}}}, {"two", {{2, "b"}, {3, "c"}}}};
    CHECK(JsonConvert::DeserializeObject<std::remove_cvref_t<decltype(original)>>(JsonConvert::SerializeObject(original)) == original);
}
