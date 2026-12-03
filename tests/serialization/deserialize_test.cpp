// M3.4: deserializing values with JsonConvert::DeserializeObject.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>

using namespace reflect_json;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::StartsWith;

namespace {

struct Product {
    std::string Name;
    double Price = 0;
    int Stock = 0;
    bool Active = false;
};

enum class Color { Red, Green = 5, Blue };

struct Everything {
    bool flag = false;
    int number = 0;
    short small = 0;
    std::int64_t wide = 0;
    std::uint64_t big = 0;
    unsigned char byte = 0;
    float single = 0;
    double dbl = 0;
    char letter = ' ';
    std::string text;
    Color color = Color::Red;
    std::optional<int> maybe = 1;
    BigInteger huge;
};

struct Inner {
    int Value = 0;
};
struct Outer {
    std::string Name;
    Inner Child;
    std::unique_ptr<Inner> Pointer;
    std::shared_ptr<Inner> Shared;
    std::optional<Inner> Maybe;
};

struct Entity {
    int Id = 0;
};
struct User : Entity {
    std::string Email;
};

int global = 7;

struct Odd {
    unsigned flags : 3 = 0;
    const int version = 2;
    int& ref = global;
};

struct CaseTest {
    int value = 0;
    int Value = 0;
    int other = 0;
};

} // namespace

TEST_CASE("an object from JSON", "[deserialize]") {
    const auto product =
        JsonConvert::DeserializeObject<Product>(R"({"Name":"Apple","Price":3.99,"Stock":12,"Active":true})");
    CHECK(product.Name == "Apple");
    CHECK(product.Price == 3.99);
    CHECK(product.Stock == 12);
    CHECK(product.Active);
}

TEST_CASE("a serialized object reads back", "[deserialize]") {
    const Product original{.Name = "Pear", .Price = 0.5, .Stock = -3, .Active = true};
    const auto copy = JsonConvert::DeserializeObject<Product>(JsonConvert::SerializeObject(original));
    CHECK(copy.Name == original.Name);
    CHECK(copy.Price == original.Price);
    CHECK(copy.Stock == original.Stock);
    CHECK(copy.Active == original.Active);
}

TEST_CASE("every primitive member", "[deserialize]") {
    const auto e = JsonConvert::DeserializeObject<Everything>(
        R"({"flag":true,"number":-7,"small":300,"wide":-9223372036854775808,"big":18446744073709551615,)"
        R"("byte":255,"single":1.5,"dbl":2,"letter":"x","text":"hi","color":5,"maybe":null,)"
        R"("huge":123456789012345678901234567890})");
    CHECK(e.flag);
    CHECK(e.number == -7);
    CHECK(e.small == 300);
    CHECK(e.wide == std::numeric_limits<std::int64_t>::min());
    CHECK(e.big == std::numeric_limits<std::uint64_t>::max());
    CHECK(e.byte == 255);
    CHECK(e.single == 1.5f);
    CHECK(e.dbl == 2.0);
    CHECK(e.letter == 'x');
    CHECK(e.text == "hi");
    CHECK(e.color == Color::Green);
    CHECK_FALSE(e.maybe.has_value());
    CHECK(e.huge == BigInteger::Parse("123456789012345678901234567890"));
}

TEST_CASE("values convert as the reader's typed reads do", "[deserialize]") {
    const auto e = JsonConvert::DeserializeObject<Everything>(
        R"({"flag":"true","number":"12","small":"-5","big":"42","dbl":"1.25","text":5.0,"huge":"77"})");
    CHECK(e.flag);
    CHECK(e.number == 12);
    CHECK(e.small == -5);
    CHECK(e.big == 42);
    CHECK(e.dbl == 1.25);
    CHECK(e.text == "5.0");
    CHECK(e.huge == BigInteger::Parse("77"));
    CHECK(JsonConvert::DeserializeObject<Everything>(R"({"text":true})").text == "true");
    CHECK(JsonConvert::DeserializeObject<Everything>(R"({"huge":5})").huge == BigInteger::Parse("5"));
    CHECK(JsonConvert::DeserializeObject<Everything>(R"({"huge":-5})").huge == BigInteger::Parse("-5"));
    CHECK(JsonConvert::DeserializeObject<Everything>(R"({"huge":18446744073709551615})").huge ==
          BigInteger::Parse("18446744073709551615"));
}

