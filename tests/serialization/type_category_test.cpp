// M3.1: the category the serializer gives each type.
#include <reflect_json/serialization/type_category.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <variant>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace reflect_json;

namespace {

struct Point {
    int x;
    int y;
};

enum class Color { red, green };
enum Plain { one, two };

union Number {
    int i;
    float f;
};

// A class that is a range but should be written as an object.
struct Grid {
    std::vector<int> cells;
    auto begin() const { return cells.begin(); }
    auto end() const { return cells.end(); }
};

} // namespace

template <>
struct reflect_json::type_category_override<Grid> {
    static constexpr type_category value = type_category::object;
};

TEST_CASE("primitives", "[type_category]") {
    STATIC_REQUIRE(category_of<bool> == type_category::primitive);
    STATIC_REQUIRE(category_of<int> == type_category::primitive);
    STATIC_REQUIRE(category_of<unsigned char> == type_category::primitive);
    STATIC_REQUIRE(category_of<signed char> == type_category::primitive);
    STATIC_REQUIRE(category_of<std::int64_t> == type_category::primitive);
    STATIC_REQUIRE(category_of<std::uint16_t> == type_category::primitive);
    STATIC_REQUIRE(category_of<float> == type_category::primitive);
    STATIC_REQUIRE(category_of<double> == type_category::primitive);
    STATIC_REQUIRE(category_of<BigInteger> == type_category::primitive);
    STATIC_REQUIRE(category_of<const int> == type_category::primitive);
}

TEST_CASE("strings", "[type_category]") {
    STATIC_REQUIRE(category_of<std::string> == type_category::string);
    STATIC_REQUIRE(category_of<std::string_view> == type_category::string);
    STATIC_REQUIRE(category_of<const char*> == type_category::string);
    STATIC_REQUIRE(category_of<char> == type_category::string);
    STATIC_REQUIRE(category_of<char[8]> == type_category::string);
    STATIC_REQUIRE(category_of<const char[8]> == type_category::string);
    STATIC_REQUIRE(category_of<const std::string> == type_category::string);
}

TEST_CASE("bytes", "[type_category]") {
    STATIC_REQUIRE(category_of<std::vector<std::uint8_t>> == type_category::bytes);
    STATIC_REQUIRE(category_of<std::vector<std::byte>> == type_category::bytes);
    // Other containers of bytes are arrays of numbers.
    STATIC_REQUIRE(category_of<std::array<std::uint8_t, 4>> == type_category::sequence);
    STATIC_REQUIRE(category_of<std::list<std::uint8_t>> == type_category::sequence);
}

TEST_CASE("enums", "[type_category]") {
    STATIC_REQUIRE(category_of<Color> == type_category::enumeration);
    STATIC_REQUIRE(category_of<Plain> == type_category::enumeration);
    STATIC_REQUIRE(category_of<std::byte> == type_category::enumeration);
}

TEST_CASE("nullables", "[type_category]") {
    STATIC_REQUIRE(category_of<std::optional<int>> == type_category::nullable);
    STATIC_REQUIRE(category_of<std::unique_ptr<Point>> == type_category::nullable);
    STATIC_REQUIRE(category_of<std::shared_ptr<std::string>> == type_category::nullable);
    STATIC_REQUIRE(category_of<Point*> == type_category::nullable);
    STATIC_REQUIRE(category_of<const Point*> == type_category::nullable);
}

TEST_CASE("sequences", "[type_category]") {
    STATIC_REQUIRE(category_of<std::vector<int>> == type_category::sequence);
    STATIC_REQUIRE(category_of<std::list<std::string>> == type_category::sequence);
    STATIC_REQUIRE(category_of<std::deque<Point>> == type_category::sequence);
    STATIC_REQUIRE(category_of<std::set<int>> == type_category::sequence);
    STATIC_REQUIRE(category_of<std::unordered_set<int>> == type_category::sequence);
    STATIC_REQUIRE(category_of<std::array<int, 3>> == type_category::sequence);
    STATIC_REQUIRE(category_of<std::vector<bool>> == type_category::sequence);
    STATIC_REQUIRE(category_of<int[3]> == type_category::sequence);
}

TEST_CASE("maps", "[type_category]") {
    STATIC_REQUIRE(category_of<std::map<std::string, int>> == type_category::map);
    STATIC_REQUIRE(category_of<std::unordered_map<int, Point>> == type_category::map);
    STATIC_REQUIRE(category_of<std::multimap<std::string, int>> == type_category::map);
}

TEST_CASE("variants", "[type_category]") {
    STATIC_REQUIRE(category_of<std::variant<int, std::string>> == type_category::variant);
    STATIC_REQUIRE(category_of<const std::variant<std::monostate>> == type_category::variant);
}

TEST_CASE("tuples", "[type_category]") {
    STATIC_REQUIRE(category_of<std::pair<int, std::string>> == type_category::tuple);
    STATIC_REQUIRE(category_of<std::tuple<int, double, Point>> == type_category::tuple);
    STATIC_REQUIRE(category_of<std::tuple<>> == type_category::tuple);
}

TEST_CASE("objects and the rest", "[type_category]") {
    STATIC_REQUIRE(category_of<Point> == type_category::object);
    STATIC_REQUIRE(category_of<Number> == type_category::unsupported);
    STATIC_REQUIRE(category_of<void> == type_category::unsupported);
    STATIC_REQUIRE(category_of<void (*)()> == type_category::unsupported);
    STATIC_REQUIRE(category_of<wchar_t> == type_category::unsupported);
}

TEST_CASE("an override changes the category", "[type_category]") {
    STATIC_REQUIRE(std::ranges::range<Grid>);
    STATIC_REQUIRE(category_of<Grid> == type_category::object);
    STATIC_REQUIRE(category_of<const Grid> == type_category::object);
}
