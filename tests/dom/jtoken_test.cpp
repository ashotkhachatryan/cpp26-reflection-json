// M6.1: the node model.
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace reflect_json;

namespace {

template <typename T>
const T& get(const JToken& token) {
    return std::get<T>(static_cast<const JValue&>(token).Value());
}

} // namespace

TEST_CASE("values and their types", "[jtoken]") {
    CHECK(JValue().Type() == JTokenType::Null);
    CHECK(JValue(nullptr).Type() == JTokenType::Null);
    CHECK(JValue::CreateNull().Type() == JTokenType::Null);
    CHECK(JValue::CreateUndefined().Type() == JTokenType::Undefined);
    CHECK(JValue(true).Type() == JTokenType::Boolean);
    CHECK(JValue(5).Type() == JTokenType::Integer);
    CHECK(std::get<std::int64_t>(JValue(5u).Value()) == 5);
    CHECK(std::get<std::uint64_t>(JValue(UINT64_MAX).Value()) == UINT64_MAX);
    CHECK(std::get<std::int64_t>(JValue(std::int8_t{-3}).Value()) == -3);
    CHECK(JValue(BigInteger::Parse("123456789012345678901234567890")).Type() == JTokenType::Integer);
    CHECK(JValue(1.5).Type() == JTokenType::Float);
    CHECK(std::get<double>(JValue(1.5f).Value()) == 1.5);
    CHECK(JValue("text").Type() == JTokenType::String);
    CHECK(std::get<std::string>(JValue(std::string_view("view")).Value()) == "view");
    CHECK(std::get<std::string>(JValue('c').Value()) == "c");
    CHECK(JValue::CreateString("s").Type() == JTokenType::String);
    CHECK(JValue::CreateComment("note").Type() == JTokenType::Comment);
    CHECK(JValue(std::vector<std::uint8_t>{1, 2}).Type() == JTokenType::Bytes);
    CHECK_FALSE(JValue(1).HasValues());
    JValue value(1);
    value.Value(JValue("now a string"));
    CHECK(value.Type() == JTokenType::String);
}

TEST_CASE("type names", "[jtoken]") {
    CHECK(ToString(JTokenType::None) == "None");
    CHECK(ToString(JTokenType::Object) == "Object");
    CHECK(ToString(JTokenType::Array) == "Array");
    CHECK(ToString(JTokenType::Constructor) == "Constructor");
    CHECK(ToString(JTokenType::Property) == "Property");
    CHECK(ToString(JTokenType::Comment) == "Comment");
    CHECK(ToString(JTokenType::Integer) == "Integer");
    CHECK(ToString(JTokenType::Float) == "Float");
    CHECK(ToString(JTokenType::String) == "String");
    CHECK(ToString(JTokenType::Boolean) == "Boolean");
    CHECK(ToString(JTokenType::Null) == "Null");
    CHECK(ToString(JTokenType::Undefined) == "Undefined");
    CHECK(ToString(JTokenType::Date) == "Date");
    CHECK(ToString(JTokenType::Raw) == "Raw");
    CHECK(ToString(JTokenType::Bytes) == "Bytes");
    CHECK(ToString(JTokenType::Guid) == "Guid");
    CHECK(ToString(JTokenType::Uri) == "Uri");
    CHECK(ToString(JTokenType::TimeSpan) == "TimeSpan");
    CHECK(ToString(static_cast<JTokenType>(99)) == "Unknown");
}

TEST_CASE("objects keep their properties in order and find them by name", "[jtoken]") {
    JObject object;
    CHECK_FALSE(object.HasValues());
    CHECK(object.First() == nullptr);
    object.Add("b", 1);
    object.Add("a", "two");
    object.Add(JProperty("c", JArray()));
    CHECK(object.Type() == JTokenType::Object);
    CHECK(object.Count() == 3);
    CHECK(object.HasValues());
    std::vector<std::string> names;
    for (const JProperty& property : object.Properties()) {
        names.push_back(property.Name());
    }
    CHECK(names == std::vector<std::string>{"b", "a", "c"});
    REQUIRE(object.Property("a") != nullptr);
    CHECK(get<std::string>(object.Property("a")->Value()) == "two");
    CHECK(get<std::int64_t>(*object.GetValue("b")) == 1);
    CHECK(object.GetValue("C") == nullptr);
    CHECK(object.Property("missing") == nullptr);
    CHECK(object.ContainsKey("c"));
    CHECK_FALSE(object.ContainsKey("d"));
    CHECK(object.GetValue("c")->Type() == JTokenType::Array);
    CHECK(static_cast<const JProperty*>(object.First())->Name() == "b");
    CHECK(static_cast<const JProperty*>(object.Last())->Name() == "c");
}

TEST_CASE("a property name can only be used once in an object", "[jtoken]") {
    JObject object;
    object.Add("a", 1);
    CHECK_THROWS_WITH(object.Add("a", 2),
                      "Can not add property a to JObject. Property with the same name already exists on object.");
}

TEST_CASE("containers reject children that can't go there", "[jtoken]") {
    JArray array;
    CHECK_THROWS_WITH(array.Add(JProperty("a", 1)), "Can not add JProperty to JArray.");
    CHECK_THROWS_WITH(JProperty("a", JProperty("b", 1)), "Can not add JProperty to JProperty.");
    JProperty property("p", 1);
    CHECK_THROWS_WITH(property.Value(JProperty("b", 1)), "Can not add JProperty to JProperty.");
    CHECK_THROWS_AS(array.Add(std::unique_ptr<JToken>()), std::invalid_argument);
}

