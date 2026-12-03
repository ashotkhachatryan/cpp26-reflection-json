// M9.5: handling errors while writing.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

using namespace reflect_json;

namespace {

/// Fails after writing a part of its JSON.
struct Bad {
    int A = 0;
    bool operator==(const Bad&) const = default;
};

} // namespace

template <>
struct reflect_json::text_conversion<Bad> {
    static std::string to_text(const Bad&) { throw std::runtime_error("bad"); }
    static std::optional<Bad> from_text(std::string_view) { return std::nullopt; }
};

namespace {

struct Inner {
    int A = 1;
    Bad B;
    int C = 3;
};

struct Outer {
    Inner Value;
    std::vector<Inner> List{1};
    int D = 4;
};

struct Strict {
    [[=JsonProperty{.Required = Required::Always}]] std::optional<int> A;
    int B = 2;
};

class Watching {
public:
    Bad A;
    int B = 2;
    mutable int calls = 0;

private:
    [[=OnError{}]] void on_error(ErrorContext& error) const {
        ++calls;
        error.Handled = true;
    }
    // Not called when writing: it isn't const.
    [[=OnError{}]] void on_read_error(ErrorContext&) { calls += 100; }
};

using list = std::vector<std::string>;

JsonSerializerSettings noting(list& paths) {
    JsonSerializerSettings settings;
    settings.Error = [&paths](ErrorEventArgs& args) {
        CHECK_FALSE(args.ErrorContext.Message().empty());
        paths.push_back(args.ErrorContext.Path);
        args.ErrorContext.Handled = true;
    };
    return settings;
}

} // namespace

TEST_CASE("a property that can't be written becomes null", "[errors]") {
    list paths;
    CHECK(JsonConvert::SerializeObject(Outer{}, noting(paths)) ==
          R"({"Value":{"A":1,"B":null,"C":3},"List":[{"A":1,"B":null,"C":3}],"D":4})");
    CHECK(paths == list{"Value", "List[0]"});
}

TEST_CASE("elements and entries that can't be written", "[errors]") {
    list paths;
    CHECK(JsonConvert::SerializeObject(std::vector<std::variant<int, Bad>>{1, Bad{}, 3}, noting(paths)) == "[1,3]");
    CHECK(JsonConvert::SerializeObject(std::map<std::string, Bad>{{"a", {}}, {"b", {}}}, noting(paths)) ==
          R"({"a":null,"b":null})");
    CHECK(paths.size() == 3);
}

TEST_CASE("an error handled further out ends what was open", "[errors]") {
    JsonSerializerSettings settings;
    list seen;
    settings.Error = [&](ErrorEventArgs& args) {
        seen.push_back(args.CurrentObject.As<Inner>() ? "inner" : args.CurrentObject.As<Outer>() ? "outer" : "list");
        CHECK(args.ErrorContext.OriginalObject.As<Inner>() != nullptr);
        CHECK(std::get<std::string>(args.ErrorContext.Member) == "B");
        args.ErrorContext.Handled = args.CurrentObject.As<Outer>() != nullptr;
    };
    CHECK(JsonConvert::SerializeObject(Outer{}, settings) ==
          R"({"Value":{"A":1,"B":null},"List":[{"A":1,"B":null}],"D":4})");
    CHECK(seen == list{"inner", "outer", "inner", "list", "outer"});
}

TEST_CASE("an error that isn't handled is thrown", "[errors]") {
    CHECK_THROWS_AS(JsonConvert::SerializeObject(Outer{}), std::runtime_error);
    JsonSerializerSettings settings;
    int calls = 0;
    settings.Error = [&](ErrorEventArgs&) { ++calls; };
    CHECK_THROWS_AS(JsonConvert::SerializeObject(Outer{}, settings), std::runtime_error);
    CHECK(calls == 3);
}

TEST_CASE("a required property without a value is left out", "[errors]") {
    list paths;
    CHECK(JsonConvert::SerializeObject(Strict{}, noting(paths)) == R"({"B":2})");
    CHECK(paths == list{""});
}

TEST_CASE("const OnError methods are called when writing", "[errors]") {
    const Watching value;
    CHECK(JsonConvert::SerializeObject(value) == R"({"A":null,"B":2,"calls":1})");
}

TEST_CASE("an error in the outermost value can be handled", "[errors]") {
    list paths;
    CHECK(JsonConvert::SerializeObject(Bad{}, noting(paths)).empty());
    CHECK(paths.size() == 1);
}
