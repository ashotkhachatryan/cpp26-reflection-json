// M8.4: dates without a time, times of day and durations.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <ratio>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

using namespace reflect_json;
using namespace std::chrono;

namespace {

struct Shift {
    year_month_day Day;
    hh_mm_ss<milliseconds> Start;
    minutes Length;
    std::optional<seconds> Break;
};

template <typename T>
T read(const std::string& text) {
    return JsonConvert::DeserializeObject<T>("\"" + text + "\"");
}

template <typename T>
std::string write(const T& value) {
    const std::string json = JsonConvert::SerializeObject(value);
    return json.substr(1, json.size() - 2);
}

template <typename T>
bool fails(const std::string& text) {
    try {
        (void)read<T>(text);
        return false;
    } catch (const JsonSerializationException&) {
        return true;
    }
}

struct Color {
    int Value = 0;
    friend auto operator<=>(const Color&, const Color&) = default;
};

} // namespace

template <>
struct reflect_json::text_conversion<Color> {
    static std::string to_text(const Color& color) { return "#" + std::to_string(color.Value); }
    static std::optional<Color> from_text(std::string_view text) {
        return text == "#7" ? std::optional(Color{7}) : std::nullopt;
    }
};

TEST_CASE("time members round-trip", "[time_text]") {
    const Shift shift{year(2000) / 2 / 3, hh_mm_ss<milliseconds>(8h + 30min + 5ms), 450min, std::nullopt};
    const std::string json = JsonConvert::SerializeObject(shift);
    CHECK(json == R"({"Day":"2000-02-03","Start":"08:30:00.005","Length":"07:30:00","Break":null})");
    const auto back = JsonConvert::DeserializeObject<Shift>(json);
    CHECK(back.Day == shift.Day);
    CHECK(back.Start.to_duration() == shift.Start.to_duration());
    CHECK(back.Length == shift.Length);
    CHECK_FALSE(back.Break.has_value());
}

TEST_CASE("dates without a time", "[time_text]") {
    CHECK(write(year_month_day(year(1) / 1 / 1)) == "0001-01-01");
    CHECK(read<year_month_day>("9999-12-31") == year(9999) / 12 / 31);
    CHECK(read<year_month_day>("2000-02-03T23:00:00+01:00") == year(2000) / 2 / 3);
    for (const char* text : {"", "x", "2000-02-30", "2000-13-01", "0000-01-01", "2000/01/01", "2000-01/01",
                             "2000-01-1x", "2000-1-001", "2000-01-", "2000-01-01 "}) {
        INFO(text);
        CHECK(fails<year_month_day>(text));
    }
    CHECK_THROWS_AS(write(year_month_day(year(2001) / 2 / 29)), std::out_of_range);
    CHECK_THROWS_AS(write(year_month_day(year(10000) / 1 / 1)), std::out_of_range);
}

TEST_CASE("times of day", "[time_text]") {
    using time = hh_mm_ss<nanoseconds>;
    CHECK(write(time(0ns)) == "00:00:00");
    CHECK(write(time(23h + 59min + 59s + 999999999ns)) == "23:59:59.999999999");
    CHECK(read<time>("23:59:59.25").to_duration() == 23h + 59min + 59s + 250ms);
    CHECK(read<time>("1:02").to_duration() == 1h + 2min);
    CHECK(read<time>("2000-01-01T10:20:30.5Z").to_duration() == 10h + 20min + 30s + 500ms);
    CHECK(read<hh_mm_ss<seconds>>("10:20:30.9").to_duration() == 10h + 20min + 30s);
    for (const char* text : {"", "x", "10", "24:00", "10:60", "10:00:60", "10:x", "10:00:", "10:00:00.", "10:00:00.1234567891",
                             "10:00x", "-10:00"}) {
        INFO(text);
        CHECK(fails<time>(text));
    }
    CHECK_THROWS_AS(write(time(24h)), std::out_of_range);
    CHECK_THROWS_AS(write(time(-1ns)), std::out_of_range);
}

