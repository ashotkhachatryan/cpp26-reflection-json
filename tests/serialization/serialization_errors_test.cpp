// M3.7: every error the serializer reports, with its type, path, line and
// position.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

using namespace reflect_json;

namespace {

struct Item {
    std::string Name;
    int Stock = 0;
};

struct Order {
    std::vector<Item> Items;
    std::map<std::string, double> Prices;
    std::array<int, 2> Pair{};
};

namespace shop {
template <typename T>
struct Page {
    std::vector<T> Values;
};
} // namespace shop

// Deserializes and returns the exception, which must be thrown.
template <typename T>
JsonSerializationException error_of(std::string_view json) {
    try {
        (void)JsonConvert::DeserializeObject<T>(json);
    } catch (const JsonSerializationException& e) {
        return e;
    }
    FAIL("no JsonSerializationException for " << json);
    return JsonSerializationException("unreachable");
}

} // namespace

TEST_CASE("type names read the way they are written", "[serialization_errors]") {
    CHECK(std::string_view(detail::type_name<std::string>) == "std::string");
    CHECK(std::string_view(detail::type_name<std::map<std::string, std::vector<std::string>>>) ==
          "std::map<std::string, std::vector<std::string>>");
    CHECK(std::string_view(detail::type_name<std::optional<std::string>>) == "std::optional<std::string>");
    CHECK(std::string_view(detail::type_name<Item>) == "Item");
    CHECK(std::string_view(detail::type_name<shop::Page<Item>>) == "shop::Page<Item>");
    CHECK(std::string_view(detail::type_name<short>) == "short int");
}

TEST_CASE("a conversion error names the value, the type and where it is", "[serialization_errors]") {
    const auto e = error_of<Order>(R"({"Items":[{"Name":"a"},{"Name":"b","Stock":null}]})");
    CHECK(std::string(e.what()) ==
          "Error converting value {null} to type 'int'. Path 'Items[1].Stock', line 1, position 47.");
    CHECK(e.Path() == "Items[1].Stock");
    CHECK(e.LineNumber() == 1);
    CHECK(e.LinePosition() == 47);
}

TEST_CASE("errors on later lines", "[serialization_errors]") {
    const auto e = error_of<Order>("{\n  \"Items\": [\n    {\"Name\": null}\n  ]\n}");
    CHECK(std::string(e.what()) ==
          "Error converting value {null} to type 'std::string'. Path 'Items[0].Name', line 3, position 17.");
    CHECK(e.LineNumber() == 3);
}

TEST_CASE("every serializer message", "[serialization_errors]") {
    CHECK(std::string(error_of<Order>(R"({"Items":[5]})").what()) ==
          "Error converting value 5 to type 'Item'. Path 'Items[0]', line 1, position 11.");
    CHECK(std::string(error_of<Order>(R"({"Pair":[1,2,3]})").what()) ==
          "Too many values in a JSON array for type 'std::array<int, 2>', which holds 2. Path 'Pair[2]', line 1, "
          "position 14.");
    CHECK(std::string(error_of<Order>(R"({"Pair":[1]})").what()) ==
          "Too few values in a JSON array for type 'std::array<int, 2>', which holds 2: 1. Path 'Pair', line 1, "
          "position 11.");
    CHECK(std::string(error_of<std::map<int, int>>(R"({"one":1})").what()) ==
          "Could not convert string 'one' to dictionary key type 'int'. Path 'one', line 1, position 7.");
    CHECK(std::string(error_of<Order>(R"({"Items":{}})").what()) ==
          R"(Cannot deserialize the current JSON object (e.g. {"name":"value"}) into type 'std::vector<Item>' )"
          "because the type requires a JSON array (e.g. [1,2,3]) to deserialize correctly. Path 'Items', line 1, "
          "position 10.");
    CHECK(std::string(error_of<Item>("[]").what()) ==
          "Cannot deserialize the current JSON array (e.g. [1,2,3]) into type 'Item' because the type requires a "
          R"(JSON object (e.g. {"name":"value"}) to deserialize correctly. Path '', line 1, position 1.)");
    CHECK(std::string(error_of<std::map<std::string, int>>("[]").what()) ==
          "Cannot deserialize the current JSON array (e.g. [1,2,3]) into type 'std::map<std::string, int>' because "
          R"(the type requires a JSON object (e.g. {"name":"value"}) to deserialize correctly. Path '', line 1, )"
          "position 1.");
    CHECK(std::string(error_of<shop::Page<Item>>("true").what()) ==
          "Error converting value True to type 'shop::Page<Item>'. Path '', line 1, position 4.");
}

TEST_CASE("reader errors come through unchanged", "[serialization_errors]") {
    try {
        (void)JsonConvert::DeserializeObject<Item>(R"({"Stock":1.5})");
        FAIL("no exception");
    } catch (const JsonReaderException& e) {
        CHECK(std::string(e.what()) == "Input string '1.5' is not a valid integer. Path 'Stock', line 1, position 12.");
    }
    try {
        (void)JsonConvert::DeserializeObject<Order>(R"({"Prices":{"x":"cheap"}})");
        FAIL("no exception");
    } catch (const JsonReaderException& e) {
        CHECK(std::string(e.what()) == "Could not convert string to double: cheap. Path 'Prices.x', line 1, position 22.");
    }
}
