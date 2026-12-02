// M2.1: the abstract JsonWriter (state, path and structure).
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_writer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <vector>

using namespace reflect_json;

namespace {

// Records the writes and the formatting hooks the base class calls.
class RecordingWriter : public JsonWriter {
public:
    std::vector<std::string> log;

    using JsonWriter::WriteEnd; // keep WriteEnd() visible next to the hook

    void Flush() override { log.push_back("flush"); }

    void WriteStartObject() override {
        JsonWriter::WriteStartObject();
        log.push_back("{");
    }
    void WriteStartArray() override {
        JsonWriter::WriteStartArray();
        log.push_back("[");
    }
    void WriteStartConstructor(std::string_view name) override {
        JsonWriter::WriteStartConstructor(name);
        log.push_back("new " + std::string(name));
    }
    void WritePropertyName(std::string_view name) override {
        JsonWriter::WritePropertyName(name);
        log.push_back("name " + std::string(name));
    }
    void WriteNull() override {
        JsonWriter::WriteNull();
        log.push_back("null");
    }
    void WriteUndefined() override {
        JsonWriter::WriteUndefined();
        log.push_back("undefined");
    }
    void WriteComment(std::optional<std::string_view> text) override {
        JsonWriter::WriteComment(text);
        log.push_back("/*" + std::string(text.value_or("")) + "*/");
    }
    void WriteRawValue(std::string_view json) override {
        JsonWriter::WriteRawValue(json);
        log.push_back("raw " + std::string(json));
    }

    using JsonWriter::WriteValue; // keep the other overloads visible
    void WriteValue(bool value) override {
        JsonWriter::WriteValue(value);
        log.push_back(value ? "true" : "false");
    }
    void WriteValue(char value) override {
        JsonWriter::WriteValue(value);
        log.push_back("char " + std::string(1, value));
    }
    void WriteValue(std::int64_t value) override {
        JsonWriter::WriteValue(value);
        log.push_back("int " + std::to_string(value));
    }
    void WriteValue(std::uint64_t value) override {
        JsonWriter::WriteValue(value);
        log.push_back("uint " + std::to_string(value));
    }
    void WriteValue(float value) override {
        JsonWriter::WriteValue(value);
        log.push_back(std::format("float {}", value));
    }
    void WriteValue(double value) override {
        JsonWriter::WriteValue(value);
        log.push_back(std::format("double {}", value));
    }
    void WriteValue(std::string_view value) override {
        JsonWriter::WriteValue(value);
        log.push_back("string " + std::string(value));
    }
    void WriteValue(const BigInteger& value) override {
        JsonWriter::WriteValue(value);
        log.push_back("big " + value.ToString());
    }
    void WriteValue(std::span<const std::uint8_t> value) override {
        JsonWriter::WriteValue(value);
        log.push_back(std::format("bytes {}", value.size()));
    }

protected:
    void WriteEnd(JsonToken token) override { log.push_back(ToString(token)); }
    void WriteIndent() override { log.push_back("indent"); }
    void WriteValueDelimiter() override { log.push_back(","); }
    void WriteIndentSpace() override { log.push_back("space"); }
};

} // namespace

TEST_CASE("a new writer", "[json_writer]") {
    RecordingWriter writer;
    CHECK(writer.WriteState() == WriteState::Start);
    CHECK(writer.Path() == "");
    CHECK(writer.Formatting() == Formatting::None);
    CHECK(writer.AutoCompleteOnClose());
}

TEST_CASE("WriteState follows what has been written", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartObject();
    CHECK(writer.WriteState() == WriteState::Object);
    CHECK(writer.Path() == "");
    writer.WritePropertyName("CPU");
    CHECK(writer.WriteState() == WriteState::Property);
    CHECK(writer.Path() == "CPU");
    writer.WriteNull();
    CHECK(writer.WriteState() == WriteState::Object);
    CHECK(writer.Path() == "CPU");
    writer.WritePropertyName("Drives");
    CHECK(writer.WriteState() == WriteState::Property);
    writer.WriteStartArray();
    CHECK(writer.WriteState() == WriteState::Array);
    writer.WriteNull();
    CHECK(writer.WriteState() == WriteState::Array);
    CHECK(writer.Path() == "Drives[0]");
    writer.WriteEnd();
    CHECK(writer.WriteState() == WriteState::Object);
    CHECK(writer.Path() == "Drives");
    writer.WriteEndObject();
    CHECK(writer.WriteState() == WriteState::Start);
    CHECK(writer.Path() == "");
}

