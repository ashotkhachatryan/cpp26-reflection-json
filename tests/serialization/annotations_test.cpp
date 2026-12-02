// M4.1: annotations on members and classes.
#include <reflect_json/json_convert.hpp>
#include <reflect_json/serialization/annotations.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

using namespace reflect_json;

namespace {

struct Address {
    [[=JsonProperty{.PropertyName = str("City")}]] std::string city;
    std::string zip;
};

struct Account {
    std::string name;
    [[=JsonIgnore{}]] std::string password = "secret";
    [[=JsonProperty{.PropertyName = str("full name")}]] std::string full;
};

struct Settings {
    [[=JsonProperty{.Required = Required::Always, .Order = 2}]] int a = 0;
    [[=JsonProperty{.NullValueHandling = NullValueHandling::Ignore,
                    .DefaultValueHandling = DefaultValueHandling::Populate,
                    .ObjectCreationHandling = ObjectCreationHandling::Replace}]] int b = 0;
    [[=JsonRequired{}]] int c = 0;
    [[=DefaultValue{5}]] int d = 5;
    [[=DefaultValue{str("none")}]] std::string e;
    int plain = 0;
};

struct CamelCaseLike {};

struct [[=JsonObject{.MemberSerialization = MemberSerialization::OptIn, .NamingStrategy = ^^CamelCaseLike,
                     .ItemRequired = Required::AllowNull}]] Tagged {
    int x = 0;
};

// Two members may swap names.
struct Swapped {
    [[=JsonProperty{.PropertyName = str("b")}]] int a = 1;
    [[=JsonProperty{.PropertyName = str("a")}]] int b = 2;
};

} // namespace

TEST_CASE("str gives a string static storage", "[annotations]") {
    constexpr const char* text = str("hello");
    STATIC_REQUIRE(std::string_view(text) == "hello");
}

TEST_CASE("PropertyName renames a member both ways", "[annotations]") {
    const Address address{.city = "London", .zip = "N1"};
    CHECK(JsonConvert::SerializeObject(address) == R"({"City":"London","zip":"N1"})");
    const auto read = JsonConvert::DeserializeObject<Address>(R"({"City":"Paris","zip":"75"})");
    CHECK(read.city == "Paris");
    // The renamed name also matches ignoring case; the member's own name doesn't.
    CHECK(JsonConvert::DeserializeObject<Address>(R"({"CITY":"Rome"})").city == "Rome");
    CHECK(JsonConvert::DeserializeObject<Address>(R"({"city":"Rome"})").city == "Rome");
    CHECK(JsonConvert::DeserializeObject<Swapped>(R"({"a":10,"b":20})").a == 20);
    CHECK(JsonConvert::SerializeObject(Swapped{}) == R"({"b":1,"a":2})");
}

TEST_CASE("JsonIgnore leaves a member out both ways", "[annotations]") {
    const Account account{.name = "ada", .password = "hunter2", .full = "Ada Lovelace"};
    CHECK(JsonConvert::SerializeObject(account) == R"({"name":"ada","full name":"Ada Lovelace"})");
    const auto read = JsonConvert::DeserializeObject<Account>(R"({"name":"x","password":"ignored"})");
    CHECK(read.name == "x");
    CHECK(read.password == "secret");
}

TEST_CASE("JsonProperty settings can be read back", "[annotations]") {
    constexpr JsonProperty a = detail::json_property_of(^^Settings::a);
    STATIC_REQUIRE(!a.PropertyName.has_value);
    STATIC_REQUIRE(a.Required.has_value);
    STATIC_REQUIRE(a.Required.value == Required::Always);
    STATIC_REQUIRE(a.Order.value_or(0) == 2);
    STATIC_REQUIRE(!a.NullValueHandling.has_value);

    constexpr JsonProperty b = detail::json_property_of(^^Settings::b);
    STATIC_REQUIRE(b.NullValueHandling.value == NullValueHandling::Ignore);
    STATIC_REQUIRE(b.DefaultValueHandling.value == DefaultValueHandling::Populate);
    STATIC_REQUIRE(b.ObjectCreationHandling.value == ObjectCreationHandling::Replace);
    STATIC_REQUIRE(!b.Required.has_value);
    STATIC_REQUIRE(b.Order.value_or(-1) == -1);

    constexpr JsonProperty plain = detail::json_property_of(^^Settings::plain);
    STATIC_REQUIRE(!plain.Required.has_value);
}

TEST_CASE("marker annotations", "[annotations]") {
    STATIC_REQUIRE(detail::is_marked_required(^^Settings::c));
    STATIC_REQUIRE(!detail::is_marked_required(^^Settings::a));
    STATIC_REQUIRE(detail::is_ignored(^^Account::password));
    STATIC_REQUIRE(!detail::is_ignored(^^Account::name));
}

TEST_CASE("DefaultValue holds a value of any type", "[annotations]") {
    constexpr auto d = [] consteval {
        return std::meta::extract<DefaultValue<int>>(std::meta::annotations_of(^^Settings::d)[0]).Value;
    }();
    STATIC_REQUIRE(d == 5);
    constexpr auto e = [] consteval {
        return std::meta::extract<DefaultValue<const char*>>(std::meta::annotations_of(^^Settings::e)[0]).Value;
    }();
    STATIC_REQUIRE(std::string_view(e) == "none");
}

TEST_CASE("JsonObject on a class", "[annotations]") {
    constexpr auto settings = [] consteval {
        return std::meta::extract<JsonObject>(std::meta::annotations_of_with_type(^^Tagged, ^^JsonObject)[0]);
    }();
    STATIC_REQUIRE(settings.MemberSerialization.value == MemberSerialization::OptIn);
    STATIC_REQUIRE(settings.ItemRequired.value == Required::AllowNull);
    constexpr bool naming_is_camel = [] consteval {
        return std::meta::extract<JsonObject>(std::meta::annotations_of_with_type(^^Tagged, ^^JsonObject)[0])
                   .NamingStrategy == ^^CamelCaseLike;
    }();
    STATIC_REQUIRE(naming_is_camel);
}

TEST_CASE("the enums keep their numbers", "[annotations]") {
    STATIC_REQUIRE(static_cast<int>(Required::DisallowNull) == 3);
    STATIC_REQUIRE(static_cast<int>(DefaultValueHandling::IgnoreAndPopulate) == 3);
    STATIC_REQUIRE(static_cast<int>(ObjectCreationHandling::Replace) == 2);
    STATIC_REQUIRE(static_cast<int>(MemberSerialization::Fields) == 2);
    STATIC_REQUIRE(static_cast<int>(NullValueHandling::Ignore) == 1);
}
