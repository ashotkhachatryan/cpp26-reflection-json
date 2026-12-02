// M1.1: the abstract JsonReader: token state, value, depth and path.
//
// The tests drive the base class through ReplayReader, which feeds a fixed
// list of tokens to SetToken exactly as a real reader does.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_reader.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace reflect_json;

namespace {

struct Step {
    JsonToken token;
    TokenValue value{};
};

class ReplayReader : public JsonReader {
public:
    explicit ReplayReader(std::vector<Step> steps) : steps_(std::move(steps)) {}

    bool Read() override {
        if (next_ == steps_.size()) {
            return false;
        }
        const Step& step = steps_.at(next_++);
        SetToken(step.token, step.value);
        return true;
    }

    // Expose the protected members for tests.
    State state() const { return CurrentState(); }
    void set_state_based_on_current() { SetStateBasedOnCurrent(); }

private:
    std::vector<Step> steps_;
    std::size_t next_ = 0;
};

// A reader that reports line information, to check error messages.
class LineInfoReader : public ReplayReader {
public:
    using ReplayReader::ReplayReader;
    bool HasLineInfo() const noexcept override { return true; }
    int LineNumber() const noexcept override { return 1; }
    int LinePosition() const noexcept override { return 2; }
};

using T = JsonToken;

} // namespace

TEST_CASE("a new reader is before the first token", "[json_reader]") {
    ReplayReader reader({});
    CHECK(reader.TokenType() == T::None);
    CHECK(std::holds_alternative<std::monostate>(reader.Value()));
    CHECK(reader.ValueType() == typeid(void));
    CHECK(reader.Depth() == 0);
    CHECK(reader.Path() == "");
    CHECK(reader.state() == JsonReader::State::Start);
    CHECK_FALSE(reader.Read());
}

TEST_CASE("default settings", "[json_reader]") {
    ReplayReader reader({});
    CHECK(reader.MaxDepth() == 64);
    CHECK_FALSE(reader.SupportMultipleContent());
    CHECK_FALSE(reader.HasLineInfo());
    CHECK(reader.LineNumber() == 0);
    CHECK(reader.LinePosition() == 0);
}

TEST_CASE("depth and path through objects, arrays and a constructor", "[json_reader]") {
    // {value:'Purple', array:[1,2,new Date(1)], subobject:{prop:1,proparray:[1]}}
    ReplayReader reader({
        {T::StartObject},
        {T::PropertyName, "value"},
        {T::String, "Purple"},
        {T::PropertyName, "array"},
        {T::StartArray},
        {T::Integer, std::int64_t{1}},
        {T::Integer, std::int64_t{2}},
        {T::StartConstructor, "Date"},
        {T::Integer, std::int64_t{1}},
        {T::EndConstructor},
        {T::EndArray},
        {T::PropertyName, "subobject"},
        {T::StartObject},
        {T::PropertyName, "prop"},
        {T::Integer, std::int64_t{1}},
        {T::PropertyName, "proparray"},
        {T::StartArray},
        {T::Integer, std::int64_t{1}},
        {T::EndArray},
        {T::EndObject},
        {T::EndObject},
    });

    struct Expected {
        JsonToken token;
        int depth;
        std::string path;
    };
    const std::vector<Expected> expected{
        {T::StartObject, 0, ""},
        {T::PropertyName, 1, "value"},
        {T::String, 1, "value"},
        {T::PropertyName, 1, "array"},
        {T::StartArray, 1, "array"},
        {T::Integer, 2, "array[0]"},
        {T::Integer, 2, "array[1]"},
        {T::StartConstructor, 2, "array[2]"},
        {T::Integer, 3, "array[2][0]"},
        {T::EndConstructor, 2, "array[2]"},
        {T::EndArray, 1, "array"},
        {T::PropertyName, 1, "subobject"},
        {T::StartObject, 1, "subobject"},
        {T::PropertyName, 2, "subobject.prop"},
        {T::Integer, 2, "subobject.prop"},
        {T::PropertyName, 2, "subobject.proparray"},
        {T::StartArray, 2, "subobject.proparray"},
        {T::Integer, 3, "subobject.proparray[0]"},
        {T::EndArray, 2, "subobject.proparray"},
        {T::EndObject, 1, "subobject"},
        {T::EndObject, 0, ""},
    };

    for (const auto& e : expected) {
        REQUIRE(reader.Read());
        INFO("expected " << ToString(e.token) << " at " << e.path);
        CHECK(reader.TokenType() == e.token);
        CHECK(reader.Depth() == e.depth);
        CHECK(reader.Path() == e.path);
    }
    CHECK_FALSE(reader.Read());
    CHECK(reader.state() == JsonReader::State::Finished);
}

