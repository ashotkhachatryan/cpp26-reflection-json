// M10.2: pointers to base classes.
#include <reflect_json/json_convert.hpp>
#include <reflect_json/serialization/type_registry.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace reflect_json;

namespace polymorphism_test {

struct Shape {
    virtual ~Shape() = default;
    virtual double area() const = 0;
    std::string Name;
};
struct Circle : Shape {
    double Radius = 1;
    double area() const override { return Radius * Radius * 3; }
};
struct Other {
    virtual ~Other() = default;
    int X = 7;
};
/// Its Shape isn't at its start.
struct Square : Other, Shape {
    double Side = 2;
    double area() const override { return Side * Side; }
};
struct Plain {
    virtual ~Plain() = default;
    int A = 1;
};
struct Unregistered : Plain {
    int B = 2;
};

struct Drawing {
    std::unique_ptr<Shape> First;
    std::shared_ptr<Shape> Second;
    const Shape* Third = nullptr;
    std::vector<std::unique_ptr<Shape>> List;
    std::map<std::string, std::shared_ptr<Shape>> Named;
};

} // namespace polymorphism_test

using namespace polymorphism_test;

namespace {

void register_shapes() { RegisterNamespace<^^polymorphism_test, Shape>(); }

const std::string circle_json = R"({"Name":"","Radius":1.0})";
const std::string square_json = R"({"X":7,"Name":"","Side":2.0})";

} // namespace

TEST_CASE("pointers write the type of what they point to", "[polymorphism]") {
    register_shapes();
    Drawing drawing;
    const Circle circle;
    drawing.First = std::make_unique<Square>();
    drawing.Second = std::make_shared<Circle>();
    drawing.Third = &circle;
    drawing.List.push_back(std::make_unique<Circle>());
    drawing.List.push_back(nullptr);
    drawing.Named["s"] = std::make_shared<Square>();
    CHECK(JsonConvert::SerializeObject(drawing) ==
          R"({"First":)" + square_json + R"(,"Second":)" + circle_json + R"(,"Third":)" + circle_json +
              R"(,"List":[)" + circle_json + R"(,null],"Named":{"s":)" + square_json + "}}");
    const std::unique_ptr<Shape> top = std::make_unique<Circle>();
    CHECK(JsonConvert::SerializeObject(top) == circle_json);
}

TEST_CASE("a type that isn't registered is written as its base", "[polymorphism]") {
    const std::unique_ptr<Plain> value = std::make_unique<Unregistered>();
    CHECK(JsonConvert::SerializeObject(value) == R"({"A":1})");
    CHECK(JsonConvert::SerializeObject(Unregistered{}) == R"({"A":1,"B":2})");
}

TEST_CASE("an abstract class can't be created", "[polymorphism]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Drawing>(R"({"First":{"Name":"x"}})"),
                      Catch::Matchers::StartsWith("Could not create an instance of type polymorphism_test::Shape. Type is "
                                                  "an abstract class and cannot be instantiated. Path 'First'"));
    CHECK(JsonConvert::DeserializeObject<Drawing>(R"({"First":null,"List":[null]})").First == nullptr);
}

TEST_CASE("an existing object is filled in as its own type", "[polymorphism]") {
    register_shapes();
    Drawing drawing;
    drawing.First = std::make_unique<Square>();
    drawing.Second = std::make_shared<Circle>();
    JsonConvert::PopulateObject(R"({"First":{"Side":5,"X":6,"Name":"n"},"Second":{"Radius":3}})", drawing);
    const auto& square = dynamic_cast<const Square&>(*drawing.First);
    CHECK(square.Side == 5);
    CHECK(square.X == 6);
    CHECK(square.Name == "n");
    CHECK(dynamic_cast<const Circle&>(*drawing.Second).Radius == 3);
}
