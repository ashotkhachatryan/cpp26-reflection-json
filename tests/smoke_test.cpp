// Checks that the test framework and C++26 static reflection work together.
#include <catch2/catch_test_macros.hpp>

#include <meta>

namespace {

struct Point {
    int x;
    int y;
};

constexpr auto point_members = std::define_static_array(
    std::meta::nonstatic_data_members_of(^^Point, std::meta::access_context::unchecked()));

} // namespace

TEST_CASE("reflection sees the members of a struct", "[smoke]") {
    STATIC_REQUIRE(point_members.size() == 2);
    STATIC_REQUIRE(std::meta::identifier_of(point_members[0]) == "x");
    STATIC_REQUIRE(std::meta::identifier_of(point_members[1]) == "y");
}

TEST_CASE("spliced members read runtime values", "[smoke]") {
    Point p{.x = 3, .y = 4};
    CHECK(p.[:point_members[0]:] == 3);
    CHECK(p.[:point_members[1]:] == 4);
}
