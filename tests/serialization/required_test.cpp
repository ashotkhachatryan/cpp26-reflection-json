// M4.6: Required, JsonRequired, ItemRequired and MissingMemberHandling.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <optional>
#include <string>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Person {
    [[=JsonProperty{.Required = Required::Always}]] std::optional<std::string> Name{};
    [[=JsonProperty{.Required = Required::AllowNull}]] std::optional<int> Age{};
    [[=JsonProperty{.Required = Required::DisallowNull}]] std::optional<std::string> Email{};
    [[=JsonProperty{.Required = Required::Default}]] std::optional<int> Height{};
};

struct Marked {
    [[=JsonRequired{}]] int Id = 0;
};

struct [[=JsonObject{.ItemRequired = Required::Always}]] AllRequired {
    int A = 0;
    [[=JsonProperty{.Required = Required::Default}]] int B = 0;
};

struct [[=JsonObject{.MissingMemberHandling = MissingMemberHandling::Error}]] Strict {
    int A = 0;
};

struct [[=JsonObject{.MissingMemberHandling = MissingMemberHandling::Ignore}]] Lenient {
    int A = 0;
};

struct Plain {
    int A = 0;
};

struct Outer {
    Person Inner{};
};

struct ErrorWithPopulate {
    [[=JsonProperty{.Required = Required::Always,
                    .DefaultValueHandling = DefaultValueHandling::Populate}]] int A = 0;
};

const JsonSerializerSettings error_on_missing{.MissingMemberHandling = MissingMemberHandling::Error};

} // namespace

TEST_CASE("a required property must be in the JSON", "[required]") {
    CHECK_NOTHROW(JsonConvert::DeserializeObject<Person>(R"({"Name":"a","Age":null})"));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Person>(R"({"Age":1})"),
                      "Required property 'Name' not found in JSON. Path '', line 1, position 9.");
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Person>(R"({"Name":"a"})"),
                      "Required property 'Age' not found in JSON. Path '', line 1, position 12.");
    // DisallowNull and Default may be missing.
    const auto person = JsonConvert::DeserializeObject<Person>(R"({"Name":"a","Age":2})");
    CHECK(!person.Email);
    CHECK(!person.Height);
}

TEST_CASE("which properties may be null", "[required]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Person>(R"({"Name":null,"Age":1})"),
                      "Required property 'Name' expects a value but got null. Path '', line 1, position 21.");
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Person>(R"({"Name":"a","Age":1,"Email":null})"),
                      "Property 'Email' expects a non-null value. Path '', line 1, position 33.");
    CHECK_NOTHROW(JsonConvert::DeserializeObject<Person>(R"({"Name":"a","Age":null,"Height":null})"));
    // Ignoring null doesn't make a null acceptable.
    CHECK_THROWS_WITH(
        JsonConvert::DeserializeObject<Person>(R"({"Name":null,"Age":1})",
                                               JsonSerializerSettings{.NullValueHandling = NullValueHandling::Ignore}),
        StartsWith("Required property 'Name' expects a value but got null."));
}

TEST_CASE("the error is reported where the object ends", "[required]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Outer>(R"({"Inner":{"Age":1}})"),
                      "Required property 'Name' not found in JSON. Path 'Inner', line 1, position 18.");
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<std::vector<Person>>(R"([{"Name":"a","Age":1},{}])"),
                      "Required property 'Name' not found in JSON. Path '[1]', line 1, position 24.");
}

TEST_CASE("JsonRequired means Always", "[required]") {
    CHECK(JsonConvert::DeserializeObject<Marked>(R"({"Id":3})").Id == 3);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Marked>("{}"), StartsWith("Required property 'Id' not found"));
}

TEST_CASE("ItemRequired applies to members without their own setting", "[required]") {
    CHECK_NOTHROW(JsonConvert::DeserializeObject<AllRequired>(R"({"A":1})"));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<AllRequired>(R"({"B":1})"),
                      StartsWith("Required property 'A' not found"));
}

TEST_CASE("PopulateObject checks required properties too", "[required]") {
    Marked marked;
    CHECK_THROWS_WITH(JsonConvert::PopulateObject("{}", marked), StartsWith("Required property 'Id' not found"));
    // A missing required property is an error even with Populate.
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<ErrorWithPopulate>("{}"),
                      StartsWith("Required property 'A' not found"));
}

TEST_CASE("writing null into a property that requires a value", "[required]") {
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(Person{}),
                      "Cannot write a null value for property 'Name'. Property requires a value. Path ''.");
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(Outer{.Inner = {.Name = "a", .Email = std::nullopt}}),
                      "Cannot write a null value for property 'Email'. Property requires a non-null value. "
                      "Path 'Inner'.");
    // AllowNull and Default write null.
    CHECK(JsonConvert::SerializeObject(Person{.Name = "a", .Email = "e"}) ==
          R"({"Name":"a","Age":null,"Email":"e","Height":null})");
    // A null left out by NullValueHandling.Ignore isn't written, so it isn't an error.
    CHECK(JsonConvert::SerializeObject(Person{}, JsonSerializerSettings{.NullValueHandling = NullValueHandling::Ignore}) ==
          "{}");
}

TEST_CASE("MissingMemberHandling", "[required]") {
    CHECK(JsonConvert::DeserializeObject<Plain>(R"({"A":1,"B":2})").A == 1);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Plain>(R"({"A":1,"B":2})", error_on_missing),
                      "Could not find member 'B' on object of type 'Plain'. Path 'B', line 1, position 11.");
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Strict>(R"({"B":2})"), JsonSerializationException);
    CHECK(JsonConvert::DeserializeObject<Lenient>(R"({"A":1,"B":2})", error_on_missing).A == 1);
    // A name that matches ignoring case is not missing.
    CHECK(JsonConvert::DeserializeObject<Plain>(R"({"a":4})", error_on_missing).A == 4);

    JsonSerializer serializer;
    CHECK(serializer.MissingMemberHandling() == MissingMemberHandling::Ignore);
    serializer.MissingMemberHandling(MissingMemberHandling::Error);
    CHECK(serializer.MissingMemberHandling() == MissingMemberHandling::Error);
    CHECK(JsonSerializer::Create(error_on_missing).MissingMemberHandling() == MissingMemberHandling::Error);
}
