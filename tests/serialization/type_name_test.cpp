// M10.3: types named in JSON.
#include <reflect_json/json_convert.hpp>
#include <reflect_json/serialization/type_registry.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace type_name_test {

struct Animal {
    virtual ~Animal() = default;
    virtual int legs() const = 0;
    std::string Name;
};
struct Dog : Animal {
    bool Good = true;
    int legs() const override { return 4; }
};
/// Read through a constructor, and not at the start of the object.
struct Tag {
    virtual ~Tag() = default;
    int T = 1;
};
struct Bird : Tag, Animal {
    explicit Bird(int wings) : Wings(wings) {}
    int Wings;
    int legs() const override { return 2; }
};
struct Stone {
    int Weight = 1;
};
struct Plain {
    virtual ~Plain() = default;
    int A = 0;
};
struct Fancy : Plain {
    int B = 0;
};

struct Zoo {
    std::unique_ptr<Animal> First;
    std::vector<std::shared_ptr<Animal>> All;
    std::map<std::string, std::unique_ptr<Animal>> Named;
};

struct Mixed {
    [[=JsonProperty{.TypeNameHandling = TypeNameHandling::Auto}]] std::shared_ptr<Plain> A;
    std::shared_ptr<Plain> B;
    [[=JsonProperty{.ItemTypeNameHandling = TypeNameHandling::Auto}]] std::vector<std::shared_ptr<Plain>> C;
    [[=JsonProperty{.TypeNameHandling = TypeNameHandling::Objects}]] Stone D;
};

struct Holder {
    Stone Value;
    std::vector<int> List;
    std::map<std::string, int> Map;
};

class Binder : public SerializationBinder {
public:
    std::optional<std::string> BindToName(const std::type_info& type) const override {
        return type == typeid(Dog) ? std::optional<std::string>("dog") : std::nullopt;
    }
    const std::type_info* BindToType(std::string_view name) const override {
        return name == "dog" ? &typeid(Dog) : name == "stone" ? &typeid(Stone) : nullptr;
    }
};

} // namespace type_name_test

using namespace type_name_test;

namespace {

JsonSerializerSettings with(TypeNameHandling handling) {
    JsonSerializerSettings settings;
    settings.TypeNameHandling = handling;
    return settings;
}

struct registration {
    registration() {
        RegisterNamespace<^^type_name_test, Animal>();
        RegisterType<Fancy>();
        RegisterType<Stone>();
    }
};
const registration registered;

} // namespace

TEST_CASE("Auto names types that differ from their pointer's", "[type_name]") {
    Zoo zoo;
    zoo.First = std::make_unique<Dog>();
    zoo.All = {std::make_shared<Bird>(2), nullptr};
    zoo.Named["d"] = std::make_unique<Dog>();
    const std::string dog = R"({"$type":"type_name_test.Dog","Name":"","Good":true})";
    const std::string bird = R"({"$type":"type_name_test.Bird","T":1,"Name":"","Wings":2})";
    const std::string json = R"({"First":)" + dog + R"(,"All":[)" + bird + R"(,null],"Named":{"d":)" + dog + "}}";
    CHECK(JsonConvert::SerializeObject(zoo, with(TypeNameHandling::Auto)) == json);
    const auto back = JsonConvert::DeserializeObject<Zoo>(json, with(TypeNameHandling::Auto));
    CHECK(back.First->legs() == 4);
    CHECK(dynamic_cast<const Bird&>(*back.All.at(0)).Wings == 2);
    CHECK(back.All.at(1) == nullptr);
    CHECK(JsonConvert::SerializeObject(back, with(TypeNameHandling::Auto)) == json);
}

TEST_CASE("objects and arrays can always be named", "[type_name]") {
    const Holder holder{{3}, {1, 2}, {{"a", 1}}};
    CHECK(JsonConvert::SerializeObject(holder, with(TypeNameHandling::Objects)) ==
          R"({"$type":"type_name_test.Holder","Value":{"$type":"type_name_test.Stone","Weight":3},"List":[1,2],)"
          R"("Map":{"$type":"map<string,int>","a":1}})");
    CHECK(JsonConvert::SerializeObject(holder, with(TypeNameHandling::Arrays)) ==
          R"({"Value":{"Weight":3},"List":{"$type":"vector<int>","$values":[1,2]},"Map":{"a":1}})");
    const std::string all = JsonConvert::SerializeObject(holder, with(TypeNameHandling::All));
    for (const TypeNameHandling handling : {TypeNameHandling::None, TypeNameHandling::Auto, TypeNameHandling::All}) {
        const auto back = JsonConvert::DeserializeObject<Holder>(all, with(handling));
        CHECK(back.Value.Weight == 3);
        CHECK(back.List == holder.List);
        CHECK(back.Map == holder.Map);
    }
}

