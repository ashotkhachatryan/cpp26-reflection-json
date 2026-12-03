// M7.3: constructors in trees.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/dom/jtoken.hpp>
#include <reflect_json/dom/jtoken_reader.hpp>
#include <reflect_json/dom/jtoken_writer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <memory>
#include <stdexcept>
#include <string_view>
#include <utility>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

std::unique_ptr<JToken> load(std::string_view json, const JsonLoadSettings& settings = {}) {
    JsonTextReader reader(json);
    reader.StrictMode(false);
    return JToken::Load(reader, settings);
}

JConstructor constructor(std::string_view json) {
    JsonTextReader reader(json);
    reader.StrictMode(false);
    return JConstructor::Load(reader);
}

std::string compact(const JToken& token) { return token.ToString(Formatting::None); }

} // namespace

TEST_CASE("constructors are loaded and written", "[jconstructor]") {
    const auto tree = load("[new Date(1,'x',[2]),{a:new A(new B())}]");
    CHECK(compact(*tree) == R"([new Date(1,"x",[2]),{"a":new A(new B())}])");
    const auto& date = static_cast<const JConstructor&>((*tree)[0]);
    CHECK(date.Type() == JTokenType::Constructor);
    CHECK(date.Name() == "Date");
    CHECK(date.Count() == 3);
    CHECK(date[2][0].Path() == "[0][2][0]");
    CHECK(date[0].Value<int>() == 1);
    CHECK((*tree)[1]["a"][0].Path() == "[1].a[0]");
    CHECK(load("new A(1)")->Type() == JTokenType::Constructor);
    CHECK(compact(*load("new A(1,/*c*/2)", {.CommentHandling = CommentHandling::Load})) == "new A(1/*c*/,2)");
    CHECK(compact(constructor("/*c*/new A(1)")) == "new A(1)");
}

TEST_CASE("loading something else as a constructor throws", "[jconstructor]") {
    CHECK_THROWS_WITH(constructor("[]"), StartsWith("Error reading JConstructor from JsonReader. Current JsonReader "
                                                    "item is not a constructor: StartArray."));
    CHECK_THROWS_WITH(constructor(""), StartsWith("Error reading JConstructor from JsonReader."));
    CHECK_THROWS_WITH(constructor("new A(1"), StartsWith("Unexpected end of content while loading JConstructor."));
}

TEST_CASE("constructors are containers", "[jconstructor]") {
    JConstructor a("A");
    a.Add(1);
    a.AddFirst("x");
    CHECK(compact(a) == R"(new A("x",1))");
    a[0].Remove();
    a.Name("B");
    CHECK(compact(a) == "new B(1)");
    CHECK_THROWS_WITH(a.Add(JProperty("p")), "Can not add JProperty to JConstructor.");
    CHECK_THROWS_WITH(a["p"], "Accessed JConstructor values with invalid key value: \"p\". Argument position index "
                              "expected.");
    CHECK_THROWS_WITH(a[1], "Index 1 is out of range for a JConstructor of 1 items.");
    CHECK_THROWS_WITH(JConstructor(""), "Constructor name cannot be empty.");
    CHECK_THROWS_WITH(a.Value<int>(), "Can not convert Constructor to int.");
    JArray array;
    array.Add(std::move(a));
    CHECK(compact(array) == "[new B(1)]");
}

TEST_CASE("constructors are copied, moved and compared", "[jconstructor]") {
    const JConstructor a = constructor("new A(1)");
    JConstructor b = a;
    CHECK(JToken::DeepEquals(a, b));
    CHECK(JTokenEqualityComparer{}(a) == JTokenEqualityComparer{}(b));
    b.Name("B");
    CHECK_FALSE(JToken::DeepEquals(a, b));
    CHECK_FALSE(JToken::DeepEquals(a, constructor("new A(2)")));
    CHECK(compact(*a.DeepClone()) == "new A(1)");
    JConstructor outer = constructor("new A(new B(1))");
    outer = std::move(static_cast<JConstructor&>(outer[0]));
    CHECK(compact(outer) == "new B(1)");
    outer = a;
    CHECK(compact(outer) == "new A(1)");
    outer = constructor("new C(3)");
    CHECK(compact(outer) == "new C(3)");
}

TEST_CASE("constructors are merged", "[jconstructor]") {
    JConstructor a = constructor("new A(1)");
    a.Merge(constructor("new B(2)"));
    CHECK(compact(a) == "new B(1,2)");
    a.Merge(JArray::Parse("[3]"));
    CHECK(compact(a) == "new B(1,2)");
    auto tree = load("[new A(1)]");
    static_cast<JArray&>(*tree).Merge(*load("[new C(2)]"), {.MergeArrayHandling = MergeArrayHandling::Merge});
    CHECK(compact(*tree) == "[new C(2)]");
}

TEST_CASE("constructors are read and written as tokens", "[jconstructor]") {
    const auto tree = load("[new A(1,new B())]");
    JTokenReader reader(*tree);
    JTokenWriter writer;
    writer.WriteToken(reader);
    CHECK(JToken::DeepEquals(writer.Token(), tree.get()));
}