TEST_CASE("Path while writing nested containers", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartArray();
    CHECK(writer.Path() == "");
    writer.WriteStartObject();
    CHECK(writer.Path() == "[0]");
    writer.WritePropertyName("Property1");
    CHECK(writer.Path() == "[0].Property1");
    writer.WriteStartArray();
    CHECK(writer.Path() == "[0].Property1");
    writer.WriteNull();
    CHECK(writer.Path() == "[0].Property1[0]");
    writer.WriteStartArray();
    CHECK(writer.Path() == "[0].Property1[1]");
    writer.WriteStartArray();
    CHECK(writer.Path() == "[0].Property1[1][0]");
    writer.WriteStartArray();
    CHECK(writer.Path() == "[0].Property1[1][0][0]");
    // Ending the object closes the arrays inside it first.
    writer.WriteEndObject();
    CHECK(writer.Path() == "[0]");
    writer.WriteStartObject();
    CHECK(writer.Path() == "[1]");
    writer.WritePropertyName("Property2");
    CHECK(writer.Path() == "[1].Property2");
    writer.WriteStartConstructor("Constructor1");
    CHECK(writer.Path() == "[1].Property2");
    writer.WriteNull();
    CHECK(writer.Path() == "[1].Property2[0]");
    writer.WriteStartArray();
    CHECK(writer.Path() == "[1].Property2[1]");
    writer.WriteNull();
    CHECK(writer.Path() == "[1].Property2[1][0]");
    writer.WriteEnd();
    CHECK(writer.Path() == "[1].Property2[1]");
    writer.WriteEndObject();
    CHECK(writer.Path() == "[1]");
    writer.WriteEndArray();
    CHECK(writer.Path() == "");
}

TEST_CASE("the hooks are called in order", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartObject();
    writer.WritePropertyName("a");
    writer.WriteStartArray();
    writer.WriteNull();
    writer.WriteNull();
    writer.WriteEndArray();
    writer.WritePropertyName("b");
    writer.WriteNull();
    writer.WriteEndObject();
    CHECK(writer.log == std::vector<std::string>{"{", "name a", "[", "null", ",", "null", "EndArray", ",",
                                                 "name b", "null", "EndObject"});
}

TEST_CASE("indented formatting calls the indent hooks", "[json_writer]") {
    RecordingWriter writer;
    writer.Formatting(Formatting::Indented);
    writer.WriteStartObject();
    writer.WritePropertyName("a");
    writer.WriteStartArray();
    writer.WriteNull();
    writer.WriteEndArray();
    writer.WriteEndObject();
    CHECK(writer.log == std::vector<std::string>{"{", "indent", "name a", "space", "[", "indent", "null", "indent",
                                                 "EndArray", "indent", "EndObject"});

    // No indent before the end of an empty container.
    RecordingWriter empty;
    empty.Formatting(Formatting::Indented);
    empty.WriteStartArray();
    empty.WriteEndArray();
    CHECK(empty.log == std::vector<std::string>{"[", "EndArray"});
}

TEST_CASE("ending a container with a property but no value writes null", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartObject();
    writer.WritePropertyName("a");
    writer.WriteEndObject();
    CHECK(writer.log == std::vector<std::string>{"{", "name a", "null", "EndObject"});
}

TEST_CASE("Close completes open containers", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartObject();
    writer.WritePropertyName("a");
    writer.WriteStartArray();
    writer.WriteStartConstructor("Date");
    writer.Close();
    CHECK(writer.log == std::vector<std::string>{"{", "name a", "[", "new Date", "EndConstructor", "EndArray",
                                                 "EndObject"});
    CHECK(writer.WriteState() == WriteState::Closed);

    RecordingWriter keep_open;
    keep_open.AutoCompleteOnClose(false);
    keep_open.WriteStartArray();
    keep_open.Close();
    CHECK(keep_open.log == std::vector<std::string>{"["});
}

