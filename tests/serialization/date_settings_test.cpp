// M8.2: how dates are written, and which time zone they are in.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <stdexcept>
#include <string>
#include <vector>

using namespace reflect_json;
using namespace std::chrono;

namespace {

const DateTime utc = DateTime::Parse("2000-12-31T23:59:59.5Z");
const DateTime east = DateTime::Parse("2001-01-01T01:59:59.5+02:00");
const DateTime unspecified = DateTime::Parse("2000-12-31T23:59:59.5");

const JsonSerializerSettings microsoft{.DateFormatHandling = DateFormatHandling::MicrosoftDateFormat};

JsonSerializerSettings zone(DateTimeZoneHandling handling) { return {.DateTimeZoneHandling = handling}; }

} // namespace

TEST_CASE("dates in the Microsoft format are written", "[date_settings]") {
    CHECK(JsonConvert::SerializeObject(utc, microsoft) == R"("\/Date(978307199500)\/")");
    CHECK(JsonConvert::SerializeObject(east, microsoft) == R"("\/Date(978307199500+0200)\/")");
    CHECK(JsonConvert::SerializeObject(unspecified, microsoft) == R"("\/Date(978307199500)\/")");
    CHECK(JsonConvert::SerializeObject(DateTime::Parse("1969-12-31T23:59:59.9999-03:30"), microsoft) ==
          R"("\/Date(12599999-0330)\/")");
    CHECK(JsonConvert::SerializeObject(DateTime(), microsoft) == R"("\/Date(-62135596800000)\/")");
    CHECK(utc.ToString(DateFormatHandling::MicrosoftDateFormat) == "/Date(978307199500)/");
    CHECK(utc.ToString(DateFormatHandling::IsoDateFormat) == "2000-12-31T23:59:59.5Z");
}

TEST_CASE("dates in the Microsoft format are read", "[date_settings]") {
    CHECK(JsonConvert::DeserializeObject<DateTime>(R"("\/Date(978307199500)\/")") == utc);
    CHECK(JsonConvert::DeserializeObject<DateTime>(R"("/Date(978307199500+0200)/")") == east);
    CHECK(DateTime::Parse("/Date(978307199500+02)/") == east);
    CHECK(DateTime::Parse("/Date(-1)/").ToString() == "1969-12-31T23:59:59.999Z");
    CHECK(DateTime::Parse("/Date(-1-0100)/").ToString() == "1969-12-31T22:59:59.999-01:00");
    for (const char* text : {"/Date(", "/Date()/", "/Date(x)/", "/Date(1", "/Date(1)", "/Date(1x)/", "/Date(1+)/",
                             "/Date(1+1)/", "/Date(1+01000)/", "/Date(1+0160)/", "/Date(1+9900)/",
                             "/Date(9999999999999999)/", "/Date(99999999999999999999)/"}) {
        INFO(text);
        CHECK_FALSE(DateTime::TryParse(text).has_value());
    }
}

TEST_CASE("dates are converted to a time zone", "[date_settings]") {
    CHECK(east.WithZone(DateTimeZoneHandling::Utc) == utc);
    CHECK(utc.WithZone(DateTimeZoneHandling::Utc) == utc);
    CHECK(unspecified.WithZone(DateTimeZoneHandling::Utc) == utc);
    CHECK(utc.WithZone(DateTimeZoneHandling::Unspecified) == unspecified);
    CHECK(east.WithZone(DateTimeZoneHandling::Unspecified).ToString() == "2001-01-01T01:59:59.5");
    CHECK(east.WithZone(DateTimeZoneHandling::RoundtripKind) == east);

    // Whatever the machine's zone is, the instant stays the same.
    for (const DateTime& date : {utc, east}) {
        const DateTime local = date.WithZone(DateTimeZoneHandling::Local);
        CHECK(local.Kind() == DateTimeKind::Local);
        CHECK(local.ToSysTime<nanoseconds>() == utc.ToSysTime<nanoseconds>());
    }
    const DateTime here = unspecified.WithZone(DateTimeZoneHandling::Local);
    CHECK(here.Kind() == DateTimeKind::Local);
    CHECK(here.ToLocalTime() == unspecified.ToLocalTime());
}

