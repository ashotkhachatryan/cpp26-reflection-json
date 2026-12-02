// Turns C++ values into JSON tokens, using reflection for classes.
#pragma once

#include <reflect_json/core/detail/float_format.hpp>
#include <reflect_json/core/json_writer.hpp>
#include <reflect_json/serialization/contract.hpp>
#include <reflect_json/serialization/deserializer.hpp>
#include <reflect_json/serialization/type_category.hpp>

#include <cstddef>
#include <cstdint>
#include <meta>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace reflect_json {

namespace detail {

template <typename T>
constexpr bool always_false = false;

/// The name of the enumerator with value `value`, if exactly one has it.
template <typename E>
std::optional<std::string_view> enumerator_name(E value) {
    std::optional<std::string_view> found;
    int matches = 0;
    for (const auto& entry : enum_entries<E>) {
        if (entry.value == value) {
            found = entry.name;
            ++matches;
        }
    }
    return matches == 1 ? found : std::nullopt;
}

/// The property name for a map key: strings as they are, integers in
/// decimal, floating point in its shortest form without `.0`, `True` or
/// `False` for bool, and an enum's enumerator name (or its number when no
/// single enumerator has the value).
template <typename K>
std::string key_to_string(const K& key) {
    if constexpr (std::same_as<K, bool>) {
        return key ? "True" : "False";
    } else if constexpr (std::same_as<K, char>) {
        return std::string(1, key);
    } else if constexpr (std::is_convertible_v<const K&, std::string_view>) {
        return std::string(std::string_view(key));
    } else if constexpr (std::same_as<K, double>) {
        return format_double(key, false);
    } else if constexpr (std::same_as<K, float>) {
        return format_single(key, false);
    } else if constexpr (std::integral<K>) {
        return std::to_string(key);
    } else if constexpr (std::is_enum_v<K>) {
        if (const auto name = enumerator_name(key)) {
            return std::string(*name);
        }
        return std::to_string(static_cast<std::underlying_type_t<K>>(key));
    } else {
        static_assert(always_false<K>, "reflect_json: this map key type can't be written as a JSON property name");
    }
}

template <typename T>
void write_value(JsonWriter& writer, const T& value);

template <typename T>
void write_object(JsonWriter& writer, const T& value) {
    writer.WriteStartObject();
    template for (constexpr std::size_t index : member_indices<T>) {
        constexpr std::meta::info member = object_contract<T>::members[index];
        writer.WritePropertyName(property_name_of(member));
        if constexpr (std::meta::is_bit_field(member)) {
            // A bit-field can't bind to a reference.
            const auto copy = value.[:member:];
            write_value(writer, copy);
        } else {
            write_value(writer, value.[:member:]);
        }
    }
    writer.WriteEndObject();
}

template <typename T>
void write_tuple(JsonWriter& writer, const T& value) {
    // Tuples are objects with the properties Item1, Item2 and so on.
    writer.WriteStartObject();
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        ((writer.WritePropertyName("Item" + std::to_string(I + 1)), write_value(writer, std::get<I>(value))), ...);
    }(std::make_index_sequence<std::tuple_size_v<T>>());
    writer.WriteEndObject();
}

/// Writes `value` as the JSON for its type category.
template <typename T>
void write_value(JsonWriter& writer, const T& value) {
    constexpr type_category category = category_of<T>;
    if constexpr (std::is_bounded_array_v<T> && category == type_category::string) {
        // Up to the first NUL, and never past the end of the array.
        const std::string_view all(value, std::extent_v<T>);
        writer.WriteValue(all.substr(0, all.find('\0')));
    } else if constexpr (category == type_category::primitive || category == type_category::string) {
        writer.WriteValue(value);
    } else if constexpr (category == type_category::bytes) {
        writer.WriteValue(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(value.data()),
                                                        value.size()));
    } else if constexpr (category == type_category::enumeration) {
        writer.WriteValue(static_cast<std::underlying_type_t<T>>(value));
    } else if constexpr (category == type_category::nullable) {
        if (value) {
            write_value(writer, *value);
        } else {
            writer.WriteNull();
        }
    } else if constexpr (category == type_category::sequence) {
        writer.WriteStartArray();
        for (auto&& item : value) {
            write_value(writer, static_cast<const std::remove_cvref_t<decltype(item)>&>(item));
        }
        writer.WriteEndArray();
    } else if constexpr (category == type_category::map) {
        writer.WriteStartObject();
        for (const auto& [key, item] : value) {
            writer.WritePropertyName(key_to_string(key));
            write_value(writer, item);
        }
        writer.WriteEndObject();
    } else if constexpr (category == type_category::tuple) {
        write_tuple(writer, value);
    } else if constexpr (category == type_category::object) {
        write_object(writer, value);
    } else {
        static_assert(always_false<T>, "reflect_json: this type can't be serialized");
    }
}

} // namespace detail

