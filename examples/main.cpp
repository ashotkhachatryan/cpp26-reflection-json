// A tour of reflect_json: C++ types to JSON text and back, with no
// per-type code. Build the `reflect_json_example` target and run it.
#include <reflect_json/json_convert.hpp>

#include <map>
#include <optional>
#include <print>
#include <string>
#include <vector>

using reflect_json::Formatting;
using reflect_json::JsonConvert;
using reflect_json::JsonException;

struct Address {
    std::string City;
    std::string Zip;
};

struct Person {
    std::string Name;
    int Age = 0;
    double Height = 0;
    std::vector<std::string> Tags;
    Address Home;
    std::optional<std::string> Email;
};

int main() {
    // Object to JSON text.
    const Person ada{.Name = "Ada",
                     .Age = 36,
                     .Height = 1.70,
                     .Tags = {"math", "engines"},
                     .Home = {.City = "London", .Zip = "N1"},
                     .Email = std::nullopt};
    std::println("SerializeObject:\n{}\n", JsonConvert::SerializeObject(ada));
    std::println("SerializeObject (Indented):\n{}\n", JsonConvert::SerializeObject(ada, Formatting::Indented));

    // JSON text to object. Property names match ignoring case, and
    // properties without a member are skipped.
    const auto alan = JsonConvert::DeserializeObject<Person>(R"({
        "name": "Alan",
        "age": 41,
        "height": 1.78,
        "tags": ["logic", "computing"],
        "home": { "City": "Manchester", "Zip": "M13" },
        "email": "alan@example.com",
        "password": "not a member, so skipped"
    })");
    std::println("DeserializeObject<Person>:");
    std::println("  Name={} Age={} Height={} City={} Email={}\n", alan.Name, alan.Age, alan.Height, alan.Home.City,
                 alan.Email.value_or("<none>"));

    // Collections and maps work the same way.
    const std::vector<Person> people{ada, alan};
    const auto restored = JsonConvert::DeserializeObject<std::vector<Person>>(JsonConvert::SerializeObject(people));
    std::println("Round trip of {} people: first={}, second={}", restored.size(), restored[0].Name, restored[1].Name);
    const std::map<std::string, int> ages{{"Ada", 36}, {"Alan", 41}};
    std::println("A map: {}\n", JsonConvert::SerializeObject(ages));

    // PopulateObject fills an existing value; what the JSON leaves out stays.
    Person updated = ada;
    JsonConvert::PopulateObject(R"({"Age": 37, "Tags": ["poetry"]})", updated);
    std::println("PopulateObject: {}\n", JsonConvert::SerializeObject(updated));

    // Invalid input throws an exception derived from JsonException, with
    // the path, line and position of the problem.
    try {
        (void)JsonConvert::DeserializeObject<Person>(R"({"Name": "Nobody", "Age": "old"})");
    } catch (const JsonException& e) {
        std::println("Expected error: {}", e.what());
    }
}
