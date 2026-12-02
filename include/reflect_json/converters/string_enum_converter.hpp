// StringEnumConverter: enums as their names.
#pragma once

#include <reflect_json/serialization/enum_names.hpp>
#include <reflect_json/serialization/naming_strategy.hpp>
#include <reflect_json/serialization/serializer.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <vector>

namespace reflect_json {

/// Writes enums as their names, and reads them from names or numbers.
///
/// A name is the enumerator's EnumMember Value or its identifier, renamed
/// by the naming strategy if there is one (an EnumMember Value only when
/// the strategy overrides specified names). A Flags enum is written as its
/// flags' names separated by ", ". A value without a name is written as its
/// number, or is an error when AllowIntegerValues is off.
///
/// Reading accepts the names (exactly, then ignoring ASCII case), the
/// identifiers, comma-separated names, and numbers unless
/// AllowIntegerValues is off.
///
/// It converts enums and optional enums. Put it in the settings' Converters
/// for every enum, or attach it to an enum, a member, or a container
/// member's items:
///
///     enum class [[=JsonConverterAttribute<StringEnumConverter>{}]] Color { Red, Green };
///     [[=JsonConverterAttribute<StringEnumConverter, CamelCaseNamingStrategy{}, false>{}]] Size size;
class StringEnumConverter : public JsonConverter<> {
public:
    /// Names as they are; integers allowed.
    StringEnumConverter() = default;

    /// Names as they are.
    explicit StringEnumConverter(bool allowIntegerValues) : allow_integer_values_(allowIntegerValues) {}

    /// Names renamed by `namingStrategy`.
    template <typename Case>
    explicit StringEnumConverter(basic_naming_strategy<Case> namingStrategy, bool allowIntegerValues = true)
        : allow_integer_values_(allowIntegerValues) {
        NamingStrategy(namingStrategy);
    }

    /// Whether numbers are read, and values without a name written as
    /// numbers. The default is true.
    [[nodiscard]] bool AllowIntegerValues() const noexcept { return allow_integer_values_; }
    void AllowIntegerValues(bool value) noexcept { allow_integer_values_ = value; }

    /// Renames enum names with `namingStrategy`.
    template <typename Case>
    void NamingStrategy(basic_naming_strategy<Case> namingStrategy) {
        rename_ = [namingStrategy](std::string_view name, bool specified) {
            return namingStrategy.GetPropertyName(name, specified);
        };
    }

    /// True for enums and optional enums. (A type counts once a serializer
    /// has met it, which it does before asking.)
    [[nodiscard]] bool CanConvert(const std::type_info& objectType) const override {
        return detail::enum_registry::find(objectType) != nullptr;
    }

    template <typename T>
        requires detail::enum_like<T>::value
    void WriteJson(JsonWriter& writer, const T& value, const JsonSerializer& serializer) const {
        write(writer, &value, detail::enum_access_of<T>(), serializer);
    }

    template <typename T>
        requires detail::enum_like<T>::value
    T ReadJson(JsonReader& reader, const T* existingValue, const JsonSerializer& serializer) const {
        T result = existingValue != nullptr ? *existingValue : T{};
        read(reader, &result, detail::enum_access_of<T>(), serializer);
        return result;
    }

    void write_untyped(JsonWriter& writer, const void* value, const std::type_info& objectType,
                       const JsonSerializer& serializer) const override {
        write(writer, value, access_for(objectType), serializer);
    }

    void read_untyped(JsonReader& reader, void* value, bool, const std::type_info& objectType,
                      const JsonSerializer& serializer) const override {
        read(reader, value, access_for(objectType), serializer);
    }

private:
    static const detail::enum_access& access_for(const std::type_info& objectType) {
        const detail::enum_access* access = detail::enum_registry::find(objectType);
        if (access == nullptr) {
            throw JsonSerializationException::Create(
                std::string("StringEnumConverter can't convert type ") + objectType.name() + ".", "", std::nullopt);
        }
        return *access;
    }

    /// The names to use for an enum: renamed, or the enum's own.
    [[nodiscard]] std::optional<std::vector<std::string>> renamed(const detail::enum_description& description) const {
        if (!rename_) {
            return std::nullopt;
        }
        std::vector<std::string> names;
        names.reserve(description.items.size());
        for (const auto& item : description.items) {
            names.push_back(rename_(item.name, item.specified));
        }
        return names;
    }

    void write(JsonWriter& writer, const void* value, const detail::enum_access& access,
               const JsonSerializer&) const {
        if (!access.has_value(value)) {
            writer.WriteNull();
            return;
        }
        const detail::enum_description& description = *access.description;
        const std::uint64_t bits = access.load(value);
        const auto names = renamed(description);
        if (const auto name =
                detail::enum_to_string(description, bits, detail::enum_names(description, names ? &*names : nullptr))) {
            writer.WriteValue(std::string_view(*name));
            return;
        }
        const std::string number = description.is_signed ? std::to_string(static_cast<std::int64_t>(bits))
                                                         : std::to_string(bits);
        if (!allow_integer_values_) {
            throw JsonSerializationException::Create("Integer value " + number + " is not allowed.",
                                                     writer.ContainerPath(), std::nullopt);
        }
        if (description.is_signed) {
            writer.WriteValue(static_cast<std::int64_t>(bits));
        } else {
            writer.WriteValue(bits);
        }
    }

    void read(JsonReader& reader, void* value, const detail::enum_access& access, const JsonSerializer&) const {
        const detail::enum_description& description = *access.description;
        const JsonToken token = reader.TokenType();
        if (token == JsonToken::Null) {
            if (!access.nullable) {
                detail::throw_serialization_error(reader, std::string("Cannot convert null value to ") +
                                                              access.type_name + ".");
            }
            access.reset(value);
            return;
        }
        if (token == JsonToken::String) {
            const auto& text = std::get<std::string>(reader.Value());
            if (access.nullable && text.empty()) {
                access.reset(value);
                return;
            }
            const auto names = renamed(description);
            const auto bits = detail::parse_enum(description, text,
                                                 detail::enum_names(description, names ? &*names : nullptr),
                                                 allow_integer_values_);
            if (!bits) {
                detail::throw_conversion_error(reader, access.type_name);
            }
            access.store(value, *bits);
            return;
        }
        if (token == JsonToken::Integer) {
            const auto bits = allow_integer_values_ ? integer_bits(reader.Value(), description) : std::nullopt;
            if (!bits) {
                detail::throw_conversion_error(reader, access.type_name);
            }
            access.store(value, *bits);
            return;
        }
        detail::throw_serialization_error(reader, "Unexpected token " + ToString(token) + " when parsing enum.");
    }

    /// An integer token's bits, if it fits the enum.
    static std::optional<std::uint64_t> integer_bits(const TokenValue& token,
                                                     const detail::enum_description& description) {
        if (const auto* i = std::get_if<std::int64_t>(&token)) {
            if (*i < description.min || (*i > 0 && static_cast<std::uint64_t>(*i) > description.max)) {
                return std::nullopt;
            }
            return static_cast<std::uint64_t>(*i);
        }
        if (const auto* u = std::get_if<std::uint64_t>(&token)) {
            if (*u > description.max) {
                return std::nullopt;
            }
            return *u;
        }
        return std::nullopt;
    }

    std::function<std::string(std::string_view, bool)> rename_;
    bool allow_integer_values_ = true;
};

} // namespace reflect_json