TEST_CASE("writing after Close throws", "[json_writer]") {
    RecordingWriter writer;
    writer.Close();
    CHECK(writer.WriteState() == WriteState::Closed);
    CHECK_THROWS_WITH(writer.WriteStartObject(),
                      "Token StartObject in state Closed would result in an invalid JSON object. Path ''.");
}

TEST_CASE("tokens that would make invalid JSON throw", "[json_writer]") {
    RecordingWriter array;
    array.WriteStartArray();
    CHECK_THROWS_WITH(array.WritePropertyName("a"),
                      "Token PropertyName in state ArrayStart would result in an invalid JSON object. Path ''.");

    RecordingWriter object;
    object.WriteStartObject();
    CHECK_THROWS_WITH(object.WriteNull(),
                      "Token Null in state ObjectStart would result in an invalid JSON object. Path ''.");
    CHECK_THROWS_WITH(object.WriteStartArray(),
                      "Token StartArray in state ObjectStart would result in an invalid JSON object. Path ''.");
    object.WritePropertyName("a");
    CHECK_THROWS_WITH(object.WritePropertyName("b"),
                      "Token PropertyName in state Property would result in an invalid JSON object. Path 'b'.");

    // A property name may start the output, to write a fragment.
    RecordingWriter root;
    CHECK_NOTHROW(root.WritePropertyName("a"));
    CHECK(root.WriteState() == WriteState::Property);
}

TEST_CASE("ending what isn't open throws", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartArray();
    writer.WriteNull();
    writer.WriteEndArray();
    CHECK_THROWS_WITH(writer.WriteEndArray(), "No token to close. Path ''.");

    RecordingWriter wrong;
    wrong.WriteStartArray();
    CHECK_THROWS_WITH(wrong.WriteEndObject(), "No token to close. Path ''.");

    RecordingWriter nothing;
    CHECK_THROWS_WITH(nothing.WriteEnd(), "Unexpected type when writing end: None. Path ''.");
}

TEST_CASE("several root values may follow each other", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteNull();
    writer.WriteStartArray();
    writer.WriteEndArray();
    writer.WriteNull();
    CHECK(writer.log == std::vector<std::string>{"null", "[", "EndArray", "null"});
}

TEST_CASE("Top counts the open containers", "[json_writer]") {
    struct TopWriter : RecordingWriter {
        int top() const { return Top(); }
    } writer;
    CHECK(writer.top() == 0);
    writer.WriteStartArray();
    CHECK(writer.top() == 1);
    writer.WriteStartObject();
    CHECK(writer.top() == 2);
    writer.WriteEndObject();
    CHECK(writer.top() == 1);
}

TEST_CASE("ending a container type that isn't innermost closes from the outermost match", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartArray();
    writer.WriteStartObject();
    writer.WritePropertyName("a");
    writer.WriteStartArray();
    writer.WriteStartObject();
    writer.WriteEndArray();
    CHECK(writer.log == std::vector<std::string>{"[", "{", "name a", "[", "{", "EndObject", "EndArray", "EndObject",
                                                 "EndArray"});
    CHECK(writer.WriteState() == WriteState::Start);
}

TEST_CASE("after a nested container ends inside a constructor the state is Array", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartConstructor("Date");
    CHECK(writer.WriteState() == WriteState::Constructor);
    writer.WriteStartArray();
    writer.WriteEndArray();
    CHECK(writer.WriteState() == WriteState::Array);
    writer.WriteNull();
    writer.WriteEndConstructor();
    CHECK(writer.log == std::vector<std::string>{"new Date", "[", "EndArray", ",", "null", "EndConstructor"});
}

