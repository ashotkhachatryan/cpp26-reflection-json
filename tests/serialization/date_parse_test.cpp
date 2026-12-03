// M8.3: strings that look like dates are Date tokens.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

using namespace reflect_json;

namespace {

const std::string date_json = R"("2000-01-02T03:04:05.600Z")";
const DateTime date = DateTime::Parse("2000-01-02T03:04:05.6Z");

struct Note {
    std::string Text;
};

template <typename T>
T read_current(const std::string& json) {
    JsonTextReader reader(json);
    reader.Read();
    return JsonSerializer::Create().Deserialize<T>(reader);
}

} // namespace

TEST_CASE("the reader gives Date tokens", "[date_parse]") {
    JsonTextReader reader(R"(["2000-01-02T03:04:05.600Z","\/Date(0)\/","2000-01-02","x",{"2000-01-02T03:04:05Z":1}])");
    CHECK(reader.DateParseHandling() == DateParseHandling::DateTime);
    reader.Read();
    reader.Read();
    CHECK(reader.TokenType() == JsonToken::Date);
    CHECK(std::get<DateTime>(reader.Value()) == date);
    reader.Read();
    CHECK(reader.TokenType() == JsonToken::Date);
    reader.Read();
    CHECK(reader.TokenType() == JsonToken::String);
    reader.Read();
    CHECK(reader.TokenType() == JsonToken::String);
    reader.Read();
    reader.Read();
    CHECK(reader.TokenType() == JsonToken::PropertyName);
}

TEST_CASE("the reader leaves strings alone on request", "[date_parse]") {
    JsonTextReader reader(date_json);
    reader.DateParseHandling(DateParseHandling::None);
    reader.Read();
    CHECK(reader.TokenType() == JsonToken::String);
    JsonTextReader text(date_json);
    CHECK(text.ReadAsString() == "2000-01-02T03:04:05.600Z");
}

TEST_CASE("the reader's date settings apply to Date tokens", "[date_parse]") {
    JsonTextReader reader("['31.12.1999','2000-01-01T00:00:00+01:00']");
    reader.DateFormatString("dd.MM.yyyy");
    reader.DateTimeZoneHandling(DateTimeZoneHandling::Utc);
    reader.Read();
    reader.Read();
    CHECK(std::get<DateTime>(reader.Value()).ToString() == "1999-12-31T00:00:00Z");
    reader.Read();
    CHECK(std::get<DateTime>(reader.Value()).ToString() == "1999-12-31T23:00:00Z");
}

TEST_CASE("trees hold dates", "[date_parse]") {
    const auto tree = JToken::Parse("[" + date_json + "]");
    CHECK((*tree)[0].Type() == JTokenType::Date);
    CHECK((*tree)[0].Value<DateTime>() == date);
    CHECK(tree->ToString(Formatting::None) == R"(["2000-01-02T03:04:05.6Z"])");

    const JsonSerializerSettings none{.DateParseHandling = DateParseHandling::None};
    const auto text = JsonConvert::DeserializeObject<std::unique_ptr<JToken>>(date_json, none);
    CHECK(text->Type() == JTokenType::String);

    JsonSerializer serializer = JsonSerializer::Create(none);
    CHECK(serializer.DateParseHandling() == DateParseHandling::None);
    JsonTextReader reader(date_json);
    CHECK(serializer.Deserialize<std::unique_ptr<JToken>>(reader)->Type() == JTokenType::String);
    CHECK(reader.DateParseHandling() == DateParseHandling::DateTime);
    serializer.DateParseHandling(std::nullopt);
    CHECK_FALSE(serializer.DateParseHandling().has_value());
}

TEST_CASE("string members keep text that looks like a date", "[date_parse]") {
    CHECK(JsonConvert::DeserializeObject<Note>(R"({"Text":)" + date_json + "}").Text == "2000-01-02T03:04:05.600Z");
    CHECK(JsonConvert::DeserializeObject<std::vector<std::string>>("[" + date_json + "]").front() ==
          "2000-01-02T03:04:05.600Z");
}

TEST_CASE("a variant with a string and no date keeps the text", "[date_parse]") {
    using Text = std::variant<int, std::string>;
    CHECK(std::get<std::string>(JsonConvert::DeserializeObject<Text>(date_json)) == "2000-01-02T03:04:05.600Z");
    using Date = std::variant<int, DateTime>;
    CHECK(std::get<DateTime>(JsonConvert::DeserializeObject<Date>(date_json)) == date);
}

TEST_CASE("values are read from a current token of another kind", "[date_parse]") {
    CHECK(read_current<DateTime>(date_json) == date);
    CHECK(read_current<std::string>(date_json) == "2000-01-02T03:04:05.6Z");
    CHECK(read_current<std::string>("12") == "12");
    CHECK(read_current<std::string>("true") == "true");
    CHECK(read_current<std::string>("false") == "false");
    CHECK(read_current<std::string>("'x'") == "x");
    CHECK(read_current<char>("'x'") == 'x');
    CHECK_THROWS_AS(read_current<std::string>("[]"), JsonSerializationException);
    CHECK_THROWS_AS(read_current<char>("12"), JsonSerializationException);
    CHECK_THROWS_AS(read_current<std::vector<std::uint8_t>>("12"), JsonSerializationException);
}
