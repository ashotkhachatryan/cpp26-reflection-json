// M4.8: naming strategies.
#include <reflect_json/json_convert.hpp>
#include <reflect_json/serialization/naming_strategy.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

using namespace reflect_json;

namespace {

using Cases = std::vector<std::pair<std::string, std::string>>;

void check_all(const Cases& cases, std::string (*convert)(std::string_view)) {
    for (const auto& [input, expected] : cases) {
        INFO(input);
        CHECK(convert(input) == expected);
    }
}

struct [[=JsonObject{.NamingStrategy = ^^CamelCaseNamingStrategy}]] CamelPerson {
    std::string FirstName;
    int URLValue = 0;
    [[=JsonProperty{.PropertyName = str("Specified_Name")}]] int Specified = 0;
};

struct [[=JsonObject{.NamingStrategy = std::meta::reflect_constant(
              SnakeCaseNamingStrategy{.OverrideSpecifiedNames = true})}]] SnakePerson {
    std::string FirstName;
    [[=JsonProperty{.PropertyName = str("SpecifiedName")}]] int Specified = 0;
};

struct [[=JsonObject{.NamingStrategy = ^^KebabCaseNamingStrategy}]] KebabBase {
    int BaseValue = 1;
};

struct InheritsNothing : KebabBase {
    int OwnValue = 2;
};

struct [[=JsonObject{.NamingStrategy = ^^KebabCaseNamingStrategy}]] KebabDerived : InheritsNothing {
    int OwnValue2 = 3;
};

struct Upper {
    static constexpr std::string ResolvePropertyName(std::string_view name) {
        std::string out(name);
        for (char& c : out) {
            if (c >= 'a' && c <= 'z') {
                c = static_cast<char>(c - 'a' + 'A');
            }
        }
        return out;
    }
};

struct [[=JsonObject{.NamingStrategy = ^^basic_naming_strategy<Upper>}]] Shouting {
    int quiet = 1;
};

} // namespace

TEST_CASE("CamelCase lowers the leading capitals", "[naming_strategy]") {
    check_all({{"URLValue", "urlValue"},
               {"URL", "url"},
               {"ID", "id"},
               {"I", "i"},
               {"", ""},
               {"Person", "person"},
               {"iPhone", "iPhone"},
               {"IPhone", "iPhone"},
               {"I Phone", "i Phone"},
               {"I  Phone", "i  Phone"},
               {" IPhone", " IPhone"},
               {" IPhone ", " IPhone "},
               {"IsCIA", "isCIA"},
               {"VmQ", "vmQ"},
               {"Xml2Json", "xml2Json"},
               {"SnAkEcAsE", "snAkEcAsE"},
               {"SnA__kEcAsE", "snA__kEcAsE"},
               {"SnA__ kEcAsE", "snA__ kEcAsE"},
               {"already_snake_case_ ", "already_snake_case_ "},
               {"IsJSONProperty", "isJSONProperty"},
               {"SHOUTING_CASE", "shoutinG_CASE"},
               {"9999-12-31T23:59:59.9999999Z", "9999-12-31T23:59:59.9999999Z"},
               {"Hi!! This is text. Time to test.", "hi!! This is text. Time to test."},
               {"BUILDING", "building"},
               {"BUILDING Property", "building Property"},
               {"Building Property", "building Property"},
               {"BUILDING PROPERTY", "building PROPERTY"}},
              &CamelCase::ResolvePropertyName);
    STATIC_REQUIRE(CamelCase::ResolvePropertyName("URLValue") == "urlValue");
}

TEST_CASE("SnakeCase joins lowercase words with underscores", "[naming_strategy]") {
    check_all({{"URLValue", "url_value"},
               {"URL", "url"},
               {"ID", "id"},
               {"I", "i"},
               {"", ""},
               {"Person", "person"},
               {"iPhone", "i_phone"},
               {"IPhone", "i_phone"},
               {"I Phone", "i_phone"},
               {"I  Phone", "i_phone"},
               {" IPhone", "i_phone"},
               {" IPhone ", "i_phone"},
               {"IsCIA", "is_cia"},
               {"VmQ", "vm_q"},
               {"Xml2Json", "xml2_json"},
               {"SnAkEcAsE", "sn_ak_ec_as_e"},
               {"SnA__kEcAsE", "sn_a__k_ec_as_e"},
               {"SnA__ kEcAsE", "sn_a__k_ec_as_e"},
               {"already_snake_case_ ", "already_snake_case_"},
               {"IsJSONProperty", "is_json_property"},
               {"SHOUTING_CASE", "shouting_case"},
               {"9999-12-31T23:59:59.9999999Z", "9999-12-31_t23:59:59.9999999_z"},
               {"Hi!! This is text. Time to test.", "hi!!_this_is_text._time_to_test."}},
              &SnakeCase::ResolvePropertyName);
}