TEST_CASE("comments don't count as values", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartArray();
    writer.WriteComment("first");
    CHECK(writer.WriteState() == WriteState::Array);
    writer.WriteNull();
    writer.WriteComment(std::nullopt);
    writer.WriteNull();
    writer.WriteEndArray();
    // No separator before a comment.
    CHECK(writer.log == std::vector<std::string>{"[", "/*first*/", "null", "/**/", ",", "null", "EndArray"});

    RecordingWriter constructor;
    constructor.WriteStartConstructor("Date");
    constructor.WriteComment("x");
    constructor.WriteNull();
    // After a comment the constructor is no longer at its start, so a
    // separator is written.
    CHECK(constructor.log == std::vector<std::string>{"new Date", "/*x*/", ",", "null"});

    RecordingWriter closed;
    closed.Close();
    CHECK_THROWS_WITH(closed.WriteComment("x"),
                      "Token Comment in state Closed would result in an invalid JSON object. Path ''.");
}

TEST_CASE("a raw value counts as a value", "[json_writer]") {
    RecordingWriter writer;
    writer.WriteStartArray();
    writer.WriteRawValue("1");
    writer.WriteRawValue("2");
    writer.WriteRaw("/* anything */");
    CHECK(writer.WriteState() == WriteState::Array);
    CHECK(writer.Path() == "[1]");
    CHECK(writer.log == std::vector<std::string>{"[", "raw 1", ",", "raw 2"});

    RecordingWriter object;
    object.WriteStartObject();
    CHECK_THROWS_WITH(object.WriteRawValue("1"),
                      "Token Undefined in state ObjectStart would result in an invalid JSON object. Path ''.");
}

TEST_CASE("error messages name the writer's state", "[json_writer]") {
    RecordingWriter object;
    object.WriteStartObject();
    object.WritePropertyName("a");
    object.WriteNull();
    CHECK_THROWS_WITH(object.WriteNull(), "Token Null in state Object would result in an invalid JSON object. Path 'a'.");

    RecordingWriter array;
    array.WriteStartArray();
    array.WriteNull();
    CHECK_THROWS_WITH(array.WritePropertyName("a"),
                      "Token PropertyName in state Array would result in an invalid JSON object. Path '[0]'.");

    RecordingWriter constructor;
    constructor.WriteStartConstructor("Date");
    CHECK_THROWS_WITH(constructor.WritePropertyName("a"),
                      "Token PropertyName in state ConstructorStart would result in an invalid JSON object. Path ''.");
    constructor.WriteNull();
    CHECK_THROWS_WITH(constructor.WritePropertyName("a"),
                      "Token PropertyName in state Constructor would result in an invalid JSON object. Path '[0]'.");
}

TEST_CASE("the base class hooks write nothing", "[json_writer]") {
    struct BareWriter : JsonWriter {
        void Flush() override {}
    } writer;
    writer.Formatting(Formatting::Indented);
    writer.WriteStartObject();
    writer.WritePropertyName("a");
    writer.WriteStartArray();
    writer.WriteUndefined();
    writer.WriteNull();
    writer.WriteEndArray();
    writer.WriteEndObject();
    writer.Flush();
    CHECK(writer.WriteState() == WriteState::Start);
}

TEST_CASE("WriteValue picks the overload for each type", "[json_writer][write_value]") {
    RecordingWriter writer;
    writer.WriteStartArray();
    writer.WriteValue(true);
    writer.WriteValue('c');
    writer.WriteValue(static_cast<signed char>(-1));
    writer.WriteValue(static_cast<unsigned char>(200));
    writer.WriteValue(static_cast<short>(-300));
    writer.WriteValue(static_cast<unsigned short>(60000));
    writer.WriteValue(5);
    writer.WriteValue(5u);
    writer.WriteValue(-6L);
    writer.WriteValue(6UL);
    writer.WriteValue(-7LL);
    writer.WriteValue(18446744073709551615ULL);
    writer.WriteValue(1.5f);
    writer.WriteValue(2.5);
    writer.WriteValue("text");
    writer.WriteValue(std::string("owned"));
    writer.WriteValue(BigInteger::Parse("123456789012345678901234567890"));
    writer.WriteValue(std::vector<std::uint8_t>{1, 2, 3});
    writer.WriteEndArray();
    CHECK(writer.log == std::vector<std::string>{
                            "[", "true", ",", "char c", ",", "int -1", ",", "uint 200", ",", "int -300", ",",
                            "uint 60000", ",", "int 5", ",", "uint 5", ",", "int -6", ",", "uint 6", ",", "int -7",
                            ",", "uint 18446744073709551615", ",", "float 1.5", ",", "double 2.5", ",",
                            "string text", ",", "string owned", ",", "big 123456789012345678901234567890", ",",
                            "bytes 3", "EndArray"});
    CHECK(writer.Path() == "");
}