TEST_CASE("enums from numbers and names", "[deserialize]") {
    CHECK(JsonConvert::DeserializeObject<Color>("5") == Color::Green);
    CHECK(JsonConvert::DeserializeObject<Color>("9") == static_cast<Color>(9));
    CHECK(JsonConvert::DeserializeObject<Color>(R"("Blue")") == Color::Blue);
    CHECK(JsonConvert::DeserializeObject<Color>(R"("blue")") == Color::Blue);
    CHECK(JsonConvert::DeserializeObject<Color>(R"("6")") == Color::Blue);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Color>(R"("Purple")"),
                      StartsWith(R"(Error converting value "Purple" to type ')"));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Color>("1.5"), JsonSerializationException);
}

TEST_CASE("top-level values", "[deserialize]") {
    CHECK(JsonConvert::DeserializeObject<int>("42") == 42);
    CHECK(JsonConvert::DeserializeObject<std::string>(R"("a\"b")") == "a\"b");
    CHECK(JsonConvert::DeserializeObject<double>("1e3") == 1000.0);
    CHECK(JsonConvert::DeserializeObject<bool>("false") == false);
    CHECK(JsonConvert::DeserializeObject<std::optional<int>>("null") == std::nullopt);
    CHECK(JsonConvert::DeserializeObject<std::optional<int>>("3") == 3);
    CHECK(JsonConvert::DeserializeObject<std::vector<std::uint8_t>>(R"("AQID")") ==
          std::vector<std::uint8_t>{1, 2, 3});
    CHECK(JsonConvert::DeserializeObject<std::vector<std::byte>>(R"("AQ==")") == std::vector<std::byte>{std::byte{1}});
    CHECK(*JsonConvert::DeserializeObject<std::unique_ptr<int>>("5") == 5);
    CHECK(JsonConvert::DeserializeObject<std::unique_ptr<int>>("null") == nullptr);
}

TEST_CASE("nested objects and nullable members", "[deserialize]") {
    const auto outer = JsonConvert::DeserializeObject<Outer>(
        R"({"Name":"o","Child":{"Value":1},"Pointer":{"Value":2},"Shared":{"Value":3},"Maybe":{"Value":4}})");
    CHECK(outer.Name == "o");
    CHECK(outer.Child.Value == 1);
    REQUIRE(outer.Pointer);
    CHECK(outer.Pointer->Value == 2);
    REQUIRE(outer.Shared);
    CHECK(outer.Shared->Value == 3);
    REQUIRE(outer.Maybe);
    CHECK(outer.Maybe->Value == 4);

    const auto empty = JsonConvert::DeserializeObject<Outer>(R"({"Pointer":null,"Shared":null,"Maybe":null})");
    CHECK_FALSE(empty.Pointer);
    CHECK_FALSE(empty.Shared);
    CHECK_FALSE(empty.Maybe);
}

TEST_CASE("unknown properties are skipped and missing members keep their value", "[deserialize]") {
    const auto product = JsonConvert::DeserializeObject<Product>(
        R"({"Unknown":{"deep":[1,{"x":2}]},"Name":"A","Extra":[1,2],"More":null})");
    CHECK(product.Name == "A");
    CHECK(product.Price == 0);
    CHECK(product.Stock == 0);
    CHECK(JsonConvert::DeserializeObject<Product>("{}").Name.empty());
}

TEST_CASE("property names match exactly first, then ignoring case", "[deserialize]") {
    const auto exact = JsonConvert::DeserializeObject<CaseTest>(R"({"value":1,"Value":2,"OTHER":3})");
    CHECK(exact.value == 1);
    CHECK(exact.Value == 2);
    CHECK(exact.other == 3);
    const auto product = JsonConvert::DeserializeObject<Product>(R"({"name":"lower","PRICE":2})");
    CHECK(product.Name == "lower");
    CHECK(product.Price == 2);
}

TEST_CASE("a repeated property keeps the last value", "[deserialize]") {
    CHECK(JsonConvert::DeserializeObject<Product>(R"({"Stock":1,"Stock":2})").Stock == 2);
}

TEST_CASE("base class members are read", "[deserialize]") {
    const auto user = JsonConvert::DeserializeObject<User>(R"({"Email":"e@x","Id":5})");
    CHECK(user.Id == 5);
    CHECK(user.Email == "e@x");
}

TEST_CASE("bit-fields are read; const and reference members are skipped", "[deserialize]") {
    const auto odd = JsonConvert::DeserializeObject<Odd>(R"({"flags":6,"version":{"a":1},"ref":99})");
    CHECK(odd.flags == 6);
    CHECK(odd.version == 2);
    CHECK(global == 7);
}

