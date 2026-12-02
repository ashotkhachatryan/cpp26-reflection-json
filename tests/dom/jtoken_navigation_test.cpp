// M6.4: moving around a tree.
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace reflect_json;

namespace {

/// The paths of the nodes a range gives.
template <typename Range>
std::vector<std::string> paths(Range&& range) {
    std::vector<std::string> out;
    for (const JToken& token : range) {
        out.push_back(token.Path());
    }
    return out;
}

const JObject document = JObject::Parse(R"({"a":[1,{"b":2},[3]],"odd name":{"x.y":true},"c":null})");

const JToken& at(const JToken& token, std::string_view name) {
    return *static_cast<const JObject&>(token).GetValue(name);
}

} // namespace

TEST_CASE("paths", "[jtoken_navigation]") {
    const auto& a = static_cast<const JArray&>(at(document, "a"));
    CHECK(document.Path().empty());
    CHECK(a.Path() == "a");
    CHECK(document.Property("a")->Path() == "a");
    CHECK(a[0].Path() == "a[0]");
    CHECK(at(a[1], "b").Path() == "a[1].b");
    CHECK(static_cast<const JArray&>(a[2])[0].Path() == "a[2][0]");
    CHECK(at(at(document, "odd name"), "x.y").Path() == "['odd name']['x.y']");
    JArray root;
    root.Add(JArray());
    static_cast<JArray&>(root[0]).Add(1);
    CHECK(static_cast<JArray&>(root[0])[0].Path() == "[0][0]");
}

TEST_CASE("siblings", "[jtoken_navigation]") {
    const auto& a = static_cast<const JArray&>(at(document, "a"));
    CHECK(a[0].Next() == &a[1]);
    CHECK(a[1].Previous() == &a[0]);
    CHECK(a[2].Next() == nullptr);
    CHECK(a[0].Previous() == nullptr);
    CHECK(document.Next() == nullptr);
    CHECK(document.Previous() == nullptr);
    // A property's value has no siblings; the property does.
    CHECK(a.Next() == nullptr);
    CHECK(document.Property("a")->Next() == document.Property("odd name"));
    JArray array;
    array.Add(1);
    array.Add(2);
    CHECK(array[0].Next() == &array[1]);
    CHECK(array[1].Previous() == &array[0]);
    CHECK(paths(array[0].AfterSelf()) == std::vector<std::string>{"[1]"});
    CHECK(paths(array[1].BeforeSelf()) == std::vector<std::string>{"[0]"});
    CHECK(paths(a[1].AfterSelf()) == std::vector<std::string>{"a[2]"});
    CHECK(paths(a[2].BeforeSelf()) == std::vector<std::string>{"a[0]", "a[1]"});
    CHECK(paths(document.AfterSelf()).empty());
    CHECK(paths(document.BeforeSelf()).empty());
    JObject loose;
    CHECK(paths(loose.BeforeSelf()).empty());
}

TEST_CASE("children", "[jtoken_navigation]") {
    CHECK(paths(document.Children()) == std::vector<std::string>{"a", "['odd name']", "c"});
    CHECK(paths(at(document, "a").Children()) == std::vector<std::string>{"a[0]", "a[1]", "a[2]"});
    CHECK(paths(document.Property("c")->Children()) == std::vector<std::string>{"c"});
    CHECK(paths(at(document, "c").Children()).empty());
    JObject object;
    object.Add("x", 1);
    for (JToken& child : object.Children()) {
        CHECK(child.Type() == JTokenType::Property);
    }
    JValue value(1);
    CHECK(value.Children().empty());
}

TEST_CASE("descendants", "[jtoken_navigation]") {
    const auto& a = at(document, "a");
    CHECK(paths(a.Descendants()) == std::vector<std::string>{"a[0]", "a[1]", "a[1].b", "a[1].b", "a[2]", "a[2][0]"});
    CHECK(paths(a.DescendantsAndSelf()).size() == 7);
    JArray array = JArray::Parse("[[1],2]");
    std::vector<JTokenType> types;
    for (JToken& token : array.DescendantsAndSelf()) {
        types.push_back(token.Type());
    }
    CHECK(types == std::vector<JTokenType>{JTokenType::Array, JTokenType::Array, JTokenType::Integer,
                                           JTokenType::Integer});
}

TEST_CASE("ancestors", "[jtoken_navigation]") {
    const auto& b = at(static_cast<const JArray&>(at(document, "a"))[1], "b");
    CHECK(paths(b.Ancestors()) == std::vector<std::string>{"a[1].b", "a[1]", "a", "a", ""});
    CHECK(paths(b.AncestorsAndSelf()).size() == 6);
    JArray array = JArray::Parse("[[1]]");
    JToken& inner = static_cast<JArray&>(array[0])[0];
    int count = 0;
    for (JToken& ancestor : inner.Ancestors()) {
        CHECK(ancestor.Type() == JTokenType::Array);
        ++count;
    }
    CHECK(count == 2);
    count = 0;
    for (JToken& token : inner.AncestorsAndSelf()) {
        (void)token;
        ++count;
    }
    CHECK(count == 3);
    count = 0;
    for (JToken& token : array[0].AfterSelf()) {
        (void)token;
        ++count;
    }
    for (JToken& token : array[0].BeforeSelf()) {
        (void)token;
        ++count;
    }
    CHECK(count == 0);
    CHECK(array.Next() == nullptr);
    JArray pair = JArray::Parse("[1,2]");
    for (JToken& token : pair[1].BeforeSelf()) {
        CHECK(&token == &pair[0]);
    }
    JArray loose;
    for (JToken& token : loose.BeforeSelf()) {
        (void)token;
        FAIL("a node without a parent has no siblings");
    }
}
