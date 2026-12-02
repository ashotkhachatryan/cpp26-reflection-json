// M3.3: serializing values with JsonConvert::SerializeObject and JsonSerializer.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace reflect_json;

namespace {

struct Product {
    std::string Name;
    double Price = 0;
    std::vector<std::string> Sizes;
};

enum class Color { Red, Green = 5, Blue };
enum Small : std::uint8_t { Tiny = 1 };
enum class Alias { First = 1, Same = 1, Other = 2 };

struct Everything {
    bool flag = true;
    int number = -7;
    std::uint64_t big = std::numeric_limits<std::uint64_t>::max();
    float single = 1.5f;
    double whole = 2.0;
    char letter = 'x';
    std::string text = "hi";
    Color color = Color::Blue;
    Small small = Tiny;
    std::optional<int> missing;
    std::optional<int> present = 3;
};

struct Node {
    int value = 0;
    std::unique_ptr<Node> next;
};

struct Entity {
    int Id = 1;
};
struct User : Entity {
    std::string Email = "e@x";
};

int global = 42;

struct Odd {
    unsigned flags : 3 = 5;
    const int version = 2;
    int& ref = global;
    int arr[3] = {1, 2, 3};
};

} // namespace

TEST_CASE("an object with its members in order", "[serialize]") {
    const Product product{.Name = "Apple", .Price = 3.99, .Sizes = {"Small", "Medium", "Large"}};
    CHECK(JsonConvert::SerializeObject(product) == R"({"Name":"Apple","Price":3.99,"Sizes":["Small","Medium","Large"]})");
}

TEST_CASE("indented output", "[serialize]") {
    const Product product{.Name = "Apple", .Price = 3.99, .Sizes = {"Small"}};
    CHECK(JsonConvert::SerializeObject(product, Formatting::Indented) == R"({
  "Name": "Apple",
  "Price": 3.99,
  "Sizes": [
    "Small"
  ]
})");
}

TEST_CASE("every primitive member", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(Everything{}) ==
          R"({"flag":true,"number":-7,"big":18446744073709551615,"single":1.5,"whole":2.0,"letter":"x",)"
          R"("text":"hi","color":6,"small":1,"missing":null,"present":3})");
}

TEST_CASE("top-level values", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(1) == "1");
    CHECK(JsonConvert::SerializeObject(0.5) == "0.5");
    CHECK(JsonConvert::SerializeObject(std::string("a\"b")) == R"("a\"b")");
    CHECK(JsonConvert::SerializeObject("c string") == R"("c string")");
    CHECK(JsonConvert::SerializeObject(std::string_view("view")) == R"("view")");
    const char buffer[8] = "ab";
    CHECK(JsonConvert::SerializeObject(buffer) == R"("ab")");
    const char full[2] = {'x', 'y'};
    CHECK(JsonConvert::SerializeObject(full) == R"("xy")");
    CHECK(JsonConvert::SerializeObject(true) == "true");
    CHECK(JsonConvert::SerializeObject(std::optional<std::string>()) == "null");
    CHECK(JsonConvert::SerializeObject(Color::Green) == "5");
    CHECK(JsonConvert::SerializeObject(BigInteger::Parse("123456789012345678901234567890")) ==
          "123456789012345678901234567890");
    CHECK(JsonConvert::SerializeObject(std::numeric_limits<double>::quiet_NaN()) == R"("NaN")");
}

TEST_CASE("sequences", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(std::vector<int>{1, 2, 3}) == "[1,2,3]");
    CHECK(JsonConvert::SerializeObject(std::vector<int>{}) == "[]");
    CHECK(JsonConvert::SerializeObject(std::list<std::string>{"a", "b"}) == R"(["a","b"])");
    CHECK(JsonConvert::SerializeObject(std::deque<double>{1.0, 2.5}) == "[1.0,2.5]");
    CHECK(JsonConvert::SerializeObject(std::set<int>{3, 1, 2}) == "[1,2,3]");
    CHECK(JsonConvert::SerializeObject(std::array<int, 2>{4, 5}) == "[4,5]");
    CHECK(JsonConvert::SerializeObject(std::vector<bool>{true, false}) == "[true,false]");
    CHECK(JsonConvert::SerializeObject(std::vector<std::vector<int>>{{1}, {}, {2, 3}}) == "[[1],[],[2,3]]");
    const int c_array[] = {7, 8};
    CHECK(JsonConvert::SerializeObject(c_array) == "[7,8]");
    // Byte containers other than vectors are arrays of numbers.
    CHECK(JsonConvert::SerializeObject(std::array<std::uint8_t, 2>{1, 255}) == "[1,255]");
}

TEST_CASE("byte vectors are base64", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(std::vector<std::uint8_t>{1, 2, 3}) == R"("AQID")");
    CHECK(JsonConvert::SerializeObject(std::vector<std::byte>{std::byte{1}, std::byte{2}, std::byte{3}}) ==
          R"("AQID")");
}

TEST_CASE("maps", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(std::map<std::string, int>{{"b", 2}, {"a", 1}}) == R"({"a":1,"b":2})");
    CHECK(JsonConvert::SerializeObject(std::map<std::string, int>{}) == "{}");
    CHECK(JsonConvert::SerializeObject(std::map<std::string, std::optional<int>>{{"x", std::nullopt}}) ==
          R"({"x":null})");
    CHECK(JsonConvert::SerializeObject(std::unordered_map<std::string, std::vector<int>>{{"k", {1}}}) ==
          R"({"k":[1]})");
}

