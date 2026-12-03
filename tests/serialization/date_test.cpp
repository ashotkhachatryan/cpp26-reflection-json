// M8.1: dates in tokens, trees and members.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/dom/jtoken_reader.hpp>
#include <reflect_json/dom/jtoken_writer.hpp>
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

using namespace reflect_json;
using namespace std::chrono;
using Catch::Matchers::StartsWith;

namespace {

struct Event {
    system_clock::time_point Start;
    local_time<milliseconds> Wall;
    DateTime Any;
    std::optional<sys_seconds> End;
};

const DateTime sample = DateTime::Parse("2000-01-02T03:04:05.678+01:00");

} // namespace

TEST_CASE("date members round-trip", "[dates]") {
    Event event;
    event.Start = sys_days(year(2000) / 1 / 1) + 123456789ns;
    event.Wall = local_days(year(2000) / 1 / 1) + 10ms;
    event.Any = sample;
    const std::string json = JsonConvert::SerializeObject(event);
    CHECK(json == R"({"Start":"2000-01-01T00:00:00.123456789Z","Wall":"2000-01-01T00:00:00.01",)"
                  R"("Any":"2000-01-02T03:04:05.678+01:00","End":null})");
    const auto read = JsonConvert::DeserializeObject<Event>(json);
    CHECK(read.Start == event.Start);
    CHECK(read.Wall == event.Wall);
    CHECK(read.Any == event.Any);
    CHECK_FALSE(read.End.has_value());
}

TEST_CASE("dates are converted to the member's type", "[dates]") {
    const auto sys = JsonConvert::DeserializeObject<sys_seconds>(R"("2000-01-01T00:00:00+02:00")");
    CHECK(sys == sys_days(year(1999) / 12 / 31) + 22h);
    const auto local = JsonConvert::DeserializeObject<local_seconds>(R"("2000-01-01T00:00:00+02:00")");
    CHECK(local == local_days(year(2000) / 1 / 1));
    CHECK(JsonConvert::DeserializeObject<std::optional<sys_seconds>>(R"("")") == std::nullopt);
    CHECK(JsonConvert::DeserializeObject<std::vector<sys_days>>(R"(["2000-01-01T10:00:00Z"])").front() ==
          sys_days(year(2000) / 1 / 1));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<sys_seconds>("null"), JsonSerializationException);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<sys_seconds>(R"("x")"),
                      StartsWith("Could not convert string to DateTime: x."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<sys_time<nanoseconds>>(R"("3000-01-01T00:00:00Z")"),
                      StartsWith("Error converting value 3000-01-01T00:00:00Z to type"));
}

TEST_CASE("a date is read as a typed value", "[dates]") {
    const auto read = [](const char* json) {
        JsonTextReader reader(json);
        return reader.ReadAsDateTime();
    };
    CHECK(read("/*c*/'2000-01-02T03:04:05.678+01:00'") == sample);
    CHECK(read("null") == std::nullopt);
    CHECK(read("''") == std::nullopt);
    CHECK(read("") == std::nullopt);
    CHECK_THROWS_WITH(read("1"), StartsWith("Unexpected character encountered while parsing value: 1."));
    CHECK_THROWS_WITH(read("true"), StartsWith("Unexpected character encountered while parsing value: t."));
    CHECK_THROWS_WITH(read("{}"), StartsWith("Unexpected character encountered while parsing value: {."));
    const JValue number(1);
    JTokenReader tree(number);
    CHECK_THROWS_WITH(tree.ReadAsDateTime(), StartsWith("Error reading date. Unexpected token: Integer."));
}

TEST_CASE("a date is read from the reader's current token", "[dates]") {
    const auto read = [](const char* json) {
        JsonTextReader reader(json);
        reader.Read();
        return JsonSerializer::Create().Deserialize<DateTime>(reader);
    };
    CHECK(read("'2000-01-02T03:04:05.678+01:00'") == sample);
    CHECK_THROWS_AS(read("'x'"), JsonSerializationException);
    CHECK_THROWS_AS(read("1"), JsonSerializationException);
}

TEST_CASE("date nodes hold dates", "[dates]") {
    const JValue date(sample);
    CHECK(date.Type() == JTokenType::Date);
    CHECK(date.ToString() == sample.ToString());
    CHECK(date.Value<DateTime>() == sample);
    CHECK(date.Value<std::string>() == "2000-01-02T03:04:05.678+01:00");
    CHECK(JValue(" 2000-01-02T03:04:05.678+01:00 ").Value<DateTime>() == sample);
    CHECK_THROWS_AS(JValue("x").Value<DateTime>(), std::invalid_argument);
    CHECK_THROWS_AS(JValue(1).Value<DateTime>(), std::invalid_argument);
    CHECK_THROWS_AS(JValue::CreateComment("x").Value<DateTime>(), std::invalid_argument);
    CHECK_THROWS_AS(date.Value<int>(), std::invalid_argument);
    CHECK(JToken::DeepEquals(date, JValue(sample)));
    CHECK_FALSE(JToken::DeepEquals(date, JValue(DateTime())));
    CHECK(JTokenEqualityComparer{}(date) == JTokenEqualityComparer{}(JValue(sample)));

    const auto tree = JToken::FromObject(std::vector<DateTime>{sample});
    CHECK((*tree)[0].Type() == JTokenType::Date);
    CHECK(tree->ToString(Formatting::None) == R"(["2000-01-02T03:04:05.678+01:00"])");
    CHECK(tree->ToObject<std::vector<DateTime>>().front() == sample);
}

TEST_CASE("date tokens are read and written", "[dates]") {
    JArray tree;
    tree.Add(sample);
    tree.Add(sample);
    JTokenReader reader(tree);
    reader.Read();
    CHECK(reader.ReadAsDateTime() == sample);
    CHECK(reader.TokenType() == JsonToken::Date);
    CHECK(reader.ReadAsString() == sample.ToString());

    JTokenReader copy(tree);
    JTokenWriter writer;
    writer.WriteToken(copy);
    CHECK(JToken::DeepEquals(writer.Token(), &tree));
    JTokenReader load(tree);
    CHECK(JToken::DeepEquals(*JToken::Load(load), tree));

    std::string out;
    JsonTextWriter text(out);
    text.QuoteChar('\'');
    text.WriteToken(JsonToken::Date, sample);
    CHECK_THROWS_AS(text.WriteToken(JsonToken::Date, std::string("x")), std::invalid_argument);
    text.Close();
    CHECK(out == "'2000-01-02T03:04:05.678+01:00'");
}

TEST_CASE("a date is a variant's string", "[dates]") {
    using Either = std::variant<int, DateTime>;
    CHECK(std::get<DateTime>(JsonConvert::DeserializeObject<Either>("'2000-01-02T03:04:05.678+01:00'")) == sample);
    CHECK(std::get<int>(JsonConvert::DeserializeObject<Either>("1")) == 1);
}