TEST_CASE("names are ignored by default", "[type_name]") {
    CHECK(JsonConvert::DeserializeObject<Stone>(R"({"$type":"no such type","Weight":5})").Weight == 5);
    CHECK(JsonConvert::DeserializeObject<std::map<std::string, int>>(R"({"$type":"x","a":1})").size() == 1);
    JsonSerializerSettings settings;
    settings.MissingMemberHandling = MissingMemberHandling::Error;
    CHECK(JsonConvert::DeserializeObject<Stone>(R"({"$type":"x"})", settings).Weight == 1);
    const auto plain = JsonConvert::DeserializeObject<std::shared_ptr<Plain>>(R"({"$type":"type_name_test.Fancy","B":1})");
    CHECK(dynamic_cast<const Fancy*>(plain.get()) == nullptr);
}

TEST_CASE("names that can't be used are errors", "[type_name]") {
    const auto settings = with(TypeNameHandling::Auto);
    using pointer = std::unique_ptr<Animal>;
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<pointer>(R"({"$type":"nope"})", settings),
                      StartsWith("Type specified in JSON 'nope' was not resolved. Path '$type'"));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<pointer>(R"({"$type":"type_name_test.Stone"})", settings),
                      StartsWith("Type specified in JSON 'type_name_test.Stone' is not compatible with "
                                 "'type_name_test::Animal'."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<pointer>(R"({"$type":1})", settings),
                      StartsWith("Error reading '$type' metadata property. Property must have a string value, got Integer."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<pointer>(R"({"Name":"x"})", settings),
                      StartsWith("Could not create an instance of type type_name_test::Animal."));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Plain>(R"({"$type":"type_name_test.Fancy"})", settings),
                    JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::optional<Plain>>(R"({"$type":"type_name_test.Fancy"})", settings),
                    JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<pointer>(R"({"$type":)", settings), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<int>>(R"({"$type":"vector<int>"})", settings),
                    JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<int>>(R"({"$values":1})", settings),
                    JsonSerializationException);
}

TEST_CASE("an expected type may be named without being registered", "[type_name]") {
    CHECK(JsonConvert::DeserializeObject<std::unique_ptr<Plain>>(R"({"$type":"type_name_test.Plain","A":3})",
                                                                with(TypeNameHandling::Auto))
              ->A == 3);
}

TEST_CASE("a member's setting names its value or its elements", "[type_name]") {
    Mixed mixed;
    mixed.A = mixed.B = std::make_shared<Fancy>();
    mixed.C = {mixed.A};
    const std::string fancy = R"({"$type":"type_name_test.Fancy","A":0,"B":0})";
    const std::string json = R"({"A":)" + fancy + R"(,"B":{"A":0,"B":0},"C":[)" + fancy +
                             R"(],"D":{"$type":"type_name_test.Stone","Weight":1}})";
    CHECK(JsonConvert::SerializeObject(mixed) == json);
    const auto back = JsonConvert::DeserializeObject<Mixed>(json);
    CHECK(dynamic_cast<const Fancy*>(back.A.get()) != nullptr);
    CHECK(dynamic_cast<const Fancy*>(back.B.get()) == nullptr);
    CHECK(dynamic_cast<const Fancy*>(back.C.at(0).get()) != nullptr);
}

TEST_CASE("an existing object is kept if it has the named type", "[type_name]") {
    Zoo zoo;
    zoo.First = std::make_unique<Dog>();
    const Animal* const before = zoo.First.get();
    const auto settings = with(TypeNameHandling::Auto);
    JsonConvert::PopulateObject(R"({"First":{"$type":"type_name_test.Dog","Name":"x"}})", zoo, settings);
    CHECK(zoo.First.get() == before);
    CHECK(zoo.First->Name == "x");
    JsonConvert::PopulateObject(R"({"First":{"$type":"type_name_test.Bird","Wings":2}})", zoo, settings);
    CHECK(zoo.First->legs() == 2);
    JsonConvert::PopulateObject(R"({"First":{"Name":"y"}})", zoo, settings);
    CHECK(zoo.First->legs() == 2);
    CHECK(zoo.First->Name == "y");
}

