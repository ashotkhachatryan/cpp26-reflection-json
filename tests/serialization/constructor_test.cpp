// M4.9: creating classes through their constructors.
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

class Point {
public:
    Point(double x, double y, std::string label = "origin") : x_(x), y_(y), label_(std::move(label)) {}
    [[nodiscard]] double x() const { return x_; }
    [[nodiscard]] double y() const { return y_; }
    [[nodiscard]] const std::string& label() const { return label_; }

private:
    double x_;
    double y_;
    std::string label_;
};

struct Person {
    Person(std::string name, int age) : Name(std::move(name)), Age(age) {}
    const std::string Name;
    const int Age;
    std::string Nickname;
};

struct Chosen {
    Chosen() = default;
    [[=JsonConstructor{}]] explicit Chosen(int value) : Value(value * 10), FromConstructor(true) {}
    Chosen(int value, int other) : Value(value + other) {}
    int Value = 0;
    bool FromConstructor = false;
};

class Renamed {
public:
    explicit Renamed(int x [[=JsonProperty{.PropertyName = str("px")}]]) : x_(x) {}
    [[nodiscard]] int x() const { return x_; }

private:
    int x_;
};

struct [[=JsonObject{.NamingStrategy = ^^CamelCaseNamingStrategy}]] Camel {
    Camel(std::string firstName, int count) : FirstName(std::move(firstName)), Count(count) {}
    std::string FirstName;
    int Count;
};

struct Strict {
    Strict(int id, std::string name) : Id(id), Name(std::move(name)) {}
    [[=JsonRequired{}]] int Id;
    std::string Name;
};

struct Holder {
    std::vector<Point> Points;
    std::optional<Point> Maybe;
    std::map<std::string, Point> Named;
    std::unique_ptr<Point> Pointer;
};

} // namespace

TEST_CASE("a class without a default constructor is created through its constructor", "[constructor]") {
    const auto p = JsonConvert::DeserializeObject<Point>(R"({"x":1.5,"y":2,"label":"A"})");
    CHECK(p.x() == 1.5);
    CHECK(p.y() == 2);
    CHECK(p.label() == "A");
}

TEST_CASE("parameter names match ignoring case", "[constructor]") {
    const auto p = JsonConvert::DeserializeObject<Point>(R"({"X":3,"Y":4,"LABEL":"B"})");
    CHECK(p.x() == 3);
    CHECK(p.label() == "B");
}

TEST_CASE("missing arguments", "[constructor]") {
    // A trailing parameter keeps its default argument.
    const auto p = JsonConvert::DeserializeObject<Point>(R"({"x":1,"y":2})");
    CHECK(p.label() == "origin");
    // Others are value-initialized.
    const auto q = JsonConvert::DeserializeObject<Point>(R"({"x":1,"label":"C"})");
    CHECK(q.y() == 0);
    CHECK(q.label() == "C");
    CHECK(JsonConvert::DeserializeObject<Point>("{}").label() == "origin");
}

TEST_CASE("parameters take the JSON names of the members they match", "[constructor]") {
    Person person("Ada", 36);
    person.Nickname = "Countess";
    const std::string json = JsonConvert::SerializeObject(person);
    CHECK(json == R"({"Name":"Ada","Age":36,"Nickname":"Countess"})");
    const auto read = JsonConvert::DeserializeObject<Person>(json);
    CHECK(read.Name == "Ada");
    CHECK(read.Age == 36);
    // Members that aren't parameters are set after construction.
    CHECK(read.Nickname == "Countess");
    const auto reordered = JsonConvert::DeserializeObject<Person>(R"({"Nickname":"N","Age":1,"Name":"B"})");
    CHECK(reordered.Nickname == "N");
    CHECK(reordered.Age == 1);
}

TEST_CASE("JsonConstructor picks the constructor", "[constructor]") {
    const auto chosen = JsonConvert::DeserializeObject<Chosen>(R"({"value":2})");
    CHECK(chosen.FromConstructor);
    CHECK(chosen.Value == 20);
}

TEST_CASE("a parameter's own JsonProperty names it", "[constructor]") {
    CHECK(JsonConvert::DeserializeObject<Renamed>(R"({"px":5})").x() == 5);
    CHECK(JsonConvert::DeserializeObject<Renamed>(R"({"x":5})").x() == 0);
}

TEST_CASE("the class's naming strategy names the parameters", "[constructor]") {
    const auto camel = JsonConvert::DeserializeObject<Camel>(R"({"firstName":"Ada","count":2})");
    CHECK(camel.FirstName == "Ada");
    CHECK(camel.Count == 2);
}

TEST_CASE("required and missing members with a constructor", "[constructor]") {
    CHECK(JsonConvert::DeserializeObject<Strict>(R"({"id":1})").Id == 1);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Strict>(R"({"name":"x"})"),
                      "Required property 'Id' not found in JSON. Path '', line 1, position 12.");
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Strict>(
                          R"({"id":1,"other":2})",
                          JsonSerializerSettings{.MissingMemberHandling = MissingMemberHandling::Error}),
                      StartsWith("Could not find member 'other' on object of type 'Strict'"));
}

TEST_CASE("null arguments", "[constructor]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Point>(R"({"x":null})"),
                      StartsWith("Error converting value {null} to type 'double'."));
    const auto p = JsonConvert::DeserializeObject<Point>(
        R"({"x":null,"y":1})", JsonSerializerSettings{.NullValueHandling = NullValueHandling::Ignore});
    CHECK(p.x() == 0);
    CHECK(p.y() == 1);
}

TEST_CASE("constructed classes inside containers", "[constructor]") {
    const auto holder = JsonConvert::DeserializeObject<Holder>(
        R"({"Points":[{"x":1,"y":2},{"x":3,"y":4}],"Maybe":{"x":5},"Named":{"a":{"x":6}},"Pointer":{"x":7}})");
    REQUIRE(holder.Points.size() == 2);
    CHECK(holder.Points[1].x() == 3);
    REQUIRE(holder.Maybe);
    CHECK(holder.Maybe->x() == 5);
    CHECK(holder.Named.at("a").x() == 6);
    REQUIRE(holder.Pointer);
    CHECK(holder.Pointer->x() == 7);
    CHECK(JsonConvert::DeserializeObject<std::vector<Point>>(R"([{"x":8}])")[0].x() == 8);
}

TEST_CASE("constructor reading errors", "[constructor]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Point>("[1]"),
                      StartsWith("Cannot deserialize the current JSON array (e.g. [1,2,3]) into type 'Point'"));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Point>("1"), StartsWith("Error converting value 1 to type 'Point'."));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>(R"({"x":1)"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Person>(R"({"Nickname":)"), JsonException);
}