TEST_CASE("Value and ValueType report the token's value", "[json_reader]") {
    ReplayReader reader({
        {T::StartArray},
        {T::String, "text"},
        {T::Integer, std::int64_t{-5}},
        {T::Integer, std::uint64_t{18446744073709551615u}},
        {T::Float, 1.5},
        {T::Boolean, true},
        {T::Null},
        {T::Bytes, std::vector<std::uint8_t>{1, 2, 3}},
        {T::EndArray},
    });

    REQUIRE(reader.Read());
    CHECK(reader.ValueType() == typeid(void));

    REQUIRE(reader.Read());
    CHECK(std::get<std::string>(reader.Value()) == "text");
    CHECK(reader.ValueType() == typeid(std::string));

    REQUIRE(reader.Read());
    CHECK(std::get<std::int64_t>(reader.Value()) == -5);
    CHECK(reader.ValueType() == typeid(std::int64_t));

    REQUIRE(reader.Read());
    CHECK(std::get<std::uint64_t>(reader.Value()) == 18446744073709551615u);
    CHECK(reader.ValueType() == typeid(std::uint64_t));

    REQUIRE(reader.Read());
    CHECK(std::get<double>(reader.Value()) == 1.5);
    CHECK(reader.ValueType() == typeid(double));

    REQUIRE(reader.Read());
    CHECK(std::get<bool>(reader.Value()) == true);
    CHECK(reader.ValueType() == typeid(bool));

    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == T::Null);
    CHECK(reader.ValueType() == typeid(void));

    REQUIRE(reader.Read());
    CHECK(std::get<std::vector<std::uint8_t>>(reader.Value()) == std::vector<std::uint8_t>{1, 2, 3});

    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == T::EndArray);
    CHECK(reader.ValueType() == typeid(void));
}

TEST_CASE("names with special characters appear in the ['name'] form", "[json_reader]") {
    ReplayReader reader({{T::StartObject}, {T::PropertyName, "a b"}, {T::StartArray}, {T::Null}});
    for (int i = 0; i < 4; ++i) {
        REQUIRE(reader.Read());
    }
    CHECK(reader.Path() == "['a b'][0]");
}

TEST_CASE("a comment changes neither depth, path nor index", "[json_reader]") {
    ReplayReader reader({{T::StartArray}, {T::Integer, std::int64_t{1}}, {T::Comment, "note"},
                         {T::Integer, std::int64_t{2}}});
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == T::Comment);
    CHECK(std::get<std::string>(reader.Value()) == "note");
    CHECK(reader.Path() == "[0]");
    CHECK(reader.Depth() == 1);
    REQUIRE(reader.Read());
    CHECK(reader.Path() == "[1]");
}

TEST_CASE("states follow the tokens", "[json_reader]") {
    using S = JsonReader::State;
    ReplayReader reader({{T::StartObject}, {T::PropertyName, "a"}, {T::StartArray},
                         {T::Integer, std::int64_t{1}}, {T::EndArray}, {T::EndObject}});
    REQUIRE(reader.Read());
    CHECK(reader.state() == S::ObjectStart);
    REQUIRE(reader.Read());
    CHECK(reader.state() == S::Property);
    REQUIRE(reader.Read());
    CHECK(reader.state() == S::ArrayStart);
    REQUIRE(reader.Read());
    CHECK(reader.state() == S::PostValue);
    REQUIRE(reader.Read());
    CHECK(reader.state() == S::PostValue);
    REQUIRE(reader.Read());
    CHECK(reader.state() == S::Finished);
}

