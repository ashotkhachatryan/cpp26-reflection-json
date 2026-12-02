// M4.7: property order and which members are serialized.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace reflect_json;

namespace {

struct Ordered {
    [[=JsonProperty{.Order = 2}]] int C = 3;
    int First = 0;
    [[=JsonProperty{.Order = 1}]] int B = 2;
    [[=JsonProperty{.Order = -2}]] int A = 1;
    int Second = 0;
    [[=JsonProperty{.Order = 1}]] int B2 = 4;
};

class Account {
public:
    Account() = default;
    Account(std::string name, std::string secret, int pin) : Name(std::move(name)), secret_(std::move(secret)), pin_(pin) {}

    std::string Name;
    [[nodiscard]] const std::string& secret() const { return secret_; }
    [[nodiscard]] int pin() const { return pin_; }

private:
    [[=JsonProperty{.PropertyName = str("Secret")}]] std::string secret_;
    int pin_ = 0;
};

struct [[=JsonObject{.MemberSerialization = MemberSerialization::OptIn}]] OptIn {
    [[=JsonProperty{}]] int Chosen = 1;
    [[=JsonRequired{}]] int Required = 2;
    int Left = 3;
    [[=JsonProperty{}, =JsonIgnore{}]] int IgnoredWins = 4;
};

class [[=JsonObject{.MemberSerialization = MemberSerialization::Fields}]] Fields {
public:
    Fields() = default;
    explicit Fields(int hidden) : hidden_(hidden) {}
    int Shown = 1;
    [[=JsonIgnore{}]] int Skipped = 2;
    [[nodiscard]] int hidden() const { return hidden_; }

private:
    int hidden_ = 0;
};

struct OptInBase {
    int Inherited = 5;
};

struct [[=JsonObject{.MemberSerialization = MemberSerialization::OptIn}]] OptInDerived : OptInBase {
    [[=JsonProperty{}]] int Own = 6;
};

} // namespace

TEST_CASE("Order sorts properties; members without one come first", "[member_selection]") {
    CHECK(JsonConvert::SerializeObject(Ordered{}) == R"({"A":1,"First":0,"Second":0,"B":2,"B2":4,"C":3})");
    // Order doesn't matter when reading.
    const auto read = JsonConvert::DeserializeObject<Ordered>(R"({"C":30,"A":10})");
    CHECK(read.A == 10);
    CHECK(read.C == 30);
}

TEST_CASE("a non-public member marked JsonProperty is serialized", "[member_selection]") {
    const Account account("ada", "s3cret", 1234);
    CHECK(JsonConvert::SerializeObject(account) == R"({"Name":"ada","Secret":"s3cret"})");
    const auto read = JsonConvert::DeserializeObject<Account>(R"({"Name":"bob","Secret":"x","pin_":9})");
    CHECK(read.Name == "bob");
    CHECK(read.secret() == "x");
    CHECK(read.pin() == 0);
}

TEST_CASE("OptIn serializes only marked members", "[member_selection]") {
    CHECK(JsonConvert::SerializeObject(OptIn{}) == R"({"Chosen":1,"Required":2})");
    const auto read = JsonConvert::DeserializeObject<OptIn>(R"({"Chosen":10,"Required":20,"Left":30})");
    CHECK(read.Chosen == 10);
    CHECK(read.Left == 3);
    // The class's mode covers its base members.
    CHECK(JsonConvert::SerializeObject(OptInDerived{}) == R"({"Own":6})");
}

TEST_CASE("Fields serializes every data member, public or not", "[member_selection]") {
    CHECK(JsonConvert::SerializeObject(Fields(7)) == R"({"Shown":1,"hidden_":7})");
    CHECK(JsonConvert::DeserializeObject<Fields>(R"({"hidden_":8,"Skipped":9})").hidden() == 8);
}
