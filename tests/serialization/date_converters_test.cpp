// M8.5: converters for dates.
#include <reflect_json/converters/date_time_converters.hpp>
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <vector>

using namespace reflect_json;
using namespace std::chrono;
using Catch::Matchers::StartsWith;

namespace {

const DateTime date = DateTime::Parse("2000-12-31T23:59:59.5Z");

struct Events {
    [[=JsonConverterAttribute<UnixDateTimeConverter>{}]] sys_seconds Unix;
    [[=JsonConverterAttribute<UnixDateTimeConverter, true>{}]] std::optional<sys_seconds> Early;
    [[=JsonConverterAttribute<JavaScriptDateTimeConverter>{}]] system_clock::time_point Script;
    [[=JsonConverterAttribute<IsoDateTimeConverter>{}]] DateTime Iso;
    [[=JsonItemConverter<UnixDateTimeConverter>{}]] std::vector<sys_time<duration<int, std::ratio<120>>>> Items;
};

template <typename Converter, typename... Arguments>
JsonSerializerSettings with(Arguments... arguments) {
    return {.Converters = {std::make_shared<Converter>(arguments...)}};
}

template <typename T>
T read(const char* json, const JsonSerializerSettings& settings) {
    return JsonConvert::DeserializeObject<T>(json, settings);
}

class AnyDate : public UnixDateTimeConverter {
public:
    bool CanConvert(const std::type_info&) const override { return true; }
};

} // namespace

TEST_CASE("date converters are attached to members", "[date_converters]") {
    Events events;
    events.Unix = sys_seconds(10s);
    events.Early = sys_seconds(-5s);
    events.Script = system_clock::time_point(1500ms);
    events.Iso = date;
    events.Items.emplace_back(duration<int, std::ratio<120>>(2));
    const std::string json = JsonConvert::SerializeObject(events);
    CHECK(json == R"({"Unix":10,"Early":-5,"Script":new Date(1500),"Iso":"2000-12-31T23:59:59.5Z","Items":[240]})");
    const auto back = JsonConvert::DeserializeObject<Events>(json);
    CHECK(back.Unix == events.Unix);
    CHECK(back.Early == events.Early);
    CHECK(back.Script == events.Script);
    CHECK(back.Iso == date);
    CHECK(back.Items == events.Items);
}

TEST_CASE("dates as seconds since 1970", "[date_converters]") {
    const auto unix = with<UnixDateTimeConverter>();
    CHECK(JsonConvert::SerializeObject(date, unix) == "978307199");
    CHECK(JsonConvert::SerializeObject(local_days(year(1970) / 1 / 2), unix) == "86400");
    CHECK(JsonConvert::SerializeObject(std::optional<DateTime>(), unix) == "null");
    CHECK(read<DateTime>("978307199", unix).ToString() == "2000-12-31T23:59:59Z");
    CHECK(read<sys_days>("'86400'", unix) == sys_days(year(1970) / 1 / 2));
    CHECK(read<std::optional<sys_seconds>>("null", unix) == std::nullopt);
    CHECK_THROWS_WITH(read<DateTime>("null", unix), StartsWith("Cannot convert null value to "));
    CHECK_THROWS_WITH(read<DateTime>("'x'", unix), StartsWith("Cannot convert invalid value to "));
    CHECK_THROWS_WITH(read<DateTime>("18446744073709551615", unix), StartsWith("Cannot convert invalid value to "));
    CHECK_THROWS_WITH(read<DateTime>("999999999999999", unix), StartsWith("Cannot convert invalid value to "));
    CHECK_THROWS_WITH(read<sys_time<nanoseconds>>("99999999999", unix), StartsWith("Error converting value"));
    CHECK_THROWS_WITH(read<DateTime>("1.5", unix),
                      StartsWith("Unexpected token parsing date. Expected Integer or String, got Float."));
    CHECK_THROWS_WITH(read<DateTime>("-1", unix),
                      StartsWith("Cannot convert value that is before Unix epoch of 00:00:00 UTC on 1 January 1970 to "));
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(sys_seconds(-1s), unix),
                      StartsWith("Cannot convert date value that is before Unix epoch"));
    CHECK(JsonConvert::SerializeObject(sys_time<milliseconds>(-500ms), unix) == "0");

    UnixDateTimeConverter converter;
    CHECK_FALSE(converter.AllowPreEpoch());
    converter.AllowPreEpoch(true);
    CHECK(converter.AllowPreEpoch());
    const auto early = with<UnixDateTimeConverter>(true);
    CHECK(read<sys_seconds>("-1", early) == sys_seconds(-1s));
    CHECK(JsonConvert::SerializeObject(sys_seconds(-1s), early) == "-1");
}