TEST_CASE("a single value at the root finishes the reader", "[json_reader]") {
    ReplayReader reader({{T::Integer, std::int64_t{7}}});
    REQUIRE(reader.Read());
    CHECK(reader.state() == JsonReader::State::Finished);
    CHECK(reader.Path() == "");
    CHECK(reader.Depth() == 0);
}

TEST_CASE("with SupportMultipleContent a root value leaves the reader in PostValue",
          "[json_reader]") {
    // The reader stays in PostValue so it can go on to the next value.
    ReplayReader reader({{T::Integer, std::int64_t{7}}, {T::StartArray}, {T::EndArray}});
    reader.SupportMultipleContent(true);
    REQUIRE(reader.Read());
    CHECK(reader.state() == JsonReader::State::PostValue);
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    CHECK(reader.state() == JsonReader::State::PostValue);
    CHECK(reader.Depth() == 0);
}

TEST_CASE("an end token that doesn't match its container throws", "[json_reader]") {
    ReplayReader reader({{T::StartObject}, {T::EndArray}});
    REQUIRE(reader.Read());
    try {
        reader.Read();
        FAIL("expected JsonReaderException");
    } catch (const JsonReaderException& e) {
        CHECK(std::string(e.what()) ==
              "JsonToken EndArray is not valid for closing JsonType Object. Path ''.");
    }
}

TEST_CASE("closing a constructor with the wrong token names the Constructor type", "[json_reader]") {
    ReplayReader wrong_end({{T::StartConstructor, "Date"}, {T::EndArray}});
    REQUIRE(wrong_end.Read());
    CHECK_THROWS_WITH(wrong_end.Read(),
                      "JsonToken EndArray is not valid for closing JsonType Constructor. Path ''.");

    ReplayReader wrong_container({{T::StartArray}, {T::EndConstructor}});
    REQUIRE(wrong_container.Read());
    CHECK_THROWS_WITH(wrong_container.Read(),
                      "JsonToken EndConstructor is not valid for closing JsonType Array. Path ''.");
}

TEST_CASE("an end token at the root reports JsonType None", "[json_reader]") {
    ReplayReader reader({{T::EndObject}});
    CHECK_THROWS_WITH(reader.Read(),
                      "JsonToken EndObject is not valid for closing JsonType None. Path ''.");
}

TEST_CASE("SetStateBasedOnCurrent sets the state of the enclosing container", "[json_reader]") {
    using S = JsonReader::State;
    ReplayReader reader({{T::StartObject}, {T::PropertyName, "a"}, {T::StartArray},
                         {T::StartConstructor, "Date"}, {T::EndConstructor}, {T::EndArray},
                         {T::EndObject}});
    REQUIRE(reader.Read());
    reader.set_state_based_on_current();
    CHECK(reader.state() == S::Object);
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    reader.set_state_based_on_current();
    CHECK(reader.state() == S::Array);
    REQUIRE(reader.Read());
    reader.set_state_based_on_current();
    CHECK(reader.state() == S::Constructor);
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    reader.set_state_based_on_current();
    CHECK(reader.state() == S::Finished);
}

TEST_CASE("errors include line information when the reader has it", "[json_reader]") {
    LineInfoReader reader({{T::StartArray}, {T::EndObject}});
    REQUIRE(reader.Read());
    try {
        reader.Read();
        FAIL("expected JsonReaderException");
    } catch (const JsonReaderException& e) {
        CHECK(std::string(e.what()) ==
              "JsonToken EndObject is not valid for closing JsonType Array. Path '', line 1, position 2.");
        CHECK(e.LineNumber() == 1);
        CHECK(e.LinePosition() == 2);
    }
}

