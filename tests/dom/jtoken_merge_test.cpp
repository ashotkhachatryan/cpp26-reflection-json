// M6.8: merging trees.
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

using namespace reflect_json;

namespace {

std::string merged(std::string_view target, std::string_view content, const JsonMergeSettings& settings = {}) {
    const auto a = JToken::Parse(target);
    const auto b = JToken::Parse(content);
    static_cast<JContainer&>(*a).Merge(*b, settings);
    return a->ToString(Formatting::None);
}

} // namespace

TEST_CASE("objects are merged by property", "[jtoken_merge]") {
    CHECK(merged(R"({"a":1,"b":{"c":1,"d":2}})", R"({"b":{"d":3,"e":4},"f":[5]})") ==
          R"({"a":1,"b":{"c":1,"d":3,"e":4},"f":[5]})");
    CHECK(merged(R"({"a":1})", R"({"a":"x"})") == R"({"a":"x"})");
    CHECK(merged(R"({"a":{"b":1}})", R"({"a":[2]})") == R"({"a":[2]})");
    CHECK(merged(R"({"a":[1]})", R"({"a":3})") == R"({"a":3})");
    CHECK(merged(R"({"a":null})", R"({"a":{"b":1}})") == R"({"a":{"b":1}})");
}

TEST_CASE("nulls replace values only when asked", "[jtoken_merge]") {
    CHECK(merged(R"({"a":1,"b":{}})", R"({"a":null,"b":null,"c":null})") == R"({"a":1,"b":{},"c":null})");
    CHECK(merged(R"({"a":1,"b":{}})", R"({"a":null,"b":null})",
                 {.MergeNullValueHandling = MergeNullValueHandling::Merge}) == R"({"a":null,"b":null})");
}

TEST_CASE("arrays are merged as the settings say", "[jtoken_merge]") {
    const std::string a = R"([1,{"x":1},[2],null])";
    const std::string b = R"([1,{"x":1,"y":2},[3],4,5,5])";
    CHECK(merged(a, b) == R"([1,{"x":1},[2],null,1,{"x":1,"y":2},[3],4,5,5])");
    CHECK(merged(a, b, {.MergeArrayHandling = MergeArrayHandling::Union}) ==
          R"([1,{"x":1},[2],null,{"x":1,"y":2},[3],4,5])");
    CHECK(merged(a, b, {.MergeArrayHandling = MergeArrayHandling::Replace}) == b);
    CHECK(merged(a, b, {.MergeArrayHandling = MergeArrayHandling::Merge}) ==
          R"([1,{"x":1,"y":2},[3],4,5,5])");
    CHECK(merged("[1,2]", "[null,3]", {.MergeArrayHandling = MergeArrayHandling::Merge}) == "[1,3]");
    CHECK(merged("[[1],{}]", "[5,6]", {.MergeArrayHandling = MergeArrayHandling::Merge}) == "[[1],{}]");
    CHECK(merged(R"({"a":[1]})", R"({"a":[1,2]})", {.MergeArrayHandling = MergeArrayHandling::Union}) ==
          R"({"a":[1,2]})");
}

TEST_CASE("content of another type is ignored", "[jtoken_merge]") {
    CHECK(merged("{}", "[1]") == "{}");
    CHECK(merged("[1]", R"({"a":1})") == "[1]");
    CHECK(merged("[1]", "2") == "[1]");
}

TEST_CASE("names can be matched ignoring case", "[jtoken_merge]") {
    CHECK(merged(R"({"Name":1,"b":0})", R"({"name":2})") == R"({"Name":1,"b":0,"name":2})");
    CHECK(merged(R"({"Name":1,"b":0})", R"({"name":2})",
                 {.PropertyNameComparison = StringComparison::OrdinalIgnoreCase}) == R"({"Name":2,"b":0})");
    JObject object = JObject::Parse(R"({"A":1,"a":2})");
    const JObject& view = object;
    CHECK(object.GetValue("a", StringComparison::OrdinalIgnoreCase)->Value<int>() == 2);
    CHECK(view.GetValue("A", StringComparison::OrdinalIgnoreCase)->Value<int>() == 1);
    CHECK(object.GetValue("b", StringComparison::OrdinalIgnoreCase) == nullptr);
    CHECK(view.GetValue("b", StringComparison::Ordinal) == nullptr);
    object.Remove("a");
    CHECK(object.Property("a", StringComparison::OrdinalIgnoreCase)->Name() == "A");
}

TEST_CASE("properties take the other's value", "[jtoken_merge]") {
    JProperty a("a", 1);
    a.Merge(JProperty("b", 2));
    CHECK(a.Name() == "a");
    CHECK(a.Value().ToString() == "2");
    a.Merge(JProperty("b"));
    a.Merge(JValue(5));
    CHECK(a.Value().ToString() == "2");
}

TEST_CASE("a tree can be merged with part of itself", "[jtoken_merge]") {
    JArray array = JArray::Parse("[1,[2]]");
    array.Merge(array);
    CHECK(array.ToString(Formatting::None) == "[1,[2],1,[2]]");
    array.Merge(array, {.MergeArrayHandling = MergeArrayHandling::Replace});
    CHECK(array.ToString(Formatting::None) == "[1,[2],1,[2]]");
    array.Merge(array[1], {.MergeArrayHandling = MergeArrayHandling::Replace});
    CHECK(array.ToString(Formatting::None) == "[2]");
    JObject object = JObject::Parse(R"({"a":{"b":1}})");
    static_cast<JObject&>(object["a"]).Merge(object);
    CHECK(object.ToString(Formatting::None) == R"({"a":{"b":1,"a":{"b":1}}})");
}
