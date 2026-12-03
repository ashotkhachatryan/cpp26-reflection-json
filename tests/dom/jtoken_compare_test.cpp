// M6.6: comparing and copying trees.
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>
#include <unordered_set>
#include <vector>

using namespace reflect_json;

namespace {

bool equal(std::string_view a, std::string_view b) {
    const auto x = JToken::Parse(a);
    const auto y = JToken::Parse(b);
    const bool result = JToken::DeepEquals(*x, *y);
    CHECK(JToken::DeepEquals(*y, *x) == result);
    if (result) {
        CHECK(JTokenEqualityComparer{}(*x) == JTokenEqualityComparer{}(*y));
    }
    return result;
}

} // namespace

TEST_CASE("containers are compared by content", "[jtoken_compare]") {
    CHECK(equal(R"({"a":1,"b":[true,null,"x"]})", R"({"b":[true,null,"x"],"a":1})"));
    CHECK_FALSE(equal(R"({"a":1})", R"({"a":1,"b":2})"));
    CHECK_FALSE(equal(R"({"a":1})", R"({"b":1})"));
    CHECK_FALSE(equal(R"({"a":1})", R"({"A":1})"));
    CHECK_FALSE(equal(R"({"a":null})", R"({})"));
    CHECK_FALSE(equal("[1,2]", "[2,1]"));
    CHECK_FALSE(equal("[1]", "[1,2]"));
    CHECK_FALSE(equal("[]", "{}"));
    CHECK(equal("[[],{}]", "[[],{}]"));
    CHECK(JToken::DeepEquals(JProperty("a", 1), JProperty("a", 1)));
    CHECK_FALSE(JToken::DeepEquals(JProperty("a", 1), JProperty("b", 1)));
    CHECK_FALSE(JToken::DeepEquals(JProperty("a", 1), JProperty("a", 2)));
}

TEST_CASE("values are compared with their types", "[jtoken_compare]") {
    CHECK(equal("1", "1"));
    CHECK_FALSE(equal("1", "1.0"));
    CHECK_FALSE(equal("1", "\"1\""));
    CHECK_FALSE(equal("true", "1"));
    CHECK_FALSE(equal("true", "false"));
    CHECK(equal("null", "null"));
    CHECK_FALSE(equal("null", "0"));
    CHECK_FALSE(JToken::DeepEquals(JValue(), JValue::CreateUndefined()));
    CHECK_FALSE(JToken::DeepEquals(JValue("x"), JValue::CreateComment("x")));
    CHECK(equal("123456789012345678901234567890", "123456789012345678901234567890"));
    CHECK(JToken::DeepEquals(JValue(5), JValue(BigInteger::Parse("5"))));
    CHECK(JToken::DeepEquals(JValue(UINT64_MAX), JValue(BigInteger::Parse("18446744073709551615"))));
    CHECK_FALSE(JToken::DeepEquals(JValue(UINT64_MAX), JValue(-1)));
    CHECK(JTokenEqualityComparer{}(JValue(5)) == JTokenEqualityComparer{}(JValue(BigInteger::Parse("5"))));
    const std::vector<std::uint8_t> bytes{1, 2};
    CHECK(JToken::DeepEquals(JValue(bytes), JValue(bytes)));
    CHECK(JTokenEqualityComparer{}(JValue(bytes)) == JTokenEqualityComparer{}(JValue(bytes)));
}

TEST_CASE("floats are compared within a rounding error", "[jtoken_compare]") {
    CHECK(JToken::DeepEquals(JValue(0.1 + 0.2), JValue(0.3)));
    CHECK_FALSE(JToken::DeepEquals(JValue(0.3), JValue(0.3001)));
    CHECK(JToken::DeepEquals(JValue(std::nan("")), JValue(std::nan(""))));
    CHECK_FALSE(JToken::DeepEquals(JValue(std::nan("")), JValue(1.0)));
    const double infinity = std::numeric_limits<double>::infinity();
    CHECK(JToken::DeepEquals(JValue(infinity), JValue(infinity)));
    CHECK_FALSE(JToken::DeepEquals(JValue(infinity), JValue(-infinity)));
    CHECK_FALSE(JToken::DeepEquals(JValue(infinity), JValue(1.0)));
    CHECK(equal("0.0", "-0.0"));
    CHECK(JTokenEqualityComparer{}(JValue(std::nan(""))) == JTokenEqualityComparer{}(JValue(-std::nan(""))));
}

TEST_CASE("null pointers equal only each other", "[jtoken_compare]") {
    const JValue value;
    const JToken* none = nullptr;
    CHECK(JToken::DeepEquals(none, none));
    CHECK_FALSE(JToken::DeepEquals(&value, none));
    CHECK_FALSE(JToken::DeepEquals(none, &value));
    CHECK(JToken::DeepEquals(&value, &value));
}

TEST_CASE("nodes can be kept in hash sets", "[jtoken_compare]") {
    std::unordered_set<JValue, JTokenEqualityComparer, JTokenEqualityComparer> set;
    set.insert(JValue(1));
    set.insert(JValue(1));
    set.insert(JValue("1"));
    set.insert(JValue());
    set.insert(JValue(true));
    CHECK(set.size() == 4);
}

TEST_CASE("a clone is equal and independent", "[jtoken_compare]") {
    JObject object = JObject::Parse(R"({"a":[1,{"b":null}],"c":"x"})");
    const auto clone = object["a"].DeepClone();
    CHECK(clone->Parent() == nullptr);
    CHECK(JToken::DeepEquals(*clone, object["a"]));
    (*clone)[0].Replace(2);
    CHECK_FALSE(JToken::DeepEquals(*clone, object["a"]));
    CHECK(object["a"][0].Value<int>() == 1);
    CHECK((*clone)[1].Parent() == clone.get());
}
