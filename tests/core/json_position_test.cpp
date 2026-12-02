// M1.1: building paths such as `a.b[2]` and `['odd key']` from container positions.
#include <reflect_json/core/detail/json_position.hpp>

#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace reflect_json::detail;

namespace {

json_position object_at(std::string name) {
    json_position p(container_type::object);
    p.property_name = std::move(name);
    return p;
}

json_position array_at(int index) {
    json_position p(container_type::array);
    p.position = index;
    return p;
}

std::string path_of(std::vector<json_position> positions) {
    return build_path(positions, nullptr);
}

} // namespace

TEST_CASE("a new position has no index yet", "[json_position]") {
    CHECK(json_position(container_type::array).position == -1);
    CHECK(json_position(container_type::array).has_index());
    CHECK(json_position(container_type::constructor).has_index());
    CHECK_FALSE(json_position(container_type::object).has_index());
}

TEST_CASE("plain property names are joined with dots", "[json_position]") {
    CHECK(path_of({object_at("a")}) == "a");
    CHECK(path_of({object_at("a"), object_at("b"), object_at("c")}) == "a.b.c");
}

TEST_CASE("array and constructor indexes are written in brackets", "[json_position]") {
    CHECK(path_of({array_at(0)}) == "[0]");
    CHECK(path_of({array_at(0), array_at(12)}) == "[0][12]");
    CHECK(path_of({object_at("items"), array_at(2), object_at("name")}) == "items[2].name");

    json_position constructor(container_type::constructor);
    constructor.position = 3;
    CHECK(path_of({object_at("d"), constructor}) == "d[3]");
}

TEST_CASE("names with special characters use the ['name'] form", "[json_position]") {
    // The example from Newtonsoft's tests.
    CHECK(path_of({object_at("frameworks"), object_at("dnxcore50"), object_at("dependencies"),
                   object_at("System.Xml.ReaderWriter"), object_at("source")}) ==
          "frameworks.dnxcore50.dependencies['System.Xml.ReaderWriter'].source");
    CHECK(path_of({object_at("a b")}) == "['a b']");
    CHECK(path_of({object_at("x"), object_at("[*]")}) == "x['[*]']");
    CHECK(path_of({object_at("f(x)")}) == "['f(x)']");
    CHECK(path_of({object_at("a/b")}) == "['a/b']");
    CHECK(path_of({object_at("say \"hi\"")}) == "['say \"hi\"']");
}

TEST_CASE("quotes, backslashes and control characters are escaped inside ['name']",
          "[json_position]") {
    CHECK(path_of({object_at("it's")}) == R"(['it\'s'])");
    CHECK(path_of({object_at("a\\b")}) == R"(['a\\b'])");
    CHECK(path_of({object_at("tab\there")}) == R"(['tab\there'])");
    CHECK(path_of({object_at("line\nbreak")}) == R"(['line\nbreak'])");
    CHECK(path_of({object_at("cr\r ff\f bs\b")}) == R"(['cr\r ff\f bs\b'])");
    // Other control characters become \u escapes with lowercase hex.
    CHECK(path_of({object_at(std::string("x y\x01\x1f", 5))}) == R"(['x y\u0001\u001f'])");
}

TEST_CASE("Unicode line separators force the ['name'] form and are escaped", "[json_position]") {
    // UTF-8 for U+0085 NEXT LINE, U+2028 LINE SEPARATOR, U+2029 PARAGRAPH SEPARATOR.
    CHECK(path_of({object_at("a\xC2\x85" "b")}) == R"(['a\u0085b'])");
    CHECK(path_of({object_at("a\xE2\x80\xA8" "b")}) == R"(['a\u2028b'])");
    CHECK(path_of({object_at("a\xE2\x80\xA9" "b")}) == R"(['a\u2029b'])");
    // Other non-ASCII text, here U+00E9, is a plain name.
    CHECK(path_of({object_at("caf\xC3\xA9")}) == "caf\xC3\xA9");
}

TEST_CASE("a control character alone does not force the ['name'] form", "[json_position]") {
    // Newtonsoft only switches form for its list of special characters.
    CHECK(path_of({object_at(std::string("a\x01", 2))}) == std::string("a\x01", 2));
}

TEST_CASE("an empty property name is written as a plain name", "[json_position]") {
    CHECK(path_of({object_at("a"), object_at("")}) == "a.");
    CHECK(path_of({object_at("")}) == "");
}

TEST_CASE("the current position is appended after the stack", "[json_position]") {
    std::vector<json_position> stack{object_at("a")};
    json_position current = array_at(1);
    CHECK(build_path(stack, &current) == "a[1]");
    CHECK(build_path({}, &current) == "[1]");
    CHECK(build_path({}, nullptr) == "");
}