/// Serializes C++ values to JSON through a JsonWriter, and back.
///
/// Each type is written by its category (see category_of): classes become
/// objects with a property per public data member, ranges become arrays,
/// maps become objects, tuples become objects with Item1, Item2 and so on,
/// enums are written as their underlying integer, and empty nullables as
/// null.
class JsonSerializer {
public:
    /// The formatting applied to the writer while serializing, if set.
    [[nodiscard]] std::optional<reflect_json::Formatting> Formatting() const noexcept { return formatting_; }
    void Formatting(std::optional<reflect_json::Formatting> value) noexcept { formatting_ = value; }

    /// Reads a T from `reader`: from its current token if it has one, or
    /// else from the next. Throws JsonSerializationException when the JSON
    /// doesn't fit T, and if there is no JSON and T isn't nullable.
    template <typename T>
    [[nodiscard]] T Deserialize(JsonReader& reader) const {
        T result{};
        if (reader.TokenType() == JsonToken::None && !detail::advance_for<T>(reader)) {
            if constexpr (category_of<T> == type_category::nullable) {
                return result;
            } else {
                detail::throw_serialization_error(reader, std::string("No JSON content found and type '") +
                                                              detail::type_name<T> + "' is not nullable.");
            }
        }
        detail::read_current(reader, result);
        return result;
    }

    /// Reads the JSON object or array at the reader into an existing
    /// value: a class or map from an object, a sequence from an array.
    /// Members without a property keep their value, collections get the
    /// new elements added, and maps keep their other keys. Throws
    /// JsonSerializationException for any other JSON or type.
    template <typename T>
    void Populate(JsonReader& reader, T& target) const {
        while (reader.TokenType() == JsonToken::None || reader.TokenType() == JsonToken::Comment) {
            if (!reader.Read()) {
                detail::throw_serialization_error(reader, "No JSON content found.");
            }
        }
        constexpr type_category category = category_of<T>;
        const JsonToken token = reader.TokenType();
        if (token == JsonToken::StartArray) {
            if constexpr (category == type_category::sequence) {
                detail::read_sequence(reader, target);
            } else {
                detail::throw_serialization_error(reader, std::string("Cannot populate JSON array onto type '") +
                                                              detail::type_name<T> + "'.");
            }
        } else if (token == JsonToken::StartObject) {
            if constexpr (category == type_category::map) {
                detail::read_map(reader, target);
            } else if constexpr (category == type_category::object) {
                detail::read_object(reader, target);
            } else if constexpr (category == type_category::tuple) {
                detail::read_tuple(reader, target);
            } else {
                detail::throw_serialization_error(reader, std::string("Cannot populate JSON object onto type '") +
                                                              detail::type_name<T> + "'.");
            }
        } else {
            detail::throw_serialization_error(reader, "Unexpected initial token '" + ToString(token) +
                                                          "' when populating object. Expected JSON object or array.");
        }
    }

    /// Writes `value` to `writer`.
    template <typename T>
    void Serialize(JsonWriter& writer, const T& value) const {
        const reflect_json::Formatting previous = writer.Formatting();
        if (formatting_) {
            writer.Formatting(*formatting_);
        }
        try {
            detail::write_value(writer, value);
        } catch (...) {
            writer.Formatting(previous);
            throw;
        }
        writer.Formatting(previous);
    }

private:
    std::optional<reflect_json::Formatting> formatting_;
};

} // namespace reflect_json