TEST_CASE("exceeding MaxDepth throws once until the depth drops back", "[json_reader]") {
    // [[[[]]],[[]]] with MaxDepth 1
    ReplayReader reader({{T::StartArray}, {T::StartArray}, {T::StartArray}, {T::StartArray},
                         {T::EndArray}, {T::EndArray}, {T::EndArray}, {T::StartArray},
                         {T::StartArray}, {T::EndArray}, {T::EndArray}, {T::EndArray}});
    reader.MaxDepth(1);

    REQUIRE(reader.Read());
    CHECK(reader.Depth() == 0);

    try {
        reader.Read();
        FAIL("expected JsonReaderException");
    } catch (const JsonReaderException& e) {
        CHECK(std::string(e.what()) == "The reader's MaxDepth of 1 has been exceeded. Path '[0]'.");
    }
    // The token was still read, and deeper levels don't throw again.
    CHECK(reader.Depth() == 1);
    REQUIRE(reader.Read());
    CHECK(reader.Depth() == 2);
    REQUIRE(reader.Read());
    CHECK(reader.Depth() == 3);
    REQUIRE(reader.Read());
    CHECK(reader.Depth() == 3);
    REQUIRE(reader.Read());
    CHECK(reader.Depth() == 2);
    REQUIRE(reader.Read());
    CHECK(reader.Depth() == 1);

    // Back within the limit, so the next nested array throws again.
    CHECK_THROWS_AS(reader.Read(), JsonReaderException);
}

TEST_CASE("MaxDepth can be removed or must be positive", "[json_reader]") {
    ReplayReader reader({{T::StartArray}, {T::StartArray}, {T::StartArray}});
    reader.MaxDepth(std::nullopt);
    CHECK_FALSE(reader.MaxDepth().has_value());
    CHECK_NOTHROW(reader.Read());
    CHECK_NOTHROW(reader.Read());
    CHECK_NOTHROW(reader.Read());

    CHECK_THROWS_AS(reader.MaxDepth(0), std::invalid_argument);
    CHECK_THROWS_AS(reader.MaxDepth(-3), std::invalid_argument);
}

TEST_CASE("Close resets the token and value", "[json_reader]") {
    ReplayReader reader({{T::String, "x"}});
    REQUIRE(reader.Read());
    reader.Close();
    CHECK(reader.TokenType() == T::None);
    CHECK(std::holds_alternative<std::monostate>(reader.Value()));
    CHECK(reader.state() == JsonReader::State::Closed);
}

TEST_CASE("the generic ReadAsString converts primitive tokens", "[json_reader][read_as]") {
    ReplayReader reader({{T::StartArray},
                         {T::Comment, std::string("skipped")},
                         {T::String, std::string("s")},
                         {T::Integer, std::int64_t{-7}},
                         {T::Integer, std::uint64_t{18446744073709551615u}},
                         {T::Integer, BigInteger::Parse("123456789012345678901234567890")},
                         {T::Float, 1.5},
                         {T::Boolean, true},
                         {T::Boolean, false},
                         {T::Null},
                         {T::EndArray}});
    REQUIRE(reader.Read());
    CHECK(reader.ReadAsString() == "s");
    CHECK(reader.ReadAsString() == "-7");
    CHECK(reader.TokenType() == T::String);
    CHECK(std::get<std::string>(reader.Value()) == "-7");
    CHECK(reader.ReadAsString() == "18446744073709551615");
    CHECK(reader.ReadAsString() == "123456789012345678901234567890");
    CHECK(reader.ReadAsString() == "1.5");
    CHECK(reader.ReadAsString() == "true");
    CHECK(reader.ReadAsString() == "false");
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.ReadAsString() == std::nullopt);
    CHECK(reader.ReadAsString() == std::nullopt); // no more tokens
}

TEST_CASE("the generic ReadAsString names special doubles", "[json_reader][read_as]") {
    ReplayReader reader({{T::Float, std::numeric_limits<double>::infinity()},
                         {T::Float, -std::numeric_limits<double>::infinity()},
                         {T::Float, std::numeric_limits<double>::quiet_NaN()}});
    CHECK(reader.ReadAsString() == "Infinity");
    CHECK(reader.ReadAsString() == "-Infinity");
    CHECK(reader.ReadAsString() == "NaN");
}

TEST_CASE("the generic ReadAsString rejects other tokens", "[json_reader][read_as]") {
    ReplayReader reader({{T::StartObject}, {T::Bytes, std::vector<std::uint8_t>{1}}});
    CHECK_THROWS_WITH(reader.ReadAsString(), "Error reading string. Unexpected token: StartObject. Path ''.");
    CHECK_THROWS_WITH(reader.ReadAsString(), "Error reading string. Unexpected token: Bytes. Path ''.");
}

