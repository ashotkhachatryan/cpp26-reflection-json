// M5.2: StringEnumConverter.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

enum class [[=JsonConverterAttribute<StringEnumConverter>{}]] Color { Red, Green, Blue };

enum class Size {
    Small,
    MediumLarge,
    ExtraLarge [[=EnumMember{.Value = str("XL")}]],
};

enum class [[=Flags{}]] Permissions : std::uint8_t {
    None = 0,
    Read = 1,
    Write = 2,
    Execute = 4,
    ReadWrite = 3,
};

enum class [[=Flags{}]] NoZero { One = 1, Two = 2 };

struct Shirt {
    Color Shade = Color::Red;
    [[=JsonConverterAttribute<StringEnumConverter>{}]] Size Fit = Size::Small;
    [[=JsonConverterAttribute<StringEnumConverter, CamelCaseNamingStrategy{}>{}]] Size Camel = Size::Small;
    [[=JsonConverterAttribute<StringEnumConverter, false>{}]] Size Strict = Size::Small;
    [[=JsonConverterAttribute<StringEnumConverter>{}]] std::optional<Size> Maybe = {};
    [[=JsonConverterAttribute<StringEnumConverter>{}]] Permissions Access = Permissions::None;
    [[=JsonItemConverter<StringEnumConverter>{}]] std::vector<Size> Sizes = {};
    Size Plain = Size::Small;
};

struct Overridden {
    [[=JsonConverterAttribute<StringEnumConverter,
                              CamelCaseNamingStrategy{.OverrideSpecifiedNames = true}>{}]] Size Value = Size::Small;
    [[=JsonConverterAttribute<StringEnumConverter, CamelCaseNamingStrategy{}>{}]] Size Kept = Size::ExtraLarge;
};

struct FlagsHolder {
    [[=JsonConverterAttribute<StringEnumConverter>{}]] Permissions Access = Permissions::None;
    [[=JsonConverterAttribute<StringEnumConverter>{}]] NoZero Other = NoZero::One;
};

} // namespace

TEST_CASE("an enum's own StringEnumConverter writes names everywhere", "[string_enum]") {
    CHECK(JsonConvert::SerializeObject(Color::Green) == R"("Green")");
    CHECK(JsonConvert::SerializeObject(std::vector<Color>{Color::Red, Color::Blue}) == R"(["Red","Blue"])");
    CHECK(JsonConvert::SerializeObject(std::optional<Color>{}) == "null");
    CHECK(JsonConvert::DeserializeObject<Color>(R"("blue")") == Color::Blue);
    CHECK(JsonConvert::DeserializeObject<Color>("1") == Color::Green);
    CHECK(JsonConvert::DeserializeObject<std::optional<Color>>("null") == std::nullopt);
    // A value without a name is written as its number.
    CHECK(JsonConvert::SerializeObject(static_cast<Color>(7)) == "7");
}

TEST_CASE("member converters, naming strategies and EnumMember names", "[string_enum]") {
    Shirt shirt{.Shade = Color::Blue,
                .Fit = Size::ExtraLarge,
                .Camel = Size::MediumLarge,
                .Strict = Size::Small,
                .Maybe = Size::MediumLarge,
                .Access = Permissions::Read,
                .Sizes = {Size::Small, Size::ExtraLarge},
                .Plain = Size::ExtraLarge};
    CHECK(JsonConvert::SerializeObject(shirt) ==
          R"({"Shade":"Blue","Fit":"XL","Camel":"mediumLarge","Strict":"Small","Maybe":"MediumLarge",)"
          R"("Access":"Read","Sizes":["Small","XL"],"Plain":2})");
    const auto read = JsonConvert::DeserializeObject<Shirt>(
        R"({"Fit":"xl","Camel":"mediumLarge","Strict":"ExtraLarge","Maybe":"","Access":"Read, Write",)"
        R"("Sizes":["XL","MediumLarge"],"Plain":"XL"})");
    CHECK(read.Fit == Size::ExtraLarge);
    CHECK(read.Camel == Size::MediumLarge);
    // Identifiers are accepted besides the written names.
    CHECK(read.Strict == Size::ExtraLarge);
    CHECK(read.Maybe == std::nullopt);
    CHECK(read.Access == Permissions::ReadWrite);
    CHECK(read.Sizes == std::vector<Size>{Size::ExtraLarge, Size::MediumLarge});
    CHECK(read.Plain == Size::ExtraLarge);
}

