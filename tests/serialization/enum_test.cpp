// M5.1: enums as integers, read from numbers or names.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <map>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

enum class Color { Red = 1, Green = 2, Blue = 4 };
enum Plain : std::uint8_t { First, Second };
enum class Signed : std::int16_t { Low = -5, High = 5 };

struct Paint {
    Color Shade = Color::Red;
    Plain Order = First;
};

} // namespace

TEST_CASE("enums are written as their numbers", "[enum]") {
    CHECK(JsonConvert::SerializeObject(Color::Blue) == "4");
    CHECK(JsonConvert::SerializeObject(Second) == "1");
    CHECK(JsonConvert::SerializeObject(Signed::Low) == "-5");
    CHECK(JsonConvert::SerializeObject(Paint{.Shade = Color::Green}) == R"({"Shade":2,"Order":0})");
    // A value without a name is still a number.
    CHECK(JsonConvert::SerializeObject(static_cast<Color>(3)) == "3");
}

TEST_CASE("enums are read from numbers", "[enum]") {
    CHECK(JsonConvert::DeserializeObject<Color>("2") == Color::Green);
    CHECK(JsonConvert::DeserializeObject<Signed>("-5") == Signed::Low);
    // Values without a name are kept.
    CHECK(JsonConvert::DeserializeObject<Color>("7") == static_cast<Color>(7));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Plain>("300"), StartsWith("Error converting value 300 to type"));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Color>("1.5"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Color>("true"), JsonSerializationException);
}

TEST_CASE("enums are read from names", "[enum]") {
    CHECK(JsonConvert::DeserializeObject<Color>(R"("Blue")") == Color::Blue);
    CHECK(JsonConvert::DeserializeObject<Color>(R"("blue")") == Color::Blue);
    CHECK(JsonConvert::DeserializeObject<Color>(R"("  Green ")") == Color::Green);
    CHECK(JsonConvert::DeserializeObject<Plain>(R"("second")") == Second);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Color>(R"("Purple")"),
                      "Error converting value \"Purple\" to type 'Color'. Path '', line 1, position 8.");
}

TEST_CASE("enums are read from numbers in strings", "[enum]") {
    CHECK(JsonConvert::DeserializeObject<Color>(R"("4")") == Color::Blue);
    CHECK(JsonConvert::DeserializeObject<Color>(R"(" +2 ")") == Color::Green);
    CHECK(JsonConvert::DeserializeObject<Signed>(R"("-5")") == Signed::Low);
    CHECK(JsonConvert::DeserializeObject<Color>(R"("9")") == static_cast<Color>(9));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Color>(R"("")"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Color>(R"("   ")"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Color>(R"("4x")"), JsonSerializationException);
}

TEST_CASE("comma-separated names combine their values", "[enum]") {
    CHECK(JsonConvert::DeserializeObject<Color>(R"("Red, Blue")") == static_cast<Color>(5));
    CHECK(JsonConvert::DeserializeObject<Color>(R"("red,green ,BLUE")") == static_cast<Color>(7));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Color>(R"("Red,")"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Color>(R"("Red, Purple")"), JsonSerializationException);
}

TEST_CASE("enum members, sequences and map keys", "[enum]") {
    const auto paint = JsonConvert::DeserializeObject<Paint>(R"({"Shade":"green","Order":1})");
    CHECK(paint.Shade == Color::Green);
    CHECK(paint.Order == Second);
    CHECK(JsonConvert::DeserializeObject<std::vector<Color>>(R"([1,"Blue"])") ==
          std::vector<Color>{Color::Red, Color::Blue});
    const auto map = JsonConvert::DeserializeObject<std::map<Color, int>>(R"({"Red":1,"green":2,"4":3,"Red, Green":4})");
    CHECK(map.at(Color::Red) == 1);
    CHECK(map.at(Color::Green) == 2);
    CHECK(map.at(Color::Blue) == 3);
    CHECK(map.at(static_cast<Color>(3)) == 4);
}