TEST_CASE("the generic ReadAsBoolean converts tokens", "[json_reader][read_as]") {
    ReplayReader reader({{T::StartArray},
                         {T::Comment, std::string("skipped")},
                         {T::Boolean, true},
                         {T::Integer, std::int64_t{0}},
                         {T::Integer, std::uint64_t{18446744073709551615u}},
                         {T::Integer, BigInteger::Parse("-123456789012345678901234567890")},
                         {T::Float, 0.0},
                         {T::Float, std::numeric_limits<double>::quiet_NaN()},
                         {T::String, std::string("false")},
                         {T::String, std::string("")},
                         {T::Null},
                         {T::EndArray}});
    REQUIRE(reader.Read());
    CHECK(reader.ReadAsBoolean() == true);
    CHECK(reader.ReadAsBoolean() == false);
    CHECK(reader.TokenType() == T::Boolean);
    CHECK(reader.ReadAsBoolean() == true);
    CHECK(reader.ReadAsBoolean() == true);
    CHECK(reader.ReadAsBoolean() == false);
    CHECK(reader.ReadAsBoolean() == true); // NaN is not zero
    CHECK(reader.ReadAsBoolean() == false);
    CHECK(reader.ReadAsBoolean() == std::nullopt);
    CHECK(reader.TokenType() == T::Null);
    CHECK(reader.ReadAsBoolean() == std::nullopt);
    CHECK(reader.ReadAsBoolean() == std::nullopt);
    CHECK(reader.ReadAsBoolean() == std::nullopt);
    CHECK(reader.TokenType() == T::None);
}

TEST_CASE("the generic ReadAsBoolean rejects other tokens", "[json_reader][read_as]") {
    ReplayReader reader({{T::StartObject}});
    CHECK_THROWS_WITH(reader.ReadAsBoolean(), "Error reading boolean. Unexpected token: StartObject. Path ''.");
}

TEST_CASE("generic typed reads give no value at the end of an object", "[json_reader][read_as]") {
    ReplayReader reader({{T::StartObject}, {T::EndObject}, {T::StartObject}, {T::EndObject}});
    REQUIRE(reader.Read());
    CHECK(reader.ReadAsString() == std::nullopt);
    REQUIRE(reader.Read());
    CHECK(reader.ReadAsBoolean() == std::nullopt);
}

TEST_CASE("the generic ReadAsInt32 converts numbers and strings", "[json_reader][read_as]") {
    ReplayReader reader({{T::StartArray},
                         {T::Integer, std::int64_t{-5}},
                         {T::Integer, std::uint64_t{7}},
                         {T::Float, 2.5},
                         {T::Float, 3.5},
                         {T::Float, -2147483648.4},
                         {T::String, std::string(" 42")},
                         {T::Null},
                         {T::EndArray}});
    REQUIRE(reader.Read());
    CHECK(reader.ReadAsInt32() == -5);
    CHECK(reader.ReadAsInt32() == 7);
    CHECK(reader.TokenType() == T::Integer);
    CHECK(std::get<std::int64_t>(reader.Value()) == 7);
    // Floats round to the nearest integer, ties to even.
    CHECK(reader.ReadAsInt32() == 2);
    CHECK(reader.ReadAsInt32() == 4);
    CHECK(reader.ReadAsInt32() == -2147483647 - 1);
    CHECK(reader.ReadAsInt32() == 42);
    CHECK(reader.ReadAsInt32() == std::nullopt);
    CHECK(reader.ReadAsInt32() == std::nullopt);
}

TEST_CASE("the generic ReadAsInt32 reports values out of range", "[json_reader][read_as]") {
    ReplayReader reader({{T::Integer, std::int64_t{2147483648}},
                         {T::Integer, std::uint64_t{18446744073709551615u}},
                         {T::Integer, BigInteger::Parse("123456789012345678901234567890")},
                         {T::Float, 3e10},
                         {T::Float, std::numeric_limits<double>::quiet_NaN()},
                         {T::Boolean, true}});
    CHECK_THROWS_WITH(reader.ReadAsInt32(), "Could not convert to integer: 2147483648. Path ''.");
    CHECK_THROWS_WITH(reader.ReadAsInt32(), "Could not convert to integer: 18446744073709551615. Path ''.");
    CHECK_THROWS_WITH(reader.ReadAsInt32(),
                      "Could not convert to integer: 123456789012345678901234567890. Path ''.");
    CHECK_THROWS_WITH(reader.ReadAsInt32(), "Could not convert to integer: 3e+10. Path ''.");
    CHECK_THROWS_WITH(reader.ReadAsInt32(), "Could not convert to integer: NaN. Path ''.");
    CHECK_THROWS_WITH(reader.ReadAsInt32(), "Error reading integer. Unexpected token: Boolean. Path ''.");
}

