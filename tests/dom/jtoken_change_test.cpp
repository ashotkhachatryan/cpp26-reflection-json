// M6.5: changing a tree.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <memory>
#include <stdexcept>
#include <utility>

using namespace reflect_json;

namespace {

std::string compact(const JToken& token) { return token.ToString(Formatting::None); }

} // namespace

TEST_CASE("Remove takes a node out of its parent", "[jtoken_change]") {
    JArray array = JArray::Parse("[1,[2],3]");
    const auto removed = array[1].Remove();
    CHECK(compact(*removed) == "[2]");
    CHECK(removed->Parent() == nullptr);
    CHECK(compact(array) == "[1,3]");
    JObject object = JObject::Parse(R"({"a":1,"b":2})");
    object.Property("a")->Remove();
    CHECK(compact(object) == R"({"b":2})");
    CHECK_FALSE(object.ContainsKey("a"));
    CHECK_THROWS_WITH(object["b"].Remove(), "Cannot add or remove items from JProperty.");
    CHECK_THROWS_AS(object["b"].Remove(), JsonException);
    CHECK_THROWS_WITH(object.Remove(), "The parent is missing.");
    CHECK_THROWS_AS(JValue(1).Remove(), std::logic_error);
}

TEST_CASE("Replace puts another node in its place", "[jtoken_change]") {
    JArray array = JArray::Parse("[1,2,3]");
    const auto old = array[1].Replace("x");
    CHECK(compact(*old) == "2");
    CHECK(old->Parent() == nullptr);
    CHECK(array[1].Parent() == &array);
    array[0].Replace(array[2]);
    array[2].Replace(JObject());
    array[1].Replace(nullptr);
    CHECK(compact(array) == "[3,null,{}]");
    JObject object = JObject::Parse(R"({"a":1,"b":2})");
    object["a"].Replace(array);
    object.Property("b")->Replace(JProperty("c", 4));
    CHECK(compact(object) == R"({"a":[3,null,{}],"c":4})");
    CHECK(object.ContainsKey("c"));
    CHECK_FALSE(object.ContainsKey("b"));
    object.Property("c")->Replace(JProperty("c", 5));
    CHECK(object["c"].Value<int>() == 5);
    CHECK_THROWS_AS(object.Property("c")->Replace(JProperty("a", 0)), std::invalid_argument);
    CHECK_THROWS_AS(object.Property("c")->Replace(1), std::invalid_argument);
    CHECK_THROWS_WITH(object.Replace(1), "The parent is missing.");
    // A node can be replaced with part of itself.
    array = JArray::Parse("[[7]]");
    array[0].Replace(array[0][0]);
    CHECK(compact(array) == "[7]");
}

TEST_CASE("siblings are added next to a node", "[jtoken_change]") {
    JArray array = JArray::Parse("[2]");
    array[0].AddBeforeSelf(1);
    array[1].AddAfterSelf("x");
    array[1].AddAfterSelf(std::make_unique<JArray>());
    CHECK(compact(array) == R"([1,2,[],"x"])");
    JObject object = JObject::Parse(R"({"b":2})");
    object.Property("b")->AddBeforeSelf(JProperty("a", 1));
    object.Property("b")->AddAfterSelf(JProperty("c", 3));
    CHECK(compact(object) == R"({"a":1,"b":2,"c":3})");
    CHECK(object["c"].Value<int>() == 3);
    CHECK_THROWS_AS(object.Property("b")->AddAfterSelf(JProperty("a", 1)), std::invalid_argument);
    CHECK_THROWS_WITH(object.Property("b")->AddAfterSelf(1), "Can not add JValue to JObject.");
    CHECK_THROWS_AS(object["b"].AddAfterSelf(1), JsonException);
    CHECK_THROWS_WITH(object.AddAfterSelf(1), "The parent is missing.");
    CHECK_THROWS_AS(object.AddBeforeSelf(1), std::logic_error);
}

