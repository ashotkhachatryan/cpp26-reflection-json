// M11.3: conditions in JSONPath.
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::Message;

namespace {

std::string select(const JToken& token, std::string_view path) {
    std::string result;
    for (const JToken* const found : token.SelectTokens(path)) {
        result += (result.empty() ? "" : " ") + found->ToString(Formatting::None);
    }
    return result;
}

std::string select(std::string_view json, std::string_view path) { return select(*JToken::Parse(json), path); }

/// Whether `condition` holds for the JSON value.
bool holds(std::string_view value, std::string_view condition) {
    return !select("[" + std::string(value) + "]", "[?(" + std::string(condition) + ")]").empty();
}

} // namespace

TEST_CASE("a path must lead somewhere", "[json_path]") {
    const std::string json = R"([{"hi":1},{"no":2},{"hi":null}])";
    CHECK(select(json, "[?(@.hi)]") == R"({"hi":1} {"hi":null})");
    CHECK(select(json, "[ ?( @.hi ) ]") == R"({"hi":1} {"hi":null})");
    CHECK(select(json, "[?(@['hi'])].hi") == "1 null");
    CHECK(select("[1,2]", "[?(@)]") == "1 2");
    CHECK(select("[1,2]", "[?(true)]") == "1 2");
    CHECK(select(R"({"a":{"x":1},"b":{}})", "*[?(@.x)]") == "");
    CHECK(select(R"([{"a":[{"b":1}]},{"a":[]}])", "[?(@.a[?(@.b == 1)])]") == R"({"a":[{"b":1}]})");
}

TEST_CASE("comparing numbers", "[json_path]") {
    const std::string json = "[1,2,3]";
    CHECK(select(json, "[?(@ == 2)]") == "2");
    CHECK(select(json, "[?(@==2)]") == "2");
    CHECK(select(json, "[?(@ != 2)]") == "1 3");
    CHECK(select(json, "[?(@ <> 2)]") == "1 3");
    CHECK(select(json, "[?(@ > 2)]") == "3");
    CHECK(select(json, "[?(@ >= 2)]") == "2 3");
    CHECK(select(json, "[?(@ < 2)]") == "1");
    CHECK(select(json, "[?(@ <= 2)]") == "1 2");
    CHECK(select(json, "[?(2 < @)]") == "3");
    CHECK(select("[-1,1.5,1e3]", "[?(@ > -0.5)]") == "1.5 1000.0");
    CHECK(holds("1", "@ == 1.0"));
    CHECK(holds("1.0", "@ === 1"));
    CHECK(holds("2", "@ > 1.5"));
    CHECK(holds("123456789012345678901234567890", "@ > 1"));
    CHECK(holds("-123456789012345678901234567890", "@ < -1"));
    CHECK(holds("0.1", "@ <= 0.1"));
}

TEST_CASE("comparing text and other values", "[json_path]") {
    CHECK(holds("\"a\"", "@ == 'a'"));
    CHECK(holds("\"b\"", "@ > 'a'"));
    CHECK(holds("\"it's\"", R"(@ == 'it\'s')"));
    CHECK(holds("true", "@ == true"));
    CHECK(holds("true", "@ > false"));
    CHECK(holds("false", "@ != true"));
    CHECK(holds("null", "@ == null"));
    CHECK(holds("null", "@ < 1"));
    CHECK(holds("1", "@ > null"));
    CHECK(holds("null", "@ >= null"));
    CHECK_FALSE(holds("null", "@ > null"));
    // Text is converted for an order, but isn't equal to a number.
    CHECK(holds("\"10\"", "@ > 9"));
    CHECK(holds("10", "@ > '9'"));
    CHECK(holds("1.5", "@ > '1'"));
    CHECK_FALSE(holds("\"1\"", "@ == 1"));
    CHECK_FALSE(holds("1", "@ == '1'"));
    // What can't be compared has no order.
    CHECK_FALSE(holds("\"x\"", "@ > 1"));
    CHECK_FALSE(holds("\"x\"", "@ <= 1"));
    CHECK_FALSE(holds("1", "@ < 'x'"));
}

TEST_CASE("dates and bytes", "[json_path]") {
    JArray dates;
    dates.Add(DateTime::Parse("2000-01-02T03:04:05Z"));
    CHECK_FALSE(select(dates, "[?(@ == '2000-01-02T03:04:05Z')]").empty());
    CHECK(select(dates, "[?(@ == 'x')]").empty());
    CHECK_FALSE(select(dates, "[?(@ > '1999-01-01T00:00:00Z')]").empty());
    CHECK(select(dates, "[?(@ < '1999-01-01T00:00:00Z')]").empty());
    CHECK_FALSE(select(dates, "[?(@ >= $[0])]").empty());
    JArray bytes;
    bytes.Add(std::vector<std::uint8_t>{1, 2});
    CHECK_FALSE(select(bytes, "[?(@ == 'AQI=')]").empty());
    CHECK_FALSE(select(bytes, "[?(@ >= $[0])]").empty());
    CHECK(select(bytes, "[?(@ > 1)]").empty());
}

TEST_CASE("strict equality compares types", "[json_path]") {
    CHECK(holds("\"a\"", "@ === 'a'"));
    CHECK(holds("\"1\"", "@ !== 1"));
    CHECK_FALSE(holds("1", "@ !== 1.0"));
    CHECK(holds("null", "@ === null"));
    CHECK_FALSE(holds("null", "@ === false"));
}

