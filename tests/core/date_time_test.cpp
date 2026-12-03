// M8.1: dates and times, and their ISO 8601 text.
#include <reflect_json/core/date_time.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace std::chrono;
using reflect_json::DateTime;
using reflect_json::DateTimeKind;

namespace {

constexpr local_days day_2000 = local_days(year(2000) / 12 / 31);

std::string round_trip(std::string_view text) { return DateTime::Parse(text).ToString(); }

} // namespace

TEST_CASE("ISO 8601 text gives the time, kind and offset", "[date_time]") {
    const DateTime unspecified = DateTime::Parse("2000-12-31T23:59:58");
    CHECK(unspecified.Kind() == DateTimeKind::Unspecified);
    CHECK(unspecified.ToLocalTime() == day_2000 + 23h + 59min + 58s);
    CHECK(unspecified == DateTime(day_2000 + 23h + 59min + 58s));

    const DateTime utc = DateTime::Parse("2000-12-31T10:00:00Z");
    CHECK(utc.Kind() == DateTimeKind::Utc);
    CHECK(utc == DateTime(sys_days(year(2000) / 12 / 31) + 10h));
    CHECK(DateTime::Parse("2000-12-31T10:00:00z") == utc);

    const DateTime local = DateTime::Parse("2000-12-31T10:00:00-05:30");
    CHECK(local.Kind() == DateTimeKind::Local);
    CHECK(local.Offset() == -330min);
    CHECK(local.ToLocalTime() == day_2000 + 10h);
    CHECK(local.ToSysTime() == sys_days(year(2000) / 12 / 31) + 15h + 30min);
    CHECK(local == DateTime(day_2000 + 10h, -330min));
    CHECK(DateTime::Parse("2000-12-31T10:00:00-0530") == local);
    CHECK(DateTime::Parse("2000-12-31T10:00:00+02").Offset() == 120min);
    CHECK(local != DateTime::Parse("2000-12-31T15:30:00Z"));
}

TEST_CASE("dates round-trip through text", "[date_time]") {
    for (const char* text :
         {"0001-01-01T00:00:00", "9999-12-31T23:59:59.999999999Z", "2000-02-29T00:00:00.5", "1969-12-31T23:59:59.1Z",
          "2000-01-01T00:00:00.000000001", "2000-01-01T00:00:00+14:00", "2000-01-01T00:00:00+00:00",
          "2000-01-01T00:00:00-00:30"}) {
        CHECK(round_trip(text) == text);
    }
    CHECK(DateTime().ToString() == "0001-01-01T00:00:00");
    CHECK(round_trip("2000-01-01T00:00:00.500Z") == "2000-01-01T00:00:00.5Z");
    CHECK(round_trip("2000-12-31T24:00:00") == "2001-01-01T00:00:00");
}

TEST_CASE("other text is not a date", "[date_time]") {
    for (const char* text :
         {"", "2000", "2000-12-31", "2000-12-31 10:00:00", "2000-13-01T00:00:00", "2000-00-01T00:00:00",
          "2001-02-29T00:00:00", "2000-12-00T00:00:00", "0000-01-01T00:00:00", "2000-12-31T25:00:00",
          "2000-12-31T24:00:01", "2000-12-31T24:00:00.1", "2000-12-31T10:60:00", "2000-12-31T10:00:60",
          "2000-12-31T10:00", "2000-12-31T10:00:00.", "2000-12-31T10:00:00.1234567890", "2000-12-31T10:00:00X",
          "2000-12-31T10:00:00ZZ", "2000-12-31T10:00:00+", "2000-12-31T10:00:00+1", "2000-12-31T10:00:00+01:",
          "2000-12-31T10:00:00+01:60", "2000-12-31T10:00:00+24:00", "2000-12-31T10:00:00+01:000",
          "0001-01-01T00:00:00+01:00", "9999-12-31T23:00:00-02:00", "9999-12-31T24:00:00", "20x0-12-31T10:00:00"}) {
        INFO(text);
        CHECK_FALSE(DateTime::TryParse(text).has_value());
    }
    CHECK_THROWS_AS(DateTime::Parse("2000"), std::invalid_argument);
}

TEST_CASE("dates are converted to and from chrono times", "[date_time]") {
    const auto now = sys_time<nanoseconds>(946684800123456789ns);
    const DateTime date(now);
    CHECK(date.ToString() == "2000-01-01T00:00:00.123456789Z");
    CHECK(date.Fraction() == 123456789ns);
    CHECK(date.ToSysTime<nanoseconds>() == now);
    CHECK(date.ToSysTime<milliseconds>() == floor<milliseconds>(now));
    CHECK(date.ToSysTime<days>() == sys_days(year(2000) / 1 / 1));
    CHECK(date.ToSysTime<duration<double>>().time_since_epoch().count() > 946684800.1);
    CHECK(date.ToLocalTime<microseconds>().time_since_epoch() == 946684800123456us);

    // Before the epoch, rounding is still downwards.
    const DateTime before(sys_time<milliseconds>(-1ms));
    CHECK(before.ToString() == "1969-12-31T23:59:59.999Z");
    CHECK(before.ToSysTime<milliseconds>() == sys_time<milliseconds>(-1ms));
    CHECK(before.ToSysTime<hours>() == sys_time<hours>(-1h));
}

TEST_CASE("times out of range throw", "[date_time]") {
    CHECK_THROWS_AS(DateTime::Parse("3000-01-01T00:00:00Z").ToSysTime<nanoseconds>(), std::out_of_range);
    CHECK_THROWS_AS(DateTime().ToLocalTime<nanoseconds>(), std::out_of_range);
    CHECK_THROWS_AS(DateTime(local_days(year(10000) / 1 / 1)), std::out_of_range);
    CHECK_THROWS_AS(DateTime(sys_days(year(0) / 12 / 31)), std::out_of_range);
    CHECK_THROWS_AS(DateTime(day_2000, 24h), std::out_of_range);
    CHECK_THROWS_AS(DateTime(local_days(year(1) / 1 / 1), 1min), std::out_of_range);
}