TEST_CASE("children are added, removed and replaced", "[jtoken_change]") {
    JArray array;
    array.Add(2);
    array.AddFirst(1);
    array.Add(JArray());
    CHECK(compact(array) == "[1,2,[]]");
    CHECK_THROWS_WITH(array.Add(JProperty("a")), "Can not add JProperty to JArray.");
    CHECK_THROWS_AS(array.Add(std::unique_ptr<JToken>()), std::invalid_argument);
    array.ReplaceAll(array[1]);
    CHECK(compact(array) == "[2]");
    CHECK_THROWS_AS(array.ReplaceAll(JProperty("a")), std::invalid_argument);
    CHECK(compact(array) == "[2]");
    array.RemoveAll();
    CHECK(array.Count() == 0);

    JObject object = JObject::Parse(R"({"b":1})");
    object.AddFirst(JProperty("a", 0));
    const std::unique_ptr<JToken> part = JToken::Parse("[5]");
    object.Add("c", *part);
    CHECK(compact(object) == R"({"a":0,"b":1,"c":[5]})");
    CHECK_THROWS_WITH(object.Add(1), "Can not add JValue to JObject.");
    CHECK_THROWS_WITH(object.Add("a", 1),
                      "Can not add property a to JObject. Property with the same name already exists on object.");
    object.ReplaceAll(*object.Property("b"));
    CHECK(compact(object) == R"({"b":1})");
    CHECK(object["b"].Value<int>() == 1);
    object.RemoveAll();
    CHECK_FALSE(object.ContainsKey("b"));
    object.Add("b", 2);
    CHECK(compact(object) == R"({"b":2})");
}

TEST_CASE("a property always has one value", "[jtoken_change]") {
    JProperty property("p", 1);
    CHECK_THROWS_AS(property.Add(2), JsonException);
    CHECK_THROWS_AS(property.AddFirst(2), JsonException);
    CHECK_THROWS_AS(property.RemoveAll(), JsonException);
    CHECK_THROWS_AS(property.ReplaceAll(2), JsonException);
    CHECK_THROWS_WITH(property.Value(JProperty("q")), "Can not add JProperty to JProperty.");
    property.Value().Replace("v");
    CHECK(property.Value<std::string>() == "v");
}

TEST_CASE("array items by index", "[jtoken_change]") {
    JArray array = JArray::Parse("[1,2,3]");
    array.Item(1, "two");
    array.Insert(0, 0);
    array.Insert(4, true);
    CHECK(compact(array) == R"([0,1,"two",3,true])");
    CHECK(compact(*array.RemoveAt(2)) == "\"two\"");
    JToken& third = array[2];
    CHECK(array.IndexOf(third) == 2);
    CHECK(array.Contains(third));
    const JValue other(3);
    CHECK(array.IndexOf(other) == -1);
    CHECK_FALSE(array.Remove(other));
    CHECK(array.Remove(third));
    CHECK(compact(array) == "[0,1,true]");
    CHECK_THROWS_WITH(array.Item(3, 1), "Index 3 is out of range for a JArray of 3 items.");
    CHECK_THROWS_AS(array.Insert(4, 1), std::out_of_range);
    CHECK_THROWS_AS(array.RemoveAt(3), std::out_of_range);
    array.Clear();
    CHECK(array.Count() == 0);
}

TEST_CASE("object values by name", "[jtoken_change]") {
    JObject object;
    object.Item("a", 1);
    object.Item("b", JArray());
    object.Item("a", "x");
    CHECK(compact(object) == R"({"a":"x","b":[]})");
    object.Item("c", object["b"]);
    object.Item("c", std::move(object));
    CHECK(compact(object) == R"({"a":"x","b":[],"c":{"a":"x","b":[],"c":[]}})");
    CHECK(object.Remove("c"));
    CHECK_FALSE(object.Remove("c"));
    CHECK(compact(object) == R"({"a":"x","b":[]})");
}

TEST_CASE("pointers are not values", "[jtoken_change]") {
    STATIC_REQUIRE_FALSE(json_node_source<JToken*>);
    STATIC_REQUIRE_FALSE(json_node_source<const int*>);
    STATIC_REQUIRE(json_node_source<const char*>);
    STATIC_REQUIRE(json_node_source<std::unique_ptr<JObject>>);
    STATIC_REQUIRE(json_node_source<std::nullptr_t>);
}
