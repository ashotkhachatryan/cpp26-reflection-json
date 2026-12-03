// M9.2: members written only when the class says so.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>

using namespace reflect_json;

namespace {

struct Person {
    std::string Name;
    int Salary = 0;
    [[=JsonProperty{.PropertyName = str("note"), .Required = Required::Always}]] std::optional<int> Note;

    [[=JsonIgnore{}]] bool show_salary = false;

    bool ShouldSerializeSalary() const { return show_salary; }
    bool ShouldSerializeNote() const { return Note.has_value(); }
    // Not conditions: they take an argument, or don't return bool.
    bool ShouldSerializeName(int) const { return false; }
    int ShouldSerializeName() const { return 0; }
};

struct Manager : Person {
    int Reports = 0;
    bool ShouldSerializeReports() const { return Reports != 0; }
    bool ShouldSerializeSalary() const { return true; }
};

struct Update {
    int Count = 0;
    [[=JsonIgnore{}]] bool CountSpecified = false;
    std::optional<std::string> Text;
    [[=JsonIgnore{}]] bool TextSpecified = false;
    // Not a condition: not a bool.
    int Other = 0;
    [[=JsonIgnore{}]] int OtherSpecified = 0;
};

class Hidden {
public:
    int A = 1;

private:
    bool ShouldSerializeA() const { return false; }
};

struct Built {
    explicit Built(int a) : A(a) {}
    int A;
    int B = 0;
    int C = 0;
    [[=JsonIgnore{}]] bool ASpecified = false;
    [[=JsonIgnore{}]] bool BSpecified = false;
    [[=JsonIgnore{}]] bool CSpecified = false;
};

} // namespace

TEST_CASE("a ShouldSerialize method decides whether its member is written", "[conditional]") {
    Person person{.Name = "A", .Salary = 5, .Note = {}};
    CHECK(JsonConvert::SerializeObject(person) == R"({"Name":"A"})");
    person.show_salary = true;
    person.Note = 1;
    CHECK(JsonConvert::SerializeObject(person) == R"({"Name":"A","Salary":5,"note":1})");
    // Reading isn't affected.
    CHECK(JsonConvert::DeserializeObject<Person>(R"({"Salary":7,"note":1})").Salary == 7);
}

TEST_CASE("a derived class's ShouldSerialize method wins", "[conditional]") {
    Manager manager;
    CHECK(JsonConvert::SerializeObject(manager) == R"({"Name":"","Salary":0})");
    manager.Reports = 2;
    CHECK(JsonConvert::SerializeObject(manager) == R"({"Name":"","Salary":0,"Reports":2})");
}

TEST_CASE("a Specified flag decides whether its member is written", "[conditional]") {
    Update update;
    CHECK(JsonConvert::SerializeObject(update) == R"({"Other":0})");
    update.CountSpecified = true;
    update.TextSpecified = true;
    CHECK(JsonConvert::SerializeObject(update) == R"({"Count":0,"Text":null,"Other":0})");
}

TEST_CASE("a Specified flag is set when its member is read", "[conditional]") {
    const auto update = JsonConvert::DeserializeObject<Update>(R"({"Text":null})");
    CHECK_FALSE(update.CountSpecified);
    CHECK(update.TextSpecified);
    const auto built = JsonConvert::DeserializeObject<Built>(R"({"A":1,"C":2})");
    CHECK(built.ASpecified);
    CHECK_FALSE(built.BSpecified);
    CHECK(built.CSpecified);
}

TEST_CASE("private methods aren't conditions", "[conditional]") {
    CHECK(JsonConvert::SerializeObject(Hidden{}) == R"({"A":1})");
}
