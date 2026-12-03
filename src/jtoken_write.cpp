// Writing nodes to a JsonWriter.
#include <reflect_json/core/detail/float_format.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include "base64.hpp"

#include <string>
#include <variant>

namespace reflect_json {

std::string JToken::ToString(reflect_json::Formatting formatting) const {
    std::string out;
    JsonTextWriter writer(out);
    writer.Formatting(formatting);
    WriteTo(writer);
    writer.Close();
    return out;
}

void JValue::WriteTo(JsonWriter& writer) const {
    switch (type_) {
    case JTokenType::Null:
        writer.WriteNull();
        return;
    case JTokenType::Undefined:
        writer.WriteUndefined();
        return;
    case JTokenType::Comment:
        writer.WriteComment(std::string_view(std::get<std::string>(value_)));
        return;
    case JTokenType::Raw:
        writer.WriteRawValue(std::get<std::string>(value_));
        return;
    default:
        break;
    }
    std::visit(
        [&](const auto& held) {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, std::monostate>) {
                writer.WriteNull();
            } else if constexpr (std::same_as<H, std::string>) {
                writer.WriteValue(std::string_view(held));
            } else if constexpr (std::same_as<H, std::vector<std::uint8_t>>) {
                writer.WriteValue(std::span<const std::uint8_t>(held));
            } else {
                writer.WriteValue(held);
            }
        },
        value_);
}

std::string JValue::ToString() const {
    return std::visit(
        [](const auto& held) -> std::string {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, std::monostate>) {
                return {};
            } else if constexpr (std::same_as<H, bool>) {
                return held ? "True" : "False";
            } else if constexpr (std::same_as<H, std::int64_t> || std::same_as<H, std::uint64_t>) {
                return std::to_string(held);
            } else if constexpr (std::same_as<H, BigInteger> || std::same_as<H, Decimal> ||
                                 std::same_as<H, DateTime>) {
                return held.ToString();
            } else if constexpr (std::same_as<H, double>) {
                return detail::format_double(held, false);
            } else if constexpr (std::same_as<H, std::string>) {
                return held;
            } else {
                std::string text;
                detail::encode_base64(held, text);
                return text;
            }
        },
        value_);
}

void JProperty::WriteTo(JsonWriter& writer) const {
    writer.WritePropertyName(name_);
    Value().WriteTo(writer);
}

void JConstructor::WriteTo(JsonWriter& writer) const {
    writer.WriteStartConstructor(name_);
    for (const JToken& argument : *this) {
        argument.WriteTo(writer);
    }
    writer.WriteEndConstructor();
}

void JArray::WriteTo(JsonWriter& writer) const {
    writer.WriteStartArray();
    for (const JToken& item : *this) {
        item.WriteTo(writer);
    }
    writer.WriteEndArray();
}

void JObject::WriteTo(JsonWriter& writer) const {
    writer.WriteStartObject();
    for (const JProperty& property : Properties()) {
        property.WriteTo(writer);
    }
    writer.WriteEndObject();
}

} // namespace reflect_json
