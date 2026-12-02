// M5.6: creating values with a factory.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

class Widget;
Widget make_widget();

/// Two constructors and no default one: reading can't choose without the
/// factory.
class [[=JsonObject{.Factory = ^^make_widget}]] Widget {
public:
    Widget(std::string name, int size) : Name(std::move(name)), Size(size) {}
    explicit Widget(int size) : Size(size) {}
    std::string Name;
    int Size = 0;
    std::string Source;
};

Widget make_widget() {
    Widget widget("default", 1);
    widget.Source = "factory";
    return widget;
}

struct Counted;
Counted make_counted();

struct [[=JsonObject{.Factory = ^^make_counted}]] Counted {
    int Value = 0;
    bool FromFactory = false;
};

Counted make_counted() { return {.Value = 0, .FromFactory = true}; }

struct Animal {
    virtual ~Animal() = default;
    std::string Name;
    [[nodiscard]] virtual std::string Kind() const { return "animal"; }
};

struct Dog : Animal {
    [[nodiscard]] std::string Kind() const override { return "dog"; }
};

class AnimalConverter : public CustomCreationConverter<std::unique_ptr<Animal>> {
public:
    [[nodiscard]] std::unique_ptr<Animal> Create() const override { return std::make_unique<Dog>(); }
};

class NullAnimalConverter : public CustomCreationConverter<std::unique_ptr<Animal>> {
public:
    [[nodiscard]] std::unique_ptr<Animal> Create() const override { return nullptr; }
};

/// Needs a value the JSON doesn't have.
class Account {
public:
    explicit Account(std::string bank) : Bank(std::move(bank)) {}
    std::string Bank;
    int Balance = 0;
};

class AccountConverter : public CustomCreationConverter<Account> {
public:
    [[nodiscard]] Account Create() const override { return Account("central"); }
};

struct Zoo {
    [[=JsonConverterAttribute<AnimalConverter>{}]] std::unique_ptr<Animal> Star;
    std::vector<Account> Accounts;
};

} // namespace

TEST_CASE("a class's Factory creates it for reading", "[factory]") {
    const auto widget = JsonConvert::DeserializeObject<Widget>(R"({"Name":"w","Size":3})");
    CHECK(widget.Name == "w");
    CHECK(widget.Size == 3);
    // What the JSON doesn't set keeps the factory's value.
    CHECK(widget.Source == "factory");
    const auto list = JsonConvert::DeserializeObject<std::vector<Widget>>(R"([{"Size":4}])");
    REQUIRE(list.size() == 1);
    CHECK(list[0].Name == "default");
    CHECK(list[0].Size == 4);
    const auto maybe = JsonConvert::DeserializeObject<std::optional<Widget>>(R"({"Size":5})");
    REQUIRE(maybe);
    CHECK(maybe->Size == 5);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Widget>("[]"),
                      StartsWith("Cannot deserialize the current JSON array"));
}

TEST_CASE("the Factory is used even when there is a default constructor", "[factory]") {
    const auto counted = JsonConvert::DeserializeObject<Counted>(R"({"Value":2})");
    CHECK(counted.FromFactory);
    CHECK(counted.Value == 2);
}

TEST_CASE("CustomCreationConverter creates the value and populates it", "[factory]") {
    const auto zoo = JsonConvert::DeserializeObject<Zoo>(R"({"Star":{"Name":"Rex"}})");
    REQUIRE(zoo.Star);
    CHECK(zoo.Star->Kind() == "dog");
    CHECK(zoo.Star->Name == "Rex");
    CHECK(JsonConvert::DeserializeObject<Zoo>(R"({"Star":null})").Star == nullptr);
    // It doesn't write: the serializer does.
    Zoo written;
    written.Star = std::make_unique<Dog>();
    written.Star->Name = "Max";
    CHECK(JsonConvert::SerializeObject(written) == R"({"Star":{"Name":"Max"},"Accounts":[]})");
}

TEST_CASE("CustomCreationConverter in the settings", "[factory]") {
    const JsonSerializerSettings settings{.Converters = {std::make_shared<AccountConverter>()}};
    const auto zoo = JsonConvert::DeserializeObject<Zoo>(R"({"Accounts":[{"Balance":5},{"Balance":6}]})", settings);
    REQUIRE(zoo.Accounts.size() == 2);
    CHECK(zoo.Accounts[1].Bank == "central");
    CHECK(zoo.Accounts[1].Balance == 6);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<std::vector<Account>>("[null]", settings),
                      StartsWith("Error converting value {null} to type 'Account'."));
}

TEST_CASE("CustomCreationConverter errors", "[factory]") {
    const AccountConverter converter;
    CHECK_FALSE(converter.CanWrite());
    std::string out;
    JsonTextWriter writer(out);
    CHECK_THROWS_WITH(converter.WriteJson(writer, Account("x"), JsonSerializer{}),
                      "CustomCreationConverter should only be used while deserializing. Path ''.");
    const NullAnimalConverter null_converter;
    JsonTextReader reader(R"({"Name":"x"})");
    reader.Read();
    CHECK_THROWS_WITH(null_converter.ReadJson(reader, nullptr, JsonSerializer{}),
                      StartsWith("CustomCreationConverter created a null"));
}

TEST_CASE("converters that can't create values in place say so", "[factory]") {
    const StringEnumConverter converter;
    JsonTextReader reader("1");
    reader.Read();
    alignas(int) unsigned char storage[sizeof(int)];
    CHECK_THROWS_WITH(converter.create_untyped(reader, storage, typeid(int), JsonSerializer{}),
                      StartsWith("This converter can't create a value of type"));
}
