#include <reflect_json/dom/jtoken_reader.hpp>

#include <string>
#include <utility>

namespace reflect_json {

JTokenReader::JTokenReader(const JToken& token) : JTokenReader(token, token.Path()) {}

JTokenReader::JTokenReader(const JToken& token, std::string initialPath)
    : root_(&token), initial_path_(std::move(initialPath)) {}

bool JTokenReader::Read() {
    if (!started_) {
        started_ = true;
        enter(*root_);
        return true;
    }
    while (!frames_.empty()) {
        frame& top = frames_.back();
        const JContainer& container = *top.container;
        if (top.next < container.Count()) {
            enter(container.begin()[static_cast<std::ptrdiff_t>(top.next++)]);
            return true;
        }
        frames_.pop_back();
        // A property has no end token.
        if (container.Type() != JTokenType::Property) {
            current_ = &container;
            SetToken(container.Type() == JTokenType::Object  ? JsonToken::EndObject
                     : container.Type() == JTokenType::Array ? JsonToken::EndArray
                                                             : JsonToken::EndConstructor);
            return true;
        }
    }
    current_ = nullptr;
    SetToken(JsonToken::None);
    return false;
}

void JTokenReader::enter(const JToken& token) {
    current_ = &token;
    const auto value = [&]() -> const JValueData& { return static_cast<const JValue&>(token).Value(); };
    const auto container = [&] { frames_.push_back({static_cast<const JContainer*>(&token), 0}); };
    switch (token.Type()) {
    case JTokenType::Object:
        container();
        SetToken(JsonToken::StartObject);
        break;
    case JTokenType::Array:
        container();
        SetToken(JsonToken::StartArray);
        break;
    case JTokenType::Constructor:
        container();
        SetToken(JsonToken::StartConstructor, static_cast<const JConstructor&>(token).Name());
        break;
    case JTokenType::Property:
        container();
        SetToken(JsonToken::PropertyName, static_cast<const JProperty&>(token).Name());
        break;
    case JTokenType::Comment:
        SetToken(JsonToken::Comment, value());
        break;
    case JTokenType::Integer:
        SetToken(JsonToken::Integer, value());
        break;
    case JTokenType::Float:
        SetToken(JsonToken::Float, value());
        break;
    case JTokenType::Boolean:
        SetToken(JsonToken::Boolean, value());
        break;
    case JTokenType::Null:
        SetToken(JsonToken::Null);
        break;
    case JTokenType::Undefined:
        SetToken(JsonToken::Undefined);
        break;
    case JTokenType::Raw:
        SetToken(JsonToken::Raw, value());
        break;
    case JTokenType::Date:
        SetToken(JsonToken::Date, value());
        break;
    case JTokenType::Bytes:
        SetToken(JsonToken::Bytes, value());
        break;
    default:
        SetToken(JsonToken::String, value());
        break;
    }
}

std::string JTokenReader::Path() const {
    std::string path = JsonReader::Path();
    if (initial_path_.empty()) {
        return path;
    }
    if (path.empty()) {
        return initial_path_;
    }
    return initial_path_ + (path.front() == '[' ? "" : ".") + path;
}

} // namespace reflect_json
