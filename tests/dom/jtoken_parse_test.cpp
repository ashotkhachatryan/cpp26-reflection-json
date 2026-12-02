// M6.2: loading nodes from JSON.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace {

template <typename T>
const T& get(const JToken& token) {
    return std::get<T>(static_cast<const JValue&>(token).Value());
}

const JObject& as_object(const JToken& token) { return static_cast<const JObject&>(token); }
const JArray& as_array(const JToken& token) { return static_cast<const JArray&>(token); }

/// Replays tokens, so that comments can be fed to loading.
class ReplayReader : public JsonReader {
public:
    struct Step {
        JsonToken token;
        TokenValue value{};
    };
    explicit ReplayReader(std::vector<Step> steps) : steps_(std::move(steps)) {}
    bool Read() override {
        if (next_ == steps_.size()) {
            return false;
        }
        const Step& step = steps_[next_++];
        SetToken(step.token, step.value);
        return true;
    }

private:
    std::vector<Step> steps_;
    std::size_t next_ = 0;
};

using T = JsonToken;

} // namespace

TEST_CASE("JObject::Parse builds the tree", "[jtoken_parse]") {
    const JObject object = JObject::Parse(R"({"name":"Apple","price":3.99,"count":3,"ok":true,"none":null,)"
                                          R"("sizes":["Small",{"x":[]}],"big":123456789012345678901234567890,)"
                                          R"("max":18446744073709551615})");
    CHECK(object.Count() == 8);
    CHECK(get<std::string>(*object.GetValue("name")) == "Apple");
    CHECK(get<double>(*object.GetValue("price")) == 3.99);
    CHECK(object.GetValue("price")->Type() == JTokenType::Float);
    CHECK(get<std::int64_t>(*object.GetValue("count")) == 3);
    CHECK(get<bool>(*object.GetValue("ok")));
    CHECK(object.GetValue("none")->Type() == JTokenType::Null);
    const JArray& sizes = as_array(*object.GetValue("sizes"));
    CHECK(sizes.Count() == 2);
    CHECK(get<std::string>(sizes[0]) == "Small");
    CHECK(as_array(*as_object(sizes[1]).GetValue("x")).Count() == 0);
    CHECK(sizes[1].Parent() == &sizes);
    CHECK(&sizes[1].Root() == &object);
    CHECK(object.GetValue("big")->Type() == JTokenType::Integer);
    CHECK(get<BigInteger>(*object.GetValue("big")).ToString() == "123456789012345678901234567890");
    CHECK(get<std::uint64_t>(*object.GetValue("max")) == UINT64_MAX);
}

TEST_CASE("JArray::Parse and JToken::Parse", "[jtoken_parse]") {
    const JArray array = JArray::Parse(R"([1,[2,[3]],{"a":{"b":4}}])");
    CHECK(array.Count() == 3);
    CHECK(get<std::int64_t>(as_array(as_array(array[1])[1])[0]) == 3);
    CHECK(get<std::int64_t>(*as_object(*as_object(array[2]).GetValue("a")).GetValue("b")) == 4);
    CHECK(JToken::Parse("[]")->Type() == JTokenType::Array);
    CHECK(JToken::Parse("{}")->Type() == JTokenType::Object);
    CHECK(get<std::string>(*JToken::Parse(R"("s")")) == "s");
    CHECK(JToken::Parse("null")->Type() == JTokenType::Null);
    CHECK(JToken::Parse(" 12 ")->Type() == JTokenType::Integer);
    CHECK(JToken::Parse("1.5")->Type() == JTokenType::Float);
    CHECK(JToken::Parse("false")->Type() == JTokenType::Boolean);
}

TEST_CASE("parse errors", "[jtoken_parse]") {
    CHECK_THROWS_WITH(JObject::Parse("[]"),
                      "Error reading JObject from JsonReader. Current JsonReader item is not an object: StartArray. "
                      "Path '', line 1, position 1.");
    CHECK_THROWS_WITH(JArray::Parse("{}"),
                      "Error reading JArray from JsonReader. Current JsonReader item is not an array: StartObject. "
                      "Path '', line 1, position 1.");
    // The text reader rejects empty text itself.
    CHECK_THROWS_AS(JObject::Parse(""), JsonReaderException);
    CHECK_THROWS_AS(JToken::Parse(""), JsonReaderException);
    CHECK_THROWS_AS(JObject::Parse(R"({"a":1)"), JsonReaderException);
    CHECK_THROWS_AS(JArray::Parse("[1,"), JsonReaderException);
    CHECK_THROWS_WITH(JObject::Parse("{} []"), StartsWith("Additional text encountered after finished reading JSON content"));
    CHECK_THROWS_WITH(JToken::Parse("1 2"), StartsWith("Additional text encountered after finished reading JSON content"));
}

