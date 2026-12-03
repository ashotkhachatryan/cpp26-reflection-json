// M7.5: reading and writing exact decimals.
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

std::optional<std::string> read_decimal(std::string_view json) {
    JsonTextReader reader(json);
    const auto value = reader.ReadAsDecimal();
    if (!value) {
        return std::nullopt;
    }
    CHECK(reader.TokenType() == JsonToken::Float);
    CHECK(std::get<Decimal>(reader.Value()) == *value);
    return value->ToString();
}

} // namespace

TEST_CASE("values are read as decimals", "[exact_numbers]") {
    CHECK(read_decimal("1.10") == "1.10");
    CHECK(read_decimal("12345678901234567890.0123456789") == "12345678901234567890.0123456789");
    CHECK(read_decimal("7") == "7");
    CHECK(read_decimal("1e2") == "100");
    CHECK(read_decimal("0x10") == "16");
    CHECK(read_decimal("/*c*/' 1,234.50 '") == "1234.50");
    CHECK(read_decimal("'96.014e-05'") == "0.00096014");
    CHECK(read_decimal("''") == std::nullopt);
    CHECK(read_decimal("null") == std::nullopt);
    CHECK(read_decimal("") == std::nullopt);
    JsonTextReader end("[]");
    end.Read();
    CHECK(end.ReadAsDecimal() == std::nullopt);
}

TEST_CASE("values that aren't decimals throw", "[exact_numbers]") {
    CHECK_THROWS_WITH(read_decimal("'x'"), StartsWith("Could not convert string to decimal: x."));
    CHECK_THROWS_WITH(read_decimal("NaN"), StartsWith("Cannot read NaN value."));
    CHECK_THROWS_WITH(read_decimal("-Infinity"), StartsWith("Cannot read -Infinity value."));
    CHECK_THROWS_WITH(read_decimal("1e999"), StartsWith("Input string '1e999' is not a valid decimal."));
    CHECK_THROWS_WITH(read_decimal("1-1"), StartsWith("Input string '1-1' is not a valid decimal."));
    CHECK_THROWS_AS(read_decimal("true"), JsonReaderException);
    CHECK_THROWS_AS(read_decimal("{}"), JsonReaderException);
    strict_text_reader strict("01");
    CHECK_THROWS_AS(strict.ReadAsDecimal(), JsonReaderException);
}

TEST_CASE("floats are read as decimals on request", "[exact_numbers]") {
    JsonTextReader reader("[1.10,2,1e1]");
    CHECK(reader.FloatParseHandling() == FloatParseHandling::Double);
    reader.FloatParseHandling(FloatParseHandling::Decimal);
    reader.Read();
    reader.Read();
    CHECK(reader.TokenType() == JsonToken::Float);
    CHECK(std::get<Decimal>(reader.Value()).ToString() == "1.10");
    reader.Read();
    CHECK(std::get<std::int64_t>(reader.Value()) == 2);
    reader.Read();
    CHECK(std::get<Decimal>(reader.Value()).ToString() == "10");

    JsonTextReader nan("NaN");
    nan.FloatParseHandling(FloatParseHandling::Decimal);
    CHECK_THROWS_WITH(nan.Read(), StartsWith("Cannot read NaN value."));
    JsonTextReader large("1e999");
    large.FloatParseHandling(FloatParseHandling::Decimal);
    CHECK_THROWS_WITH(large.Read(), StartsWith("Input string '1e999' is not a valid decimal."));
}

TEST_CASE("decimals are written with a decimal point", "[exact_numbers]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartArray();
    writer.WriteValue(Decimal::Parse("1.10"));
    writer.WriteValue(Decimal::Parse("2"));
    writer.WriteToken(JsonToken::Float, Decimal::Parse("-0.5"));
    writer.WriteEndArray();
    writer.Close();
    CHECK(out == "[1.10,2.0,-0.5]");
}