TEST_CASE("WriteValue writes null for an empty optional or a null pointer", "[json_writer][write_value]") {
    RecordingWriter writer;
    writer.WriteStartArray();
    writer.WriteValue(std::optional<int>());
    writer.WriteValue(std::optional<int>(3));
    writer.WriteValue(std::optional<std::string>());
    writer.WriteValue(static_cast<const char*>(nullptr));
    writer.WriteEndArray();
    CHECK(writer.log == std::vector<std::string>{"[", "null", ",", "int 3", ",", "null", ",", "null", "EndArray"});
}

TEST_CASE("each value counts toward the path", "[json_writer][write_value]") {
    RecordingWriter writer;
    writer.WriteStartArray();
    writer.WriteValue(1);
    CHECK(writer.Path() == "[0]");
    writer.WriteValue("x");
    CHECK(writer.Path() == "[1]");
    writer.WriteStartObject();
    CHECK_THROWS_WITH(writer.WriteValue(1),
                      "Token Integer in state ObjectStart would result in an invalid JSON object. Path '[2]'.");
}

TEST_CASE("WriteToken writes a token and its value", "[json_writer][write_token]") {
    RecordingWriter writer;
    writer.WriteToken(JsonToken::None, {});
    writer.WriteToken(JsonToken::StartArray, {});
    writer.WriteToken(JsonToken::StartConstructor, std::string("Date"));
    writer.WriteToken(JsonToken::EndConstructor, {});
    writer.WriteToken(JsonToken::StartObject, {});
    writer.WriteToken(JsonToken::PropertyName, std::string("a"));
    writer.WriteToken(JsonToken::Integer, std::int64_t{1});
    writer.WriteToken(JsonToken::PropertyName, std::string("b"));
    writer.WriteToken(JsonToken::Integer, std::uint64_t{2});
    writer.WriteToken(JsonToken::PropertyName, std::string("c"));
    writer.WriteToken(JsonToken::Integer, BigInteger::Parse("-99999999999999999999"));
    writer.WriteToken(JsonToken::EndObject, {});
    writer.WriteToken(JsonToken::Comment, std::string("note"));
    writer.WriteToken(JsonToken::Comment, {});
    writer.WriteToken(JsonToken::Float, 1.25);
    writer.WriteToken(JsonToken::Float, std::int64_t{3});
    writer.WriteToken(JsonToken::String, std::string("s"));
    writer.WriteToken(JsonToken::String, {});
    writer.WriteToken(JsonToken::Boolean, false);
    writer.WriteToken(JsonToken::Null, {});
    writer.WriteToken(JsonToken::Undefined, {});
    writer.WriteToken(JsonToken::Raw, std::string("[0]"));
    writer.WriteToken(JsonToken::Bytes, std::vector<std::uint8_t>{9});
    writer.WriteToken(JsonToken::EndArray, {});
    CHECK(writer.log == std::vector<std::string>{
                            "[", "new Date", "EndConstructor", ",", "{", "name a", "int 1", ",", "name b", "uint 2",
                            ",", "name c", "big -99999999999999999999", "EndObject", "/*note*/", "/**/", ",",
                            "double 1.25", ",", "double 3", ",", "string s", ",", "null", ",", "false", ",", "null",
                            ",", "undefined", ",", "raw [0]", ",", "bytes 1", "EndArray"});
}

