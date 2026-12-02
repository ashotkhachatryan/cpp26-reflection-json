// M2.4: how JsonTextWriter writes numbers.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdint>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <bit>
#include <cmath>

using namespace reflect_json;

namespace {

std::string write_double(double value) {
    std::string out;
    JsonTextWriter writer(out);
    writer.FloatFormatHandling(FloatFormatHandling::Symbol);
    writer.WriteValue(value);
    return out;
}

std::string write_float(float value) {
    std::string out;
    JsonTextWriter writer(out);
    writer.FloatFormatHandling(FloatFormatHandling::Symbol);
    writer.WriteValue(value);
    return out;
}

} // namespace

TEST_CASE("integers of every width", "[json_text_writer][numbers]") {
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartArray();
    writer.WriteValue(std::numeric_limits<int>::max());
    writer.WriteValue(std::numeric_limits<int>::min());
    writer.WriteValue(0);
    writer.WriteValue(-0);
    writer.WriteValue(9L);
    writer.WriteValue(9UL);
    writer.WriteValue(std::numeric_limits<std::int64_t>::max());
    writer.WriteValue(std::numeric_limits<std::int64_t>::min());
    writer.WriteValue(std::numeric_limits<std::uint64_t>::max());
    writer.WriteValue(std::uint64_t{0});
    writer.WriteValue(std::uint64_t{4294967294});
    writer.WriteValue(std::uint64_t{4294967296});
    writer.WriteValue(static_cast<signed char>(-128));
    writer.WriteValue(static_cast<unsigned short>(65535));
    writer.WriteEndArray();
    CHECK(out == "[2147483647,-2147483648,0,0,9,9,9223372036854775807,-9223372036854775808,"
                 "18446744073709551615,0,4294967294,4294967296,-128,65535]");
}

TEST_CASE("doubles use the shortest text that reads back the same", "[json_text_writer][numbers]") {
    CHECK(write_double(0.0) == "0.0");
    CHECK(write_double(-0.0) == "-0.0");
    CHECK(write_double(0.1) == "0.1");
    CHECK(write_double(1.0) == "1.0");
    CHECK(write_double(-60.0) == "-60.0");
    CHECK(write_double(1.000001) == "1.000001");
    CHECK(write_double(3.99) == "3.99");
    CHECK(write_double(1.0 / 3.0) == "0.3333333333333333");
    CHECK(write_double(0.0001) == "0.0001");
    CHECK(write_double(0.000123) == "0.000123");
    CHECK(write_double(0.00001) == "1E-05");
    CHECK(write_double(0.000001) == "1E-06");
    CHECK(write_double(1.5e-7) == "1.5E-07");
    CHECK(write_double(std::numeric_limits<double>::denorm_min()) == "5E-324");
    CHECK(write_double(std::numeric_limits<double>::max()) == "1.7976931348623157E+308");
    CHECK(write_double(std::numeric_limits<double>::lowest()) == "-1.7976931348623157E+308");
}

TEST_CASE("large doubles switch to E notation past 15 digits", "[json_text_writer][numbers]") {
    CHECK(write_double(1e14) == "100000000000000.0");
    CHECK(write_double(123456789012345.0) == "123456789012345.0");
    CHECK(write_double(1e15) == "1E+15");
    CHECK(write_double(1.5e15) == "1.5E+15");
    CHECK(write_double(1e100) == "1E+100");
    // With more significant digits the fixed form lasts longer.
    CHECK(write_double(1234567890123456.8) == "1234567890123456.8");
    CHECK(write_double(12345678901234567.0) == "12345678901234568.0");
    CHECK(write_double(123456789012345678.0) == "1.2345678901234568E+17");
}

TEST_CASE("floats use the shortest text for a float", "[json_text_writer][numbers]") {
    CHECK(write_float(0.0f) == "0.0");
    CHECK(write_float(0.1f) == "0.1");
    CHECK(write_float(1.5f) == "1.5");
    CHECK(write_float(3.4028235e38f) == "3.4028235E+38");
    CHECK(write_float(1e7f) == "1E+07");
    CHECK(write_float(1234567.0f) == "1234567.0");
    CHECK(write_float(16777216.0f) == "16777216.0");
    CHECK(write_float(1e-5f) == "1E-05");
}

TEST_CASE("written doubles read back to the same value", "[json_text_writer][numbers]") {
    std::mt19937_64 random(12345);
    for (int i = 0; i < 2000; ++i) {
        const double value = std::bit_cast<double>(random());
        if (!std::isfinite(value)) {
            continue;
        }
        const std::string text = write_double(value);
        JsonTextReader reader(text);
        REQUIRE(reader.Read());
        INFO(text);
        REQUIRE(reader.TokenType() == JsonToken::Float);
        CHECK(std::bit_cast<std::uint64_t>(std::get<double>(reader.Value())) == std::bit_cast<std::uint64_t>(value));
    }
}

TEST_CASE("FloatFormatHandling", "[json_text_writer][numbers]") {
    const auto write_all = [](FloatFormatHandling handling) {
        std::string out;
        JsonTextWriter writer(out);
        writer.FloatFormatHandling(handling);
        writer.WriteStartArray();
        writer.WriteValue(std::numeric_limits<double>::quiet_NaN());
        writer.WriteValue(std::numeric_limits<double>::infinity());
        writer.WriteValue(-std::numeric_limits<double>::infinity());
        writer.WriteValue(std::numeric_limits<float>::quiet_NaN());
        writer.WriteValue(std::numeric_limits<float>::infinity());
        writer.WriteValue(-std::numeric_limits<float>::infinity());
        writer.WriteValue(std::optional<double>(std::numeric_limits<double>::quiet_NaN()));
        writer.WriteValue(std::optional<float>(-std::numeric_limits<float>::infinity()));
        writer.WriteValue(std::optional<double>(1.5));
        writer.WriteValue(std::optional<float>());
        writer.WriteEndArray();
        return out;
    };
    CHECK(write_all(FloatFormatHandling::String) ==
          R"(["NaN","Infinity","-Infinity","NaN","Infinity","-Infinity","NaN","-Infinity",1.5,null])");
    CHECK(write_all(FloatFormatHandling::Symbol) == "[NaN,Infinity,-Infinity,NaN,Infinity,-Infinity,NaN,-Infinity,1.5,null]");
    // An optional gets null in place of a non-finite number; others get 0.0.
    CHECK(write_all(FloatFormatHandling::DefaultValue) == "[0.0,0.0,0.0,0.0,0.0,0.0,null,null,1.5,null]");
}

TEST_CASE("FloatFormatHandling defaults to String", "[json_text_writer][numbers]") {
    std::string out;
    JsonTextWriter writer(out);
    CHECK(writer.FloatFormatHandling() == FloatFormatHandling::String);
}
