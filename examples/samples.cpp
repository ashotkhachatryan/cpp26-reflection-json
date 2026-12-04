// Every example in README.md. scripts/readme.py copies the parts between
// `// [name]` and `// [end]` into it. Each part is also checked here.
#include <reflect_json/converters/date_time_converters.hpp>
#include <reflect_json/dom/jtoken_reader.hpp>
#include <reflect_json/dom/jtoken_writer.hpp>
#include <reflect_json/json_convert.hpp>
#include <reflect_json/serialization/type_registry.hpp>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <print>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace reflect_json;

namespace {
int failures = 0;

void expect(bool holds, int line) {
    if (!holds) {
        ++failures;
        std::println("samples.cpp:{} doesn't hold", line);
    }
}
} // namespace

#define EXPECT(...) expect(static_cast<bool>(__VA_ARGS__), __LINE__)

namespace samples {

// [types]
struct Account {
    std::string Email;
    bool Active = false;
    std::vector<std::string> Roles;
    std::optional<int> Age;
};
// [end]

void objects() {
    // [objects]
    const Account account{.Email = "james@example.com", .Active = true, .Roles = {"User", "Admin"}, .Age = {}};
    const std::string json = JsonConvert::SerializeObject(account);
    // {"Email":"james@example.com","Active":true,"Roles":["User","Admin"],"Age":null}
    const std::string readable = JsonConvert::SerializeObject(account, Formatting::Indented);

    const auto back = JsonConvert::DeserializeObject<Account>(json);
    // [end]
    EXPECT(json == R"({"Email":"james@example.com","Active":true,"Roles":["User","Admin"],"Age":null})");
    EXPECT(readable.contains("\n  \"Active\": true"));
    EXPECT(back.Roles == account.Roles);
}

void collections() {
    // [collections]
    const std::map<std::string, int> points{{"James", 9001}, {"Jo", 3474}};
    const std::string json = JsonConvert::SerializeObject(points); // {"James":9001,"Jo":3474}
    const auto back = JsonConvert::DeserializeObject<std::map<std::string, int>>(json);
    const auto games = JsonConvert::DeserializeObject<std::vector<std::string>>("['Starcraft','Halo']");
    // [end]
    EXPECT(json == R"({"James":9001,"Jo":3474})");
    EXPECT(back == points);
    EXPECT(games.size() == 2);
}

void populate() {
    // [populate]
    Account account{.Email = "james@example.com", .Active = true, .Roles = {"User"}, .Age = {}};
    JsonConvert::PopulateObject(R"({"Active":false,"Roles":["Expired"]})", account);
    // Email is kept; Roles is now User, Expired
    // [end]
    EXPECT(!account.Active);
    EXPECT(account.Roles == std::vector<std::string>{"User", "Expired"});
}

void files(const std::string& path) {
    // [files]
    const JsonSerializer serializer;
    {
        std::ofstream file(path);
        JsonTextWriter writer(file);
        serializer.Serialize(writer, Account{.Email = "a@b.c", .Active = true, .Roles = {}, .Age = {}});
    }
    std::ifstream file(path);
    JsonTextReader reader(file);
    const auto account = serializer.Deserialize<Account>(reader);
    // [end]
    EXPECT(account.Email == "a@b.c");
}

// [annotations]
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
// [end]

void annotations() {
    EXPECT(JsonConvert::SerializeObject(Video{.Name = "n", .Id = 1, .Length = {}, .Password = "p"}) ==
           R"({"Id":1,"name":"n"})");
    EXPECT(JsonConvert::SerializeObject(File{"a", "b"}) == R"({"Name":"a"})");
    EXPECT(JsonConvert::SerializeObject(Row{"x"}) == R"({"first_name":"x"})");
    bool thrown = false;
    try {
        (void)JsonConvert::DeserializeObject<Video>(R"({"name":"n"})");
    } catch (const JsonSerializationException&) {
        thrown = true;
    }
    EXPECT(thrown);
}

// [constructor]
class User {
public:
    User() = default;
    [[=JsonConstructor{}]] User(std::string name, bool enabled) : Name(std::move(name)), Enabled(enabled) {}

    std::string Name;
    bool Enabled = false;
};
// [end]

void constructor() {
    const auto user = JsonConvert::DeserializeObject<User>(R"({"Name":"x","Enabled":true})");
    EXPECT(user.Name == "x" && user.Enabled);
}

// [conditional]
struct Employee {
    std::string Name;
    std::optional<std::string> Manager;

