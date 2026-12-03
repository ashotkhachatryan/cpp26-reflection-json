// M8.2: dates by a custom pattern.
#include <reflect_json/core/date_time.hpp>

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

using reflect_json::DateTime;

namespace {

const DateTime sample = DateTime::Parse("2000-02-03T14:05:06.0780-03:30");

std::string parsed(std::string_view text, std::string_view format) {
    const auto date = DateTime::TryParseExact(text, format);
    return date ? date->ToString() : "none";
}

} // namespace

TEST_CASE("dates are written by a pattern", "[date_format]") {
    CHECK(sample.ToString("") == sample.ToString());
    CHECK(sample.ToString("yyyy-MM-dd HH:mm:ss") == "2000-02-03 14:05:06");
    CHECK(sample.ToString("d/M/yy H:m:s") == "3/2/00 14:5:6");
    CHECK(sample.ToString("yyyyy y%d") == "02000 03");
    CHECK(sample.ToString("dddd, dd MMMM yyyy") == "Thursday, 03 February 2000");
    CHECK(sample.ToString("ddd MMM") == "Thu Feb");
    CHECK(sample.ToString("hh:mm tt") == "02:05 PM");
    CHECK(sample.ToString("%h t") == "2 P");
    CHECK(sample.ToString("ss.f ss.fff ss.fffffffff") == "06.0 06.078 06.078000000");
    CHECK(sample.ToString("ss.F ss.FFF ss.FFFFF") == "06 06.078 06.078");
    CHECK(sample.ToString("z zz zzz K") == "-3 -03 -03:30 -03:30");
    CHECK(sample.ToString("yyyy gg") == "2000 A.D.");
    CHECK(sample.ToString("'year' yyyy \"day\" d \\d%d") == "year 2000 day 3 d3");
    CHECK(DateTime::Parse("2000-01-01T00:00:00Z").ToString("h tt K") == "12 AM Z");
    CHECK(DateTime::Parse("2000-01-01T12:00:00").ToString("h tt K.") == "12 PM .");
    CHECK(DateTime::Parse("2000-01-01T12:00:00").ToString("zzz") == "+00:00");
}

TEST_CASE("standard patterns", "[date_format]") {
    CHECK(sample.ToString("o") == "2000-02-03T14:05:06.0780000-03:30");
    CHECK(sample.ToString("O") == sample.ToString("o"));
    CHECK(sample.ToString("s") == "2000-02-03T14:05:06");
    CHECK(sample.ToString("u") == "2000-02-03 14:05:06Z");
    CHECK(parsed("2000-02-03T14:05:06.0780000-03:30", "o") == sample.ToString());
}

TEST_CASE("patterns that aren't supported throw", "[date_format]") {
    for (const char* format : {"d", "x", "'open", "yyyy\\", "yyyy%", "%%", "ffffffffff"}) {
        INFO(format);
        CHECK_THROWS_AS(sample.ToString(format), std::invalid_argument);
        CHECK_THROWS_AS(DateTime::TryParseExact("2000", format), std::invalid_argument);
    }
}

TEST_CASE("dates are parsed by a pattern", "[date_format]") {
    CHECK(parsed("2000-02-03 14:05:06", "yyyy-MM-dd HH:mm:ss") == "2000-02-03T14:05:06");
    CHECK(parsed("3/12/49", "d/M/yy") == "2049-12-03T00:00:00");
    CHECK(parsed("13/1/50", "d/M/yy") == "1950-01-13T00:00:00");
    CHECK(parsed("thursday, 03 FEBRUARY 2000", "dddd, dd MMMM yyyy") == "2000-02-03T00:00:00");
    CHECK(parsed("Feb 2000", "MMM yyyy") == "2000-02-01T00:00:00");
    CHECK(parsed("12:30 am", "h:mm tt") == "0001-01-01T00:30:00");
    CHECK(parsed("12:30 PM", "h:mm tt") == "0001-01-01T12:30:00");
    CHECK(parsed("1 P", "h t") == "0001-01-01T13:00:00");
    CHECK(parsed("06.078", "ss.fff") == "0001-01-01T00:00:06.078");
    CHECK(parsed("06.07", "ss.FFF") == "0001-01-01T00:00:06.07");
    CHECK(parsed("06", "ss.FFF") == "0001-01-01T00:00:06");
    CHECK(parsed("2000 A.D.", "yyyy g") == "2000-01-01T00:00:00");
    CHECK(parsed("2000-03:30", "yyyyzzz") == "2000-01-01T00:00:00-03:30");
    CHECK(parsed("2000+3", "yyyyz") == "2000-01-01T00:00:00+03:00");
    CHECK(parsed("2000+03", "yyyyzz") == "2000-01-01T00:00:00+03:00");
    CHECK(parsed("2000Z", "yyyyK") == "2000-01-01T00:00:00Z");
    CHECK(parsed("2000+01:00", "yyyyK") == "2000-01-01T00:00:00+01:00");
    CHECK(parsed("2000", "yyyyK") == "2000-01-01T00:00:00");
    CHECK(parsed("2000-01-01T00:00:00", "") == "2000-01-01T00:00:00");
}

TEST_CASE("text that doesn't have the pattern is not a date", "[date_format]") {
    CHECK(parsed("2000", "yyyy-MM") == "none");
    CHECK(parsed("2000-01x", "yyyy-MM") == "none");
    CHECK(parsed("2000-13", "yyyy-MM") == "none");
    CHECK(parsed("200", "yyyy") == "none");
    CHECK(parsed("0000", "yyyy") == "none");
    CHECK(parsed("x", "yy") == "none");
    CHECK(parsed("Foo", "MMM") == "none");
    CHECK(parsed("Fri 2000-02-03", "ddd yyyy-MM-dd") == "none");
    CHECK(parsed("24", "HH") == "none");
    CHECK(parsed("0", "%h") == "none");
    CHECK(parsed("13", "hh") == "none");
    CHECK(parsed("60", "mm") == "none");
    CHECK(parsed("60", "ss") == "none");
    CHECK(parsed("1.1", "s.ff") == "none");
    CHECK(parsed("x06", "'y'ss") == "none");
    CHECK(parsed("x.1", "'y.'F") == "none");
    CHECK(parsed("2000 03", "yyyy zz") == "none");
    CHECK(parsed("2000+03:60", "yyyyzzz") == "none");
    CHECK(parsed("2000+30", "yyyyzz") == "none");
}