TEST_CASE("unknown names are errors", "[string_enum]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Shirt>(R"({"Sizes":["medium_large"]})"),
                      StartsWith("Error converting value \"medium_large\" to type 'Size'. Path 'Sizes[0]'"));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Color>(R"("Purple")"),
                      StartsWith("Error converting value \"Purple\" to type 'Color'."));
}

TEST_CASE("naming strategies rename EnumMember names only when they override them", "[string_enum]") {
    CHECK(JsonConvert::SerializeObject(Overridden{.Value = Size::ExtraLarge}) == R"({"Value":"xl","Kept":"XL"})");
    CHECK(JsonConvert::DeserializeObject<Overridden>(R"({"Value":"xl","Kept":"XL"})").Kept == Size::ExtraLarge);
}

TEST_CASE("AllowIntegerValues off rejects numbers", "[string_enum]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Shirt>(R"({"Strict":1})"),
                      "Error converting value 1 to type 'Size'. Path 'Strict', line 1, position 11.");
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Shirt>(R"({"Strict":"1"})"),
                      StartsWith("Error converting value \"1\" to type 'Size'."));
    // The path is the object the property is in.
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(std::vector<Shirt>{{.Strict = static_cast<Size>(9)}}),
                      "Integer value 9 is not allowed. Path '[0]'.");
    // Allowed: numbers in strings and number tokens.
    CHECK(JsonConvert::DeserializeObject<Shirt>(R"({"Fit":"2"})").Fit == Size::ExtraLarge);
    CHECK(JsonConvert::DeserializeObject<Shirt>(R"({"Fit":1})").Fit == Size::MediumLarge);
}

TEST_CASE("nulls and other tokens", "[string_enum]") {
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Shirt>(R"({"Fit":null})"),
                      StartsWith("Cannot convert null value to Size. Path 'Fit'"));
    CHECK(JsonConvert::DeserializeObject<Shirt>(R"({"Maybe":null})").Maybe == std::nullopt);
    CHECK(JsonConvert::DeserializeObject<Shirt>(R"({"Maybe":"XL"})").Maybe == Size::ExtraLarge);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Shirt>(R"({"Fit":true})"),
                      StartsWith("Unexpected token Boolean when parsing enum. Path 'Fit'"));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Shirt>(R"({"Fit":300000000000})"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Shirt>(R"({"Fit":"")"), JsonException);
}

TEST_CASE("flags enums are written as their flags' names", "[string_enum]") {
    const auto write = [](Permissions p) { return JsonConvert::SerializeObject(FlagsHolder{.Access = p}); };
    CHECK(write(Permissions::None) == R"({"Access":"None","Other":"One"})");
    CHECK(write(Permissions::Execute) == R"({"Access":"Execute","Other":"One"})");
    // The largest named values are taken first, and listed smallest first.
    CHECK(write(static_cast<Permissions>(7)) == R"({"Access":"ReadWrite, Execute","Other":"One"})");
    CHECK(write(static_cast<Permissions>(5)) == R"({"Access":"Read, Execute","Other":"One"})");
    // Bits without a name: a number.
    CHECK(write(static_cast<Permissions>(9)) == R"({"Access":9,"Other":"One"})");
    // Zero without a name: a number.
    CHECK(JsonConvert::SerializeObject(FlagsHolder{.Other = static_cast<NoZero>(0)}) ==
          R"({"Access":"None","Other":0})");
    CHECK(JsonConvert::SerializeObject(FlagsHolder{.Other = static_cast<NoZero>(3)}) ==
          R"({"Access":"None","Other":"One, Two"})");
    const auto read = JsonConvert::DeserializeObject<FlagsHolder>(R"({"Access":"read , execute","Other":"One,Two"})");
    CHECK(read.Access == static_cast<Permissions>(5));
    CHECK(read.Other == static_cast<NoZero>(3));
}

TEST_CASE("EnumMember names without a converter", "[string_enum]") {
    // Written as numbers, read from names or identifiers.
    CHECK(JsonConvert::SerializeObject(Size::ExtraLarge) == "2");
    CHECK(JsonConvert::DeserializeObject<Size>(R"("XL")") == Size::ExtraLarge);
    CHECK(JsonConvert::DeserializeObject<Size>(R"("ExtraLarge")") == Size::ExtraLarge);
    // Map keys use the names.
    CHECK(JsonConvert::SerializeObject(std::map<Size, int>{{Size::ExtraLarge, 1}}) == R"({"XL":1})");
    CHECK(JsonConvert::SerializeObject(std::map<Permissions, int>{{static_cast<Permissions>(5), 1}}) ==
          R"({"Read, Execute":1})");
    CHECK(JsonConvert::DeserializeObject<std::map<Size, int>>(R"({"xl":1})").at(Size::ExtraLarge) == 1);
}

