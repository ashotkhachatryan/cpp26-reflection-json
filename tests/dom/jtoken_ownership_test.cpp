// Moving and assigning nodes that are in trees, including the same tree.
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <stdexcept>
#include <utility>

using namespace reflect_json;

namespace {

std::string compact(const JToken& token) { return token.ToString(Formatting::None); }

JArray& array_at(JToken& token, std::size_t index) { return static_cast<JArray&>(token[index]); }

} // namespace

TEST_CASE("a moved-from property keeps its name and has a null value", "[jtoken_ownership]") {
    JProperty a("a", 1);
    const JProperty b = std::move(a);
    CHECK(compact(b.Value()) == "1");
    CHECK(a.Name() == "a");
    CHECK(a.Value().Type() == JTokenType::Null);
    JProperty c("c", 2);
    c = JProperty("d", 3);
    CHECK(c.Name() == "d");
    CHECK(compact(c.Value()) == "3");
    JProperty e("e");
    e = std::move(c);
    CHECK(e.Name() == "d");
    CHECK(c.Value().Type() == JTokenType::Null);
}

TEST_CASE("moving a property out of an object leaves the object usable", "[jtoken_ownership]") {
    JObject object = JObject::Parse(R"({"a":1})");
    const JProperty taken = std::move(*object.Property("a"));
    CHECK(compact(taken.Value()) == "1");
    CHECK(compact(object) == R"({"a":null})");
    CHECK(object.ContainsKey("a"));
}

TEST_CASE("assigning to a property in an object renames it there", "[jtoken_ownership]") {
    JObject object = JObject::Parse(R"({"a":1,"z":0})");
    *object.Property("a") = JProperty("b", 2);
    CHECK(object.ContainsKey("b"));
    CHECK_FALSE(object.ContainsKey("a"));
    const JProperty c("c", 3);
    *object.Property("b") = c;
    CHECK(compact(object) == R"({"c":3,"z":0})");
    CHECK(object.Property("c") == &*object.Properties().begin());
    *object.Property("c") = JProperty("c", 4);
    CHECK(compact(object) == R"({"c":4,"z":0})");
    CHECK_THROWS_AS(*object.Property("c") = JProperty("z", 5), std::invalid_argument);
    const JProperty z("z", 5);
    CHECK_THROWS_AS(*object.Property("c") = z, std::invalid_argument);
    CHECK(compact(object) == R"({"c":4,"z":0})");
}

TEST_CASE("a container can be assigned one of its descendants", "[jtoken_ownership]") {
    JArray array = JArray::Parse("[[1,[2]]]");
    array = std::move(array_at(array, 0));
    CHECK(compact(array) == "[1,[2]]");
    array = std::as_const(array_at(array, 1));
    CHECK(compact(array) == "[2]");
    CHECK(array[0].Parent() == &array);

    JObject object = JObject::Parse(R"({"a":{"b":1}})");
    object = std::move(static_cast<JObject&>(object["a"]));
    CHECK(compact(object) == R"({"b":1})");
    CHECK(object.ContainsKey("b"));

    JProperty property("p", JObject::Parse(R"({"q":7})"));
    property = std::move(*static_cast<JObject&>(property.Value()).Property("q"));
    CHECK(property.Name() == "q");
    CHECK(compact(property.Value()) == "7");
}

TEST_CASE("a container can be assigned one of its ancestors", "[jtoken_ownership]") {
    JArray array = JArray::Parse("[[1]]");
    array_at(array, 0) = std::move(array);
    CHECK(compact(array) == "[[[1]]]");
    JObject object = JObject::Parse(R"({"a":{"b":1}})");
    static_cast<JObject&>(object["a"]) = std::move(object);
    CHECK(compact(object) == R"({"a":{"a":{"b":1}}})");
    CHECK(object["a"]["a"]["b"].Value<int>() == 1);
}

TEST_CASE("self-assignment changes nothing", "[jtoken_ownership]") {
    JArray array = JArray::Parse("[1]");
    JArray& same_array = array;
    array = std::move(same_array);
    CHECK(compact(array) == "[1]");
    JObject object = JObject::Parse(R"({"a":1})");
    JObject& same_object = object;
    object = std::move(same_object);
    CHECK(object.ContainsKey("a"));
    JProperty property("p", 1);
    JProperty& same_property = property;
    property = std::move(same_property);
    CHECK(compact(property.Value()) == "1");
}

TEST_CASE("adding an ancestor, or the container itself, adds a copy", "[jtoken_ownership]") {
    JArray array = JArray::Parse("[[1]]");
    array_at(array, 0).Add(std::move(array));
    CHECK(compact(array) == "[[1,[[1]]]]");
    JArray self = JArray::Parse("[1]");
    self.Add(std::move(self));
    CHECK(compact(self) == "[1,[1]]");
    JObject object = JObject::Parse(R"({"a":{}})");
    static_cast<JObject&>(object["a"]).Add("b", std::move(object));
    CHECK(compact(object) == R"({"a":{"b":{"a":{}}}})");
    JProperty property("p", JObject());
    static_cast<JObject&>(property.Value()).Add(std::move(property));
    CHECK(compact(property.Value()) == R"({"p":{}})");
    property.Value(std::move(property.Value()));
    CHECK(compact(property.Value()) == R"({"p":{}})");
}
