// Loading nodes from a JsonReader.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace reflect_json {

namespace detail {

class token_loader {
public:
    token_loader(JsonReader& reader, const JsonLoadSettings& settings) : reader_(reader), settings_(settings) {}

    [[noreturn]] void fail(std::string_view message) const {
        std::optional<LineInfo> line;
        if (reader_.HasLineInfo()) {
            line = LineInfo{reader_.LineNumber(), reader_.LinePosition()};
        }
        throw JsonReaderException::Create(message, reader_.Path(), line);
    }

    /// Records where the reader is on `token`, if the settings ask for it.
    void set_line_info(JToken& token) const {
        if (settings_.LineInfoHandling == LineInfoHandling::Load && reader_.HasLineInfo()) {
            token.line_number_ = reader_.LineNumber();
            token.line_position_ = reader_.LinePosition();
        }
    }

    /// A value node for the reader's current primitive token.
    [[nodiscard]] std::unique_ptr<JValue> value() const {
        std::unique_ptr<JValue> result;
        const TokenValue& data = reader_.Value();
        switch (reader_.TokenType()) {
        case JsonToken::Null:
            result = std::make_unique<JValue>();
            break;
        case JsonToken::Undefined:
            result = std::make_unique<JValue>(JValue::CreateUndefined());
            break;
        case JsonToken::Comment:
            result = std::make_unique<JValue>(JValue::CreateComment(std::get<std::string>(data)));
            break;
        case JsonToken::Boolean:
            result = std::make_unique<JValue>(std::get<bool>(data));
            break;
        case JsonToken::Integer:
            result = std::make_unique<JValue>(JValue(JTokenType::Integer, to_value_data(data)));
            break;
        case JsonToken::Float:
            result = std::make_unique<JValue>(JValue(JTokenType::Float, to_value_data(data)));
            break;
        case JsonToken::Bytes:
            result = std::make_unique<JValue>(std::get<std::vector<std::uint8_t>>(data));
            break;
        case JsonToken::Date:
            if (const auto* date = std::get_if<DateTime>(&data)) {
                result = std::make_unique<JValue>(*date);
                break;
            }
            [[fallthrough]];
        default:
            result = std::make_unique<JValue>(JValue(JTokenType::String, to_value_data(data)));
            break;
        }
        set_line_info(*result);
        return result;
    }

    /// Reads the content of `root`, whose start token the reader is on,
    /// up to and including its end token.
    void load_content(JContainer& root) {
        const int start_depth = reader_.Depth();
        const std::string_view name = root.class_name();
        if (!reader_.Read()) {
            fail("Error reading " + std::string(name) + " from JsonReader.");
        }
        JContainer* parent = &root;
        bool ended = false;
        do {
            ended = step(root, parent);
        } while (!ended && reader_.Read());
        if (!ended || reader_.Depth() > start_depth) {
            fail("Unexpected end of content while loading " + std::string(name) + ".");
        }
    }

    /// Loads whatever the reader is on, for JToken::Load.
    [[nodiscard]] std::unique_ptr<JToken> load_token() {
        switch (reader_.TokenType()) {
        case JsonToken::StartObject: {
            auto object = std::make_unique<JObject>();
            set_line_info(*object);
            load_content(*object);
            return object;
        }
        case JsonToken::StartArray: {
            auto array = std::make_unique<JArray>();
            set_line_info(*array);
            load_content(*array);
            return array;
        }
        case JsonToken::StartConstructor: {
            auto constructor = std::make_unique<JConstructor>(std::get<std::string>(reader_.Value()));
            set_line_info(*constructor);
            load_content(*constructor);
            return constructor;
        }
        case JsonToken::String:
        case JsonToken::Integer:
        case JsonToken::Float:
        case JsonToken::Date:
        case JsonToken::Boolean:
        case JsonToken::Bytes:
        case JsonToken::Comment:
        case JsonToken::Null:
        case JsonToken::Undefined:
            return value();
        default:
            fail("Error reading JToken from JsonReader. Unexpected token: " +
                 reflect_json::ToString(reader_.TokenType()));
        }
    }

    /// Moves past comments that loading skips (all of them when `all`).
    /// Returns false at the end.
    bool skip_comments(bool all) {
        while (reader_.TokenType() == JsonToken::Comment &&
               (all || settings_.CommentHandling == CommentHandling::Ignore)) {
            if (!reader_.Read()) {
                return false;
            }
        }
        return true;
    }

    JsonReader& reader() noexcept { return reader_; }

private:
    static JValueData to_value_data(const TokenValue& data) {
        return std::visit(
            [](const auto& held) -> JValueData {
                using H = std::decay_t<decltype(held)>;
                if constexpr (std::is_constructible_v<JValueData, H>) {
                    return held;
                } else {
                    return std::monostate{};
                }
            },
            data);
    }

    /// Adds `child` where `parent` takes values: as the value of a
    /// property (and then continues in the property's object), or as an
    /// item of an array.
    void add(JContainer*& parent, std::unique_ptr<JToken> child, bool descend) {
        JToken* added = child.get();
        if (parent->Type() == JTokenType::Property) {
            auto* property = static_cast<JProperty*>(parent);
            property->replace_child(0, std::move(child));
            parent = property->Parent();
        } else {
            parent->insert_child(parent->Count(), std::move(child));
        }
        if (descend) {
            parent = static_cast<JContainer*>(added);
        }
    }

