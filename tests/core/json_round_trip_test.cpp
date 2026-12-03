// M2.5: JSONTestSuite's valid documents go through reader -> writer -> reader
// and give the same tokens.
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <variant>
#include <vector>

using namespace reflect_json;

namespace {

struct token {
    JsonToken type;
    TokenValue value;
    std::string path;

    bool operator==(const token& other) const {
        if (type != other.type || path != other.path || value.index() != other.value.index()) {
            return false;
        }
        // Doubles are compared bit for bit, so -0.0 differs from 0.0.
        if (const auto* d = std::get_if<double>(&value)) {
            return std::bit_cast<std::uint64_t>(*d) == std::bit_cast<std::uint64_t>(std::get<double>(other.value));
        }
        return value == other.value;
    }
};

std::vector<token> tokens_of(std::string_view json) {
    strict_text_reader reader(json);
    std::vector<token> tokens;
    while (reader.Read()) {
        tokens.push_back({reader.TokenType(), reader.Value(), reader.Path()});
    }
    return tokens;
}

std::string rewrite(std::string_view json, Formatting formatting) {
    strict_text_reader reader(json);
    std::string out;
    JsonTextWriter writer(out);
    writer.Formatting(formatting);
    writer.WriteToken(reader);
    writer.Close();
    return out;
}

std::vector<std::filesystem::path> valid_files() {
    const auto directory = std::filesystem::path(REFLECT_JSON_TEST_DATA_DIR) / "JSONTestSuite" / "test_parsing";
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (entry.path().filename().native().starts_with("y_")) {
            files.push_back(entry.path());
        }
    }
    std::ranges::sort(files);
    return files;
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

} // namespace

TEST_CASE("every valid JSONTestSuite document round-trips", "[round_trip]") {
    const auto files = valid_files();
    REQUIRE(files.size() == 95);
    for (const auto& path : files) {
        INFO(path.filename().native());
        const std::string json = read_file(path);
        const auto expected = tokens_of(json);
        for (const auto formatting : {Formatting::None, Formatting::Indented}) {
            const std::string written = rewrite(json, formatting);
            INFO(written);
            CHECK(tokens_of(written) == expected);
            // Writing the output again gives the same text.
            CHECK(rewrite(written, formatting) == written);
        }
    }
}

TEST_CASE("compact output has no whitespace", "[round_trip]") {
    CHECK(rewrite(" { \"a\" : [ 1 , 2.5 , \"x\" ] , \"b\" : { } } ", Formatting::None) ==
          R"({"a":[1,2.5,"x"],"b":{}})");
    CHECK(rewrite("[1e2, -0.0, 0.5E-10, 123456789012345678901234567890]", Formatting::None) ==
          "[100.0,-0.0,5E-11,123456789012345678901234567890]");
}