TEST_CASE("null into a value that can't hold it", "[deserialize]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Product>(R"({"Stock":null})"),
                      StartsWith("Error converting value {null} to type 'int'. Path 'Stock', line 1, position 13."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Product>(R"({"Name":null})"),
                      ContainsSubstring("Error converting value {null} to type '"));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Outer>(R"({"Child":null})"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<int>("null"), JsonSerializationException);
}

TEST_CASE("values that don't fit the type", "[deserialize]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Everything>(R"({"small":70000})"),
                      StartsWith("Error converting value 70000 to type 'short int'. Path 'small'"));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Everything>(R"({"byte":-1})"),
                      StartsWith("Error converting value -1 to type 'unsigned char'."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Everything>(R"({"big":1.5})"),
                      StartsWith("Error converting value 1.5 to type "));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Everything>(R"({"big":"x"})"),
                      StartsWith(R"(Error converting value "x" to type )"));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Everything>(R"({"big":true})"),
                      StartsWith("Error converting value True to type "));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Everything>(R"({"letter":"ab"})"),
                      StartsWith(R"(Error converting value "ab" to type 'char'.)"));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Everything>(R"({"huge":1.5})"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Everything>(R"({"huge":"1x"})"), JsonSerializationException);
    // The integer reads report their own errors.
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Everything>(R"({"number":1.5})"), JsonReaderException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Everything>(R"({"flag":"maybe"})"), JsonReaderException);
}

TEST_CASE("an object needs a JSON object", "[deserialize]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Product>("[1]"),
                      StartsWith("Cannot deserialize the current JSON array (e.g. [1,2,3]) into type '"));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Product>("5"), StartsWith("Error converting value 5 to type '"));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Product>(R"("s")"),
                      StartsWith(R"(Error converting value "s" to type ')"));
    // Numbers become booleans in the typed read.
    CHECK(JsonConvert::DeserializeObject<bool>("1.5e3"));
    // From a reader already on another token there is no conversion.
    JsonTextReader reader("1");
    REQUIRE(reader.Read());
    CHECK_THROWS_WITH(JsonSerializer().Deserialize<bool>(reader), StartsWith("Error converting value 1 to type 'bool'."));
}

TEST_CASE("an unfinished document", "[deserialize]") {
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Product>(R"({"Name":"A")"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Product>(R"({"Name":)"), JsonSerializationException);
}

TEST_CASE("JsonSerializer reads from the reader's current token", "[deserialize]") {
    JsonTextReader reader(R"([{"Name":"A"},{"Name":"B"}])");
    JsonSerializer serializer;
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(serializer.Deserialize<Product>(reader).Name == "A");
    CHECK(reader.TokenType() == JsonToken::EndObject);
    REQUIRE(reader.Read());
    CHECK(serializer.Deserialize<Product>(reader).Name == "B");
}

TEST_CASE("JsonSerializer at the end of the input", "[deserialize]") {
    struct EmptyReader : JsonReader {
        bool Read() override { return false; }
    };
    EmptyReader reader;
    JsonSerializer serializer;
    CHECK(serializer.Deserialize<std::optional<int>>(reader) == std::nullopt);
    EmptyReader again;
    CHECK_THROWS_WITH(serializer.Deserialize<Product>(again), StartsWith("No JSON content found and type '"));
}

namespace {

// A hand-made reader that returns the tokens it is given; it goes where a
// text reader would throw first.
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

} // namespace

TEST_CASE("only comments may follow the value", "[deserialize]") {
    ScriptedReader comments;
    comments.tokens = {{JsonToken::Comment, std::string("a")}, {JsonToken::Comment, std::string("b")}};
    CHECK_NOTHROW(detail::check_additional_content(comments));

    ScriptedReader more;
    more.tokens = {{JsonToken::Comment, std::string("a")}, {JsonToken::Integer, std::int64_t{2}}};
    CHECK_THROWS_WITH(detail::check_additional_content(more),
                      "Additional text found in JSON string after finishing deserializing object. Path ''.");
}

TEST_CASE("a reader that ends inside an object or before a value", "[deserialize]") {
    JsonSerializer serializer;
    ScriptedReader open_object;
    open_object.tokens = {{JsonToken::StartObject, {}}};
    CHECK_THROWS_WITH(serializer.Deserialize<Product>(open_object), StartsWith("Unexpected end when deserializing object."));

    ScriptedReader no_value;
    no_value.tokens = {{JsonToken::StartObject, {}}, {JsonToken::PropertyName, std::string("Name")}};
    CHECK_THROWS_WITH(serializer.Deserialize<Product>(no_value), StartsWith("Unexpected end when deserializing value."));
}
