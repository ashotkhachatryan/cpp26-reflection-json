// M12.1 and M12.2: changing contracts at run time.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Person {
    std::string Name = "n";
    int Age = 3;
    std::optional<int> Score = {};
};
struct Built {
    Built(int x, int y) : X(x), Y(y) {}
    int X;
    const int Y;
    int Z = 0;
};
struct [[=JsonObject{.Accessors = true}]] WithAccessor {
    int get_value() const { return v; }
    void set_value(int x) { v = x; }
    [[=JsonIgnore{}]] int v = 1;
};
struct Bits {
    unsigned B : 3 = 1;
};
struct Extra {
    int A = 1;
    [[=JsonExtensionData{}]] std::map<std::string, int> Rest;
};

/// Calls a function for each property, or for the class.
class Resolver : public DefaultContractResolver {
public:
    explicit Resolver(std::function<void(JsonContractProperty&)> property) : property_(std::move(property)) {}
    explicit Resolver(std::function<void(JsonObjectContract&)> object) : object_(std::move(object)) {}
    mutable int calls = 0;

protected:
    void CreateProperty(JsonContractProperty& property) const override {
        DefaultContractResolver::CreateProperty(property);
        if (property_) {
            property_(property);
        }
    }
    void CreateObjectContract(JsonObjectContract& contract) const override {
        ++calls;
        DefaultContractResolver::CreateObjectContract(contract);
        if (object_) {
            object_(contract);
        }
    }

private:
    std::function<void(JsonContractProperty&)> property_;
    std::function<void(JsonObjectContract&)> object_;
};

JsonSerializerSettings with(std::shared_ptr<const DefaultContractResolver> resolver) {
    JsonSerializerSettings settings;
    settings.ContractResolver = std::move(resolver);
    return settings;
}
JsonSerializerSettings per_property(std::function<void(JsonContractProperty&)> change) {
    return with(std::make_shared<Resolver>(std::move(change)));
}
JsonSerializerSettings per_class(std::function<void(JsonObjectContract&)> change) {
    return with(std::make_shared<Resolver>(std::move(change)));
}

class Stars : public JsonConverter<std::string> {
public:
    void WriteJson(JsonWriter& writer, const std::string& value, const JsonSerializer&) const override {
        writer.WriteValue(value + "*");
    }
    std::string ReadJson(JsonReader& reader, const std::string* existing, const JsonSerializer&) const override {
        return std::get<std::string>(reader.Value()) + (existing != nullptr ? "+" + *existing : "");
    }
};

} // namespace

TEST_CASE("a resolver that changes nothing", "[contract_resolver]") {
    const auto settings = with(std::make_shared<DefaultContractResolver>());
    CHECK(JsonConvert::SerializeObject(Person{}, settings) == R"({"Name":"n","Age":3,"Score":null})");
    CHECK(JsonConvert::DeserializeObject<Person>(R"({"age":4})", settings).Age == 4);
}

TEST_CASE("a resolver can rename", "[contract_resolver]") {
    const auto settings = per_property([](JsonContractProperty& p) { p.PropertyName = "x" + p.UnderlyingName; });
    CHECK(JsonConvert::SerializeObject(Person{}, settings) == R"({"xName":"n","xAge":3,"xScore":null})");
    const auto back = JsonConvert::DeserializeObject<Person>(R"({"xAge":5,"Age":6})", settings);
    CHECK(back.Age == 5);
    const auto clash = per_property([](JsonContractProperty& p) { p.PropertyName = "same"; });
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(Person{}, clash),
                      StartsWith("A member with the name 'same' already exists on"));
}

TEST_CASE("a resolver can ignore", "[contract_resolver]") {
    const auto settings = per_property([](JsonContractProperty& p) {
        p.Ignored = p.UnderlyingName == "Age";
        p.Required = Required::Always;
    });
    CHECK(JsonConvert::SerializeObject(Person{.Score = 1}, settings) == R"({"Name":"n","Score":1})");
    const auto back = JsonConvert::DeserializeObject<Person>(R"({"Age":9,"Name":"m","Score":2})", settings);
    CHECK(back.Age == 3);
    CHECK(back.Name == "m");
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Person>(R"({"Name":"m"})", settings), JsonSerializationException);
}

TEST_CASE("a resolver can make properties read-only or write-only", "[contract_resolver]") {
    const auto settings = per_property([](JsonContractProperty& p) {
        p.Readable = p.UnderlyingName != "Age";
        p.Writable = p.UnderlyingName != "Name";
    });
    CHECK(JsonConvert::SerializeObject(Person{}, settings) == R"({"Name":"n","Score":null})");
    const auto back = JsonConvert::DeserializeObject<Person>(R"({"Name":"z","Age":7})", settings);
    CHECK(back.Name == "n");
    CHECK(back.Age == 7);
}

