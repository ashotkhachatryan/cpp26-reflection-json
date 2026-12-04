# reflect_json

[![CI](https://github.com/ashotkhachatryan/cpp26-reflection-json/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/ashotkhachatryan/cpp26-reflection-json/actions/workflows/ci.yml)

A C++26 JSON library built on static reflection: C++ types to JSON and back,
with no code per type. It also has a streaming reader and writer, a tree of
nodes and JSONPath.

It needs a compiler with P2996 reflection: GCC trunk with
`-std=c++26 -freflection`.

## Using it

```cmake
find_package(reflect_json 0.1 REQUIRED)   # after cmake --install
target_link_libraries(app PRIVATE reflect_json::reflect_json)
```

`reflect_json::core` is the reader, writer and tree alone, without
reflection. `<reflect_json/version.hpp>` has the version macros. The library
is header-only above the core; a precompiled header of
`<reflect_json/json_convert.hpp>` saves about 2 s per source file.

The reader accepts comments, single quotes and unquoted names. For RFC 8259
JSON only, set `StrictMode`.

The code below is compiled and checked by `examples/samples.cpp`.

## Objects

Structs need no registration: their public members are read and written.

<!-- sample: types -->
```cpp
struct Account {
    std::string Email;
    bool Active = false;
    std::vector<std::string> Roles;
    std::optional<int> Age;
};
```

<!-- sample: objects -->
```cpp
const Account account{.Email = "james@example.com", .Active = true, .Roles = {"User", "Admin"}, .Age = {}};
const std::string json = JsonConvert::SerializeObject(account);
// {"Email":"james@example.com","Active":true,"Roles":["User","Admin"],"Age":null}
const std::string readable = JsonConvert::SerializeObject(account, Formatting::Indented);

const auto back = JsonConvert::DeserializeObject<Account>(json);
```

## Collections and maps

<!-- sample: collections -->
```cpp
const std::map<std::string, int> points{{"James", 9001}, {"Jo", 3474}};
const std::string json = JsonConvert::SerializeObject(points); // {"James":9001,"Jo":3474}
const auto back = JsonConvert::DeserializeObject<std::map<std::string, int>>(json);
const auto games = JsonConvert::DeserializeObject<std::vector<std::string>>("['Starcraft','Halo']");
```

## Filling an existing value

Sequences are added to; other members are replaced.

<!-- sample: populate -->
```cpp
Account account{.Email = "james@example.com", .Active = true, .Roles = {"User"}, .Age = {}};
JsonConvert::PopulateObject(R"({"Active":false,"Roles":["Expired"]})", account);
// Email is kept; Roles is now User, Expired
```

## Files and streams

<!-- sample: files -->
```cpp
const JsonSerializer serializer;
{
    std::ofstream file(path);
    JsonTextWriter writer(file);
    serializer.Serialize(writer, Account{.Email = "a@b.c", .Active = true, .Roles = {}, .Age = {}});
}
std::ifstream file(path);
JsonTextReader reader(file);
const auto account = serializer.Deserialize<Account>(reader);
```

## Annotations

Names, order, required members, ignored members, opt-in classes and naming.

<!-- sample: annotations -->
```cpp
struct Video {
    [[=JsonProperty{.PropertyName = str("name"), .Order = 1}]] std::string Name;
    [[=JsonProperty{.Required = Required::Always}]] int Id = 0;
    [[=JsonProperty{.NullValueHandling = NullValueHandling::Ignore}]] std::optional<int> Length;
    [[=JsonIgnore{}]] std::string Password;
};

struct [[=JsonObject{.MemberSerialization = MemberSerialization::OptIn}]] File {
    [[=JsonProperty{}]] std::string Name;
    std::string NotWritten;
};

struct [[=JsonObject{.NamingStrategy = ^^SnakeCaseNamingStrategy}]] Row {
    std::string FirstName;
};
```

## Constructors

<!-- sample: constructor -->
```cpp
class User {
public:
    User() = default;
    [[=JsonConstructor{}]] User(std::string name, bool enabled) : Name(std::move(name)), Enabled(enabled) {}

    std::string Name;
    bool Enabled = false;
};
```

## Conditional members

A `ShouldSerializeX` method decides whether `X` is written.

<!-- sample: conditional -->
```cpp
struct Employee {
    std::string Name;
    std::optional<std::string> Manager;

    bool ShouldSerializeManager() const { return Manager != Name; }
};
```

## Properties without a member

<!-- sample: extension -->
```cpp
struct Directory {
    std::string Name;
    [[=JsonExtensionData{}]] std::map<std::string, std::unique_ptr<JToken>> Rest;
};
```

## Callbacks

`OnSerializing`, `OnSerialized`, `OnDeserializing`, `OnDeserialized` and `OnError`.

<!-- sample: callbacks -->
```cpp
struct Order {
    int Price = 0;
    int Count = 0;
    [[=JsonIgnore{}]] int Total = 0;

    [[=OnDeserialized{}]] void finish() { Total = Price * Count; }
};
```

## Converters

<!-- sample: converter -->
```cpp
struct Version {
    int Major = 0;
    int Minor = 0;
};

class VersionConverter : public JsonConverter<Version> {
public:
    void WriteJson(JsonWriter& writer, const Version& value, const JsonSerializer&) const override {
        writer.WriteValue(std::to_string(value.Major) + "." + std::to_string(value.Minor));
    }
    Version ReadJson(JsonReader& reader, const Version*, const JsonSerializer& serializer) const override {
        const auto text = serializer.Deserialize<std::string>(reader);
        const auto dot = text.find('.');
        return {std::stoi(text.substr(0, dot)), std::stoi(text.substr(dot + 1))};
    }
};

struct Package {
    [[=JsonConverterAttribute<VersionConverter>{}]] Version Current; // for a member
};
```

<!-- sample: converter settings -->
```cpp
JsonSerializerSettings settings;
settings.Converters = {std::make_shared<VersionConverter>()}; // for every Version
const std::string json = JsonConvert::SerializeObject(Version{1, 2}, settings); // "1.2"
```

## Enums as text

Enums are integers unless a converter says otherwise.

<!-- sample: enums -->
```cpp
enum class [[=JsonConverterAttribute<StringEnumConverter>{}]] Status { Active, OnHold [[=EnumMember{.Value = str("on_hold")}]] };
```

## Settings

<!-- sample: settings -->
```cpp
JsonSerializerSettings settings;
settings.Formatting = Formatting::Indented;
settings.NullValueHandling = NullValueHandling::Ignore;
settings.DefaultValueHandling = DefaultValueHandling::Ignore;
settings.MissingMemberHandling = MissingMemberHandling::Error;
settings.DateFormatString = "yyyy-MM-dd";
settings.MaxDepth = 64;
const std::string json = JsonConvert::SerializeObject(Account{}, settings);
```

## Naming

<!-- sample: naming -->
```cpp
const auto resolver = std::make_shared<DefaultContractResolver>();
resolver->NamingStrategy(CamelCaseNamingStrategy{});
JsonSerializerSettings settings;
settings.ContractResolver = resolver;
const std::string json = JsonConvert::SerializeObject(Employee{"a", "b"}, settings); // {"name":"a","manager":"b"}
```

## Contract resolvers

Change what classes look like at run time.

<!-- sample: resolver -->
```cpp
class StarResolver : public DefaultContractResolver {
protected:
    void CreateProperty(JsonContractProperty& property) const override {
        DefaultContractResolver::CreateProperty(property);
        property.PropertyName = "x-" + property.UnderlyingName;
        property.Ignored = property.UnderlyingName == "Password";
    }
};
```

## Errors

Errors are exceptions derived from `JsonException`, with the path, line and position. A callback can handle them.

<!-- sample: errors -->
```cpp
std::vector<std::string> messages;
JsonSerializerSettings settings;
settings.Error = [&](ErrorEventArgs& args) {
    messages.push_back(args.ErrorContext.Path);
    args.ErrorContext.Handled = true;
};
const auto numbers = JsonConvert::DeserializeObject<std::vector<int>>(R"([1,"x",3])", settings); // 1, 3
```

## Derived classes

Only registered types are created from JSON. Leave `TypeNameHandling` off for JSON you do not trust, or limit the types with a `SerializationBinder`.

<!-- sample: types named -->
```cpp
struct Animal {
    virtual ~Animal() = default;
    std::string Name;
};
struct Dog : Animal {
    bool Good = true;
};
```

<!-- sample: type names -->
```cpp
RegisterType<Animal>();
RegisterType<Dog>();
JsonSerializerSettings settings;
settings.TypeNameHandling = TypeNameHandling::Auto;
std::vector<std::unique_ptr<Animal>> animals;
animals.push_back(std::make_unique<Dog>());
const std::string json = JsonConvert::SerializeObject(animals, settings);
// [{"$type":"samples.Dog","Name":"","Good":true}]
const auto back = JsonConvert::DeserializeObject<std::vector<std::unique_ptr<Animal>>>(json, settings);
```

## Shared objects

<!-- sample: references -->
```cpp
struct Person {
    std::string Name;
    std::shared_ptr<Person> Friend;
};
```

<!-- sample: preserve -->
```cpp
const auto ada = std::make_shared<Person>("Ada");
JsonSerializerSettings settings;
settings.PreserveReferencesHandling = PreserveReferencesHandling::Objects;
const std::string json = JsonConvert::SerializeObject(std::vector{ada, ada}, settings);
// [{"$id":"1","Name":"Ada","Friend":null},{"$ref":"1"}]
const auto back = JsonConvert::DeserializeObject<std::vector<std::shared_ptr<Person>>>(json, settings);
```

## Reading tokens

<!-- sample: reader -->
```cpp
JsonTextReader reader(R"({"CPU":"Intel","Drives":[1,2]})");
while (reader.Read()) {
    const JsonToken type = reader.TokenType();  // StartObject, PropertyName, String, ...
    const std::string path = reader.Path();     // "", "CPU", "CPU", "Drives", ...
    (void)type;
    (void)path;
}
```

<!-- sample: many -->
```cpp
JsonTextReader reader("{\"Name\":\"a\"} {\"Name\":\"b\"}");
reader.SupportMultipleContent(true);
const JsonSerializer serializer;
std::vector<Employee> employees;
while (reader.Read()) {
    employees.push_back(serializer.Deserialize<Employee>(reader));
}
```

## Writing tokens

<!-- sample: writer -->
```cpp
std::string json;
JsonTextWriter writer(json);
writer.Formatting(Formatting::Indented);
writer.WriteStartObject();
writer.WritePropertyName("CPU");
writer.WriteValue("Intel");
writer.WriteComment("a comment");
writer.WriteEndObject();
```

## Trees

<!-- sample: nodes -->
```cpp
JObject o = JObject::Parse(R"({"Title":"Post","Tags":["a","b"],"Author":{"Name":"Ada"}})");
const auto title = o["Title"].Value<std::string>();
const auto second = o["Tags"][1].Value<std::string>();
o.Item("Title", "New title");
o.Add("Views", 10);
o.Remove("Tags");
const std::string json = o.ToString(Formatting::None);
// {"Title":"New title","Author":{"Name":"Ada"},"Views":10}
```

<!-- sample: node conversion -->
```cpp
const JObject from = JObject::FromObject(Employee{"a", "b"});
const auto employee = from.ToObject<Employee>();
const bool equal = JToken::DeepEquals(from, *from.DeepClone());
```

<!-- sample: merge -->
```cpp
JObject target = JObject::Parse(R"({"A":1,"List":[1]})");
target.Merge(JObject::Parse(R"({"B":2,"List":[1,2]})"), {.MergeArrayHandling = MergeArrayHandling::Union});
// {"A":1,"List":[1,2],"B":2}
```

<!-- sample: node writer -->
```cpp
JTokenWriter writer;
writer.WriteStartArray();
writer.WriteValue(1);
writer.WriteEndArray();
JTokenReader reader(*writer.Token());
```

<!-- sample: raw -->
```cpp
JObject o;
o.Add("Script", JRaw("new Date(1)"));
// {"Script":new Date(1)}
```

## JSONPath

<!-- sample: paths -->
```cpp
const auto store = JToken::Parse(R"({"Items":[{"Name":"Ball","Price":5},{"Name":"Car","Price":50}]})");
const JToken* first = std::as_const(*store).SelectToken("Items[0].Name");            // "Ball"
const auto dear = std::as_const(*store).SelectTokens("$.Items[?(@.Price > 10)].Name"); // "Car"
const auto all = std::as_const(*store).SelectTokens("$..Name");                      // "Ball", "Car"
```

## Dates

`DateTime` keeps its kind and offset; `std::chrono` times work too.

<!-- sample: dates -->
```cpp
struct Event {
    DateTime When;
    std::chrono::sys_seconds Logged;
};
```

<!-- sample: date settings -->
```cpp
const Event event{DateTime::Parse("2026-12-04T10:30:00Z"), std::chrono::sys_days{std::chrono::December / 4 / 2026}};
JsonSerializerSettings settings;
settings.DateFormatString = "yyyy-MM-dd";
const std::string json = JsonConvert::SerializeObject(event, settings); // {"When":"2026-12-04","Logged":"2026-12-04"}
settings.DateFormatString.reset();
settings.DateFormatHandling = DateFormatHandling::MicrosoftDateFormat;
settings.DateTimeZoneHandling = DateTimeZoneHandling::Utc;
const std::string microsoft = JsonConvert::SerializeObject(event, settings);
// {"When":"\/Date(1796380200000)\/","Logged":"\/Date(1796342400000)\/"}
```

## Creating values

A class can also name a `Factory` in `JsonObject`.

<!-- sample: creation -->
```cpp
struct Bank {
    explicit Bank(std::string name) : Name(std::move(name)) {}
    std::string Name;
    int Balance = 0;
};

class BankConverter : public CustomCreationConverter<Bank> {
public:
    Bank Create() const override { return Bank("central"); }
};
```

## Metadata anywhere

<!-- sample: metadata -->
```cpp
JsonSerializerSettings settings;
settings.TypeNameHandling = TypeNameHandling::Auto;
settings.MetadataPropertyHandling = MetadataPropertyHandling::ReadAhead; // $type need not come first
const auto animal =
    JsonConvert::DeserializeObject<std::unique_ptr<Animal>>(R"({"Name":"Rex","$type":"samples.Dog"})", settings);
```

## Defaults

<!-- sample: default value -->
```cpp
struct Options {
    [[=DefaultValue{8}]] int Threads = 8;
    std::string Name;
};
```

<!-- sample: default settings -->
```cpp
JsonConvert::DefaultSettings([] {
    JsonSerializerSettings settings;
    settings.DefaultValueHandling = DefaultValueHandling::Ignore;
    return settings;
});
const std::string json = JsonConvert::SerializeObject(Options{.Threads = 8, .Name = "x"}); // {"Name":"x"}
JsonConvert::DefaultSettings({});
```

## Not supported

XML, BSON, JSON Schema, `dynamic` values, data sets, and trace writers.
