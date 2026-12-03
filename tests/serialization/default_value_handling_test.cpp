// M4.5: DefaultValueHandling and DefaultValue.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <memory>
#include <string>
#include <vector>

using namespace reflect_json;

namespace {

struct NoEquality {
    int A = 0;
};

struct Widget {
    int Count = 7;
    std::string Label = "x";
    std::vector<int> Sizes{};
    std::optional<int> Limit{};
    [[=DefaultValue{5}]] int Five = 5;
    [[=DefaultValue{str("none")}]] std::string Note = "none";
    NoEquality Plain{};
};

struct PerMember {
    [[=JsonProperty{.DefaultValueHandling = DefaultValueHandling::Ignore}]] int Skipped = 0;
    [[=JsonProperty{.DefaultValueHandling = DefaultValueHandling::Include}]] int Kept = 0;
};

const JsonSerializerSettings ignore{.DefaultValueHandling = DefaultValueHandling::Ignore};
const JsonSerializerSettings populate{.DefaultValueHandling = DefaultValueHandling::Populate};
const JsonSerializerSettings both{.DefaultValueHandling = DefaultValueHandling::IgnoreAndPopulate};

} // namespace

TEST_CASE("Ignore leaves out members equal to their default", "[default_value_handling]") {
    const Widget defaults{.Count = 0, .Label = ""};
    CHECK(JsonConvert::SerializeObject(defaults, ignore) == R"({"Plain":{}})");
    const Widget changed{.Count = 1, .Label = "a", .Sizes = {1}, .Limit = 0, .Five = 0, .Note = "n"};
    CHECK(JsonConvert::SerializeObject(changed, ignore) ==
          R"({"Count":1,"Label":"a","Sizes":[1],"Limit":0,"Five":0,"Note":"n","Plain":{}})");
    CHECK(JsonConvert::SerializeObject(Widget{}) ==
          R"({"Count":7,"Label":"x","Sizes":[],"Limit":null,"Five":5,"Note":"none","Plain":{"A":0}})");
}

TEST_CASE("a member's DefaultValueHandling wins", "[default_value_handling]") {
    CHECK(JsonConvert::SerializeObject(PerMember{}) == R"({"Kept":0})");
    CHECK(JsonConvert::SerializeObject(PerMember{}, ignore) == R"({"Kept":0})");
    JsonSerializer serializer;
    serializer.DefaultValueHandling(DefaultValueHandling::Populate);
    CHECK(serializer.DefaultValueHandling() == DefaultValueHandling::Populate);
    CHECK(JsonSerializer::Create(both).DefaultValueHandling() == DefaultValueHandling::IgnoreAndPopulate);
}

TEST_CASE("Populate sets missing members to their default", "[default_value_handling]") {
    const auto read = JsonConvert::DeserializeObject<Widget>(R"({"Label":"y"})", populate);
    CHECK(read.Count == 0);
    CHECK(read.Label == "y");
    CHECK(read.Five == 5);
    CHECK(read.Note == "none");
    Widget widget{.Count = 3, .Sizes = {1}, .Limit = 2, .Five = 9};
    JsonConvert::PopulateObject("{}", widget, both);
    CHECK(widget.Count == 0);
    CHECK(widget.Sizes.empty());
    CHECK(!widget.Limit);
    CHECK(widget.Five == 5);
    // Without Populate, missing members keep their value.
    CHECK(JsonConvert::DeserializeObject<Widget>("{}").Count == 7);
}

TEST_CASE("reading with Ignore skips values equal to the default", "[default_value_handling]") {
    const auto read = JsonConvert::DeserializeObject<Widget>(R"({"Count":0,"Label":"","Five":5,"Note":"z"})", ignore);
    CHECK(read.Count == 7);
    CHECK(read.Label == "x");
    CHECK(read.Note == "z");
    CHECK(JsonConvert::DeserializeObject<Widget>(R"({"Count":1})", ignore).Count == 1);
    // IgnoreAndPopulate reads every value.
    CHECK(JsonConvert::DeserializeObject<Widget>(R"({"Count":0})", both).Count == 0);
}

namespace {

struct MoveOnly {
    std::vector<std::unique_ptr<int>> List;
    int Grid[2][2] = {{1, 2}, {3, 4}};
};

} // namespace

TEST_CASE("members that can't be copied get their default", "[default_value]") {
    MoveOnly value;
    value.List.push_back(std::make_unique<int>(1));
    JsonConvert::PopulateObject("{}", value, populate);
    CHECK(value.List.empty());
    CHECK(value.Grid[1][1] == 0);
    CHECK(*JsonConvert::DeserializeObject<MoveOnly>(R"({"List":[5]})").List.at(0) == 5);
}
