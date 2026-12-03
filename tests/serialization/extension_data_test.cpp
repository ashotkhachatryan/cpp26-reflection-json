// M9.3: JSON properties without a member, kept in a map.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

using namespace reflect_json;

namespace {

using tokens = std::map<std::string, std::unique_ptr<JToken>>;

struct Item {
    int A = 0;
    [[=JsonIgnore{}]] int Hidden = 0;
    [[=JsonExtensionData{}]] tokens Rest;
    int B = 0;
};

struct WriteOnly {
    [[=JsonExtensionData{.ReadData = false}]] std::map<std::string, int> Rest;
};

struct ReadOnly {
    [[=JsonExtensionData{.WriteData = false}]] std::unordered_map<std::string, int> Rest;
};

struct ConstData {
    [[=JsonExtensionData{.ReadData = false}]] const std::map<std::string, int> Rest{{"x", 1}};
};

class Private {
public:
    const std::map<std::string, int>& rest() const { return rest_; }

private:
    [[=JsonExtensionData{}]] std::map<std::string, int> rest_;
};

struct Derived : Private {
    int C = 0;
};

struct Overriding : Private {
    [[=JsonExtensionData{}]] std::map<std::string, int> Own;
};

struct Built {
    explicit Built(int a) : A(a) {}
    int A;
    int B = 0;
    [[=JsonExtensionData{}]] tokens Rest;
};

struct Camel {
    [[=JsonExtensionData{}]] std::map<std::string, int> Rest;
};

struct [[=JsonObject{.NamingStrategy =
                         std::meta::reflect_constant(CamelCaseNamingStrategy{.ProcessExtensionDataNames = true})}]] Renamed {
    [[=JsonExtensionData{}]] std::map<std::string, int> Rest;
};

} // namespace

TEST_CASE("properties without a member are kept and written back", "[extension_data]") {
    const auto item = JsonConvert::DeserializeObject<Item>(R"({"X":[1,{"y":null}],"a":1,"Z":null,"B":2,"Hidden":5})");
    CHECK(item.A == 1);
    CHECK(item.B == 2);
    CHECK(item.Hidden == 0);
    CHECK(item.Rest.size() == 3);
    CHECK(JsonConvert::SerializeObject(item) == R"({"A":1,"B":2,"Hidden":5,"X":[1,{"y":null}],"Z":null})");
}

TEST_CASE("a repeated extension property keeps the last value", "[extension_data]") {
    CHECK(JsonConvert::DeserializeObject<Private>(R"({"x":1,"x":2})").rest() == std::map<std::string, int>{{"x", 2}});
}

TEST_CASE("populating adds to extension data", "[extension_data]") {
    Camel value{{{"a", 1}, {"b", 2}}};
    JsonConvert::PopulateObject(R"({"b":3,"c":4})", value);
    CHECK(value.Rest == std::map<std::string, int>{{"a", 1}, {"b", 3}, {"c", 4}});
}

TEST_CASE("extension data can be only written or only read", "[extension_data]") {
    CHECK(JsonConvert::DeserializeObject<WriteOnly>(R"({"x":1})").Rest.empty());
    CHECK(JsonConvert::SerializeObject(WriteOnly{{{"x", 1}}}) == R"({"x":1})");
    CHECK(JsonConvert::DeserializeObject<ReadOnly>(R"({"x":1})").Rest.at("x") == 1);
    CHECK(JsonConvert::SerializeObject(ReadOnly{{{"x", 1}}}) == "{}");
    CHECK(JsonConvert::SerializeObject(ConstData{}) == R"({"x":1})");
}

TEST_CASE("extension data can be private or in a base class", "[extension_data]") {
    const auto derived = JsonConvert::DeserializeObject<Derived>(R"({"x":1,"C":2})");
    CHECK(derived.rest().at("x") == 1);
    CHECK(JsonConvert::SerializeObject(derived) == R"({"C":2,"x":1})");
    const auto overriding = JsonConvert::DeserializeObject<Overriding>(R"({"x":1})");
    CHECK(overriding.rest().empty());
    CHECK(overriding.Own.at("x") == 1);
}

TEST_CASE("extension data is read after a constructor", "[extension_data]") {
    const std::string json = R"({"A":1,"B":2,"x":{"y":[]},"z":null})";
    CHECK(JsonConvert::SerializeObject(JsonConvert::DeserializeObject<Built>(json)) == json);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Built>(R"({"x":)"), JsonException);
}

TEST_CASE("extension data names are renamed only when asked", "[extension_data]") {
    CHECK(JsonConvert::SerializeObject(Camel{{{"Abc", 1}}}) == R"({"Abc":1})");
    CHECK(JsonConvert::SerializeObject(Renamed{{{"Abc", 1}}}) == R"({"abc":1})");
}

TEST_CASE("errors in extension data are reported", "[extension_data]") {
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Item>(R"({"x":)"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Private>(R"({"x":"y"})"), JsonException);
    JsonSerializerSettings settings;
    settings.MissingMemberHandling = MissingMemberHandling::Error;
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Item>(R"({"x":1})", settings), JsonSerializationException);
}
