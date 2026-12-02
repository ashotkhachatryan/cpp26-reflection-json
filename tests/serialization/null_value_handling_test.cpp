// M4.4: NullValueHandling, for the whole call, per class and per member.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Movie {
    std::string Name{};
    std::optional<std::string> Description{};
    std::unique_ptr<int> Rating{};
    std::shared_ptr<std::string> Director{};
    std::vector<std::optional<int>> Scores{};
    std::map<std::string, std::optional<int>> Awards{};
};

struct Cinema {
    std::optional<std::string> Address{};
    Movie Showing{};
};

struct PerMember {
    [[=JsonProperty{.NullValueHandling = NullValueHandling::Ignore}]] std::optional<int> Skipped{};
    [[=JsonProperty{.NullValueHandling = NullValueHandling::Include}]] std::optional<int> Kept{};
    std::optional<int> Plain{};
};

struct [[=JsonObject{.ItemNullValueHandling = NullValueHandling::Ignore}]] IgnoringClass {
    std::optional<int> A{};
    [[=JsonProperty{.NullValueHandling = NullValueHandling::Include}]] std::optional<int> B{};
};

struct [[=JsonObject{.ItemNullValueHandling = NullValueHandling::Include}]] IncludingClass {
    std::optional<int> A{};
};

struct Counter {
    int Count = 5;
    std::optional<int> Limit = 9;
    std::string Label = "x";
};

const JsonSerializerSettings ignore{.NullValueHandling = NullValueHandling::Ignore};
const JsonSerializerSettings include{.NullValueHandling = NullValueHandling::Include};

} // namespace

TEST_CASE("null values are written by default", "[null_value_handling]") {
    const Movie movie{.Name = "Up"};
    const std::string expected =
        R"({"Name":"Up","Description":null,"Rating":null,"Director":null,"Scores":[],"Awards":{}})";
    CHECK(JsonConvert::SerializeObject(movie) == expected);
    CHECK(JsonConvert::SerializeObject(movie, include) == expected);
    CHECK(JsonSerializer().NullValueHandling() == NullValueHandling::Include);
}

TEST_CASE("Ignore leaves out properties whose value is null", "[null_value_handling]") {
    Movie movie{.Name = "Up"};
    CHECK(JsonConvert::SerializeObject(movie, ignore) == R"({"Name":"Up","Scores":[],"Awards":{}})");
    movie.Rating = std::make_unique<int>(8);
    movie.Description = "";
    CHECK(JsonConvert::SerializeObject(movie, ignore) ==
          R"({"Name":"Up","Description":"","Rating":8,"Scores":[],"Awards":{}})");
}

TEST_CASE("Ignore keeps nulls inside collections and maps", "[null_value_handling]") {
    const Movie movie{.Name = "Up", .Scores = {1, std::nullopt}, .Awards = {{"Oscar", std::nullopt}}};
    CHECK(JsonConvert::SerializeObject(movie, ignore) ==
          R"({"Name":"Up","Scores":[1,null],"Awards":{"Oscar":null}})");
}

TEST_CASE("Ignore applies to nested objects", "[null_value_handling]") {
    const Cinema cinema{.Showing = {.Name = "Up"}};
    CHECK(JsonConvert::SerializeObject(cinema, ignore) == R"({"Showing":{"Name":"Up","Scores":[],"Awards":{}}})");
}

TEST_CASE("JsonSerializer NullValueHandling", "[null_value_handling]") {
    JsonSerializer serializer;
    serializer.NullValueHandling(NullValueHandling::Ignore);
    CHECK(serializer.NullValueHandling() == NullValueHandling::Ignore);
    std::string out;
    JsonTextWriter writer(out);
    serializer.Serialize(writer, PerMember{});
    writer.Close();
    CHECK(out == R"({"Kept":null})");
    CHECK(JsonSerializer::Create(ignore).NullValueHandling() == NullValueHandling::Ignore);
}

TEST_CASE("a member's setting wins over the call's", "[null_value_handling]") {
    CHECK(JsonConvert::SerializeObject(PerMember{}) == R"({"Kept":null,"Plain":null})");
    CHECK(JsonConvert::SerializeObject(PerMember{}, ignore) == R"({"Kept":null})");
    CHECK(JsonConvert::SerializeObject(PerMember{.Skipped = 1}) == R"({"Skipped":1,"Kept":null,"Plain":null})");
}

TEST_CASE("a class's ItemNullValueHandling sits between the member's and the call's", "[null_value_handling]") {
    CHECK(JsonConvert::SerializeObject(IgnoringClass{}) == R"({"B":null})");
    CHECK(JsonConvert::SerializeObject(IgnoringClass{}, include) == R"({"B":null})");
    CHECK(JsonConvert::SerializeObject(IncludingClass{}, ignore) == R"({"A":null})");
}

TEST_CASE("DefaultSettings can set NullValueHandling", "[null_value_handling]") {
    JsonConvert::DefaultSettings([] { return JsonSerializerSettings{.NullValueHandling = NullValueHandling::Ignore}; });
    const std::string ignored = JsonConvert::SerializeObject(PerMember{});
    const std::string included = JsonConvert::SerializeObject(PerMember{}, include);
    JsonConvert::DefaultSettings(nullptr);
    CHECK(ignored == R"({"Kept":null})");
    CHECK(included == R"({"Kept":null,"Plain":null})");
}

TEST_CASE("reading null with Ignore leaves the member as it is", "[null_value_handling]") {
    // Without Ignore, null can't go into an int.
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Counter>(R"({"Count":null})"),
                      StartsWith("Error converting value {null} to type 'int'."));

    const auto read = JsonConvert::DeserializeObject<Counter>(R"({"Count":null,"Limit":null,"Label":null})", ignore);
    CHECK(read.Count == 5);
    CHECK(read.Limit == 9);
    CHECK(read.Label == "x");

    // With Include, null empties a nullable member.
    Counter counter;
    JsonConvert::PopulateObject(R"({"Limit":null})", counter);
    CHECK(!counter.Limit);
    counter.Limit = 3;
    JsonConvert::PopulateObject(R"({"Limit":null,"Count":1})", counter, ignore);
    CHECK(counter.Limit == 3);
    CHECK(counter.Count == 1);
}

TEST_CASE("reading follows the member's and the class's settings", "[null_value_handling]") {
    PerMember per{.Skipped = 1, .Kept = 2, .Plain = 3};
    JsonConvert::PopulateObject(R"({"Skipped":null,"Kept":null,"Plain":null})", per);
    CHECK(per.Skipped == 1);
    CHECK(!per.Kept);
    CHECK(!per.Plain);

    IgnoringClass ignoring{.A = 1, .B = 2};
    JsonConvert::PopulateObject(R"({"A":null,"B":null})", ignoring);
    CHECK(ignoring.A == 1);
    CHECK(!ignoring.B);
}

TEST_CASE("Ignore doesn't skip nulls in collections when reading", "[null_value_handling]") {
    const auto movie = JsonConvert::DeserializeObject<Movie>(R"({"Scores":[null,1],"Awards":{"a":null}})", ignore);
    REQUIRE(movie.Scores.size() == 2);
    CHECK(!movie.Scores[0]);
    CHECK(movie.Awards.contains("a"));
}
