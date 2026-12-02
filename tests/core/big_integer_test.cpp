// M1.4: BigInteger, an integer of any size kept as decimal text.
#include <reflect_json/core/big_integer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <stdexcept>
#include <string>

using namespace reflect_json;

TEST_CASE("BigInteger parses decimal text", "[big_integer]") {
    CHECK(BigInteger::Parse("123456789012345678901234567890").ToString() == "123456789012345678901234567890");
    CHECK(BigInteger::Parse("-98765432109876543210").ToString() == "-98765432109876543210");
    CHECK(BigInteger::Parse("+42").ToString() == "42");
}

TEST_CASE("BigInteger drops leading zeros and the sign of zero", "[big_integer]") {
    CHECK(BigInteger::Parse("000123").ToString() == "123");
    CHECK(BigInteger::Parse("-0").ToString() == "0");
    CHECK(BigInteger::Parse("-000").ToString() == "0");
    CHECK(BigInteger{}.ToString() == "0");
}

TEST_CASE("BigInteger Sign is -1, 0 or 1", "[big_integer]") {
    CHECK(BigInteger::Parse("-5").Sign() == -1);
    CHECK(BigInteger::Parse("0").Sign() == 0);
    CHECK(BigInteger{}.Sign() == 0);
    CHECK(BigInteger::Parse("5").Sign() == 1);
}

TEST_CASE("BigInteger compares by value", "[big_integer]") {
    CHECK(BigInteger::Parse("0042") == BigInteger::Parse("42"));
    CHECK(BigInteger::Parse("-0") == BigInteger{});
    CHECK(BigInteger::Parse("42") != BigInteger::Parse("-42"));
}

TEST_CASE("BigInteger rejects text that isn't an integer", "[big_integer]") {
    for (const char* text : {"", "-", "+", "1.5", "1e5", " 1", "12a", "--1"}) {
        INFO(text);
        CHECK_THROWS_AS(BigInteger::Parse(text), std::invalid_argument);
    }
}
