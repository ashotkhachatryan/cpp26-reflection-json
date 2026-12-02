// M6.4: indexers and typed values.
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using namespace reflect_json;

TEST_CASE("indexers", "[jtoken_value]") {
    JObject object = JObject::Parse(R"({"a":{"b":[10,20]},"s":"x"})");
    CHECK(object["a"]["b"][1].Value<int>() == 20);
    const JObject& view = object;
    CHECK(view["s"].Value<std::string>() == "x");
    CHECK_THROWS_WITH(object["missing"], "Property 'missing' not found on JObject.");
    CHECK_THROWS_WITH(object["a"]["b"]["key"],
                      "Accessed JArray values with invalid key value: \"key\". Int32 array index expected.");
    CHECK_THROWS_WITH(object[std::size_t{0}],
                      "Accessed JObject values with invalid key value: 0. Object property name expected.");
    CHECK_THROWS_WITH(object["s"]["x"], "Cannot access child value on JValue.");
    CHECK_THROWS_WITH(object["s"][std::size_t{0}], "Cannot access child value on JValue.");
    CHECK_THROWS_AS(object["a"]["b"][5], std::out_of_range);
    JArray array = JArray::Parse("[1]");
    CHECK(array[0].Value<int>() == 1);
    const JArray& constant = array;
    CHECK(constant[0].Value<long>() == 1);
}

TEST_CASE("numbers", "[jtoken_value]") {
    CHECK(JValue(5).Value<int>() == 5);
    CHECK(static_cast<int>(JValue("  -12 ")) == -12);
    CHECK(JValue("+7").Value<int>() == 7);
    CHECK(JValue(true).Value<int>() == 1);
    CHECK(JValue(1.5).Value<int>() == 2);
    CHECK(JValue(2.5).Value<int>() == 2);
    CHECK(JValue(-2.5).Value<long long>() == -2);
    CHECK(JValue(UINT64_MAX).Value<std::uint64_t>() == UINT64_MAX);
    CHECK(JValue(BigInteger::Parse("42")).Value<short>() == 42);
    CHECK(JValue("18446744073709551615").Value<unsigned long long>() == UINT64_MAX);
    CHECK(JValue("-0").Value<unsigned>() == 0);
    CHECK(JValue(3.7).Value<unsigned char>() == 4);
    CHECK(JValue::CreateComment("9").Value<int>() == 9);
    CHECK_THROWS_WITH(JValue(5000000000LL).Value<int>(), "Value was either too large or too small for int.");
    CHECK_THROWS_AS(JValue(-1).Value<unsigned>(), std::overflow_error);
    CHECK_THROWS_AS(JValue("-5").Value<unsigned>(), std::overflow_error);
    CHECK_THROWS_AS(JValue(UINT64_MAX).Value<long long>(), std::overflow_error);
    CHECK_THROWS_AS(JValue(1e300).Value<long long>(), std::overflow_error);
    CHECK_THROWS_AS(JValue(-1.0).Value<unsigned>(), std::overflow_error);
    CHECK_THROWS_AS(JValue(std::nan("")).Value<int>(), std::overflow_error);
    CHECK_THROWS_AS(JValue(BigInteger::Parse("99999999999999999999")).Value<long long>(), std::overflow_error);
    CHECK_THROWS_AS(JValue("99999999999999999999").Value<int>(), std::overflow_error);
    CHECK_THROWS_WITH(JValue("1.5").Value<int>(), "Input string was not in a correct format.");
    CHECK_THROWS_AS(JValue("").Value<int>(), std::invalid_argument);
    CHECK_THROWS_AS(JValue("+-1").Value<int>(), std::invalid_argument);
    CHECK_THROWS_WITH(JValue().Value<int>(), "Can not convert Null to int.");
    CHECK_THROWS_WITH(JArray().Value<int>(), "Can not convert Array to int.");
    CHECK_THROWS_AS(JValue(std::vector<std::uint8_t>{1}).Value<int>(), std::invalid_argument);
}

TEST_CASE("floating point", "[jtoken_value]") {
    CHECK(JValue(2).Value<double>() == 2.0);
    CHECK(JValue(UINT64_MAX).Value<double>() == 18446744073709551615.0);
    CHECK(JValue(BigInteger::Parse("100000000000000000000")).Value<double>() == 1e20);
    CHECK(JValue(false).Value<double>() == 0.0);
    CHECK(JValue(" 1.25 ").Value<float>() == 1.25f);
    CHECK(JValue("+3").Value<double>() == 3.0);
    CHECK(std::isinf(JValue("1e400").Value<double>()));
    CHECK(JValue("-1e400").Value<double>() < 0);
    CHECK(JValue("1e-400").Value<double>() == 0.0);
    CHECK(std::isinf(JValue("Infinity").Value<double>()));
    CHECK(std::isinf(JValue("+Infinity").Value<double>()));
    CHECK(JValue("-Infinity").Value<double>() < 0);
    CHECK(std::isnan(JValue("NaN").Value<double>()));
    CHECK_THROWS_AS(JValue("abc").Value<double>(), std::invalid_argument);
    CHECK_THROWS_AS(JValue().Value<double>(), std::invalid_argument);
}