TEST_CASE("arrays", "[jtoken]") {
    JArray array;
    array.Add(1);
    array.Add(JValue("x"));
    array.Add(std::make_unique<JObject>());
    CHECK(array.Type() == JTokenType::Array);
    CHECK(array.Count() == 3);
    CHECK(get<std::int64_t>(array[0]) == 1);
    CHECK(array[2].Type() == JTokenType::Object);
    const JArray& view = array;
    CHECK(view[1].Type() == JTokenType::String);
    CHECK_THROWS_AS(array[3], std::out_of_range);
    int count = 0;
    for (const JToken& item : view) {
        CHECK(item.Parent() == &array);
        ++count;
    }
    CHECK(count == 3);
    CHECK(std::ranges::distance(array.begin(), array.end()) == 3);
}

TEST_CASE("parents and roots", "[jtoken]") {
    JObject root;
    root.Add("list", JArray());
    auto& list = static_cast<JArray&>(*root.GetValue("list"));
    list.Add(JObject());
    JToken& inner = list[0];
    CHECK(root.Parent() == nullptr);
    CHECK(&root.Root() == &root);
    CHECK(list.Parent() == root.Property("list"));
    CHECK(root.Property("list")->Parent() == &root);
    CHECK(inner.Parent() == &list);
    CHECK(&inner.Root() == &root);
    const JToken& constant = inner;
    CHECK(&constant.Root() == &root);
    CHECK(constant.Parent() == &list);
}

TEST_CASE("adding a node that has a parent adds a copy", "[jtoken]") {
    JObject first;
    first.Add("value", JArray());
    JToken& value = *first.GetValue("value");
    JObject second;
    second.Add("copy", value);
    second.Add("moved", std::move(value));
    CHECK(second.GetValue("copy") != &value);
    CHECK(second.GetValue("moved") != &value);
    CHECK(value.Parent() == first.Property("value"));
    static_cast<JArray&>(*second.GetValue("copy")).Add(1);
    CHECK_FALSE(value.HasValues());
}

TEST_CASE("adding a node without a parent moves it in", "[jtoken]") {
    JArray inner;
    inner.Add(1);
    inner.Add(2);
    JArray outer;
    outer.Add(std::move(inner));
    CHECK(outer[0].Parent() == &outer);
    const auto& moved = static_cast<const JArray&>(outer[0]);
    CHECK(moved.Count() == 2);
    CHECK(moved[1].Parent() == &moved);
    JArray copied_from;
    copied_from.Add(3);
    outer.Add(copied_from);
    CHECK(copied_from.Count() == 1);
}

TEST_CASE("copying a container copies its tree; moving keeps parents right", "[jtoken]") {
    JObject original;
    original.Add("a", JArray());
    static_cast<JArray&>(*original.GetValue("a")).Add(1);
    JObject copy = original;
    CHECK(copy.GetValue("a") != original.GetValue("a"));
    CHECK(copy.Property("a")->Parent() == &copy);
    CHECK(copy.GetValue("a")->Parent() == copy.Property("a"));
    JObject moved = std::move(copy);
    CHECK(moved.Property("a")->Parent() == &moved);
    CHECK(moved.ContainsKey("a"));
    JObject assigned;
    assigned.Add("old", 1);
    assigned = original;
    CHECK_FALSE(assigned.ContainsKey("old"));
    CHECK(assigned.Property("a")->Parent() == &assigned);
    JObject move_assigned;
    move_assigned = std::move(assigned);
    CHECK(move_assigned.Property("a")->Parent() == &move_assigned);
    JObject& self = move_assigned;
    move_assigned = self;
    CHECK(move_assigned.ContainsKey("a"));
}

TEST_CASE("DeepClone copies a node and everything below it", "[jtoken]") {
    JObject original;
    original.Add("a", JArray());
    static_cast<JArray&>(*original.GetValue("a")).Add("x");
    const auto clone = original.DeepClone();
    REQUIRE(clone->Type() == JTokenType::Object);
    const auto& object = static_cast<const JObject&>(*clone);
    CHECK(object.Parent() == nullptr);
    CHECK(get<std::string>(static_cast<const JArray&>(*object.GetValue("a"))[0]) == "x");
    const auto property_clone = original.Property("a")->DeepClone();
    CHECK(property_clone->Parent() == nullptr);
    CHECK(JValue(1).DeepClone()->Type() == JTokenType::Integer);
}

TEST_CASE("properties", "[jtoken]") {
    JProperty empty("e");
    CHECK(empty.Name() == "e");
    CHECK(empty.Value().Type() == JTokenType::Null);
    CHECK(empty.Type() == JTokenType::Property);
    CHECK(empty.Count() == 1);
    empty.Value(5);
    CHECK(get<std::int64_t>(empty.Value()) == 5);
    JArray replacement;
    empty.Value(replacement);
    CHECK(empty.Value().Type() == JTokenType::Array);
    empty.Value(std::make_unique<JValue>("s"));
    CHECK(empty.Value().Parent() == &empty);
    const JProperty from_pointer("p", std::make_unique<JValue>(true));
    CHECK(get<bool>(from_pointer.Value()) == true);
    JObject object;
    object.Add(from_pointer);
    CHECK(object.ContainsKey("p"));
    JProperty copy = from_pointer;
    CHECK(copy.Value().Parent() == &copy);
    JProperty moved = std::move(copy);
    CHECK(moved.Value().Parent() == &moved);
}

TEST_CASE("class names for messages", "[jtoken]") {
    CHECK(class_name_of(JObject()) == "JObject");
    CHECK(class_name_of(JArray()) == "JArray");
    CHECK(class_name_of(JProperty("a")) == "JProperty");
    CHECK(class_name_of(JValue(1)) == "JValue");
}