TEST_CASE("WriteToken checks that the value fits the token", "[json_writer][write_token]") {
    RecordingWriter writer;
    CHECK_THROWS_AS(writer.WriteToken(JsonToken::PropertyName, {}), std::invalid_argument);
    CHECK_THROWS_AS(writer.WriteToken(JsonToken::StartConstructor, std::int64_t{1}), std::invalid_argument);
    CHECK_THROWS_AS(writer.WriteToken(JsonToken::Integer, std::string("1")), std::invalid_argument);
    CHECK_THROWS_AS(writer.WriteToken(JsonToken::Float, std::string("1")), std::invalid_argument);
    CHECK_THROWS_AS(writer.WriteToken(JsonToken::Boolean, {}), std::invalid_argument);
    CHECK_THROWS_AS(writer.WriteToken(JsonToken::Bytes, {}), std::invalid_argument);
    CHECK_THROWS_AS(writer.WriteToken(JsonToken::Date, {}), std::invalid_argument);
    CHECK_THROWS_AS(writer.WriteToken(static_cast<JsonToken>(99), {}), std::invalid_argument);
}

TEST_CASE("WriteToken copies a reader's current token with its children", "[json_writer][write_token]") {
    JsonTextReader reader(R"({"a":[1,{"b":null}],"c":"d"})");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    REQUIRE(reader.Read()); // the array
    RecordingWriter writer;
    writer.WriteToken(reader);
    CHECK(writer.log == std::vector<std::string>{"[", "int 1", ",", "{", "name b", "null", "EndObject", "EndArray"});
    // The reader is left on the array's end.
    CHECK(reader.TokenType() == JsonToken::EndArray);
    CHECK(reader.Path() == "a");
}

TEST_CASE("WriteToken from a reader before its first Read copies the whole document", "[json_writer][write_token]") {
    JsonTextReader reader(R"({"a":[true]})");
    RecordingWriter writer;
    writer.WriteToken(reader);
    CHECK(writer.log == std::vector<std::string>{"{", "name a", "[", "true", "EndArray", "EndObject"});
}

TEST_CASE("WriteToken without children copies one token", "[json_writer][write_token]") {
    JsonTextReader reader(R"([1,2])");
    REQUIRE(reader.Read());
    RecordingWriter writer;
    writer.WriteToken(reader, false);
    CHECK(writer.log == std::vector<std::string>{"["});
    CHECK(reader.TokenType() == JsonToken::StartArray);

    // A property name is copied alone; its value is the next token.
    JsonTextReader object(R"({"a":{"b":1},"c":2})");
    REQUIRE(object.Read());
    REQUIRE(object.Read());
    RecordingWriter property;
    property.WriteStartObject();
    property.WriteToken(object);
    CHECK(property.log == std::vector<std::string>{"{", "name a"});
    CHECK(object.TokenType() == JsonToken::PropertyName);
}

TEST_CASE("WriteToken from a reader that ends early throws", "[json_writer][write_token]") {
    struct ShortReader : JsonReader {
        int count = 0;
        bool Read() override {
            if (count++ == 0) {
                SetToken(JsonToken::StartArray);
                return true;
            }
            return false;
        }
    } reader;
    RecordingWriter writer;
    CHECK_THROWS_WITH(writer.WriteToken(reader), "Unexpected end when reading token. Path ''.");
}

TEST_CASE("optional floating-point values", "[json_writer][write_value]") {
    RecordingWriter writer;
    writer.WriteStartArray();
    writer.WriteValue(std::optional<double>(2.5));
    writer.WriteValue(std::optional<double>());
    writer.WriteValue(std::optional<float>(1.5f));
    writer.WriteValue(std::optional<float>());
    writer.WriteEndArray();
    CHECK(writer.log == std::vector<std::string>{"[", "double 2.5", ",", "null", ",", "float 1.5", ",", "null",
                                                 "EndArray"});
}

TEST_CASE("ContainerPath names the container being written", "[json_writer]") {
    RecordingWriter writer;
    CHECK(writer.ContainerPath() == "");
    writer.WriteStartObject();
    CHECK(writer.ContainerPath() == "");
    writer.WritePropertyName("a");
    CHECK(writer.Path() == "a");
    CHECK(writer.ContainerPath() == "");
    writer.WriteStartObject();
    writer.WritePropertyName("b");
    writer.WriteStartArray();
    writer.WriteValue(1);
    writer.WriteValue(2);
    CHECK(writer.Path() == "a.b[1]");
    CHECK(writer.ContainerPath() == "a.b");
}