TEST_CASE("dates as JavaScript constructors", "[date_converters]") {
    const auto script = with<JavaScriptDateTimeConverter>();
    CHECK(JsonConvert::SerializeObject(std::vector{date}, script) == "[new Date(978307199500)]");
    CHECK(read<DateTime>("new Date(978307199500)", script) == date);
    CHECK(read<DateTime>("new Date(/*c*/0)", script).ToString() == "1970-01-01T00:00:00Z");
    CHECK(read<DateTime>("new Date(2000, 11)", script).ToString() == "2000-12-01T00:00:00");
    CHECK(read<DateTime>("new Date(2000, 1, 29, 1, 2, 3, 4)", script).ToString() == "2000-02-29T01:02:03.004");
    CHECK(read<std::vector<DateTime>>("[new Date(1), new Date(2)]", script).size() == 2);
    CHECK(read<std::optional<DateTime>>("null", script) == std::nullopt);
    CHECK_THROWS_WITH(read<DateTime>("null", script), StartsWith("Cannot convert null value to "));
    CHECK_THROWS_WITH(read<DateTime>("new Foo(1)", script),
                      StartsWith("Unexpected token or value when parsing date. Token: StartConstructor, Value: \"Foo\""));
    CHECK_THROWS_WITH(read<DateTime>("1", script),
                      StartsWith("Unexpected token or value when parsing date. Token: Integer, Value: 1"));
    CHECK_THROWS_WITH(read<DateTime>("new Date()", script), StartsWith("Date constructor has no arguments."));
    CHECK_THROWS_WITH(read<DateTime>("new Date('x')", script),
                      StartsWith("Unexpected token when reading date constructor. Expected Integer, got String"));
    CHECK_THROWS_WITH(read<DateTime>("new Date(1", script), StartsWith("Unexpected end when reading date constructor."));
    CHECK_THROWS_WITH(read<DateTime>("new Date(1,2,3,4,5,6,7,8)", script),
                      StartsWith("Unexpected number of arguments when reading date constructor."));
    for (const char* json : {"new Date(2001, 1, 29)", "new Date(2001, 12)", "new Date(0, 1)",
                             "new Date(2001, 1, 1, 24)", "new Date(9007199254740991)"}) {
        CHECK_THROWS_WITH(read<DateTime>(json, script), StartsWith("The date constructor's arguments are not a date."));
    }
}

TEST_CASE("dates by a converter's pattern", "[date_converters]") {
    const auto pattern = with<IsoDateTimeConverter>("dd.MM.yyyy HH:mm");
    CHECK(JsonConvert::SerializeObject(date, pattern) == R"("31.12.2000 23:59")");
    CHECK(read<sys_seconds>("'31.12.2000 23:59'", pattern) == sys_days(year(2000) / 12 / 31) + 23h + 59min);
    CHECK(read<std::optional<DateTime>>("''", pattern) == std::nullopt);
    CHECK(read<std::optional<DateTime>>("null", pattern) == std::nullopt);
    CHECK(read<DateTime>("'2000-12-31T23:59:59.5Z'", pattern) == date); // a Date token
    CHECK_THROWS_WITH(read<DateTime>("''", pattern), StartsWith("Error converting value"));
    CHECK_THROWS_WITH(read<DateTime>("'x'", pattern), StartsWith("Error converting value \"x\""));
    CHECK_THROWS_WITH(read<DateTime>("1", pattern),
                      StartsWith("Unexpected token parsing date. Expected String, got Integer."));
    CHECK_THROWS_WITH(read<DateTime>("null", pattern), StartsWith("Cannot convert null value to "));

    IsoDateTimeConverter converter;
    CHECK(converter.DateTimeFormat().empty());
    converter.DateTimeFormat("yyyy");
    CHECK(converter.DateTimeFormat() == "yyyy");
    CHECK(converter.DateTimeZoneHandling() == DateTimeZoneHandling::RoundtripKind);
    converter.DateTimeZoneHandling(DateTimeZoneHandling::Utc);
    CHECK(converter.DateTimeZoneHandling() == DateTimeZoneHandling::Utc);
    const auto utc = with<IsoDateTimeConverter>("", DateTimeZoneHandling::Utc);
    CHECK(JsonConvert::SerializeObject(DateTime::Parse("2001-01-01T01:59:59.5+02:00"), utc) ==
          R"("2000-12-31T23:59:59.5Z")");
    CHECK(read<DateTime>("'2001-01-01T01:59:59.5+02:00'", utc) == date);
}

TEST_CASE("date converters convert only dates", "[date_converters]") {
    const UnixDateTimeConverter converter;
    CHECK(converter.CanConvert(typeid(DateTime)));
    CHECK(converter.CanConvert(typeid(std::optional<local_time<hours>>)));
    CHECK_FALSE(converter.CanConvert(typeid(int)));
    CHECK(JsonConvert::SerializeObject(std::vector{1, 2}, with<UnixDateTimeConverter>()) == "[1,2]");
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(1, with<AnyDate>()),
                      StartsWith("This date converter can't convert type"));
}
