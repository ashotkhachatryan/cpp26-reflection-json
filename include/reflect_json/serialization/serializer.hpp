// Turns C++ values into JSON tokens, using reflection for classes.
#pragma once

#include <reflect_json/core/detail/float_format.hpp>
#include <reflect_json/core/json_writer.hpp>
#include <reflect_json/serialization/contract.hpp>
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

/// An enumerator's value and name, in a form that can reach runtime code.
template <typename E>
struct enum_entry {
    E value;
    const char* name;
};

/// Every enumerator of E, in declaration order.
template <typename E>
inline constexpr auto enum_entries = [] consteval {
    std::vector<enum_entry<E>> entries;
    for (const std::meta::info e : std::meta::enumerators_of(^^E)) {
        entries.push_back({std::meta::extract<E>(e), std::define_static_string(std::meta::identifier_of(e))});
    }
    return std::define_static_array(entries);
}();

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

/// Serializes C++ values to JSON through a JsonWriter.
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