TEST_CASE("booleans and characters", "[jtoken_value]") {
    CHECK(JValue(true).Value<bool>());
    CHECK(JValue(" TRUE ").Value<bool>());
    CHECK_FALSE(JValue("false").Value<bool>());
    CHECK(JValue(2).Value<bool>());
    CHECK_FALSE(JValue(0.0).Value<bool>());
    CHECK(JValue(UINT64_MAX).Value<bool>());
    CHECK(JValue(BigInteger::Parse("5")).Value<bool>());
    CHECK_THROWS_WITH(JValue("yes").Value<bool>(), "String 'yes' was not recognized as a valid Boolean.");
    CHECK_THROWS_AS(JValue("tru").Value<bool>(), std::invalid_argument);
    CHECK_THROWS_AS(JValue().Value<bool>(), std::invalid_argument);
    CHECK(JValue("c").Value<char>() == 'c');
    CHECK(JValue(65).Value<char>() == 'A');
    CHECK_THROWS_WITH(JValue("ab").Value<char>(), "String must be exactly one character long.");
    CHECK_THROWS_AS(JValue(1.5).Value<char>(), std::invalid_argument);
    CHECK_THROWS_AS(JValue(300).Value<char>(), std::overflow_error);
}

TEST_CASE("strings, big integers and bytes", "[jtoken_value]") {
    CHECK(JValue(1.0).Value<std::string>() == "1");
    CHECK(JValue(true).Value<std::string>() == "True");
    CHECK(JValue().Value<std::string>().empty());
    CHECK_THROWS_WITH(JObject().Value<std::string>(), "Can not convert Object to std::string.");
    CHECK(JValue(7).Value<BigInteger>().ToString() == "7");
    CHECK(JValue(UINT64_MAX).Value<BigInteger>().ToString() == "18446744073709551615");
    CHECK(JValue(-2.9).Value<BigInteger>().ToString() == "-2");
    CHECK(JValue(true).Value<BigInteger>().ToString() == "1");
    CHECK(JValue(" 123456789012345678901 ").Value<BigInteger>().ToString() == "123456789012345678901");
    CHECK(JValue(BigInteger::Parse("3")).Value<BigInteger>().ToString() == "3");
    CHECK_THROWS_AS(JValue("x").Value<BigInteger>(), std::invalid_argument);
    CHECK_THROWS_AS(JValue(INFINITY).Value<BigInteger>(), std::overflow_error);
    CHECK(JValue("AQID").Value<std::vector<std::uint8_t>>() == std::vector<std::uint8_t>{1, 2, 3});
    CHECK(JValue(std::vector<std::uint8_t>{4}).Value<std::vector<std::uint8_t>>() == std::vector<std::uint8_t>{4});
    CHECK(JValue().Value<std::vector<std::uint8_t>>().empty());
    CHECK_THROWS_WITH(JValue("!!").Value<std::vector<std::uint8_t>>(), "The input is not a valid Base-64 string.");
    CHECK_THROWS_AS(JValue(1).Value<std::vector<std::uint8_t>>(), std::invalid_argument);
}

TEST_CASE("optionals, properties and Value by key", "[jtoken_value]") {
    const JObject object = JObject::Parse(R"({"n":null,"i":3,"u":"x"})");
    CHECK(object["n"].Value<std::optional<int>>() == std::nullopt);
    CHECK(object["i"].Value<std::optional<int>>() == 3);
    CHECK(object.Value<std::optional<int>>("missing") == std::nullopt);
    CHECK(object.Value<int>("missing") == 0);
    CHECK(object.Value<int>("i") == 3);
    CHECK(object.Property("i")->Value<int>() == 3);
    CHECK(object.Property("n")->Value<std::optional<std::string>>() == std::nullopt);
    CHECK(JValue::CreateUndefined().Value<std::optional<double>>() == std::nullopt);
    CHECK_THROWS_AS(JValue(1).Value<int>("k"), std::logic_error);
    std::vector<int> values;
    for (int v : JArray::Parse(R"([1,"2",3.0])").Values<int>()) {
        values.push_back(v);
    }
    CHECK(values == std::vector<int>{1, 2, 3});
    CHECK_THROWS_AS(JArray().Value<std::optional<int>>("x"), std::invalid_argument);
}
