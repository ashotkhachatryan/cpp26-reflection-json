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

namespace reflect_json {

namespace detail {

template <typename T>
struct string_enum_target : std::false_type {};
template <typename E>
    requires std::is_enum_v<E>
struct string_enum_target<E> : std::true_type {
    using enum_type = E;
};
template <typename E>
    requires std::is_enum_v<E>
struct string_enum_target<std::optional<E>> : std::true_type {
    using enum_type = E;
};

/// Enum names renamed by a naming strategy.
struct renamed_enum_names {
    const std::function<std::string(std::string_view, bool)>& rename;
    template <typename E>
    [[nodiscard]] std::string name(std::size_t i) const {
        return rename(enum_entries<E>[i].name, enum_entries<E>[i].specified);
    }
};

} // namespace detail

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
/// Attach it to an enum or a member (an enum or an optional enum):
///
///     enum class [[=JsonConverterAttribute<StringEnumConverter>{}]] Color { Red, Green };
///     [[=JsonConverterAttribute<StringEnumConverter, CamelCaseNamingStrategy{}, false>{}]] Size size;
class StringEnumConverter {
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

    template <typename T>
        requires detail::string_enum_target<T>::value
    void WriteJson(JsonWriter& writer, const T& value, const JsonSerializer&) const {
        using E = typename detail::string_enum_target<T>::enum_type;
        if constexpr (!std::is_enum_v<T>) {
            if (!value) {
                writer.WriteNull();
                return;
            }
        }
        const E e = enum_value(value);
        std::optional<std::string> name = rename_ ? detail::enum_to_string(e, detail::renamed_enum_names{rename_})
                                                  : detail::enum_to_string(e);
        if (name) {
            writer.WriteValue(std::string_view(*name));
            return;
        }
        using U = std::underlying_type_t<E>;
        const std::string number = std::to_string(static_cast<U>(e));
        if (!allow_integer_values_) {
            throw JsonSerializationException::Create("Integer value " + number + " is not allowed.",
                                                     writer.ContainerPath(), std::nullopt);
        }
        if constexpr (std::is_signed_v<U>) {
            writer.WriteValue(static_cast<std::int64_t>(e));
        } else {
            writer.WriteValue(static_cast<std::uint64_t>(e));
        }
    }

    template <typename T>
        requires detail::string_enum_target<T>::value
    T ReadJson(JsonReader& reader, const T*, const JsonSerializer&) const {
        using E = typename detail::string_enum_target<T>::enum_type;
        constexpr bool nullable = !std::is_enum_v<T>;
        const JsonToken token = reader.TokenType();
        if (token == JsonToken::Null) {
            if constexpr (nullable) {
                return T{};
            } else {
                detail::throw_serialization_error(reader, std::string("Cannot convert null value to ") +
                                                              detail::type_name<T> + ".");
            }
        }
        if (token == JsonToken::String) {
            const auto& text = std::get<std::string>(reader.Value());
            if constexpr (nullable) {
                if (text.empty()) {
                    return T{};
                }
            }
            const std::optional<E> parsed =
                rename_ ? detail::parse_enum<E>(text, detail::renamed_enum_names{rename_}, allow_integer_values_)
                        : detail::parse_enum<E>(text, detail::plain_enum_names{}, allow_integer_values_);
            if (!parsed) {
                detail::throw_conversion_error<T>(reader);
            }
            return T(*parsed);
        }
        if (token == JsonToken::Integer) {
            std::underlying_type_t<E> number{};
            if (!allow_integer_values_ || !detail::in_range(reader.Value(), number)) {
                detail::throw_conversion_error<T>(reader);
            }
            return T(static_cast<E>(number));
        }
        detail::throw_serialization_error(reader, "Unexpected token " + ToString(token) + " when parsing enum.");
    }

    [[nodiscard]] bool CanRead() const noexcept { return true; }
    [[nodiscard]] bool CanWrite() const noexcept { return true; }

private:
    template <typename T>
    static auto enum_value(const T& value) {
        if constexpr (std::is_enum_v<T>) {
            return value;
        } else {
            return *value;
        }
    }

    std::function<std::string(std::string_view, bool)> rename_;
    bool allow_integer_values_ = true;
};

} // namespace reflect_json