    bool ShouldSerializeManager() const { return Manager != Name; }
};
// [end]

void conditional() {
    EXPECT(JsonConvert::SerializeObject(Employee{"a", "a"}) == R"({"Name":"a"})");
    EXPECT(JsonConvert::SerializeObject(Employee{"a", "b"}) == R"({"Name":"a","Manager":"b"})");
}

// [extension]
struct Directory {
    std::string Name;
    [[=JsonExtensionData{}]] std::map<std::string, std::unique_ptr<JToken>> Rest;
};
// [end]

void extension() {
    const std::string json = R"({"Name":"a","Domain":"CORP"})";
    const auto directory = JsonConvert::DeserializeObject<Directory>(json);
    EXPECT(directory.Rest.contains("Domain"));
    EXPECT(JsonConvert::SerializeObject(directory) == json);
}

// [callbacks]
struct Order {
    int Price = 0;
    int Count = 0;
    [[=JsonIgnore{}]] int Total = 0;

    [[=OnDeserialized{}]] void finish() { Total = Price * Count; }
};
// [end]

void callbacks() { EXPECT(JsonConvert::DeserializeObject<Order>(R"({"Price":2,"Count":3})").Total == 6); }

// [converter]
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
// [end]

void converters() {
    EXPECT(JsonConvert::SerializeObject(Package{{1, 2}}) == R"({"Current":"1.2"})");
    // [converter settings]
    JsonSerializerSettings settings;
    settings.Converters = {std::make_shared<VersionConverter>()}; // for every Version
    const std::string json = JsonConvert::SerializeObject(Version{1, 2}, settings); // "1.2"
    // [end]
    EXPECT(json == R"("1.2")");
    EXPECT(JsonConvert::DeserializeObject<Version>(json, settings).Minor == 2);
}

// [enums]
enum class [[=JsonConverterAttribute<StringEnumConverter>{}]] Status { Active, OnHold [[=EnumMember{.Value = str("on_hold")}]] };
// [end]

void enums() {
    EXPECT(JsonConvert::SerializeObject(Status::OnHold) == R"("on_hold")");
    EXPECT(JsonConvert::DeserializeObject<Status>(R"("Active")") == Status::Active);
}

void settings() {
    // [settings]
    JsonSerializerSettings settings;
    settings.Formatting = Formatting::Indented;
    settings.NullValueHandling = NullValueHandling::Ignore;
    settings.DefaultValueHandling = DefaultValueHandling::Ignore;
    settings.MissingMemberHandling = MissingMemberHandling::Error;
    settings.DateFormatString = "yyyy-MM-dd";
    settings.MaxDepth = 64;
    const std::string json = JsonConvert::SerializeObject(Account{}, settings);
    // [end]
    EXPECT(!json.contains("Age"));
    bool thrown = false;
    try {
        (void)JsonConvert::DeserializeObject<Account>(R"({"Unknown":1})", settings);
    } catch (const JsonSerializationException&) {
        thrown = true;
    }
    EXPECT(thrown);
}

void naming() {
    // [naming]
    const auto resolver = std::make_shared<DefaultContractResolver>();
    resolver->NamingStrategy(CamelCaseNamingStrategy{});
    JsonSerializerSettings settings;
    settings.ContractResolver = resolver;
    const std::string json = JsonConvert::SerializeObject(Employee{"a", "b"}, settings); // {"name":"a","manager":"b"}
    // [end]
    EXPECT(json == R"({"name":"a","manager":"b"})");
}

// [resolver]
class StarResolver : public DefaultContractResolver {
protected:
    void CreateProperty(JsonContractProperty& property) const override {
        DefaultContractResolver::CreateProperty(property);
        property.PropertyName = "x-" + property.UnderlyingName;
        property.Ignored = property.UnderlyingName == "Password";
    }
};
// [end]

void resolver() {
    JsonSerializerSettings settings;
    settings.ContractResolver = std::make_shared<StarResolver>();
    EXPECT(JsonConvert::SerializeObject(Employee{"a", "b"}, settings) == R"({"x-Name":"a","x-Manager":"b"})");
}

void errors() {
    // [errors]
    std::vector<std::string> messages;
    JsonSerializerSettings settings;
    settings.Error = [&](ErrorEventArgs& args) {
        messages.push_back(args.ErrorContext.Path);
        args.ErrorContext.Handled = true;
    };
    const auto numbers = JsonConvert::DeserializeObject<std::vector<int>>(R"([1,"x",3])", settings); // 1, 3
    // [end]
    EXPECT(numbers == std::vector<int>{1, 3});
    EXPECT(messages == std::vector<std::string>{"[1]"});
}

// [types named]
struct Animal {
    virtual ~Animal() = default;
    std::string Name;
};
struct Dog : Animal {
    bool Good = true;
};
// [end]

void type_names() {
    // [type names]
    RegisterType<Animal>();
    RegisterType<Dog>();
    JsonSerializerSettings settings;
    settings.TypeNameHandling = TypeNameHandling::Auto;
    std::vector<std::unique_ptr<Animal>> animals;
    animals.push_back(std::make_unique<Dog>());
    const std::string json = JsonConvert::SerializeObject(animals, settings);
    // [{"$type":"samples.Dog","Name":"","Good":true}]
    const auto back = JsonConvert::DeserializeObject<std::vector<std::unique_ptr<Animal>>>(json, settings);
    // [end]
    EXPECT(json == R"([{"$type":"samples.Dog","Name":"","Good":true}])");
    EXPECT(dynamic_cast<const Dog*>(back.at(0).get()) != nullptr);
}

// [references]
struct Person {
    std::string Name;
    std::shared_ptr<Person> Friend;
};
// [end]

void references() {
    // [preserve]
    const auto ada = std::make_shared<Person>("Ada");
    JsonSerializerSettings settings;
    settings.PreserveReferencesHandling = PreserveReferencesHandling::Objects;
    const std::string json = JsonConvert::SerializeObject(std::vector{ada, ada}, settings);
    // [{"$id":"1","Name":"Ada","Friend":null},{"$ref":"1"}]
    const auto back = JsonConvert::DeserializeObject<std::vector<std::shared_ptr<Person>>>(json, settings);
    // [end]
    EXPECT(json == R"([{"$id":"1","Name":"Ada","Friend":null},{"$ref":"1"}])");
    EXPECT(back.at(0) == back.at(1));
    JsonSerializerSettings ignore;
    ignore.ReferenceLoopHandling = ReferenceLoopHandling::Ignore;
    ada->Friend = ada;
    EXPECT(JsonConvert::SerializeObject(ada, ignore) == R"({"Name":"Ada"})");
    ada->Friend.reset();
}

void reader() {
    // [reader]
    JsonTextReader reader(R"({"CPU":"Intel","Drives":[1,2]})");
    while (reader.Read()) {
        const JsonToken type = reader.TokenType();  // StartObject, PropertyName, String, ...
        const std::string path = reader.Path();     // "", "CPU", "CPU", "Drives", ...
        (void)type;
        (void)path;
    }
    // [end]
    EXPECT(reader.Depth() == 0);
}

void many() {
    // [many]
    JsonTextReader reader("{\"Name\":\"a\"} {\"Name\":\"b\"}");
    reader.SupportMultipleContent(true);
    const JsonSerializer serializer;
    std::vector<Employee> employees;
    while (reader.Read()) {
        employees.push_back(serializer.Deserialize<Employee>(reader));
    }
    // [end]
    EXPECT(employees.size() == 2);
}

void writer() {
    // [writer]
    std::string json;
    JsonTextWriter writer(json);
    writer.Formatting(Formatting::Indented);
    writer.WriteStartObject();
    writer.WritePropertyName("CPU");
    writer.WriteValue("Intel");
    writer.WriteComment("a comment");
    writer.WriteEndObject();
    // [end]
    EXPECT(json.contains("\"CPU\": \"Intel\""));
}

void nodes() {
    // [nodes]
    JObject o = JObject::Parse(R"({"Title":"Post","Tags":["a","b"],"Author":{"Name":"Ada"}})");
    const auto title = o["Title"].Value<std::string>();
    const auto second = o["Tags"][1].Value<std::string>();
    o.Item("Title", "New title");
    o.Add("Views", 10);
    o.Remove("Tags");
    const std::string json = o.ToString(Formatting::None);
    // {"Title":"New title","Author":{"Name":"Ada"},"Views":10}
    // [end]
    EXPECT(title == "Post" && second == "b");
    EXPECT(json == R"({"Title":"New title","Author":{"Name":"Ada"},"Views":10})");
    // [node conversion]
    const JObject from = JObject::FromObject(Employee{"a", "b"});
    const auto employee = from.ToObject<Employee>();
    const bool equal = JToken::DeepEquals(from, *from.DeepClone());
    // [end]
    EXPECT(employee.Manager == "b");
    EXPECT(equal);
    // [merge]
    JObject target = JObject::Parse(R"({"A":1,"List":[1]})");
    target.Merge(JObject::Parse(R"({"B":2,"List":[1,2]})"), {.MergeArrayHandling = MergeArrayHandling::Union});
    // {"A":1,"List":[1,2],"B":2}
    // [end]
    EXPECT(target.ToString(Formatting::None) == R"({"A":1,"List":[1,2],"B":2})");
    // [node writer]
    JTokenWriter writer;
    writer.WriteStartArray();
    writer.WriteValue(1);
    writer.WriteEndArray();
    JTokenReader reader(*writer.Token());
    // [end]
    EXPECT(reader.Read());
}

void paths() {
    // [paths]
    const auto store = JToken::Parse(R"({"Items":[{"Name":"Ball","Price":5},{"Name":"Car","Price":50}]})");
    const JToken* first = std::as_const(*store).SelectToken("Items[0].Name");            // "Ball"
    const auto dear = std::as_const(*store).SelectTokens("$.Items[?(@.Price > 10)].Name"); // "Car"
    const auto all = std::as_const(*store).SelectTokens("$..Name");                      // "Ball", "Car"
    // [end]
    EXPECT(first->Value<std::string>() == "Ball");
    EXPECT(std::ranges::distance(dear.begin(), dear.end()) == 1);
    EXPECT(std::ranges::distance(all.begin(), all.end()) == 2);
}

void raw() {
    // [raw]
    JObject o;
    o.Add("Script", JRaw("new Date(1)"));
    // {"Script":new Date(1)}
    // [end]
    EXPECT(o.ToString(Formatting::None) == R"({"Script":new Date(1)})");
}

// [dates]
struct Event {
    DateTime When;
    std::chrono::sys_seconds Logged;
};
// [end]

void dates() {
    // [date settings]
    const Event event{DateTime::Parse("2026-12-04T10:30:00Z"), std::chrono::sys_days{std::chrono::December / 4 / 2026}};
    JsonSerializerSettings settings;
    settings.DateFormatString = "yyyy-MM-dd";
    const std::string json = JsonConvert::SerializeObject(event, settings); // {"When":"2026-12-04","Logged":"2026-12-04"}
    settings.DateFormatString.reset();
    settings.DateFormatHandling = DateFormatHandling::MicrosoftDateFormat;
    settings.DateTimeZoneHandling = DateTimeZoneHandling::Utc;
    const std::string microsoft = JsonConvert::SerializeObject(event, settings);
    // {"When":"\/Date(1796380200000)\/","Logged":"\/Date(1796342400000)\/"}
    // [end]
    EXPECT(json == R"({"When":"2026-12-04","Logged":"2026-12-04"})");
    EXPECT(microsoft == R"({"When":"\/Date(1796380200000)\/","Logged":"\/Date(1796342400000)\/"})");
}

// [creation]
struct Bank {
    explicit Bank(std::string name) : Name(std::move(name)) {}
    std::string Name;
    int Balance = 0;
};

class BankConverter : public CustomCreationConverter<Bank> {
public:
    Bank Create() const override { return Bank("central"); }
};
// [end]

void creation() {
    JsonSerializerSettings settings;
    settings.Converters = {std::make_shared<BankConverter>()};
    const auto bank = JsonConvert::DeserializeObject<Bank>(R"({"Balance":5})", settings);
    EXPECT(bank.Name == "central" && bank.Balance == 5);
}

void metadata() {
    // [metadata]
    JsonSerializerSettings settings;
    settings.TypeNameHandling = TypeNameHandling::Auto;
    settings.MetadataPropertyHandling = MetadataPropertyHandling::ReadAhead; // $type need not come first
    const auto animal =
        JsonConvert::DeserializeObject<std::unique_ptr<Animal>>(R"({"Name":"Rex","$type":"samples.Dog"})", settings);
    // [end]
    EXPECT(dynamic_cast<const Dog*>(animal.get()) != nullptr);
}

// [default value]
struct Options {
    [[=DefaultValue{8}]] int Threads = 8;
    std::string Name;
};
// [end]

void defaults() {
    // [default settings]
    JsonConvert::DefaultSettings([] {
        JsonSerializerSettings settings;
        settings.DefaultValueHandling = DefaultValueHandling::Ignore;
        return settings;
    });
    const std::string json = JsonConvert::SerializeObject(Options{.Threads = 8, .Name = "x"}); // {"Name":"x"}
    JsonConvert::DefaultSettings({});
    // [end]
    EXPECT(json == R"({"Name":"x"})");
}

} // namespace samples

int main(int argc, char** argv) {
    using namespace samples;
    objects();
    collections();
    populate();
    files(argc > 1 ? argv[1] : "samples.json");
    annotations();
    constructor();
    conditional();
    extension();
    callbacks();
    converters();
    enums();
    settings();
    naming();
    resolver();
    errors();
    type_names();
    references();
    reader();
    many();
    writer();
    nodes();
    paths();
    raw();
    dates();
    creation();
    metadata();
    defaults();
    return failures == 0 ? 0 : 1;
}