TEST_CASE("a resolver can reorder", "[contract_resolver]") {
    const auto reversed = per_class([](JsonObjectContract& c) { std::ranges::reverse(c.Properties); });
    CHECK(JsonConvert::SerializeObject(Person{}, reversed) == R"({"Score":null,"Age":3,"Name":"n"})");
    const auto ordered = per_property([](JsonContractProperty& p) {
        if (p.UnderlyingName == "Name") {
            p.Order = 5;
        }
    });
    CHECK(JsonConvert::SerializeObject(Person{}, ordered) == R"({"Age":3,"Score":null,"Name":"n"})");
}

TEST_CASE("a resolver can't add or remove properties", "[contract_resolver]") {
    const auto add = per_class([](JsonObjectContract& c) { c.Properties.push_back(c.Properties[0]); });
    CHECK_THROWS_AS(JsonConvert::SerializeObject(Person{}, add), JsonSerializationException);
    const auto remove = per_class([](JsonObjectContract& c) { c.Properties.pop_back(); });
    CHECK_THROWS_AS(JsonConvert::SerializeObject(Person{}, remove), JsonSerializationException);
}

TEST_CASE("a resolver can add predicates", "[contract_resolver]") {
    const auto settings = per_property([](JsonContractProperty& p) {
        if (p.UnderlyingName == "Age") {
            p.ShouldSerialize<Person>([](const Person& person) { return person.Age > 10; });
            p.ShouldDeserialize<Person>([](const Person& person) { return person.Name == "ok"; });
        }
    });
    CHECK(JsonConvert::SerializeObject(Person{}, settings) == R"({"Name":"n","Score":null})");
    CHECK(JsonConvert::SerializeObject(Person{.Age = 11}, settings) == R"({"Name":"n","Age":11,"Score":null})");
    CHECK(JsonConvert::DeserializeObject<Person>(R"({"Age":9})", settings).Age == 3);
    CHECK(JsonConvert::DeserializeObject<Person>(R"({"Name":"ok","Age":9})", settings).Age == 9);
    const auto wrong = per_property(
        [](JsonContractProperty& p) { p.ShouldSerialize<Built>([](const Built&) { return true; }); });
    CHECK_THROWS_AS(JsonConvert::SerializeObject(Person{}, wrong), std::invalid_argument);
}

TEST_CASE("a resolver can set converters", "[contract_resolver]") {
    const auto settings = per_property([](JsonContractProperty& p) {
        if (*p.PropertyType == typeid(std::string)) {
            p.Converter = std::make_shared<Stars>();
            p.NullValueHandling = NullValueHandling::Ignore;
        }
    });
    CHECK(JsonConvert::SerializeObject(Person{}, settings) == R"({"Name":"n*","Age":3,"Score":null})");
    CHECK(JsonConvert::DeserializeObject<Person>(R"({"Name":"m"})", settings).Name == "m+n");
    CHECK(JsonConvert::DeserializeObject<Person>(R"({"Name":null})", settings).Name == "n");
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Person>(R"({"Name":)", settings), JsonException);
    const auto wrong = per_property([](JsonContractProperty& p) { p.Converter = std::make_shared<Stars>(); });
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(Person{}, wrong),
                      StartsWith("The converter for 'Age' on"));
    CHECK_THROWS_AS(JsonConvert::SerializeObject(Bits{}, wrong), JsonSerializationException);
}

TEST_CASE("a resolver can change how nulls and defaults are written", "[contract_resolver]") {
    const auto settings = per_property([](JsonContractProperty& p) {
        p.NullValueHandling = NullValueHandling::Ignore;
        p.DefaultValueHandling = DefaultValueHandling::Ignore;
    });
    CHECK(JsonConvert::SerializeObject(Person{.Name = "", .Age = 0}, settings) == "{}");
}

TEST_CASE("a resolver can change missing member handling", "[contract_resolver]") {
    const auto settings =
        per_class([](JsonObjectContract& c) { c.MissingMemberHandling = MissingMemberHandling::Error; });
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Person>(R"({"q":1})", settings), JsonSerializationException);
}

TEST_CASE("a resolver and constructors", "[contract_resolver]") {
    const auto rename = per_property([](JsonContractProperty& p) { p.PropertyName = "p" + p.UnderlyingName; });
    CHECK(JsonConvert::SerializeObject(Built(1, 2), rename) == R"({"pX":1,"pY":2,"pZ":0})");
    const auto back = JsonConvert::DeserializeObject<Built>(R"({"pX":1,"pY":2,"pZ":3,"X":9})", rename);
    CHECK(back.X == 1);
    CHECK(back.Y == 2);
    CHECK(back.Z == 3);
    const auto ignore = per_property([](JsonContractProperty& p) { p.Ignored = p.UnderlyingName == "X"; });
    CHECK(JsonConvert::DeserializeObject<Built>(R"({"X":1,"Y":2})", ignore).X == 0);
    const auto refuse = per_property([](JsonContractProperty& p) {
        if (p.UnderlyingName == "Z") {
            p.ShouldDeserialize<Built>([](const Built& b) { return b.X == 1; });
        }
    });
    CHECK(JsonConvert::DeserializeObject<Built>(R"({"X":2,"Y":2,"Z":5})", refuse).Z == 0);
    CHECK(JsonConvert::DeserializeObject<Built>(R"({"Z":5,"X":1,"Y":2})", refuse).Z == 5);
}

