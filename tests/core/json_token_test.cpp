// M1.1: the JsonToken enum and its helpers.
#include <reflect_json/core/json_token.hpp>

#include <catch2/catch_test_macros.hpp>

#include <format>
#include <type_traits>

using namespace reflect_json;

TEST_CASE("JsonToken has Newtonsoft's 18 values with the same numbers", "[json_token]") {
    STATIC_REQUIRE(std::is_same_v<std::underlying_type_t<JsonToken>, int>);
    STATIC_REQUIRE(static_cast<int>(JsonToken::None) == 0);
    STATIC_REQUIRE(static_cast<int>(JsonToken::StartObject) == 1);
    STATIC_REQUIRE(static_cast<int>(JsonToken::StartArray) == 2);
    STATIC_REQUIRE(static_cast<int>(JsonToken::StartConstructor) == 3);
    STATIC_REQUIRE(static_cast<int>(JsonToken::PropertyName) == 4);
    STATIC_REQUIRE(static_cast<int>(JsonToken::Comment) == 5);
    STATIC_REQUIRE(static_cast<int>(JsonToken::Raw) == 6);
    STATIC_REQUIRE(static_cast<int>(JsonToken::Integer) == 7);
    STATIC_REQUIRE(static_cast<int>(JsonToken::Float) == 8);
    STATIC_REQUIRE(static_cast<int>(JsonToken::String) == 9);
    STATIC_REQUIRE(static_cast<int>(JsonToken::Boolean) == 10);
    STATIC_REQUIRE(static_cast<int>(JsonToken::Null) == 11);
    STATIC_REQUIRE(static_cast<int>(JsonToken::Undefined) == 12);
    STATIC_REQUIRE(static_cast<int>(JsonToken::EndObject) == 13);
    STATIC_REQUIRE(static_cast<int>(JsonToken::EndArray) == 14);
    STATIC_REQUIRE(static_cast<int>(JsonToken::EndConstructor) == 15);
    STATIC_REQUIRE(static_cast<int>(JsonToken::Date) == 16);
    STATIC_REQUIRE(static_cast<int>(JsonToken::Bytes) == 17);
}

TEST_CASE("ToString gives the enumerator name", "[json_token]") {
    STATIC_REQUIRE(ToString(JsonToken::None) == "None");
    STATIC_REQUIRE(ToString(JsonToken::StartObject) == "StartObject");
    STATIC_REQUIRE(ToString(JsonToken::PropertyName) == "PropertyName");
    STATIC_REQUIRE(ToString(JsonToken::EndConstructor) == "EndConstructor");
    STATIC_REQUIRE(ToString(JsonToken::Bytes) == "Bytes");
}

TEST_CASE("ToString of a value outside the enum gives its number, as .NET does", "[json_token]") {
    CHECK(ToString(static_cast<JsonToken>(42)) == "42");
    CHECK(ToString(static_cast<JsonToken>(-1)) == "-1");
}

TEST_CASE("JsonToken can be formatted with std::format", "[json_token]") {
    CHECK(std::format("Unexpected token: {}.", JsonToken::StartArray) == "Unexpected token: StartArray.");
    CHECK(std::format("{}", static_cast<JsonToken>(99)) == "99");
}

TEST_CASE("start, end and primitive tokens are classified as in Newtonsoft", "[json_token]") {
    using namespace reflect_json::detail;
    for (int i = 0; i <= 17; ++i) {
        const auto token = static_cast<JsonToken>(i);
        INFO(ToString(token));

        const bool start = token == JsonToken::StartObject || token == JsonToken::StartArray ||
                           token == JsonToken::StartConstructor;
        const bool end = token == JsonToken::EndObject || token == JsonToken::EndArray ||
                         token == JsonToken::EndConstructor;
        const bool primitive = token == JsonToken::Integer || token == JsonToken::Float ||
                               token == JsonToken::String || token == JsonToken::Boolean ||
                               token == JsonToken::Undefined || token == JsonToken::Null ||
                               token == JsonToken::Date || token == JsonToken::Bytes;

        CHECK(is_start_token(token) == start);
        CHECK(is_end_token(token) == end);
        CHECK(is_primitive_token(token) == primitive);
    }
    // None, PropertyName, Comment and Raw are none of the three.
    CHECK_FALSE(is_primitive_token(JsonToken::PropertyName));
    CHECK_FALSE(is_primitive_token(JsonToken::Raw));
}
