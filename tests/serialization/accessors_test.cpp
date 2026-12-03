// M9.4: properties reached through methods.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace reflect_json;

namespace {

class [[=JsonObject{.Accessors = true}]] Person {
public:
    const std::string& name() const { return name_; }
    void name(std::string value) {
        if (value.empty()) {
            throw std::invalid_argument("name must not be empty");
        }
        name_ = std::move(value);
    }
    int age() const { return 2026 - year_; }
    int get_year() const { return year_; }
    void set_year(const int& value) { year_ = value; }
    const std::vector<int>& tags() const { return tags_; }
    std::vector<int>& tags() { return tags_; }
    [[=JsonIgnore{}]] bool empty() const { return false; }
    int add(int x) const { return x; }
    static int count() { return 1; }

private:
    int secret() const { return 1; }
    std::string name_ = "Ada";
    int year_ = 2000;
    std::vector<int> tags_{1};
};

class Off {
public:
    int x() const { return 1; }
    int A = 2;
};

class Marked {
public:
    [[=JsonGetter{.PropertyName = str("Score")}]] double score_value() const { return score_; }
    [[=JsonSetter{.PropertyName = str("Score")}]] void update(double value) { score_ = value; }
    [[=JsonSetter{}]] void set_password(std::string value) { password = std::move(value); }
    [[=JsonIgnore{}]] std::string password;

private:
    [[=JsonGetter{}]] int hidden() const { return 7; }
    double score_ = 1.5;
};

class [[=JsonObject{.Accessors = true}]] Options {
public:
    [[=JsonProperty{.PropertyName = str("n"), .NullValueHandling = NullValueHandling::Ignore}]]
    std::optional<int> note() const { return note_; }
    void note(std::optional<int> value) { note_ = value; }
    [[=JsonRequired{}]] int id() const { return id_; }
    void id(int value) { id_ = value; }
    bool ShouldSerializeid() const { return id_ != 99; }

private:
    std::optional<int> note_;
    int id_ = 0;
};

struct [[=JsonObject{.Accessors = true}]] Base {
    virtual ~Base() = default;
    virtual int kind() const { return 1; }
};

struct [[=JsonObject{.Accessors = true}]] Derived : Base {
    int kind() const override { return 2; }
};

class [[=JsonObject{.NamingStrategy = ^^SnakeCaseNamingStrategy, .Accessors = true}]] Built {
public:
    explicit Built(int firstValue) : first_(firstValue) {}
    int firstValue() const { return first_; }
    int second() const { return second_; }
    void second(int value) { second_ = value; }

private:
    int first_;
    int second_ = 0;
};

class [[=JsonObject{.Accessors = true}]] Overloaded {
public:
    const std::string& name() const { return name_; }
    [[=JsonSetter{}]] void name(std::string value) { name_ = std::move(value); }
    void name(const char* value) { name_ = value; }

private:
    std::string name_;
};

} // namespace

TEST_CASE("methods are properties when the class asks", "[accessors]") {
    CHECK(JsonConvert::SerializeObject(Person{}) == R"({"name":"Ada","age":26,"year":2000,"tags":[1]})");
    CHECK(JsonConvert::SerializeObject(Off{}) == R"({"A":2})");
}

TEST_CASE("values are read through setters", "[accessors]") {
    const auto person = JsonConvert::DeserializeObject<Person>(R"({"name":"Bob","age":3,"year":1990,"tags":[2]})");
    CHECK(person.name() == "Bob");
    CHECK(person.get_year() == 1990);
    CHECK(person.tags() == std::vector{1, 2});
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Person>(R"({"name":""})"), std::invalid_argument);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Person>(R"({"year":)"), JsonException);
}

TEST_CASE("marked methods are always properties", "[accessors]") {
    CHECK(JsonConvert::SerializeObject(Marked{}) == R"({"Score":1.5,"hidden":7})");
    const auto value = JsonConvert::DeserializeObject<Marked>(R"({"Score":2.5,"password":"x","hidden":1})");
    CHECK(JsonConvert::SerializeObject(value) == R"({"Score":2.5,"hidden":7})");
    CHECK(value.password == "x");
}

TEST_CASE("property settings apply to methods", "[accessors]") {
    CHECK(JsonConvert::SerializeObject(Options{}) == R"({"id":0})");
    const auto value = JsonConvert::DeserializeObject<Options>(R"({"id":99,"n":4})");
    CHECK(JsonConvert::SerializeObject(value) == R"({"n":4})");
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Options>("{}"), JsonSerializationException);
    JsonSerializerSettings settings;
    settings.DefaultValueHandling = DefaultValueHandling::Ignore;
    CHECK(JsonConvert::SerializeObject(Options{}, settings) == "{}");
}

TEST_CASE("an override takes its base's place", "[accessors]") {
    CHECK(JsonConvert::SerializeObject(Derived{}) == R"({"kind":2})");
}

TEST_CASE("constructors and naming strategies work with methods", "[accessors]") {
    const auto value = JsonConvert::DeserializeObject<Built>(R"({"second":2,"first_value":1})");
    CHECK(JsonConvert::SerializeObject(value) == R"({"first_value":1,"second":2})");
}

TEST_CASE("a marked setter is chosen among overloads", "[accessors]") {
    CHECK(JsonConvert::DeserializeObject<Overloaded>(R"({"name":"x"})").name() == "x");
}
