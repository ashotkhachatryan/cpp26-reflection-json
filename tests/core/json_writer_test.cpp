// M2.1: the abstract JsonWriter (state, path and structure).
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_writer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <optional>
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
    CHECK(writer.log == std::vector<std::string>{"[", "null", ",", "null", "EndArray"});

    RecordingWriter constructor;
    constructor.WriteStartConstructor("Date");
    constructor.WriteComment("x");
    constructor.WriteNull();
    // After a comment the constructor is no longer at its start, so a
    // separator is written.
    CHECK(constructor.log == std::vector<std::string>{"new Date", ",", "null"});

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
    CHECK(writer.log == std::vector<std::string>{"[", ","});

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
