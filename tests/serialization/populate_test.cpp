// M3.6: filling existing values with JsonConvert::PopulateObject.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Person {
    std::string Name;
    int Age = 0;
    std::vector<std::string> Tags;
};

struct Store {
    std::string Name;
    std::map<std::string, int> Stock;
    Person Manager;
};

} // namespace

TEST_CASE("populate an object", "[populate]") {
    Person p{.Name = "Old", .Age = 40, .Tags = {"a"}};
    JsonConvert::PopulateObject(R"({"Name":"James","Tags":["b"]})", p);
    CHECK(p.Name == "James");
    CHECK(p.Age == 40);
    CHECK(p.Tags == std::vector<std::string>{"a", "b"});
}

TEST_CASE("populate nested objects in place", "[populate]") {
    Store store{.Name = "S", .Stock = {{"apple", 1}}, .Manager = {.Name = "M", .Age = 50, .Tags = {}}};
    JsonConvert::PopulateObject(R"({"Stock":{"pear":2},"Manager":{"Age":51}})", store);
    CHECK(store.Name == "S");
    CHECK(store.Stock == std::map<std::string, int>{{"apple", 1}, {"pear", 2}});
    CHECK(store.Manager.Name == "M");
    CHECK(store.Manager.Age == 51);
}

TEST_CASE("populate a sequence adds elements", "[populate]") {
    std::vector<std::optional<Person>> people{Person{.Name = "Initial", .Age = 0, .Tags = {}}};
    JsonConvert::PopulateObject(R"([{"Name":"James"}, null])", people);
    REQUIRE(people.size() == 3);
    CHECK(people[0]->Name == "Initial");
    CHECK(people[1]->Name == "James");
    CHECK_FALSE(people[2].has_value());
}

TEST_CASE("populate a map", "[populate]") {
    std::map<std::string, std::string> map{{"Keep", "k"}, {"Name", "old"}};
    JsonConvert::PopulateObject(R"({"Name":"James"})", map);
    CHECK(map == std::map<std::string, std::string>{{"Keep", "k"}, {"Name", "James"}});
}

TEST_CASE("populate a tuple", "[populate]") {
    std::pair<int, std::string> pair{1, "a"};
    JsonConvert::PopulateObject(R"({"Item2":"b"})", pair);
    CHECK(pair == std::pair<int, std::string>{1, "b"});
}

TEST_CASE("JSON that doesn't fit the target", "[populate]") {
    Person p;
    CHECK_THROWS_WITH(JsonConvert::PopulateObject("1", p),
                      "Unexpected initial token 'Integer' when populating object. Expected JSON object or array. "
                      "Path '', line 1, position 1.");
    CHECK_THROWS_WITH(JsonConvert::PopulateObject("[1]", p), StartsWith("Cannot populate JSON array onto type '"));
    std::vector<int> list;
    CHECK_THROWS_WITH(JsonConvert::PopulateObject(R"({"a":1})", list),
                      StartsWith("Cannot populate JSON object onto type '"));
    int number = 0;
    CHECK_THROWS_AS(JsonConvert::PopulateObject("[1]", number), JsonSerializationException);
}

TEST_CASE("JsonSerializer::Populate skips leading comments and needs content", "[populate]") {
    struct ScriptedReader : JsonReader {
        std::vector<std::pair<JsonToken, TokenValue>> tokens;
        std::size_t next = 0;
        bool Read() override {
            if (next == tokens.size()) {
                return false;
            }
            const auto& [token, value] = tokens[next++];
            SetToken(token, value);
            return true;
        }
    };
    ScriptedReader reader;
    reader.tokens = {{JsonToken::Comment, std::string("c")},
                     {JsonToken::StartObject, {}},
                     {JsonToken::PropertyName, std::string("Age")},
                     {JsonToken::Integer, std::int64_t{3}},
                     {JsonToken::EndObject, {}}};
    Person p;
    JsonSerializer().Populate(reader, p);
    CHECK(p.Age == 3);

    ScriptedReader empty;
    CHECK_THROWS_WITH(JsonSerializer().Populate(empty, p), "No JSON content found. Path ''.");
}