TEST_CASE("KebabCase joins lowercase words with hyphens", "[naming_strategy]") {
    check_all({{"URLValue", "url-value"},
               {"URL", "url"},
               {"ID", "id"},
               {"I", "i"},
               {"", ""},
               {"Person", "person"},
               {"iPhone", "i-phone"},
               {"IPhone", "i-phone"},
               {"I Phone", "i-phone"},
               {"I  Phone", "i-phone"},
               {" IPhone", "i-phone"},
               {" IPhone ", "i-phone"},
               {"IsCIA", "is-cia"},
               {"VmQ", "vm-q"},
               {"Xml2Json", "xml2-json"},
               {"KeBaBcAsE", "ke-ba-bc-as-e"},
               {"KeB--aBcAsE", "ke-b--a-bc-as-e"},
               {"KeB-- aBcAsE", "ke-b--a-bc-as-e"},
               {"already-kebab-case- ", "already-kebab-case-"},
               {"IsJSONProperty", "is-json-property"},
               {"SHOUTING-CASE", "shouting-case"},
               {"9999-12-31T23:59:59.9999999Z", "9999-12-31-t23:59:59.9999999-z"},
               {"Hi!! This is text. Time to test.", "hi!!-this-is-text.-time-to-test."}},
              &KebabCase::ResolvePropertyName);
}

TEST_CASE("non-ASCII characters pass through", "[naming_strategy]") {
    CHECK(CamelCase::ResolvePropertyName("\xC3\x89t\xC3\xA9") == "\xC3\x89t\xC3\xA9");
    CHECK(SnakeCase::ResolvePropertyName("Caf\xC3\xA9Name") == "caf\xC3\xA9_name");
}

TEST_CASE("the flags choose what a strategy renames", "[naming_strategy]") {
    const CamelCaseNamingStrategy plain;
    CHECK(plain.GetPropertyName("FirstName", false) == "firstName");
    CHECK(plain.GetPropertyName("FirstName", true) == "FirstName");
    CHECK(plain.GetDictionaryKey("Key") == "Key");
    CHECK(plain.GetExtensionDataName("Extra") == "Extra");

    const CamelCaseNamingStrategy all{.ProcessDictionaryKeys = true,
                                      .OverrideSpecifiedNames = true,
                                      .ProcessExtensionDataNames = true};
    CHECK(all.GetPropertyName("FirstName", true) == "firstName");
    CHECK(all.GetDictionaryKey("Key") == "key");
    CHECK(all.GetExtensionDataName("Extra") == "extra");

    CHECK(DefaultNamingStrategy{}.GetPropertyName("FirstName", false) == "FirstName");
}

TEST_CASE("strategies are equal when their type and flags are", "[naming_strategy]") {
    CHECK(CamelCaseNamingStrategy{} == CamelCaseNamingStrategy{});
    CHECK(CamelCaseNamingStrategy{.ProcessDictionaryKeys = true} == CamelCaseNamingStrategy{.ProcessDictionaryKeys = true});
    CHECK(CamelCaseNamingStrategy{.ProcessDictionaryKeys = true} != CamelCaseNamingStrategy{});
    CHECK(SnakeCaseNamingStrategy{.OverrideSpecifiedNames = true} != SnakeCaseNamingStrategy{});
    CHECK(KebabCaseNamingStrategy{.ProcessExtensionDataNames = true} != KebabCaseNamingStrategy{});
}

TEST_CASE("a class's JsonObject names its strategy", "[naming_strategy]") {
    CHECK(JsonConvert::SerializeObject(CamelPerson{.FirstName = "Ada", .URLValue = 1, .Specified = 2}) ==
          R"({"firstName":"Ada","urlValue":1,"Specified_Name":2})");
    const auto read = JsonConvert::DeserializeObject<CamelPerson>(R"({"firstName":"Bob","urlvalue":3})");
    CHECK(read.FirstName == "Bob");
    CHECK(read.URLValue == 3);
    // OverrideSpecifiedNames renames given names too.
    CHECK(JsonConvert::SerializeObject(SnakePerson{.FirstName = "Ada", .Specified = 1}) ==
          R"({"first_name":"Ada","specified_name":1})");
}

TEST_CASE("the serialized class's strategy covers its base members", "[naming_strategy]") {
    CHECK(JsonConvert::SerializeObject(KebabDerived{}) == R"({"base-value":1,"own-value":2,"own-value2":3})");
    // A base's strategy doesn't reach a derived class that has none.
    CHECK(JsonConvert::SerializeObject(InheritsNothing{}) == R"({"BaseValue":1,"OwnValue":2})");
}

TEST_CASE("a custom strategy", "[naming_strategy]") {
    CHECK(JsonConvert::SerializeObject(Shouting{}) == R"({"QUIET":1})");
}