    /// Handles the reader's current token. Returns true at the end of root.
    bool step(JContainer& root, JContainer*& parent) {
        switch (reader_.TokenType()) {
        case JsonToken::StartArray: {
            auto array = std::make_unique<JArray>();
            set_line_info(*array);
            add(parent, std::move(array), true);
            return false;
        }
        case JsonToken::StartObject: {
            auto object = std::make_unique<JObject>();
            set_line_info(*object);
            add(parent, std::move(object), true);
            return false;
        }
        case JsonToken::StartConstructor: {
            auto constructor = std::make_unique<JConstructor>(std::get<std::string>(reader_.Value()));
            set_line_info(*constructor);
            add(parent, std::move(constructor), true);
            return false;
        }
        case JsonToken::EndArray:
        case JsonToken::EndConstructor:
        case JsonToken::EndObject: {
            if (parent == &root) {
                return true;
            }
            parent = parent->Parent();
            if (parent->Type() == JTokenType::Property) {
                parent = parent->Parent();
            }
            return false;
        }
        case JsonToken::PropertyName:
            read_property(parent);
            return false;
        case JsonToken::Comment:
            // Comments are kept where a value may go, but not in an object
            // or between a property name and its value.
            if (settings_.CommentHandling == CommentHandling::Load && (parent->Type() == JTokenType::Array || parent->Type() == JTokenType::Constructor)) {
                add(parent, value(), false);
            }
            return false;
        default:
            add(parent, value(), false);
            return false;
        }
    }

    void read_property(JContainer*& parent) {
        auto& object = static_cast<JObject&>(*parent);
        const std::string name = std::get<std::string>(reader_.Value());
        JProperty* existing = object.Property(name);
        if (existing != nullptr) {
            if (settings_.DuplicatePropertyNameHandling == DuplicatePropertyNameHandling::Ignore) {
                reader_.Skip();
                return;
            }
            if (settings_.DuplicatePropertyNameHandling == DuplicatePropertyNameHandling::Error) {
                fail("Property with the name '" + name + "' already exists in the current JSON object.");
            }
        }
        auto property = std::make_unique<JProperty>(name);
        set_line_info(*property);
        JProperty* added = property.get();
        if (existing == nullptr) {
            object.insert_child(object.Count(), std::move(property));
        } else {
            object.replace_child(object.index_of(*existing), std::move(property));
        }
        parent = added;
    }

    JsonReader& reader_;
    const JsonLoadSettings& settings_;
};

} // namespace detail

namespace {

/// Reads to the first token if the reader hasn't started, skipping
/// comments that loading ignores, or every comment when `all`. Returns
/// false if there is no content.
bool move_to_content(detail::token_loader& loader, bool all) {
    JsonReader& reader = loader.reader();
    if (reader.TokenType() == JsonToken::None && !reader.Read()) {
        return false;
    }
    return loader.skip_comments(all);
}

/// Reads whatever follows the value, which the reader rejects unless it
/// is a comment.
void finish(JsonReader& reader) {
    while (reader.Read()) {
    }
}

} // namespace

std::unique_ptr<JToken> JToken::Load(JsonReader& reader, const JsonLoadSettings& settings) {
    detail::token_loader loader(reader, settings);
    if (!move_to_content(loader, false)) {
        loader.fail("Error reading JToken from JsonReader.");
    }
    return loader.load_token();
}

std::unique_ptr<JToken> JToken::Parse(std::string_view json, const JsonLoadSettings& settings) {
    JsonTextReader reader(json);
    reader.StrictMode(settings.StrictMode);
    auto token = Load(reader, settings);
    finish(reader);
    return token;
}

JObject JObject::Load(JsonReader& reader, const JsonLoadSettings& settings) {
    detail::token_loader loader(reader, settings);
    if (!move_to_content(loader, true)) {
        loader.fail("Error reading JObject from JsonReader.");
    }
    if (reader.TokenType() != JsonToken::StartObject) {
        loader.fail("Error reading JObject from JsonReader. Current JsonReader item is not an object: " +
                    reflect_json::ToString(reader.TokenType()));
    }
    JObject object;
    loader.set_line_info(object);
    loader.load_content(object);
    return object;
}

JObject JObject::Parse(std::string_view json, const JsonLoadSettings& settings) {
    JsonTextReader reader(json);
    reader.StrictMode(settings.StrictMode);
    JObject object = Load(reader, settings);
    finish(reader);
    return object;
}

JArray JArray::Load(JsonReader& reader, const JsonLoadSettings& settings) {
    detail::token_loader loader(reader, settings);
    if (!move_to_content(loader, true)) {
        loader.fail("Error reading JArray from JsonReader.");
    }
    if (reader.TokenType() != JsonToken::StartArray) {
        loader.fail("Error reading JArray from JsonReader. Current JsonReader item is not an array: " +
                    reflect_json::ToString(reader.TokenType()));
    }
    JArray array;
    loader.set_line_info(array);
    loader.load_content(array);
    return array;
}

JArray JArray::Parse(std::string_view json, const JsonLoadSettings& settings) {
    JsonTextReader reader(json);
    reader.StrictMode(settings.StrictMode);
    JArray array = Load(reader, settings);
    finish(reader);
    return array;
}

JConstructor JConstructor::Load(JsonReader& reader, const JsonLoadSettings& settings) {
    detail::token_loader loader(reader, settings);
    if (!move_to_content(loader, true)) {
        loader.fail("Error reading JConstructor from JsonReader.");
    }
    if (reader.TokenType() != JsonToken::StartConstructor) {
        loader.fail("Error reading JConstructor from JsonReader. Current JsonReader item is not a constructor: " +
                    reflect_json::ToString(reader.TokenType()));
    }
    JConstructor constructor(std::get<std::string>(reader.Value()));
    loader.set_line_info(constructor);
    loader.load_content(constructor);
    return constructor;
}

} // namespace reflect_json