namespace {

enum class Level : std::int8_t { Low = -1, Mid = 0, High = 1 };
enum class Big : std::uint64_t { Huge = 18446744073709551615ULL, Small = 1 };

struct Settings {
    Level Volume = Level::Mid;
    std::optional<Level> Treble = {};
    std::vector<Level> Steps = {};
    std::map<std::string, Size> Fits = {};
    Big Range = Big::Small;
    int Count = 0;
};

JsonSerializerSettings with_converter(std::shared_ptr<const JsonConverter<>> converter) {
    return JsonSerializerSettings{.Converters = {std::move(converter)}};
}

} // namespace

TEST_CASE("a StringEnumConverter in the settings converts every enum", "[string_enum]") {
    const auto settings = with_converter(std::make_shared<StringEnumConverter>());
    const Settings value{.Volume = Level::Low,
                         .Treble = Level::High,
                         .Steps = {Level::Mid, static_cast<Level>(5)},
                         .Fits = {{"a", Size::ExtraLarge}},
                         .Range = Big::Huge,
                         .Count = 2};
    const std::string json = JsonConvert::SerializeObject(value, settings);
    CHECK(json == R"({"Volume":"Low","Treble":"High","Steps":["Mid",5],"Fits":{"a":"XL"},"Range":"Huge","Count":2})");
    const auto read = JsonConvert::DeserializeObject<Settings>(
        R"({"Volume":"high","Treble":null,"Steps":["Low",-1,"1"],"Fits":{"b":"MediumLarge"},)"
        R"("Range":18446744073709551615,"Count":3})",
        settings);
    CHECK(read.Volume == Level::High);
    CHECK(read.Treble == std::nullopt);
    CHECK(read.Steps == std::vector<Level>{Level::Low, Level::Low, Level::High});
    CHECK(read.Fits.at("b") == Size::MediumLarge);
    CHECK(read.Range == Big::Huge);
    CHECK(read.Count == 3);
    CHECK(JsonConvert::SerializeObject(Settings{}, settings).find(R"("Treble":null)") != std::string::npos);
}

TEST_CASE("a StringEnumConverter in the settings with options", "[string_enum]") {
    const auto strict = with_converter(std::make_shared<StringEnumConverter>(CamelCaseNamingStrategy{}, false));
    CHECK(JsonConvert::SerializeObject(Size::MediumLarge, strict) == R"("mediumLarge")");
    CHECK(JsonConvert::DeserializeObject<Size>(R"("mediumLarge")", strict) == Size::MediumLarge);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Size>("1", strict), JsonSerializationException);
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(static_cast<Size>(8), strict), "Integer value 8 is not allowed. Path ''.");
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Level>("300", with_converter(std::make_shared<StringEnumConverter>())),
                    JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Level>("-300", with_converter(std::make_shared<StringEnumConverter>())),
                    JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Level>("1.5", with_converter(std::make_shared<StringEnumConverter>())),
                    JsonSerializationException);
    CHECK(JsonConvert::DeserializeObject<std::uint8_t>("1", with_converter(std::make_shared<StringEnumConverter>())) == 1);
}

TEST_CASE("StringEnumConverter converts only enums", "[string_enum]") {
    StringEnumConverter converter;
    converter.AllowIntegerValues(false);
    CHECK_FALSE(converter.AllowIntegerValues());
    (void)JsonConvert::SerializeObject(Level::Mid, with_converter(std::make_shared<StringEnumConverter>()));
    CHECK(converter.CanConvert(typeid(Level)));
    CHECK_FALSE(converter.CanConvert(typeid(int)));
    CHECK_FALSE(converter.CanConvert(typeid(Settings)));
    std::string out;
    JsonTextWriter writer(out);
    const int number = 1;
    CHECK_THROWS_WITH(converter.write_untyped(writer, &number, typeid(int), JsonSerializer{}),
                      StartsWith("StringEnumConverter can't convert type"));
}
