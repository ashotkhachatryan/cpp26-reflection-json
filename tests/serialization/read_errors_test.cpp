// M9.5: handling errors while reading.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <array>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

struct Item {
    int A = -1;
    std::vector<int> List;
    std::map<std::string, int> Map;
    int B = -1;
};

struct Outer {
    Item Inner;
    int C = -1;
};

struct Strict {
    [[=JsonRequired{}]] int A = 0;
    [[=JsonRequired{}]] int B = 0;
};

class Watching {
public:
    int A = -1;
    int B = -1;
    std::vector<std::string> const& errors() const { return errors_; }

private:
    [[=OnError{}]] void on_error(ErrorContext& error) {
        errors_.push_back(error.Path);
        error.Handled = true;
    }
    std::vector<std::string> errors_;
};

struct WatchingOuter {
    Item Inner;
    int seen = 0;
    [[=OnError{}]] void on_error(ErrorContext& error) {
        ++seen;
        error.Handled = error.OriginalObject.As<Item>() != nullptr;
    }
};

struct Built {
    explicit Built(int a) : A(a) {}
    int A;
    int B = -1;
    int C = -1;
};

struct NoDefault {
    explicit NoDefault(int a) : A(a) {}
    int A;
};

/// Settings that handle every error and note its path.
JsonSerializerSettings noting(std::vector<std::string>& paths) {
    JsonSerializerSettings settings;
    settings.Error = [&paths](ErrorEventArgs& args) {
        paths.push_back(args.ErrorContext.Path);
        args.ErrorContext.Handled = true;
    };
    return settings;
}

using list = std::vector<std::string>;

} // namespace

TEST_CASE("a member that fails is skipped", "[errors]") {
    list paths;
    const auto item = JsonConvert::DeserializeObject<Item>(R"({"A":"x","B":2})", noting(paths));
    CHECK(item.A == -1);
    CHECK(item.B == 2);
    CHECK(paths == list{"A"});
    paths.clear();
    CHECK(JsonConvert::DeserializeObject<Item>(R"({"A":{"x":[1,{"B":7}]},"B":2})", noting(paths)).B == 2);
    CHECK(paths.size() == 1);
    paths.clear();
    CHECK(JsonConvert::DeserializeObject<Item>(R"({"A":99999999999,"B":2})", noting(paths)).B == 2);
    CHECK(paths == list{"A"});
}

TEST_CASE("a container in place of a value can be skipped after the error", "[errors]") {
    JsonTextReader reader(R"([[1,{"a":2}],3])");
    CHECK(reader.Read());
    CHECK_THROWS_WITH(reader.ReadAsInt32(),
                      StartsWith("Unexpected character encountered while parsing value: [. Path '', line 1, position 2."));
    CHECK(reader.TokenType() == JsonToken::StartArray);
    CHECK(reader.Path() == "[0]");
    reader.Skip();
    CHECK(reader.TokenType() == JsonToken::EndArray);
    CHECK(reader.ReadAsInt32() == 3);
}

TEST_CASE("elements and entries that fail are left out", "[errors]") {
    list paths;
    const auto item =
        JsonConvert::DeserializeObject<Item>(R"({"List":[1,"x",[2,[3]],{"a":1},4],"Map":{"a":1,"b":"x","c":3}})", noting(paths));
    CHECK(item.List == std::vector{1, 4});
    CHECK(item.Map == std::map<std::string, int>{{"a", 1}, {"c", 3}});
    CHECK(paths.size() == 4);
    paths.clear();
    CHECK(JsonConvert::DeserializeObject<std::array<int, 3>>(R"([1,"x",3])", noting(paths)) == std::array{1, 0, 3});
    CHECK(paths == list{"[1]"});
    paths.clear();
    CHECK(JsonConvert::DeserializeObject<std::map<int, int>>(R"({"1":1,"x":2,"3":3})", noting(paths)) ==
          std::map<int, int>{{1, 1}, {3, 3}});
}

TEST_CASE("an error that isn't handled passes through the objects around it", "[errors]") {
    JsonSerializerSettings settings;
    list seen;
    settings.Error = [&](ErrorEventArgs& args) {
        CHECK(args.ErrorContext.OriginalObject.As<Item>() != nullptr);
        CHECK(std::get<std::string>(args.ErrorContext.Member) == "A");
        CHECK(args.ErrorContext.Path == "Inner.A");
        CHECK_THAT(args.ErrorContext.Message(), StartsWith("Could not convert string to integer: x."));
        seen.push_back(args.CurrentObject.As<Item>()    ? "item"
                       : args.CurrentObject.As<Outer>() ? "outer"
                       : args.CurrentObject.Address     ? "other"
                                                        : "none");
    };
    const std::string json = R"({"Inner":{"A":"x"},"C":3})";
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Outer>(json, settings), JsonReaderException);
    CHECK(seen == list{"item", "outer", "none"});
    settings.Error = [](ErrorEventArgs& args) {
        args.ErrorContext.Handled = args.CurrentObject.As<Outer>() != nullptr;
    };
    CHECK(JsonConvert::DeserializeObject<Outer>(json, settings).C == 3);
}

