// M8.6: bytes and small value types.
#include <reflect_json/json_convert.hpp>
#include <reflect_json/types/guid.hpp>
#include <reflect_json/types/regex.hpp>
#include <reflect_json/types/version.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

constexpr const char* guid_text = "00112233-4455-6677-8899-aabbccddeeff";

struct Package {
    Guid Id;
    Version Number;
    std::optional<Regex> Filter;
    std::vector<std::byte> Hash;
    std::vector<std::uint8_t> Data;
};

} // namespace

TEST_CASE("small types are members", "[types]") {
    const Package package{Guid::Parse(guid_text), Version(1, 2, 3), Regex{"a+", RegexOptions::IgnoreCase},
                          {std::byte{1}, std::byte{2}}, {3}};
    const std::string json = JsonConvert::SerializeObject(package);
    CHECK(json == R"({"Id":"00112233-4455-6677-8899-aabbccddeeff","Number":"1.2.3",)"
                  R"("Filter":{"Pattern":"a+","Options":1},"Hash":"AQI=","Data":"Aw=="})");
    const auto back = JsonConvert::DeserializeObject<Package>(json);
    CHECK(back.Id == package.Id);
    CHECK(back.Number == package.Number);
    CHECK(back.Filter == package.Filter);
    CHECK(back.Hash == package.Hash);
    CHECK(back.Data == package.Data);
}

TEST_CASE("GUIDs are parsed and written", "[types]") {
    const Guid guid = Guid::Parse(guid_text);
    CHECK(guid.ToString() == guid_text);
    CHECK(guid.Bytes()[15] == 0xff);
    CHECK(Guid(guid.Bytes()) == guid);
    CHECK(Guid().ToString() == "00000000-0000-0000-0000-000000000000");
    for (const char* text : {"00112233445566778899AABBCCDDEEFF", "{00112233-4455-6677-8899-aabbccddeeff}",
                             "(00112233-4455-6677-8899-AABBCCDDEEFF)"}) {
        CHECK(Guid::TryParse(text) == guid);
    }
    for (const char* text : {"", "x", "{00112233-4455-6677-8899-aabbccddeeff)", "00112233-4455-6677-8899-aabbccddeefg",
                             "00112233-4455-6677-8899-aabbccddeegf", "001122334455-6677-8899-aabbccddeeff-",
                             "{00112233445566778899001122aabbccddeeff}"}) {
        INFO(text);
        CHECK_FALSE(Guid::TryParse(text).has_value());
    }
    CHECK_THROWS_AS(Guid::Parse("x"), std::invalid_argument);
    CHECK(Guid() < guid);
    CHECK(std::hash<Guid>{}(guid) == std::hash<Guid>{}(Guid::Parse(guid_text)));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Guid>("'x'"), JsonSerializationException);
    const std::map<Guid, int> map{{guid, 1}};
    CHECK(JsonConvert::DeserializeObject<std::map<Guid, int>>(JsonConvert::SerializeObject(map)) == map);
}

TEST_CASE("versions are parsed and written", "[types]") {
    for (const char* text : {"0.0", "1.2", "1.2.3", "1.2.3.4"}) {
        CHECK(Version::Parse(text).ToString() == text);
    }
    CHECK(Version().ToString() == "0.0");
    const Version version = Version::Parse("1.2.3");
    CHECK(version.Major() == 1);
    CHECK(version.Minor() == 2);
    CHECK(version.Build() == 3);
    CHECK(version.Revision() == -1);
    CHECK(version == Version(1, 2, 3));
    CHECK(Version(1, 2) < Version(1, 2, 0));
    CHECK(Version(1, 10) > Version(1, 9, 9, 9));
    for (const char* text : {"", "1", "1.", "1.x", "1.-2", "1.2.3.4.5", "1.2x", "1.99999999999"}) {
        INFO(text);
        CHECK_FALSE(Version::TryParse(text).has_value());
    }
    CHECK_THROWS_AS(Version::Parse("1"), std::invalid_argument);
    CHECK_THROWS_AS(Version(-1, 0), std::invalid_argument);
    CHECK_THROWS_AS(Version(1, 0, std::nullopt, 2), std::invalid_argument);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Version>("'1'"), JsonSerializationException);
}

TEST_CASE("regular expressions are read from text", "[types]") {
    CHECK(JsonConvert::DeserializeObject<Regex>("'/a\\/b/imsxg'") ==
          Regex{"a/b", RegexOptions::IgnoreCase | RegexOptions::Multiline | RegexOptions::Singleline |
                           RegexOptions::ExplicitCapture});
    CHECK(JsonConvert::DeserializeObject<Regex>("'//'") == Regex{});
    for (const char* json : {"''", "'x'", "'/x'"}) {
        CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Regex>(json),
                          StartsWith("Regex pattern must be enclosed by slashes."));
    }
}

TEST_CASE("regular expressions are read from objects", "[types]") {
    CHECK(JsonConvert::DeserializeObject<Regex>("{/*c*/'pattern':'a','X':[1],'OPTIONS':2}") ==
          Regex{"a", RegexOptions::Multiline});
    CHECK(JsonConvert::DeserializeObject<std::optional<Regex>>("null") == std::nullopt);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Regex>("{}"),
                      StartsWith("Error deserializing Regex. No pattern found."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Regex>("{Pattern:'a'"),
                      StartsWith("Unexpected end when reading Regex."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Regex>("{Options:"),
                      StartsWith("Unexpected end when reading Regex."));
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Regex>("[]"), StartsWith("Unexpected token when reading Regex."));
}
