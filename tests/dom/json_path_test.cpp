// M11.1 and M11.2: JSONPath.
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::Message;

namespace {

/// The selected nodes as JSON, with spaces between them.
std::string select(std::string_view json, std::string_view path, const JsonSelectSettings& settings = {}) {
    const auto token = JToken::Parse(json);
    std::string result;
    for (const JToken* const found : std::as_const(*token).SelectTokens(path, settings)) {
        result += (result.empty() ? "" : " ") + found->ToString(Formatting::None);
    }
    return result;
}

constexpr JsonSelectSettings strict{.ErrorWhenNoMatch = true};

const std::string nested = R"({"a":{"b":[1,{"c":2}],"c":3},"c":[4]})";

} // namespace

TEST_CASE("an empty path is the node itself", "[json_path]") {
    for (const char* path : {"", "   ", "$"}) {
        CHECK(select(R"({"a":1})", path) == R"({"a":1})");
    }
}

TEST_CASE("names", "[json_path]") {
    CHECK(select(nested, "a.c") == "3");
    CHECK(select(nested, "$.a.c") == "3");
    CHECK(select(nested, ".a.c") == "3");
    CHECK(select(nested, "['a']['c']") == "3");
    CHECK(select(nested, "$['a'].c") == "3");
    CHECK(select(nested, " a.c ") == "3");
    CHECK(select(nested, "[ 'a' ].c") == "3");
    CHECK(select(R"({"$x":1})", "$x") == "1");
    CHECK(select(R"({"":1})", "['']") == "1");
    CHECK(select(R"({"a b.c":1})", "['a b.c']") == "1");
    CHECK(select(R"({"it's\n\\":1})", R"(['it\'s\n\\'])") == "1");
    CHECK(select("{\"\\b\\t\\f\\r\\\"/\":1}", R"(['\b\t\f\r\"\/'])") == "1");
    CHECK(select(R"({"a":null})", "a") == "null");
    CHECK(select(nested, "x") == "");
    CHECK(select("[1]", "x") == "");
}

TEST_CASE("wildcards", "[json_path]") {
    CHECK(select(R"({"a":1,"b":2})", "*") == "1 2");
    CHECK(select(R"({"a":1,"b":2})", "$.*") == "1 2");
    CHECK(select("[1,2]", "[*]") == "1 2");
    CHECK(select("[1,2]", "[ * ]") == "1 2");
    CHECK(select("[1,2]", "*") == "");
    CHECK(select(R"({"a":[{"x":1},{"x":2},{}]})", "a[*].x") == "1 2");
}

TEST_CASE("indexes", "[json_path]") {
    CHECK(select("[1,2,3]", "[1]") == "2");
    CHECK(select("[1,2,3]", "$[ 1 ]") == "2");
    CHECK(select("[1,2,3]", "(1)") == "2");
    CHECK(select("[[1],[2]]", "[1][0]") == "2");
    CHECK(select("[1,2,3]", "[0,2]") == "1 3");
    CHECK(select("[1,2,3]", "[ 2 , 0 , 9 ]") == "3 1");
    CHECK(select("[1]", "[1]") == "");
    CHECK(select("[1]", "[-1]") == "");
    CHECK(select("{}", "[0]") == "");
    CHECK(select("new Date(1,2)", "[1]") == "2");
    CHECK(select("new Date(1,2)", "[*]") == "1 2");
}

TEST_CASE("slices", "[json_path]") {
    const std::string json = "[1,2,3,4,5]";
    CHECK(select(json, "[1:3]") == "2 3");
    CHECK(select(json, "[3:]") == "4 5");
    CHECK(select(json, "[:2]") == "1 2");
    CHECK(select(json, "[:]") == "1 2 3 4 5");
    CHECK(select(json, "[ -2 : ]") == "4 5");
    CHECK(select(json, "[:-3]") == "1 2");
    CHECK(select(json, "[::2]") == "1 3 5");
    CHECK(select(json, "[::-1]") == "5 4 3 2 1");
    CHECK(select(json, "[3:1:-1]") == "4 3");
    CHECK(select(json, "[-9:9]") == "1 2 3 4 5");
    CHECK(select(json, "[9:]") == "");
    CHECK(select(json, "[-9::-1]") == "");
    CHECK(select("[]", "[::-1]") == "");
    CHECK(select("[]", "[0:1]") == "");
    CHECK(select("{}", "[0:1]") == "");
    CHECK_THROWS_MATCHES(select(json, "[::0]"), JsonException, Message("Step cannot be zero."));
    CHECK(select(json, "[0:5:2147483647]") == "1");
}

