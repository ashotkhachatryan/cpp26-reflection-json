// M1.10: JSONTestSuite's parsing tests (tests/data/JSONTestSuite).
#include <reflect_json/core/exceptions.hpp>
#include "strict_text_reader.hpp"

#include <reflect_json/core/json_text_reader.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace reflect_json;

namespace {

struct suite_file {
    std::string name;
    std::string text;
};

// The files whose names start with `prefix`, in name order.
std::vector<suite_file> files_starting_with(std::string_view prefix) {
    const std::filesystem::path directory = std::filesystem::path(REFLECT_JSON_TEST_DATA_DIR) / "JSONTestSuite" /
                                            "test_parsing";
    std::vector<suite_file> files;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        std::string name = entry.path().filename().native();
        if (!name.starts_with(prefix)) {
            continue;
        }
        std::ifstream in(entry.path(), std::ios::binary);
        files.push_back({std::move(name), std::string(std::istreambuf_iterator<char>(in), {})});
    }
    std::ranges::sort(files, {}, &suite_file::name);
    return files;
}

// Reads the whole document. Returns true if it is accepted and false if
// the reader throws JsonReaderException; any other exception fails the test.
bool accepts(strict_text_reader& reader) {
    try {
        while (reader.Read()) {
        }
        return true;
    } catch (const JsonReaderException&) {
        return false;
    }
}

bool accepts_string(const std::string& text) {
    strict_text_reader reader(text);
    return accepts(reader);
}

bool accepts_stream(const std::string& text) {
    std::istringstream stream(text);
    strict_text_reader reader(stream);
    return accepts(reader);
}

} // namespace

TEST_CASE("JSONTestSuite: every y_ file is accepted", "[json_test_suite]") {
    const auto files = files_starting_with("y_");
    CHECK(files.size() == 95);
    for (const auto& file : files) {
        INFO(file.name);
        CHECK(accepts_string(file.text));
        CHECK(accepts_stream(file.text));
    }
}

TEST_CASE("JSONTestSuite: every n_ file is rejected", "[json_test_suite]") {
    const auto files = files_starting_with("n_");
    CHECK(files.size() == 188);
    for (const auto& file : files) {
        INFO(file.name);
        CHECK_FALSE(accepts_string(file.text));
        CHECK_FALSE(accepts_stream(file.text));
    }
}

TEST_CASE("JSONTestSuite: i_ files give the documented results", "[json_test_suite]") {
    // See tests/data/JSONTestSuite/README.md for why.
    const std::set<std::string> accepted = {
        "i_number_double_huge_neg_exp.json",
        "i_number_huge_exp.json",
        "i_number_neg_int_huge_exp.json",
        "i_number_pos_double_huge_exp.json",
        "i_number_real_neg_overflow.json",
        "i_number_real_pos_overflow.json",
        "i_number_real_underflow.json",
        "i_number_too_big_neg_int.json",
        "i_number_too_big_pos_int.json",
        "i_number_very_big_negative_int.json",
        "i_object_key_lone_2nd_surrogate.json",
        "i_string_1st_surrogate_but_2nd_missing.json",
        "i_string_1st_valid_surrogate_2nd_invalid.json",
        "i_string_incomplete_surrogate_and_escape_valid.json",
        "i_string_incomplete_surrogate_pair.json",
        "i_string_incomplete_surrogates_escape_valid.json",
        "i_string_invalid_lonely_surrogate.json",
        "i_string_invalid_surrogate.json",
        "i_string_inverted_surrogates_U+1D11E.json",
        "i_string_lone_second_surrogate.json",
    };
    const std::string bom_file = "i_structure_UTF-8_BOM_empty_object.json";

    const auto files = files_starting_with("i_");
    CHECK(files.size() == 35);
    for (const auto& file : files) {
        INFO(file.name);
        const bool expected = accepted.contains(file.name);
        CHECK(accepts_string(file.text) == expected);
        CHECK(accepts_stream(file.text) == (expected || file.name == bom_file));
    }
}