TEST_CASE("a binder chooses the names", "[type_name]") {
    auto settings = with(TypeNameHandling::Auto);
    settings.SerializationBinder = std::make_shared<Binder>();
    using pointer = std::unique_ptr<Animal>;
    const pointer dog = std::make_unique<Dog>();
    const std::string json = JsonConvert::SerializeObject(dog, settings);
    CHECK(json == R"({"$type":"dog","Name":"","Good":true})");
    CHECK(JsonConvert::DeserializeObject<pointer>(json, settings)->legs() == 4);
    const pointer bird = std::make_unique<Bird>(1);
    CHECK_THAT(JsonConvert::SerializeObject(bird, settings), StartsWith(R"({"$type":"type_name_test.Bird")"));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<pointer>(R"({"$type":"type_name_test.Bird"})", settings),
                    JsonSerializationException);
    CHECK(JsonConvert::DeserializeObject<Stone>(R"({"$type":"stone","Weight":2})", settings).Weight == 2);
    JsonSerializer serializer = JsonSerializer::Create(settings);
    CHECK(serializer.SerializationBinder() != nullptr);
    CHECK(serializer.TypeNameHandling() == TypeNameHandling::Auto);
    serializer.SerializationBinder(nullptr);
    serializer.TypeNameHandling(TypeNameHandling::Arrays | TypeNameHandling::Auto);
    CHECK(serializer.SerializationBinder() == nullptr);
}

TEST_CASE("an error in a named object can be handled", "[type_name]") {
    auto settings = with(TypeNameHandling::Auto);
    settings.Error = [](ErrorEventArgs& args) { args.ErrorContext.Handled = true; };
    const auto zoo = JsonConvert::DeserializeObject<Zoo>(
        R"({"First":{"$type":"nope","x":[1]},"All":[{"$type":"type_name_test.Dog","Good":"x","Name":"n"}]})", settings);
    CHECK(zoo.First == nullptr);
    CHECK(zoo.All.at(0)->Name == "n");
}

TEST_CASE("metadata must come first by default", "[metadata]") {
    const std::string json = R"({"Name":"x","$type":"type_name_test.Dog"})";
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::unique_ptr<Animal>>(json, with(TypeNameHandling::Auto)),
                    JsonSerializationException);
    auto settings = with(TypeNameHandling::Auto);
    settings.MetadataPropertyHandling = MetadataPropertyHandling::ReadAhead;
    const auto dog = JsonConvert::DeserializeObject<std::unique_ptr<Animal>>(json, settings);
    CHECK(dog->legs() == 4);
    CHECK(dog->Name == "x");
}

TEST_CASE("metadata can be read ahead", "[metadata]") {
    auto settings = with(TypeNameHandling::Auto);
    settings.MetadataPropertyHandling = MetadataPropertyHandling::ReadAhead;
    const auto zoo = JsonConvert::DeserializeObject<Zoo>(
        R"({"All":[{"Wings":3,"$id":"1","$type":"type_name_test.Bird"}],"First":{"Good":false,"$type":"type_name_test.Dog"}})",
        settings);
    CHECK(dynamic_cast<const Bird&>(*zoo.All.at(0)).Wings == 3);
    CHECK_FALSE(dynamic_cast<const Dog&>(*zoo.First).Good);
    CHECK(JsonConvert::DeserializeObject<std::vector<int>>(R"({"$values":[1],"$type":"vector<int>"})", settings).size() == 1);
    CHECK(JsonConvert::DeserializeObject<std::vector<int>>("[1,2]", settings).size() == 2);
    CHECK(JsonConvert::DeserializeObject<int>("3", settings) == 3);
    Zoo existing;
    JsonConvert::PopulateObject(R"({"First":{"Name":"p","$type":"type_name_test.Dog"}})", existing, settings);
    CHECK(existing.First->Name == "p");
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Zoo>("{\n\"First\":{\"Name\":1,\"$type\":\"nope\"}}", settings),
                      StartsWith("Type specified in JSON 'nope' was not resolved. Path 'First.$type', line 2"));
    // Text after the value is the same error either way.
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Stone>("{} 1", settings), JsonReaderException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Stone>("{} 1"), JsonReaderException);
}

TEST_CASE("metadata can be ignored", "[metadata]") {
    auto settings = with(TypeNameHandling::All);
    settings.MetadataPropertyHandling = MetadataPropertyHandling::Ignore;
    const auto map = JsonConvert::DeserializeObject<std::map<std::string, std::string>>(R"({"$type":"x","$id":"1"})", settings);
    CHECK(map.at("$type") == "x");
    CHECK(map.at("$id") == "1");
    CHECK(JsonConvert::DeserializeObject<std::map<std::string, int>>("{}", settings).empty());
    CHECK(JsonConvert::DeserializeObject<std::shared_ptr<Plain>>(R"({"$type":"nope","A":1})", settings)->A == 1);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<std::vector<int>>(R"({"$values":[1]})", settings),
                    JsonSerializationException);
    JsonSerializer serializer;
    serializer.MetadataPropertyHandling(MetadataPropertyHandling::ReadAhead);
    CHECK(serializer.MetadataPropertyHandling() == MetadataPropertyHandling::ReadAhead);
}
