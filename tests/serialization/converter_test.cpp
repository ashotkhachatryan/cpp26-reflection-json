// M5.3: converters on types and members.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <optional>
#include <string>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Version;

/// Writes a Version as "major.minor".
class VersionConverter : public JsonConverter<Version> {
public:
    void WriteJson(JsonWriter& writer, const Version& value, const JsonSerializer& serializer) const override;
    Version ReadJson(JsonReader& reader, const Version* existingValue,
                     const JsonSerializer& serializer) const override;
};

struct [[=JsonConverterAttribute<VersionConverter>{}]] Version {
    int Major = 0;
    int Minor = 0;
};

void VersionConverter::WriteJson(JsonWriter& writer, const Version& value, const JsonSerializer&) const {
    writer.WriteValue(std::to_string(value.Major) + "." + std::to_string(value.Minor));
}

Version VersionConverter::ReadJson(JsonReader& reader, const Version*, const JsonSerializer&) const {
    const auto& text = std::get<std::string>(reader.Value());
    const auto dot = text.find('.');
    return {std::stoi(text.substr(0, dot)), std::stoi(text.substr(dot + 1))};
}

/// Multiplies an int by a factor given in the annotation.
class ScaledConverter : public JsonConverter<int> {
public:
    explicit ScaledConverter(int factor) : factor_(factor) {}
    void WriteJson(JsonWriter& writer, const int& value, const JsonSerializer&) const override {
        writer.WriteValue(static_cast<std::int64_t>(value) * factor_);
    }
    int ReadJson(JsonReader& reader, const int*, const JsonSerializer&) const override {
        return static_cast<int>(std::get<std::int64_t>(reader.Value()) / factor_);
    }

private:
    int factor_;
};

/// Writes a vector as {"count":n,"items":[...]}, handing the items back to
/// the serializer.
class CountedConverter : public JsonConverter<std::vector<Version>> {
public:
    void WriteJson(JsonWriter& writer, const std::vector<Version>& value,
                   const JsonSerializer& serializer) const override {
        writer.WriteStartObject();
        writer.WritePropertyName("count");
        writer.WriteValue(static_cast<std::int64_t>(value.size()));
        writer.WritePropertyName("items");
        serializer.Serialize(writer, value);
        writer.WriteEndObject();
    }
    std::vector<Version> ReadJson(JsonReader& reader, const std::vector<Version>* existingValue,
                                  const JsonSerializer& serializer) const override {
        std::vector<Version> result = existingValue != nullptr ? *existingValue : std::vector<Version>{};
        while (reader.Read() && reader.TokenType() == JsonToken::PropertyName) {
            const auto name = std::get<std::string>(reader.Value());
            reader.Read();
            if (name == "items") {
                for (auto& item : serializer.Deserialize<std::vector<Version>>(reader)) {
                    result.push_back(item);
                }
            } else {
                reader.Skip();
            }
        }
        return result;
    }
};

/// Only writes; reading falls back to the serializer.
class WriteOnlyConverter : public JsonConverter<int> {
public:
    void WriteJson(JsonWriter& writer, const int& value, const JsonSerializer&) const override {
        writer.WriteValue("#" + std::to_string(value));
    }
    int ReadJson(JsonReader&, const int*, const JsonSerializer&) const override { return -1; }
    [[nodiscard]] bool CanRead() const override { return false; }
};

/// Only reads; writing falls back to the serializer.
class ReadOnlyConverter : public JsonConverter<int> {
public:
    void WriteJson(JsonWriter& writer, const int&, const JsonSerializer&) const override { writer.WriteValue("x"); }
    int ReadJson(JsonReader&, const int*, const JsonSerializer&) const override { return 42; }
    [[nodiscard]] bool CanWrite() const override { return false; }
};

struct Package {
    std::string Name;
    Version Release;
    [[=JsonConverterAttribute<ScaledConverter, 100>{}]] int Size = 0;
    [[=JsonConverterAttribute<CountedConverter>{}]] std::vector<Version> History;
    [[=JsonConverterAttribute<WriteOnlyConverter>{}]] int Written = 0;
    [[=JsonConverterAttribute<ReadOnlyConverter>{}]] int Read = 0;
    std::optional<Version> Next = {};
};

} // namespace

TEST_CASE("a type's converter writes and reads it everywhere", "[converter]") {
    CHECK(JsonConvert::SerializeObject(Version{1, 2}) == R"("1.2")");
    const auto v = JsonConvert::DeserializeObject<Version>(R"("3.4")");
    CHECK(v.Major == 3);
    CHECK(v.Minor == 4);
    CHECK(JsonConvert::SerializeObject(std::vector<Version>{{1, 0}, {2, 5}}) == R"(["1.0","2.5"])");
    const auto list = JsonConvert::DeserializeObject<std::vector<Version>>(R"(["1.0","2.5"])");
    REQUIRE(list.size() == 2);
    CHECK(list[1].Minor == 5);
    const auto maybe = JsonConvert::DeserializeObject<std::optional<Version>>(R"("7.8")");
    REQUIRE(maybe);
    CHECK(maybe->Major == 7);
}

TEST_CASE("member converters, with parameters and serializer callbacks", "[converter]") {
    Package package{.Name = "lib", .Release = {1, 2}, .Size = 3, .History = {{0, 9}}, .Written = 5, .Read = 6};
    const std::string json = JsonConvert::SerializeObject(package);
    CHECK(json == R"({"Name":"lib","Release":"1.2","Size":300,"History":{"count":1,"items":["0.9"]},)"
                  R"("Written":"#5","Read":6,"Next":null})");
    const auto read = JsonConvert::DeserializeObject<Package>(
        R"({"Release":"4.5","Size":700,"History":{"count":2,"items":["1.0","1.1"]},"Written":8,"Read":9,)"
        R"("Next":"2.0"})");
    CHECK(read.Release.Major == 4);
    CHECK(read.Size == 7);
    REQUIRE(read.History.size() == 2);
    CHECK(read.History[1].Minor == 1);
    // CanRead false: the serializer reads the value itself.
    CHECK(read.Written == 8);
    // CanWrite false only affects writing.
    CHECK(read.Read == 42);
    REQUIRE(read.Next);
    CHECK(read.Next->Major == 2);
}

TEST_CASE("a member converter gets the existing value when populating", "[converter]") {
    Package package;
    package.History = {{1, 0}};
    JsonConvert::PopulateObject(R"({"History":{"items":["2.0"]}})", package);
    REQUIRE(package.History.size() == 2);
    CHECK(package.History[0].Major == 1);
    CHECK(package.History[1].Major == 2);
}

TEST_CASE("null values around member converters", "[converter]") {
    const auto read = JsonConvert::DeserializeObject<Package>(
        R"({"Size":null})", JsonSerializerSettings{.NullValueHandling = NullValueHandling::Ignore});
    CHECK(read.Size == 0);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Package>(R"({"Size":)"), JsonException);
}

TEST_CASE("a converter's own exceptions pass through", "[converter]") {
    CHECK_THROWS(JsonConvert::DeserializeObject<Version>("1"));
}
