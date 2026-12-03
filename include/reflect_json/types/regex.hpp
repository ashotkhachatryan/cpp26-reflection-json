// A regular expression's pattern and options.
#pragma once

#include <reflect_json/serialization/serializer.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace reflect_json {

/// Options of a regular expression, as flags.
enum class RegexOptions {
    None = 0,
    IgnoreCase = 1,      ///< `i`
    Multiline = 2,       ///< `m`: `^` and `$` match at lines too.
    ExplicitCapture = 4, ///< `x`
    Singleline = 16,     ///< `s`: `.` matches a line feed too.
};

[[nodiscard]] constexpr RegexOptions operator|(RegexOptions a, RegexOptions b) noexcept {
    return static_cast<RegexOptions>(static_cast<int>(a) | static_cast<int>(b));
}

struct Regex;

/// Writes a Regex as `{"Pattern":"a+","Options":1}`; reads that, or
/// `"/a+/i"`.
class RegexConverter : public JsonConverter<Regex> {
public:
    void WriteJson(JsonWriter& writer, const Regex& value, const JsonSerializer& serializer) const override;
    Regex ReadJson(JsonReader& reader, const Regex* existingValue, const JsonSerializer& serializer) const override;
};

/// A regular expression's pattern and options, for the caller to compile
/// with a library of its choice.
struct [[=JsonConverterAttribute<RegexConverter>{}]] Regex {
    std::string Pattern;
    RegexOptions Options = RegexOptions::None;

    friend bool operator==(const Regex&, const Regex&) = default;
};

inline void RegexConverter::WriteJson(JsonWriter& writer, const Regex& value, const JsonSerializer& serializer) const {
    writer.WriteStartObject();
    writer.WritePropertyName("Pattern");
    writer.WriteValue(std::string_view(value.Pattern));
    writer.WritePropertyName("Options");
    serializer.Serialize(writer, value.Options);
    writer.WriteEndObject();
}

inline Regex RegexConverter::ReadJson(JsonReader& reader, const Regex*, const JsonSerializer& serializer) const {
    if (const auto* text = std::get_if<std::string>(&reader.Value()); reader.TokenType() == JsonToken::String) {
        const std::size_t end = text->rfind('/');
        if (!text->starts_with('/') || end == 0) {
            detail::throw_serialization_error(reader, "Regex pattern must be enclosed by slashes.");
        }
        Regex result{text->substr(1, end - 1)};
        for (const char c : std::string_view(*text).substr(end + 1)) {
            switch (c) {
            case 'i': result.Options = result.Options | RegexOptions::IgnoreCase; break;
            case 'm': result.Options = result.Options | RegexOptions::Multiline; break;
            case 's': result.Options = result.Options | RegexOptions::Singleline; break;
            case 'x': result.Options = result.Options | RegexOptions::ExplicitCapture; break;
            default: break; // an option that doesn't matter here
            }
        }
        return result;
    }
    if (reader.TokenType() != JsonToken::StartObject) {
        detail::throw_serialization_error(reader, "Unexpected token when reading Regex.");
    }
    std::optional<std::string> pattern;
    RegexOptions options = RegexOptions::None;
    while (reader.Read()) {
        if (reader.TokenType() == JsonToken::PropertyName) {
            const std::string name = std::get<std::string>(reader.Value());
            if (detail::equals_ignoring_ascii_case(name, "Pattern")) {
                pattern = reader.ReadAsString();
            } else if (!reader.Read()) {
                break;
            } else if (detail::equals_ignoring_ascii_case(name, "Options")) {
                options = serializer.Deserialize<RegexOptions>(reader);
            } else {
                reader.Skip();
            }
        } else if (reader.TokenType() == JsonToken::EndObject) {
            if (!pattern) {
                detail::throw_serialization_error(reader, "Error deserializing Regex. No pattern found.");
            }
            return {*std::move(pattern), options};
        }
    }
    detail::throw_serialization_error(reader, "Unexpected end when reading Regex.");
}

} // namespace reflect_json