TEST_CASE("dates are read and written in a time zone", "[date_settings]") {
    const std::string json = R"("2001-01-01T01:59:59.5+02:00")";
    CHECK(JsonConvert::DeserializeObject<DateTime>(json, zone(DateTimeZoneHandling::Utc)) == utc);
    CHECK(JsonConvert::DeserializeObject<DateTime>(json, zone(DateTimeZoneHandling::RoundtripKind)) == east);
    CHECK(JsonConvert::SerializeObject(east, zone(DateTimeZoneHandling::Utc)) == R"("2000-12-31T23:59:59.5Z")");
    CHECK(JsonConvert::SerializeObject(east, zone(DateTimeZoneHandling::Unspecified)) == R"("2001-01-01T01:59:59.5")");

    // Dates in a tree too.
    JArray tree;
    tree.Add(east);
    const JsonSerializer serializer = JsonSerializer::Create(zone(DateTimeZoneHandling::Utc));
    CHECK(tree.ToObject<std::vector<DateTime>>(serializer).front() == utc);

    // And when the reader is already on the value.
    JsonTextReader reader(json);
    reader.Read();
    CHECK(serializer.Deserialize<DateTime>(reader) == utc);
}

TEST_CASE("the reader's and the writer's own date settings come back", "[date_settings]") {
    JsonSerializer serializer = JsonSerializer::Create();
    serializer.DateFormatHandling(DateFormatHandling::MicrosoftDateFormat);
    serializer.DateTimeZoneHandling(DateTimeZoneHandling::Utc);
    CHECK(serializer.DateFormatHandling() == DateFormatHandling::MicrosoftDateFormat);
    CHECK(serializer.DateTimeZoneHandling() == DateTimeZoneHandling::Utc);
    std::string out;
    JsonTextWriter writer(out);
    serializer.Serialize(writer, east);
    writer.Close();
    CHECK(out == R"("\/Date(978307199500)\/")");
    CHECK(writer.DateFormatHandling() == DateFormatHandling::IsoDateFormat);
    CHECK(writer.DateTimeZoneHandling() == DateTimeZoneHandling::RoundtripKind);
    JsonTextReader reader(out);
    CHECK(serializer.Deserialize<DateTime>(reader) == utc);
    CHECK(reader.DateTimeZoneHandling() == DateTimeZoneHandling::RoundtripKind);
}

TEST_CASE("dates are written and read by a pattern", "[date_settings]") {
    const JsonSerializerSettings settings{.DateFormatHandling = DateFormatHandling::MicrosoftDateFormat,
                                          .DateFormatString = "dd MMM yyyy '\"'HH"};
    const std::string json = JsonConvert::SerializeObject(utc, settings);
    CHECK(json == R"("31 Dec 2000 \"23")");
    CHECK(JsonConvert::DeserializeObject<DateTime>(json, settings).ToString() == "2000-12-31T23:00:00");
    CHECK(JsonConvert::DeserializeObject<DateTime>(R"("2000-12-31T23:59:59.5Z")", settings) == utc);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<DateTime>(json), JsonReaderException);

    JsonSerializer serializer = JsonSerializer::Create(settings);
    CHECK(serializer.DateFormatString() == "dd MMM yyyy '\"'HH");
    serializer.DateFormatString("yyyy");
    JsonTextReader reader("'1999'");
    reader.DateFormatString("MM");
    reader.Read();
    CHECK(serializer.Deserialize<DateTime>(reader).ToString() == "1999-01-01T00:00:00");
    CHECK(reader.DateFormatString() == "MM");
    std::string out;
    JsonTextWriter writer(out);
    writer.DateFormatString("MM");
    serializer.Serialize(writer, utc);
    CHECK(out == "\"2000\"");
    CHECK(writer.DateFormatString() == "MM");
}
