// M7.5: exact decimal numbers.
#include <reflect_json/core/decimal.hpp>

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <stdexcept>
#include <string>

using reflect_json::Decimal;

TEST_CASE("decimals keep every digit", "[decimal]") {
    CHECK(Decimal().ToString() == "0");
    CHECK(Decimal::Parse("1.10").ToString() == "1.10");
    CHECK(Decimal::Parse("+12").ToString() == "12");
    CHECK(Decimal::Parse("-007.50").ToString() == "-7.50");
    CHECK(Decimal::Parse(".5").ToString() == "0.5");
    CHECK(Decimal::Parse("5.").ToString() == "5");
    CHECK(Decimal::Parse("-0.00").ToString() == "0.00");
    CHECK(Decimal::Parse("123456789012345678901234567890.123456789").ToString() ==
          "123456789012345678901234567890.123456789");
}

TEST_CASE("a decimal's exponent is applied", "[decimal]") {
    CHECK(Decimal::Parse("1.5e3").ToString() == "1500");
    CHECK(Decimal::Parse("1.5E+1").ToString() == "15");
    CHECK(Decimal::Parse("1.25e1").ToString() == "12.5");
    CHECK(Decimal::Parse("15e-1").ToString() == "1.5");
    CHECK(Decimal::Parse("-15e-4").ToString() == "-0.0015");
    CHECK(Decimal::Parse("0e999").ToString() == "0");
    CHECK(Decimal::Parse("0.05e1").ToString() == "0.5");
}

TEST_CASE("decimals are equal when the numbers are", "[decimal]") {
    const Decimal a = Decimal::Parse("1.10");
    const Decimal b = Decimal::Parse("1.1");
    CHECK(a == b);
    CHECK(std::hash<Decimal>{}(a) == std::hash<Decimal>{}(b));
    CHECK(Decimal::Parse("1.00") == Decimal::Parse("1"));
    CHECK(Decimal::Parse("100") != Decimal::Parse("1"));
    CHECK(Decimal::Parse("-0") == Decimal());
    CHECK(Decimal::Parse("-1") != Decimal::Parse("1"));
}

TEST_CASE("a decimal's sign and double", "[decimal]") {
    CHECK(Decimal::Parse("-0.1").Sign() == -1);
    CHECK(Decimal::Parse("0.00").Sign() == 0);
    CHECK(Decimal::Parse("0.01").Sign() == 1);
    CHECK(Decimal::Parse("-1.25").ToDouble() == -1.25);
    CHECK(Decimal::Parse("0.1").ToDouble() == 0.1);
}

TEST_CASE("text that isn't a decimal throws", "[decimal]") {
    for (const char* text : {"", "-", ".", "e1", "1e", "1e+", "1e+-1", "1x", "1.2.3", "--1", " 1", "1e1.5", "NaN"}) {
        INFO(text);
        CHECK_THROWS_AS(Decimal::Parse(text), std::invalid_argument);
    }
    for (const char* text : {"1e500", "1e-500", "1e99999999999999999999"}) {
        INFO(text);
        CHECK_THROWS_AS(Decimal::Parse(text), std::out_of_range);
    }
    CHECK_THROWS_AS(Decimal::Parse(std::string(401, '1')), std::out_of_range);
    CHECK_THROWS_AS(Decimal::Parse(std::string(300, '1') + "." + std::string(300, '1')), std::out_of_range);
    CHECK(Decimal::Parse("1e399").ToString().size() == 400);
}

TEST_CASE("decimals round to the nearest integer, ties to even", "[decimal]") {
    const auto round = [](const char* text) { return Decimal::Parse(text).Round().ToString(); };
    CHECK(round("12") == "12");
    CHECK(round("1.5") == "2");
    CHECK(round("2.5") == "2");
    CHECK(round("2.500") == "2");
    CHECK(round("2.501") == "3");
    CHECK(round("2.49") == "2");
    CHECK(round("99.6") == "100");
    CHECK(round("-9.5") == "-10");
    CHECK(round("-0.4") == "0");
}