TEST_CASE("unions of names", "[json_path]") {
    CHECK(select(R"({"a":1,"b":2,"c":3})", "['c','a']") == "3 1");
    CHECK(select(R"({"a":1})", "['a' , 'x']") == "1");
    CHECK(select("[1]", "['a','b']") == "");
}

TEST_CASE("names at any depth", "[json_path]") {
    CHECK(select(nested, "$..c") == "2 3 [4]");
    CHECK(select(nested, "..c") == "2 3 [4]");
    CHECK(select(nested, "a..c") == "2 3");
    CHECK(select(nested, "..['c']") == "2 3 [4]");
    CHECK(select(R"({"a":1,"x":{"b":2}})", "..['a','b']") == "1 2");
    CHECK(select("[1,{\"a\":2}]", "$..*") == R"([1,{"a":2}] 1 {"a":2} 2)");
    CHECK(select("1", "..*") == "1");
    CHECK(select(R"({"a":{"a":1}})", "..a") == R"({"a":1} 1)");
}

TEST_CASE("one node", "[json_path]") {
    auto token = JToken::Parse(nested);
    JToken* const found = token->SelectToken("a.c");
    REQUIRE(found != nullptr);
    CHECK(found->Path() == "a.c");
    (void)found->Replace(9);
    CHECK(std::as_const(*token).SelectToken("a.c")->Value<int>() == 9);
    CHECK(token->SelectToken("x") == nullptr);
    CHECK(token->SelectTokens("a.*").size() == 2);
    CHECK_THROWS_MATCHES(token->SelectToken("a.*"), JsonException, Message("Path returned multiple tokens."));
}

TEST_CASE("no match can be an error", "[json_path]") {
    const auto error = [](std::string_view json, std::string_view path, const std::string& message) {
        CAPTURE(path);
        CHECK_THROWS_MATCHES(select(json, path, strict), JsonException, Message(message));
    };
    error("{}", "a", "Property 'a' does not exist on JObject.");
    error("[1]", "a", "Property 'a' not valid on JArray.");
    error("[1]", "*", "Property '*' not valid on JArray.");
    error("{}", "['a','b']", "Property 'a' does not exist on JObject.");
    error("[]", "['a','b']", "Properties 'a', 'b' not valid on JArray.");
    error("{}", "[0]", "Index 0 not valid on JObject.");
    error("{}", "[*]", "Index * not valid on JObject.");
    error("[]", "[0,1]", "Index 0 outside the bounds of JArray.");
    error("new Date()", "[1]", "Index 1 outside the bounds of JConstructor.");
    error("{}", "[0:1]", "Array slice is not valid on JObject.");
    error("[]", "[1:]", "Array slice of 1 to * returned no results.");
    error("[]", "[:2]", "Array slice of * to 2 returned no results.");
    CHECK(select(R"({"a":1,"b":2})", "['a','b']", strict) == "1 2");
}

TEST_CASE("paths that aren't valid", "[json_path]") {
    const auto error = [](std::string_view path, const std::string& message) {
        CAPTURE(path);
        CHECK_THROWS_MATCHES(select("{}", path), JsonException, Message(message));
    };
    error("a[", "Path ended with open indexer. Position 3.");
    error("a[0", "Path ended with open indexer. Position 4.");
    error("a['x'", "Path ended with open indexer. Position 6.");
    error("a['x',", "Path ended with open indexer. Position 7.");
    error("a[*", "Path ended with open indexer. Position 4.");
    error("a['x", "Path ended with an open string. Position 5.");
    error("a['\\x']", "Unknown escape character: \\x. Position 5.");
    error("a[]", "Array index expected. Position 3.");
    error("a[1,]", "Array index expected. Position 5.");
    error("a[,1]", "Array index expected. Position 3.");
    error("a[1 2]", "Unexpected character while parsing path indexer: 2. Position 5.");
    error("a[x]", "Unexpected character while parsing path indexer: x. Position 3.");
    error("a[*x]", "Unexpected character while parsing path indexer: x. Position 4.");
    error("a[1:2,3]", "Unexpected character while parsing path indexer: ,. Position 6.");
    error("a[1:2:3:4]", "Unexpected character while parsing path indexer: :. Position 8.");
    error("a['x'y]", "Unexpected character while parsing path indexer: y. Position 6.");
    error("a['x',y]", "Unexpected character while parsing path indexer: y. Position 7.");
    error("a[1-2]", "'1-2' isn't an array index. Position 3.");
    error("a[99999999999]", "'99999999999' isn't an array index. Position 3.");
    error("a[0]b", "Unexpected character following indexer: b. Position 5.");
    error("a.", "Unexpected end while parsing path. Position 3.");
    error("a..", "Unexpected end while parsing path. Position 4.");
    error("a]", "Unexpected character while parsing path: ]. Position 2.");
    error("a b", "Unexpected character while parsing path:  . Position 2.");
}