TEST_CASE("unexpected ends from a reader", "[jtoken_parse]") {
    ReplayReader open({{T::StartObject}});
    CHECK_THROWS_WITH(JObject::Load(open), "Error reading JObject from JsonReader. Path ''.");
    ReplayReader empty({});
    CHECK_THROWS_WITH(JObject::Load(empty), "Error reading JObject from JsonReader. Path ''.");
    ReplayReader empty_array({});
    CHECK_THROWS_WITH(JArray::Load(empty_array), "Error reading JArray from JsonReader. Path ''.");
    ReplayReader empty_token({});
    CHECK_THROWS_WITH(JToken::Load(empty_token), "Error reading JToken from JsonReader. Path ''.");
    ReplayReader unfinished({{T::StartArray}, {T::Integer, std::int64_t{1}}});
    CHECK_THROWS_WITH(JArray::Load(unfinished), "Unexpected end of content while loading JArray. Path '[0]'.");
    ReplayReader property({{T::PropertyName, std::string("a")}});
    CHECK_THROWS_WITH(JToken::Load(property), "Error reading JToken from JsonReader. Unexpected token: PropertyName. Path ''.");
}

TEST_CASE("duplicate property names", "[jtoken_parse]") {
    const std::string json = R"({"a":1,"b":2,"a":[3]})";
    const JObject replaced = JObject::Parse(json);
    CHECK(replaced.Count() == 2);
    // The later property takes the earlier one's place.
    CHECK(static_cast<const JProperty*>(replaced.First())->Name() == "a");
    CHECK(replaced.GetValue("a")->Type() == JTokenType::Array);
    const JObject ignored =
        JObject::Parse(json, {.DuplicatePropertyNameHandling = DuplicatePropertyNameHandling::Ignore});
    CHECK(get<std::int64_t>(*ignored.GetValue("a")) == 1);
    CHECK(ignored.Count() == 2);
    CHECK_THROWS_WITH(JObject::Parse(json, {.DuplicatePropertyNameHandling = DuplicatePropertyNameHandling::Error}),
                      "Property with the name 'a' already exists in the current JSON object. Path 'a', line 1, "
                      "position 17.");
}

TEST_CASE("line information", "[jtoken_parse]") {
    const JObject object = JObject::Parse("{\n  \"a\": [\n    1,\n    {}\n  ]\n}");
    CHECK(object.HasLineInfo());
    CHECK(object.LineNumber() == 1);
    CHECK(object.LinePosition() == 1);
    const JProperty& property = *object.Property("a");
    CHECK(property.LineNumber() == 2);
    CHECK(property.LinePosition() == 6);
    const JArray& array = as_array(property.Value());
    CHECK(array.LineNumber() == 2);
    CHECK(array.LinePosition() == 8);
    CHECK(array[0].LineNumber() == 3);
    CHECK(array[0].LinePosition() == 5);
    CHECK(array[1].LineNumber() == 4);
    // Copies keep it.
    CHECK(array.DeepClone()->LineNumber() == 2);
    const JObject without = JObject::Parse("{\"a\":1}", {.LineInfoHandling = LineInfoHandling::Ignore});
    CHECK_FALSE(without.HasLineInfo());
    CHECK_FALSE(without.Property("a")->HasLineInfo());
    CHECK(without.LineNumber() == 0);
    CHECK(without.LinePosition() == 0);
    CHECK_FALSE(JValue(1).HasLineInfo());
}

TEST_CASE("comments are skipped, or kept where a value may go", "[jtoken_parse]") {
    const auto steps = [] {
        return std::vector<ReplayReader::Step>{
            {T::Comment, std::string("before")},  {T::StartArray},
            {T::Comment, std::string("first")},   {T::Integer, std::int64_t{1}},
            {T::StartObject},                     {T::Comment, std::string("in object")},
            {T::PropertyName, std::string("a")},  {T::Comment, std::string("before value")},
            {T::Integer, std::int64_t{2}},        {T::EndObject},
            {T::EndArray}};
    };
    ReplayReader ignoring(steps());
    const JArray ignored = JArray::Load(ignoring);
    CHECK(ignored.Count() == 2);
    ReplayReader loading(steps());
    const JArray loaded = JArray::Load(loading, {.CommentHandling = CommentHandling::Load});
    REQUIRE(loaded.Count() == 3);
    CHECK(loaded[0].Type() == JTokenType::Comment);
    CHECK(get<std::string>(loaded[0]) == "first");
    CHECK(get<std::int64_t>(*as_object(loaded[2]).GetValue("a")) == 2);
    ReplayReader lone({{T::Comment, std::string("only")}});
    const auto comment = JToken::Load(lone, {.CommentHandling = CommentHandling::Load});
    CHECK(comment->Type() == JTokenType::Comment);
    ReplayReader only_comments({{T::Comment, std::string("only")}});
    CHECK_THROWS_WITH(JToken::Load(only_comments), "Error reading JToken from JsonReader. Path ''.");
}

TEST_CASE("loading from a reader that has started", "[jtoken_parse]") {
    JsonTextReader reader(R"({"outer":{"a":1},"next":2})");
    reader.Read();
    reader.Read();
    reader.Read();
    const JObject inner = JObject::Load(reader);
    CHECK(inner.ContainsKey("a"));
    CHECK(reader.TokenType() == JsonToken::EndObject);
    reader.Read();
    CHECK(std::get<std::string>(reader.Value()) == "next");
    ReplayReader values({{T::Undefined}, {T::Bytes, std::vector<std::uint8_t>{1}}, {T::Date, std::string("d")}});
    CHECK(JToken::Load(values)->Type() == JTokenType::Undefined);
    values.Read();
    CHECK(JToken::Load(values)->Type() == JTokenType::Bytes);
    values.Read();
    CHECK(JToken::Load(values)->Type() == JTokenType::String);
}