TEST_CASE("a resolver and accessors", "[contract_resolver]") {
    const auto settings = per_property([](JsonContractProperty& p) { p.PropertyName = "q"; });
    CHECK(JsonConvert::SerializeObject(WithAccessor{}, settings) == R"({"q":1})");
    CHECK(JsonConvert::DeserializeObject<WithAccessor>(R"({"q":4})", settings).v == 4);
}

TEST_CASE("a resolver keeps extension data", "[contract_resolver]") {
    const auto settings = per_property([](JsonContractProperty& p) { p.PropertyName = "b"; });
    const auto extra = JsonConvert::DeserializeObject<Extra>(R"({"b":2,"c":3})", settings);
    CHECK(extra.A == 2);
    CHECK(JsonConvert::SerializeObject(extra, settings) == R"({"b":2,"c":3})");
}

TEST_CASE("a resolver is asked once for each class", "[contract_resolver]") {
    const auto resolver = std::make_shared<Resolver>([](JsonContractProperty&) {});
    for (int i = 0; i < 3; ++i) {
        (void)JsonConvert::SerializeObject(Person{}, with(resolver));
        (void)JsonConvert::DeserializeObject<Person>("{}", with(resolver));
    }
    CHECK(resolver->calls == 1);
    (void)JsonConvert::SerializeObject(Extra{}, with(resolver));
    CHECK(resolver->calls == 2);
}

TEST_CASE("the serializer has the resolver too", "[contract_resolver]") {
    JsonSerializer serializer;
    CHECK(serializer.ContractResolver() == nullptr);
    const auto resolver = std::make_shared<DefaultContractResolver>();
    serializer.ContractResolver(resolver);
    CHECK(serializer.ContractResolver() == resolver);
}

namespace {

struct Named {
    int FirstName = 1;
    [[=JsonProperty{.PropertyName = str("SecondName")}]] int B = 2;
    std::map<std::string, int> Map = {{"KeyOne", 1}};
    [[=JsonExtensionData{}]] std::map<std::string, int> Rest = {{"RestOne", 1}};
};
struct [[=JsonObject{.NamingStrategy = ^^SnakeCaseNamingStrategy}]] Snake {
    int FirstName = 1;
    [[=JsonExtensionData{}]] std::map<std::string, int> Rest = {{"RestOne", 1}};
};
class Upper : public DefaultContractResolver {
protected:
    std::string ResolvePropertyName(std::string_view name) const override { return "P" + std::string(name); }
    std::string ResolveDictionaryKey(std::string_view key) const override { return "K" + std::string(key); }
};

} // namespace

TEST_CASE("a resolver has a naming strategy", "[contract_resolver]") {
    const auto resolver = std::make_shared<DefaultContractResolver>();
    CHECK(resolver->GetResolvedPropertyName("FirstName") == "FirstName");
    CHECK(resolver->GetResolvedDictionaryKey("KeyOne") == "KeyOne");
    CHECK(resolver->GetResolvedExtensionDataName("RestOne") == "RestOne");
    resolver->NamingStrategy(KebabCaseNamingStrategy{});
    CHECK(resolver->GetResolvedPropertyName("FirstName") == "first-name");
    CHECK(JsonConvert::SerializeObject(Named{}, with(resolver)) ==
          R"({"first-name":1,"SecondName":2,"map":{"KeyOne":1},"RestOne":1})");
    CHECK(JsonConvert::DeserializeObject<Named>(R"({"first-name":7})", with(resolver)).FirstName == 7);
    const auto all = std::make_shared<DefaultContractResolver>();
    all->NamingStrategy(KebabCaseNamingStrategy{
        .ProcessDictionaryKeys = true, .OverrideSpecifiedNames = true, .ProcessExtensionDataNames = true});
    CHECK(JsonConvert::SerializeObject(Named{}, with(all)) ==
          R"({"first-name":1,"second-name":2,"map":{"key-one":1},"rest-one":1})");
}

TEST_CASE("a class's naming strategy wins", "[contract_resolver]") {
    const auto camel = std::make_shared<CamelCasePropertyNamesContractResolver>();
    CHECK(JsonConvert::SerializeObject(Snake{}, with(camel)) == R"({"first_name":1,"RestOne":1})");
}

TEST_CASE("the camel case resolver", "[contract_resolver]") {
    const auto camel = std::make_shared<CamelCasePropertyNamesContractResolver>();
    const std::string json = R"({"firstName":1,"secondName":2,"map":{"keyOne":1},"RestOne":1})";
    CHECK(JsonConvert::SerializeObject(Named{}, with(camel)) == json);
    const auto back = JsonConvert::DeserializeObject<Named>(R"({"firstName":5,"secondName":6})", with(camel));
    CHECK(back.FirstName == 5);
    CHECK(back.B == 6);
}

TEST_CASE("a resolver can resolve names itself", "[contract_resolver]") {
    CHECK(JsonConvert::SerializeObject(Named{}, with(std::make_shared<Upper>())) ==
          R"({"PFirstName":1,"SecondName":2,"PMap":{"KKeyOne":1},"RestOne":1})");
}
