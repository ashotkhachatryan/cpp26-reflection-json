#include <reflect_json/dom/jtoken_writer.hpp>

#include <string>
#include <utility>
#include <vector>

namespace reflect_json {

std::unique_ptr<JToken> JTokenWriter::TakeToken() noexcept {
    if (owned_ != nullptr) {
        token_ = nullptr;
        parent_ = nullptr;
        current_ = nullptr;
    }
    return std::move(owned_);
}

JToken& JTokenWriter::add(std::unique_ptr<JToken> item) {
    JToken& added = *item;
    if (parent_ == nullptr) {
        owned_ = std::move(item);
        token_ = owned_.get();
    } else if (parent_->Type() == JTokenType::Property) {
        static_cast<JProperty&>(*parent_).Value(std::move(item));
        parent_ = parent_->Parent();
    } else {
        parent_->Add(std::move(item));
    }
    current_ = &added;
    return added;
}

void JTokenWriter::add_container(std::unique_ptr<JContainer> container) {
    parent_ = &static_cast<JContainer&>(add(std::move(container)));
}

void JTokenWriter::add_value(JValue value) { add(std::make_unique<JValue>(std::move(value))); }

void JTokenWriter::WriteStartObject() {
    JsonWriter::WriteStartObject();
    add_container(std::make_unique<JObject>());
}

void JTokenWriter::WriteStartArray() {
    JsonWriter::WriteStartArray();
    add_container(std::make_unique<JArray>());
}

void JTokenWriter::WriteStartConstructor(std::string_view name) {
    auto constructor = std::make_unique<JConstructor>(std::string(name));
    JsonWriter::WriteStartConstructor(name);
    add_container(std::move(constructor));
}

void JTokenWriter::WritePropertyName(std::string_view name) {
    JsonWriter::WritePropertyName(name);
    auto& object = static_cast<JObject&>(*parent_);
    JProperty* property = object.Property(name);
    if (property == nullptr) {
        object.Add(JProperty(std::string(name)));
        property = static_cast<JProperty*>(object.Last());
    }
    parent_ = property;
    current_ = property;
}

void JTokenWriter::WriteEnd(JsonToken) {
    current_ = parent_;
    parent_ = parent_->Parent();
    if (parent_ != nullptr && parent_->Type() == JTokenType::Property) {
        parent_ = parent_->Parent();
    }
}

void JTokenWriter::WriteNull() {
    JsonWriter::WriteNull();
    add_value(JValue());
}

void JTokenWriter::WriteUndefined() {
    JsonWriter::WriteUndefined();
    add_value(JValue::CreateUndefined());
}

void JTokenWriter::WriteComment(std::optional<std::string_view> text) {
    JsonWriter::WriteComment(text);
    if (parent_ == nullptr ? token_ == nullptr : parent_->Type() != JTokenType::Object && parent_->Type() != JTokenType::Property) {
        add_value(JValue::CreateComment(std::string(text.value_or(""))));
    }
}

void JTokenWriter::WriteRaw(std::string_view json) {
    JsonWriter::WriteRaw(json);
    add(std::make_unique<JRaw>(std::string(json)));
}

void JTokenWriter::WriteRawValue(std::string_view json) {
    InternalWriteValue(JsonToken::Undefined);
    add(std::make_unique<JRaw>(std::string(json)));
}

void JTokenWriter::WriteValue(bool value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(char value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(std::int64_t value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(std::uint64_t value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(float value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(double value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(std::string_view value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(const DateTime& value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(const Decimal& value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(const BigInteger& value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(value));
}

void JTokenWriter::WriteValue(std::span<const std::uint8_t> value) {
    JsonWriter::WriteValue(value);
    add_value(JValue(std::vector<std::uint8_t>(value.begin(), value.end())));
}

} // namespace reflect_json