TEST_CASE("map keys become property names", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(std::map<int, std::string>{{-1, "a"}, {2, "b"}}) == R"({"-1":"a","2":"b"})");
    CHECK(JsonConvert::SerializeObject(std::map<bool, int>{{false, 0}, {true, 1}}) == R"({"False":0,"True":1})");
    CHECK(JsonConvert::SerializeObject(std::map<double, int>{{1.0, 1}, {1.5, 2}, {1e20, 3}}) ==
          R"({"1":1,"1.5":2,"1E+20":3})");
    CHECK(JsonConvert::SerializeObject(std::map<float, int>{{2.0f, 1}}) == R"({"2":1})");
    CHECK(JsonConvert::SerializeObject(std::map<char, int>{{'c', 1}}) == R"({"c":1})");
    CHECK(JsonConvert::SerializeObject(std::map<std::string_view, int>{{"v", 1}}) == R"({"v":1})");
    CHECK(JsonConvert::SerializeObject(std::map<Color, int>{{Color::Red, 1}, {static_cast<Color>(9), 2}}) ==
          R"({"Red":1,"9":2})");
    // A value two enumerators share is written with the first one's name.
    CHECK(JsonConvert::SerializeObject(std::map<Alias, int>{{Alias::First, 1}, {Alias::Other, 2}}) ==
          R"({"First":1,"Other":2})");
}

TEST_CASE("tuples are objects with Item1, Item2 and so on", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(std::pair<int, std::string>{500, "x"}) == R"({"Item1":500,"Item2":"x"})");
    CHECK(JsonConvert::SerializeObject(std::tuple<int, bool, double>{1, true, 2.5}) ==
          R"({"Item1":1,"Item2":true,"Item3":2.5})");
    CHECK(JsonConvert::SerializeObject(std::tuple<>{}) == "{}");
}

TEST_CASE("nullables", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(std::make_unique<int>(4)) == "4");
    CHECK(JsonConvert::SerializeObject(std::unique_ptr<int>()) == "null");
    CHECK(JsonConvert::SerializeObject(std::make_shared<std::string>("s")) == R"("s")");
    const int value = 9;
    const int* pointer = &value;
    CHECK(JsonConvert::SerializeObject(pointer) == "9");
    CHECK(JsonConvert::SerializeObject(static_cast<const int*>(nullptr)) == "null");
    CHECK(JsonConvert::SerializeObject(static_cast<const char*>(nullptr)) == "null");
}

TEST_CASE("a recursive type", "[serialize]") {
    Node list{.value = 1, .next = std::make_unique<Node>(Node{.value = 2, .next = nullptr})};
    CHECK(JsonConvert::SerializeObject(list) == R"({"value":1,"next":{"value":2,"next":null}})");
}

TEST_CASE("base class members come first", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(User{}) == R"({"Id":1,"Email":"e@x"})");
}

TEST_CASE("bit-fields, const, reference and array members are written", "[serialize]") {
    CHECK(JsonConvert::SerializeObject(Odd{}) == R"({"flags":5,"version":2,"ref":42,"arr":[1,2,3]})");
}

TEST_CASE("objects inside containers", "[serialize]") {
    const std::vector<Product> products{{.Name = "A", .Price = 1, .Sizes = {}}, {.Name = "B", .Price = 2.5, .Sizes = {"S"}}};
    CHECK(JsonConvert::SerializeObject(products) ==
          R"([{"Name":"A","Price":1.0,"Sizes":[]},{"Name":"B","Price":2.5,"Sizes":["S"]}])");
    const std::map<std::string, Product> by_name{{"a", {.Name = "A", .Price = 1, .Sizes = {}}}};
    CHECK(JsonConvert::SerializeObject(by_name) == R"({"a":{"Name":"A","Price":1.0,"Sizes":[]}})");
}

TEST_CASE("JsonSerializer writes to any JsonWriter", "[serialize]") {
    std::ostringstream stream;
    JsonTextWriter writer(stream);
    JsonSerializer serializer;
    CHECK_FALSE(serializer.Formatting().has_value());
    writer.WriteStartArray();
    serializer.Serialize(writer, Product{.Name = "A", .Price = 1, .Sizes = {}});
    serializer.Serialize(writer, 2);
    writer.WriteEndArray();
    writer.Flush();
    CHECK(stream.str() == R"([{"Name":"A","Price":1.0,"Sizes":[]},2])");
}

TEST_CASE("the serializer's Formatting applies while it writes", "[serialize]") {
    std::string out;
    JsonTextWriter writer(out);
    JsonSerializer serializer;
    serializer.Formatting(Formatting::Indented);
    serializer.Serialize(writer, std::vector<int>{1});
    CHECK(out == "[\n  1\n]");
    CHECK(writer.Formatting() == Formatting::None);
}

TEST_CASE("the writer's Formatting is restored after an error", "[serialize]") {
    std::string out;
    JsonTextWriter writer(out);
    JsonSerializer serializer;
    serializer.Formatting(Formatting::Indented);
    writer.Close();
    CHECK_THROWS_AS(serializer.Serialize(writer, 1), JsonWriterException);
    CHECK(writer.Formatting() == Formatting::None);
}