TEST_CASE("durations", "[time_text]") {
    CHECK(write(0s) == "00:00:00");
    CHECK(write(36h + 1ms) == "1.12:00:00.0010000");
    CHECK(write(-36h) == "-1.12:00:00");
    CHECK(write(-1ms) == "-00:00:00.0010000");
    CHECK(write(1ns) == "00:00:00.000000001");
    CHECK(write(-1ns) == "-00:00:00.000000001");
    CHECK(write(duration<double>(1.5)) == "00:00:01.5000000");
    CHECK(write(days(10)) == "10.00:00:00");
    CHECK(write(seconds::min()) == "-106751991167300.15:30:08");

    for (const nanoseconds value : {nanoseconds(0), nanoseconds(1), nanoseconds(-1), nanoseconds(36h),
                                    nanoseconds(-36h - 5ms), nanoseconds(1234567890123456789)}) {
        CHECK(read<nanoseconds>(write(value)) == value);
    }
    CHECK(read<seconds>("10:20") == 10h + 20min);
    CHECK(read<hours>("3") == 72h);
    CHECK(read<hours>("-1.01:00") == -25h);
    CHECK(read<duration<double>>("00:00:01.5").count() == 1.5);
    CHECK(read<duration<std::uint32_t>>("00:01").count() == 60);
    for (const char* text : {"", "x", "1:", "1.", "1.25:00", "00:00:00.x", "--1", "1.2.3", "1234567890"}) {
        INFO(text);
        CHECK(fails<seconds>(text));
    }
    CHECK(fails<nanoseconds>("200000"));
    CHECK(fails<duration<std::uint8_t>>("00:10"));
    CHECK(fails<duration<std::uint32_t>>("-00:00:01"));
    CHECK_THROWS_AS(write(hours(INT64_MAX)), std::out_of_range);
    CHECK_THROWS_AS(write(hours(INT64_MIN)), std::out_of_range);
    CHECK_THROWS_AS(write(duration<double>(1e30)), std::out_of_range);
}

TEST_CASE("only strings are read as times", "[time_text]") {
    CHECK(JsonConvert::DeserializeObject<std::vector<seconds>>(R"(["00:00:01"])").front() == 1s);
    CHECK(JsonConvert::DeserializeObject<std::optional<seconds>>("null") == std::nullopt);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<seconds>("null"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<seconds>("{}"), JsonException);
    JsonTextReader reader("12");
    reader.Read();
    CHECK_THROWS_AS(JsonSerializer::Create().Deserialize<seconds>(reader), JsonSerializationException);

    // A tree may hold the text as a date.
    const auto tree = JToken::Parse(R"(["2000-02-03T10:00:00"])");
    CHECK(tree->ToObject<std::vector<year_month_day>>().front() == year(2000) / 2 / 3);
    JsonTextReader date(R"("2000-02-03T10:00:00")");
    date.Read();
    CHECK(JsonSerializer::Create().Deserialize<hh_mm_ss<seconds>>(date).to_duration() == 10h);

    using Either = std::variant<int, seconds>;
    CHECK(std::get<seconds>(JsonConvert::DeserializeObject<Either>("'00:00:02'")) == 2s);
}

TEST_CASE("a type's own text conversion", "[time_text]") {
    CHECK(write(Color{7}) == "#7");
    CHECK(read<Color>("#7").Value == 7);
    CHECK(fails<Color>("#8"));
    const std::map<Color, int> map{{Color{7}, 1}};
    CHECK(JsonConvert::SerializeObject(map) == R"({"#7":1})");
    CHECK(JsonConvert::DeserializeObject<std::map<Color, int>>(R"({"#7":1})") == map);
    CHECK_THROWS_AS((JsonConvert::DeserializeObject<std::map<Color, int>>(R"({"x":1})")), JsonSerializationException);
}
