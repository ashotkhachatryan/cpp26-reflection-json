// M4.2: JsonSerializerSettings and JsonConvert::DefaultSettings.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <stdexcept>
#include <string>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Point {
    int X = 0;
    int Y = 0;
};

/// Sets JsonConvert::DefaultSettings() for one test and clears it after.
struct default_settings_guard {
    explicit default_settings_guard(JsonSerializerSettings settings) {
        JsonConvert::DefaultSettings([settings] { return settings; });
    }
    default_settings_guard(const default_settings_guard&) = delete;
    default_settings_guard& operator=(const default_settings_guard&) = delete;
    ~default_settings_guard() { JsonConvert::DefaultSettings(nullptr); }
};

/// `{"Skipped":[[...]]}` with `depth` nested arrays.
std::string nested(int depth) {
    return R"({"Skipped":)" + std::string(static_cast<std::size_t>(depth), '[') +
           std::string(static_cast<std::size_t>(depth), ']') + "}";
}

} // namespace

TEST_CASE("Formatting comes from the settings", "[settings]") {
    const JsonSerializerSettings indented{.Formatting = Formatting::Indented};
    CHECK(JsonConvert::SerializeObject(Point{1, 2}, indented) == "{\n  \"X\": 1,\n  \"Y\": 2\n}");
    CHECK(JsonConvert::SerializeObject(Point{1, 2}, JsonSerializerSettings{}) == R"({"X":1,"Y":2})");
    // An explicit formatting wins over the settings'.
    CHECK(JsonConvert::SerializeObject(Point{1, 2}, Formatting::None, indented) == R"({"X":1,"Y":2})");
    CHECK(JsonConvert::SerializeObject(Point{1, 2}, Formatting::Indented, JsonSerializerSettings{}) ==
          "{\n  \"X\": 1,\n  \"Y\": 2\n}");
}

TEST_CASE("DefaultSettings apply to every call", "[settings]") {
    CHECK(!JsonConvert::DefaultSettings());
    {
        const default_settings_guard guard(JsonSerializerSettings{.Formatting = Formatting::Indented});
        CHECK(JsonConvert::DefaultSettings());
        CHECK(JsonConvert::SerializeObject(Point{1, 2}) == "{\n  \"X\": 1,\n  \"Y\": 2\n}");
        // Settings given to the call only replace the fields they set.
        CHECK(JsonConvert::SerializeObject(Point{1, 2}, JsonSerializerSettings{.MaxDepth = 5}) ==
              "{\n  \"X\": 1,\n  \"Y\": 2\n}");
        CHECK(JsonConvert::SerializeObject(Point{1, 2}, JsonSerializerSettings{.Formatting = Formatting::None}) ==
              R"({"X":1,"Y":2})");
        CHECK(JsonConvert::SerializeObject(Point{1, 2}, Formatting::None) == R"({"X":1,"Y":2})");
    }
    CHECK(!JsonConvert::DefaultSettings());
    CHECK(JsonConvert::SerializeObject(Point{1, 2}) == R"({"X":1,"Y":2})");
}

TEST_CASE("DefaultSettings is called once per call", "[settings]") {
    int calls = 0;
    JsonConvert::DefaultSettings([&calls] {
        ++calls;
        return JsonSerializerSettings{};
    });
    (void)JsonConvert::SerializeObject(Point{});
    (void)JsonConvert::DeserializeObject<Point>("{}");
    Point p;
    JsonConvert::PopulateObject("{}", p);
    JsonConvert::DefaultSettings(nullptr);
    CHECK(calls == 3);
}

TEST_CASE("MaxDepth limits nesting while reading", "[settings]") {
    // The reader's own limit is 64.
    CHECK_NOTHROW(JsonConvert::DeserializeObject<Point>(nested(63)));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>(nested(64)), JsonReaderException);

    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Point>(nested(3), JsonSerializerSettings{.MaxDepth = 2}),
                      "The reader's MaxDepth of 2 has been exceeded. Path 'Skipped[0]', line 1, position 13.");
    CHECK_NOTHROW(JsonConvert::DeserializeObject<Point>(nested(2), JsonSerializerSettings{.MaxDepth = 3}));
    // std::nullopt removes the limit.
    CHECK_NOTHROW(JsonConvert::DeserializeObject<Point>(nested(200), JsonSerializerSettings{.MaxDepth = std::nullopt}));

    Point p;
    CHECK_THROWS_AS(JsonConvert::PopulateObject(nested(3), p, JsonSerializerSettings{.MaxDepth = 2}),
                    JsonReaderException);
    CHECK_THROWS_AS(JsonConvert::SerializeObject(Point{}, JsonSerializerSettings{.MaxDepth = 0}),
                    std::invalid_argument);
}

