// The kinds of token a JsonReader produces and a JsonWriter accepts.
#pragma once

#include <format>
#include <string>
#include <string_view>

namespace reflect_json {

/// The type of the token a JsonReader is positioned on.
///
/// The names and numbers match Newtonsoft.Json's `JsonToken`.
enum class JsonToken : int {
    None = 0,             ///< No token has been read yet.
    StartObject = 1,      ///< `{`
    StartArray = 2,       ///< `[`
    StartConstructor = 3, ///< `new Name(`, a lenient-mode extension.
    PropertyName = 4,     ///< An object property name.
    Comment = 5,          ///< A `//` or `/* */` comment.
    Raw = 6,              ///< Raw JSON text, written as it is.
    Integer = 7,          ///< An integer number.
    Float = 8,            ///< A number with a fraction or exponent, or NaN or Infinity.
    String = 9,           ///< A string.
    Boolean = 10,         ///< `true` or `false`.
    Null = 11,            ///< `null`
    Undefined = 12,       ///< `undefined`, a lenient-mode extension.
    EndObject = 13,       ///< `}`
    EndArray = 14,        ///< `]`
    EndConstructor = 15,  ///< The `)` that closes a constructor.
    Date = 16,            ///< A date and time.
    Bytes = 17,           ///< Binary data.
};

/// The enumerator's name, such as `"StartObject"`. A value outside the enum
/// gives its number, as .NET's `Enum.ToString()` does.
[[nodiscard]] constexpr std::string ToString(JsonToken token) {
    switch (token) {
    case JsonToken::None: return "None";
    case JsonToken::StartObject: return "StartObject";
    case JsonToken::StartArray: return "StartArray";
    case JsonToken::StartConstructor: return "StartConstructor";
    case JsonToken::PropertyName: return "PropertyName";
    case JsonToken::Comment: return "Comment";
    case JsonToken::Raw: return "Raw";
    case JsonToken::Integer: return "Integer";
    case JsonToken::Float: return "Float";
    case JsonToken::String: return "String";
    case JsonToken::Boolean: return "Boolean";
    case JsonToken::Null: return "Null";
    case JsonToken::Undefined: return "Undefined";
    case JsonToken::EndObject: return "EndObject";
    case JsonToken::EndArray: return "EndArray";
    case JsonToken::EndConstructor: return "EndConstructor";
    case JsonToken::Date: return "Date";
    case JsonToken::Bytes: return "Bytes";
    }
    return std::to_string(static_cast<int>(token));
}

namespace detail {

/// `StartObject`, `StartArray` or `StartConstructor`.
[[nodiscard]] constexpr bool is_start_token(JsonToken token) noexcept {
    return token == JsonToken::StartObject || token == JsonToken::StartArray ||
           token == JsonToken::StartConstructor;
}

/// `EndObject`, `EndArray` or `EndConstructor`.
[[nodiscard]] constexpr bool is_end_token(JsonToken token) noexcept {
    return token == JsonToken::EndObject || token == JsonToken::EndArray ||
           token == JsonToken::EndConstructor;
}

/// A token that is a complete value on its own: a number, string, boolean,
/// null, undefined, date or bytes.
[[nodiscard]] constexpr bool is_primitive_token(JsonToken token) noexcept {
    switch (token) {
    case JsonToken::Integer:
    case JsonToken::Float:
    case JsonToken::String:
    case JsonToken::Boolean:
    case JsonToken::Undefined:
    case JsonToken::Null:
    case JsonToken::Date:
    case JsonToken::Bytes: return true;
    default: return false;
    }
}

} // namespace detail

} // namespace reflect_json

/// Formats a JsonToken by name, so `std::format("{}", token)` works in messages.
template <>
struct std::formatter<reflect_json::JsonToken> : std::formatter<std::string_view> {
    auto format(reflect_json::JsonToken token, std::format_context& context) const {
        return std::formatter<std::string_view>::format(reflect_json::ToString(token), context);
    }
};