TEST_CASE("the generic ReadAsInt64 covers 64 bits", "[json_reader][read_as]") {
    ReplayReader reader({{T::Integer, std::uint64_t{9223372036854775807u}},
                         {T::Integer, std::uint64_t{9223372036854775808u}},
                         {T::Float, -9223372036854775808.0},
                         {T::Float, 9223372036854775808.0}});
    CHECK(reader.ReadAsInt64() == std::numeric_limits<std::int64_t>::max());
    CHECK_THROWS_WITH(reader.ReadAsInt64(), "Could not convert to integer: 9223372036854775808. Path ''.");
    CHECK(reader.ReadAsInt64() == std::numeric_limits<std::int64_t>::min());
    CHECK_THROWS_WITH(reader.ReadAsInt64(), "Could not convert to integer: 9223372036854775808. Path ''.");
}

TEST_CASE("the generic ReadAsDouble converts numbers and strings", "[json_reader][read_as]") {
    ReplayReader reader({{T::StartArray},
                         {T::Integer, std::int64_t{-5}},
                         {T::Integer, std::uint64_t{18446744073709551615u}},
                         {T::Integer, BigInteger::Parse("-123456789012345678901234567890")},
                         {T::Float, 2.5},
                         {T::String, std::string("1e-2")},
                         {T::String, std::string("")},
                         {T::Null},
                         {T::EndArray}});
    REQUIRE(reader.Read());
    CHECK(reader.ReadAsDouble() == -5.0);
    CHECK(reader.TokenType() == T::Float);
    CHECK(reader.ReadAsDouble() == 18446744073709551615.0);
    CHECK(reader.ReadAsDouble() == -123456789012345678901234567890.0);
    CHECK(reader.ReadAsDouble() == 2.5);
    CHECK(reader.ReadAsDouble() == 0.01);
    CHECK(reader.ReadAsDouble() == std::nullopt);
    CHECK(reader.TokenType() == T::Null);
    CHECK(reader.ReadAsDouble() == std::nullopt);
    CHECK(reader.ReadAsDouble() == std::nullopt);
    CHECK(reader.ReadAsDouble() == std::nullopt);
}

TEST_CASE("the generic ReadAsDouble rejects other tokens", "[json_reader][read_as]") {
    ReplayReader reader({{T::Boolean, true}, {T::String, std::string("x")}});
    CHECK_THROWS_WITH(reader.ReadAsDouble(), "Error reading double. Unexpected token: Boolean. Path ''.");
    CHECK_THROWS_WITH(reader.ReadAsDouble(), "Could not convert string to double: x. Path ''.");
}

TEST_CASE("the generic ReadAsBytes", "[json_reader][read_as]") {
    ReplayReader reader({{T::Bytes, std::vector<std::uint8_t>{1, 2}},
                         {T::StartArray},
                         {T::Comment, std::string("skipped")},
                         {T::Integer, std::int64_t{7}},
                         {T::EndArray},
                         {T::Integer, std::int64_t{1}}});
    CHECK(reader.ReadAsBytes() == std::vector<std::uint8_t>{1, 2});
    CHECK(reader.ReadAsBytes() == std::vector<std::uint8_t>{7});
    CHECK_THROWS_WITH(reader.ReadAsBytes(), "Error reading bytes. Unexpected token: Integer. Path ''.");
}

TEST_CASE("the generic ReadAsBytes reports an array cut short", "[json_reader][read_as]") {
    ReplayReader reader({{T::StartArray}, {T::Integer, std::int64_t{7}}});
    CHECK_THROWS_WITH(reader.ReadAsBytes(), "Unexpected end when reading bytes. Path '[0]'.");
}
