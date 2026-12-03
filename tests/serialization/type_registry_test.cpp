// M10.1: the types that JSON can name.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/json_convert.hpp>
#include <reflect_json/serialization/type_registry.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using namespace reflect_json;
using detail::type_registry;

namespace registry_test {

struct Animal {
    virtual ~Animal() = default;
    virtual int legs() const = 0;
    std::string Name;
};
struct Tagged {
    virtual ~Tagged() = default;
    int Tag = 5;
};
struct Dog : Tagged, Animal {
    int legs() const override { return 4; }
};
struct Rock {
    int Weight = 1;
};
namespace birds {
struct Parrot : Animal {
    int legs() const override { return 2; }
    std::string Says;
};
} // namespace birds
template <typename T>
struct Page {
    T Item;
    struct Inner {};
};
namespace {
struct Hidden {};
} // namespace

} // namespace registry_test

namespace rt = registry_test;

TEST_CASE("default type names don't depend on the compiler", "[registry]") {
    using detail::json_type_name;
    CHECK(std::string(json_type_name<rt::Dog>) == "registry_test.Dog");
    CHECK(std::string(json_type_name<rt::birds::Parrot>) == "registry_test.birds.Parrot");
    CHECK(std::string(json_type_name<rt::Page<rt::Rock>>) == "registry_test.Page<registry_test.Rock>");
    CHECK(std::string(json_type_name<rt::Page<int>::Inner>) == "registry_test.Page<int>.Inner");
    CHECK(std::string(json_type_name<rt::Hidden>) == "registry_test.Hidden");
    CHECK(std::string(json_type_name<std::string>) == "string");
    CHECK(std::string(json_type_name<std::vector<std::string>>) == "vector<string>");
    CHECK(std::string(json_type_name<std::map<std::string, std::vector<int>>>) == "map<string,vector<int>>");
    CHECK(std::string(json_type_name<double>) == "double");
}

TEST_CASE("registered types are found by name and by type", "[registry]") {
    RegisterType<rt::Rock>("rock");
    const auto* type = type_registry::instance().find("rock");
    REQUIRE(type != nullptr);
    CHECK(type == type_registry::instance().find(typeid(rt::Rock)));
    CHECK(type_registry::instance().find("no such type") == nullptr);
    CHECK(type_registry::instance().find(typeid(rt::Hidden)) == nullptr);
}

TEST_CASE("a type can have several names and is written by the last", "[registry]") {
    RegisterType<rt::Page<int>>("page");
    RegisterType<rt::Page<int>>();
    auto& registry = type_registry::instance();
    CHECK(registry.find("page")->type == typeid(rt::Page<int>));
    CHECK(registry.find(typeid(rt::Page<int>))->name == "registry_test.Page<int>");
    RegisterType<rt::Page<int>>("page");
    CHECK(registry.find(typeid(rt::Page<int>))->name == "page");
    CHECK_THROWS_AS(RegisterType<rt::Page<double>>("page"), std::invalid_argument);
}

TEST_CASE("a namespace's classes are registered", "[registry]") {
    RegisterNamespace<^^registry_test, rt::Animal>();
    auto& registry = type_registry::instance();
    CHECK(registry.find("registry_test.Dog") != nullptr);
    CHECK(registry.find("registry_test.birds.Parrot") != nullptr);
    CHECK(registry.find("registry_test.Animal") == nullptr);
    CHECK(registry.find("registry_test.Tagged") == nullptr);
}

TEST_CASE("a registered type can be created, written and used as its bases", "[registry]") {
    RegisterType<rt::Dog>();
    const auto* type = type_registry::instance().find(typeid(rt::Dog));
    REQUIRE(type != nullptr);
    JsonTextReader reader(R"({"Name":"Rex","Tag":6})");
    reader.Read();
    void* const object = type->create(reader, {});
    auto* const dog = static_cast<rt::Dog*>(object);
    CHECK(dog->Name == "Rex");
    CHECK(type->as(typeid(rt::Animal), object) == static_cast<rt::Animal*>(dog));
    CHECK(type->as(typeid(rt::Tagged), object) == static_cast<rt::Tagged*>(dog));
    CHECK(type->as(typeid(rt::Dog), object) == dog);
    CHECK(type->as(typeid(rt::Rock), object) == nullptr);
    std::string json;
    JsonTextWriter writer(json);
    type->write(writer, object, {});
    writer.Close();
    CHECK(json == R"({"Tag":6,"Name":"Rex"})");
    type->destroy(object);
}