TEST_CASE("the serializer restores the reader's MaxDepth", "[settings]") {
    JsonSerializer serializer = JsonSerializer::Create(JsonSerializerSettings{.MaxDepth = 10});
    CHECK(serializer.MaxDepth() == 10);
    JsonTextReader reader(R"({"X":1} {"X":[[[1]]]})");
    reader.SupportMultipleContent(true);
    reader.MaxDepth(3);
    CHECK(serializer.Deserialize<Point>(reader).X == 1);
    CHECK(reader.MaxDepth() == 3);
    CHECK_THROWS(serializer.Deserialize<Point>(reader));
    CHECK(reader.MaxDepth() == 3);

    JsonTextReader populated("{}");
    Point p;
    serializer.Populate(populated, p);
    CHECK(populated.MaxDepth() == 64);

    // Without a MaxDepth of its own, the serializer leaves the reader alone.
    JsonTextReader untouched("{}");
    untouched.MaxDepth(7);
    (void)JsonSerializer().Deserialize<Point>(untouched);
    CHECK(untouched.MaxDepth() == 7);
}

TEST_CASE("JsonSerializer MaxDepth and CheckAdditionalContent", "[settings]") {
    JsonSerializer serializer;
    CHECK(!serializer.MaxDepth());
    CHECK(!serializer.CheckAdditionalContent());
    serializer.MaxDepth(4);
    CHECK(serializer.MaxDepth() == 4);
    serializer.MaxDepth(std::nullopt);
    CHECK(!serializer.MaxDepth());
    CHECK_THROWS_WITH(serializer.MaxDepth(0), "Value must be positive.");
    CHECK_THROWS_AS(serializer.MaxDepth(-1), std::invalid_argument);

    JsonTextReader reader(R"({"X":1} 2)");
    serializer.CheckAdditionalContent(true);
    CHECK(serializer.CheckAdditionalContent());
    CHECK_THROWS_WITH(serializer.Deserialize<Point>(reader),
                      StartsWith("Additional text"));
    JsonTextReader second(R"({"X":1} 2)");
    serializer.CheckAdditionalContent(false);
    CHECK(serializer.Deserialize<Point>(second).X == 1);
}

TEST_CASE("CheckAdditionalContent", "[settings]") {
    // DeserializeObject checks unless told not to.
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>(R"({"X":1} x)"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Point>(R"({"X":1} x)", JsonSerializerSettings{}),
                    JsonException);
    CHECK(JsonConvert::DeserializeObject<Point>(R"({"X":1} x)",
                                                JsonSerializerSettings{.CheckAdditionalContent = false})
              .X == 1);
    {
        const default_settings_guard guard(JsonSerializerSettings{.CheckAdditionalContent = false});
        CHECK(JsonConvert::DeserializeObject<Point>(R"({"X":1} x)").X == 1);
    }

    // PopulateObject checks only when the settings it is given ask.
    Point p;
    JsonConvert::PopulateObject(R"({"X":1} x)", p);
    CHECK(p.X == 1);
    JsonConvert::PopulateObject(R"({"X":2} x)", p, JsonSerializerSettings{});
    CHECK(p.X == 2);
    CHECK_THROWS_WITH(JsonConvert::PopulateObject(R"({"X":3} x)", p,
                                                  JsonSerializerSettings{.CheckAdditionalContent = true}),
                      StartsWith("Additional text"));
    JsonConvert::PopulateObject(R"({"X":4}  )", p, JsonSerializerSettings{.CheckAdditionalContent = true});
    CHECK(p.X == 4);
    {
        const default_settings_guard guard(JsonSerializerSettings{.CheckAdditionalContent = true});
        JsonConvert::PopulateObject(R"({"X":5} x)", p);
        CHECK(p.X == 5);
    }
}

TEST_CASE("Create ignores DefaultSettings and CreateDefault uses them", "[settings]") {
    const default_settings_guard guard(
        JsonSerializerSettings{.Formatting = Formatting::Indented, .CheckAdditionalContent = true});
    CHECK(!JsonSerializer::Create().Formatting());
    CHECK(!JsonSerializer::Create(JsonSerializerSettings{.MaxDepth = 3}).Formatting());
    CHECK(JsonSerializer::Create(JsonSerializerSettings{.MaxDepth = 3}).MaxDepth() == 3);
    CHECK(JsonSerializer::CreateDefault().Formatting() == Formatting::Indented);
    CHECK(JsonSerializer::CreateDefault().CheckAdditionalContent());
    const JsonSerializer merged = JsonSerializer::CreateDefault(JsonSerializerSettings{.CheckAdditionalContent = false});
    CHECK(merged.Formatting() == Formatting::Indented);
    CHECK(!merged.CheckAdditionalContent());
}

TEST_CASE("setting holds an unset value apart from a set one", "[settings]") {
    constexpr detail::setting<int> unset;
    constexpr detail::setting<int> five = 5;
    STATIC_REQUIRE(!unset.has_value);
    STATIC_REQUIRE(unset.value_or(7) == 7);
    STATIC_REQUIRE(five.has_value);
    STATIC_REQUIRE(five.value_or(7) == 5);
    const detail::setting<std::optional<int>> none = std::nullopt;
    CHECK(none.has_value);
    CHECK(!none.value);
}