TEST_CASE("an element's index is its member", "[errors]") {
    JsonSerializerSettings settings;
    std::size_t index = 0;
    settings.Error = [&](ErrorEventArgs& args) {
        index = std::get<std::size_t>(args.ErrorContext.Member);
        args.ErrorContext.Handled = true;
    };
    CHECK(JsonConvert::DeserializeObject<std::vector<int>>(R"([1,2,"x"])", settings) == std::vector{1, 2});
    CHECK(index == 2);
}

TEST_CASE("each missing required property is an error", "[errors]") {
    list paths;
    list members;
    JsonSerializerSettings settings;
    settings.Error = [&](ErrorEventArgs& args) {
        members.push_back(std::get<std::string>(args.ErrorContext.Member));
        args.ErrorContext.Handled = true;
    };
    (void)JsonConvert::DeserializeObject<Strict>("{}", settings);
    CHECK(members == list{"A", "B"});
}

TEST_CASE("a member that isn't there can be handled", "[errors]") {
    list paths;
    JsonSerializerSettings settings = noting(paths);
    settings.MissingMemberHandling = MissingMemberHandling::Error;
    CHECK(JsonConvert::DeserializeObject<Item>(R"({"X":{"A":1},"B":2})", settings).B == 2);
    CHECK(paths == list{"X"});
}

TEST_CASE("OnError methods are called with errors", "[errors]") {
    const auto value = JsonConvert::DeserializeObject<Watching>(R"({"A":"x","B":2})");
    CHECK(value.B == 2);
    CHECK(value.errors() == list{"A"});
    const auto outer = JsonConvert::DeserializeObject<WatchingOuter>(R"({"Inner":{"A":"x"},"seen":0})");
    CHECK(outer.Inner.A == -1);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<WatchingOuter>(R"({"seen":"x"})"), JsonReaderException);
}

TEST_CASE("an OnError method that handles an error keeps it from the callback", "[errors]") {
    list paths;
    (void)JsonConvert::DeserializeObject<Watching>(R"({"A":"x"})", noting(paths));
    CHECK(paths.empty());
}

TEST_CASE("errors around a constructor can be handled", "[errors]") {
    list paths;
    const auto value = JsonConvert::DeserializeObject<Built>(R"({"A":"x","B":"y","C":3})", noting(paths));
    CHECK(value.A == 0);
    CHECK(value.B == -1);
    CHECK(value.C == 3);
    CHECK(paths.size() == 2);
}

TEST_CASE("what was read before the JSON ends is kept", "[errors]") {
    list paths;
    CHECK(JsonConvert::DeserializeObject<Outer>(R"({"Inner":{"A":1,"List":[1,2)", noting(paths)).Inner.List ==
          std::vector{1, 2});
    CHECK_FALSE(paths.empty());
    CHECK(JsonConvert::DeserializeObject<std::map<std::string, int>>(R"({"a":1,)", noting(paths)).size() == 1);
}

TEST_CASE("an error outside every object can be handled", "[errors]") {
    list paths;
    CHECK(JsonConvert::DeserializeObject<int>("'x'", noting(paths)) == 0);
    CHECK(JsonConvert::DeserializeObject<int>("", noting(paths)) == 0);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<NoDefault>("[]", noting(paths)), JsonSerializationException);
    Item item{.A = 5, .List = {}, .Map = {}};
    JsonConvert::PopulateObject("[1]", item, noting(paths));
    JsonConvert::PopulateObject(R"({"A":"x","B":2})", item, noting(paths));
    CHECK(item.A == 5);
    CHECK(item.B == 2);
}

TEST_CASE("an array that can't move on doesn't loop forever", "[errors]") {
    JsonSerializerSettings settings;
    int calls = 0;
    settings.Error = [&](ErrorEventArgs& args) {
        ++calls;
        args.ErrorContext.Handled = true;
    };
    (void)JsonConvert::DeserializeObject<std::vector<int>>("[0,x]", settings);
    (void)JsonConvert::DeserializeObject<std::vector<std::vector<int>>>("[[0,x", settings);
    CHECK(calls < 50);
}

TEST_CASE("an exception from the callback replaces the error", "[errors]") {
    JsonSerializerSettings settings;
    settings.Error = [](ErrorEventArgs&) { throw std::domain_error("mine"); };
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Item>(R"({"A":"x"})", settings), std::domain_error);
}

TEST_CASE("an exception that isn't a std::exception has no message", "[errors]") {
    ErrorContext context;
    context.Error = std::make_exception_ptr(1);
    CHECK(context.Message().empty());
    CHECK(ObjectReference{}.As<int>() == nullptr);
}