TEST_CASE("objects and arrays equal nothing", "[json_path]") {
    CHECK(holds("{}", "@ != 1"));
    CHECK_FALSE(holds("{}", "@ == 1"));
    CHECK_FALSE(holds("{}", "@ !== 1"));
    CHECK_FALSE(holds("[]", "@ > 1"));
}

TEST_CASE("joined conditions", "[json_path]") {
    CHECK(select("[1,2,3,4]", "[?(@ > 1 && @ < 4)]") == "2 3");
    CHECK(select("[1,2,3,4]", "[?(@ < 2||@ > 3)]") == "1 4");
    CHECK(select("[1,2,3,4]", "[?(@>1&&@<4&&@!=2)]") == "3");
    // Grouped from the right.
    CHECK_FALSE(holds("1", "@ == 2 && @ == 3 || @ == 1"));
    CHECK(holds("1", "@ == 1 || @ == 2 && @ == 3"));
    CHECK(select(R"([{"a":1,"b":2},{"a":1}])", "[?(@.a&&@.b)].b") == "2");
}

TEST_CASE("paths on both sides", "[json_path]") {
    CHECK(select(R"([{"a":1,"b":1},{"a":1,"b":2}])", "[?(@.a == @.b)].b") == "1");
    CHECK(select(R"({"max":2,"v":[1,2,3]})", "v[?(@ <= $.max)]") == "1 2");
    CHECK(select(R"({"ok":[1,3],"v":[1,2,3]})", "$.v[?(@ == $.ok[*])]") == "1 3");
    CHECK(holds("1", "@ == $[0]"));
    CHECK_FALSE(holds("1", "@.x == 1"));
}

TEST_CASE("conditions at any depth", "[json_path]") {
    CHECK(select(R"({"a":{"x":1},"b":[{"x":2}]})", "$..[?(@.x)]") == R"({"x":1} {"x":2})");
    CHECK(select("1", "..[?(@ == 1)]") == "1");
}

TEST_CASE("regexes", "[json_path]") {
    CHECK(holds("\"hello\"", "@ =~ /ell/"));
    CHECK(holds("\"hello\"", "@ =~ /^HEL+o$/i"));
    CHECK_FALSE(holds("\"hello\"", "@ =~ /HELLO/"));
    CHECK(holds(R"("a/b")", R"(@ =~ /a\/b/)"));
    CHECK(holds(R"("x\ny")", "@ =~ /^y/m"));
    CHECK_FALSE(holds(R"("x\ny")", "@ =~ /^y/"));
    CHECK(holds(R"("x\ny")", "@ =~ /x.y/s"));
    CHECK_FALSE(holds(R"("x\ny")", "@ =~ /x.y/"));
    CHECK_FALSE(holds(R"("xzy")", R"(@ =~ /x\.y/s)"));
    CHECK_FALSE(holds(R"("xzy")", "@ =~ /x[.]y/s"));
    CHECK(holds("\"a\"", "@ =~ /a/x"));
    CHECK_FALSE(holds("1", "@ =~ /1/"));
    CHECK_FALSE(holds("\"a\"", "@ == /a/"));
    CHECK(select(R"({"p":"/b/","v":["a","b"]})", "v[?(@ =~ $.p)]") == R"("b")");
    CHECK_FALSE(holds("1", "@ =~ 'x'"));
    // Neither many ways to match nor long text is a problem.
    CHECK_FALSE(holds("\"" + std::string(2000, 'a') + "\"", "@ =~ /^(a+)+$b/"));
    CHECK(holds("\"" + std::string(100000, 'a') + "b\"", "@ =~ /^a*b$/"));
}

TEST_CASE("conditions that aren't valid", "[json_path]") {
    const auto error = [](std::string_view path, const std::string& message) {
        CAPTURE(path);
        CHECK_THROWS_MATCHES(select("[\"a\"]", path), JsonException, Message(message));
    };
    error("[?", "Path ended with open indexer. Position 3.");
    error("[?x", "Unexpected character while parsing path indexer: x. Position 3.");
    error("[?(", "Path ended with open query. Position 4.");
    error("[?(@", "Path ended with open query. Position 5.");
    error("[?(@.a", "Path ended with open query. Position 7.");
    error("[?(@.)]", "Unexpected end while parsing path. Position 6.");
    error("[?(@ ==", "Path ended with open query. Position 8.");
    error("[?(@ == 1", "Path ended with open query. Position 10.");
    error("[?(@ == 1)", "Path ended with open indexer. Position 11.");
    error("[?(@ == 1)x", "Unexpected character while parsing path indexer: x. Position 11.");
    error("[?(@ == x)]", "Unexpected character while parsing path query: x. Position 9.");
    error("[?(@ == 1 2)]", "Unexpected character while parsing path query: 2. Position 11.");
    error("[?(@ & 1)]", "Unexpected character while parsing path query: &. Position 6.");
    error("[?(@ = 1)]", "Could not read query operator. Position 6.");
    error("[?(@ == 1x)]", "'1x' isn't a number. Position 9.");
    error("[?(@ == 1.x)]", "'1.x' isn't a number. Position 9.");
    error("[?(@ =~ /a)]", "Path ended with an open regex. Position 13.");
    error("[?(@ =~ /a\\", "Path ended with an open regex. Position 12.");
    error("[?(@ =~ 'a')]", "'a' isn't a regex: it must be /pattern/flags.");
    CHECK_THROWS_AS(select("[\"a\"]", "[?(@ =~ /(/)]"), JsonException);
    std::string deep;
    for (int i = 0; i < 65; ++i) {
        deep += "[?(@";
    }
    CHECK_THROWS_AS(select("[]", deep), JsonException);
}
