// Turns JSON tokens into C++ values, reading straight from a JsonReader.
#pragma once

#include <reflect_json/core/big_integer.hpp>
#include <reflect_json/core/detail/float_format.hpp>
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/serialization/contract.hpp>
#include <reflect_json/serialization/type_category.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace reflect_json::detail {

template <typename T>
constexpr bool always_false_reading = false;

/// The C++ name of T, for error messages.
template <typename T>
inline constexpr const char* type_name = std::define_static_string(std::meta::display_string_of(^^T));

[[noreturn]] inline void throw_serialization_error(const JsonReader& reader, std::string_view message) {
    std::optional<LineInfo> line;
    if (reader.HasLineInfo()) {
        line = LineInfo{reader.LineNumber(), reader.LinePosition()};
    }
    throw JsonSerializationException::Create(message, reader.Path(), line);
}

/// The current value as error messages show it: `{null}`, a quoted string,
/// `True`/`False`, or a number.
inline std::string describe_current_value(const JsonReader& reader) {
    return std::visit(
        []<typename V>(const V& v) -> std::string {
            if constexpr (std::same_as<V, std::monostate>) {
                return "{null}";
            } else if constexpr (std::same_as<V, std::string>) {
                return "\"" + v + "\"";
            } else if constexpr (std::same_as<V, bool>) {
                return v ? "True" : "False";
            } else if constexpr (std::same_as<V, double>) {
                return format_double(v, false);
            } else if constexpr (std::same_as<V, BigInteger>) {
                return v.ToString();
            } else if constexpr (std::same_as<V, std::vector<std::uint8_t>>) {
                return "System.Byte[]";
            } else {
                return std::to_string(v);
            }
        },
        reader.Value());
}

template <typename T>
[[noreturn]] void throw_conversion_error(const JsonReader& reader) {
    throw_serialization_error(reader, "Error converting value " + describe_current_value(reader) + " to type '" +
                                          type_name<T> + "'.");
}

/// Reads the next token, skipping comments. Returns false at the end.
inline bool read_skipping_comments(JsonReader& reader) {
    while (reader.Read()) {
        if (reader.TokenType() != JsonToken::Comment) {
            return true;
        }
    }
    return false;
}

/// Throws if anything but comments follows the value just read.
inline void check_additional_content(JsonReader& reader) {
    while (reader.Read()) {
        if (reader.TokenType() != JsonToken::Comment) {
            throw_serialization_error(reader,
                                      "Additional text found in JSON string after finishing deserializing object.");
        }
    }
}

template <typename T>
struct nullable_value;
template <typename T>
struct nullable_value<std::optional<T>> {
    using type = T;
};
template <typename T, typename D>
struct nullable_value<std::unique_ptr<T, D>> {
    using type = T;
};
template <typename T>
struct nullable_value<std::shared_ptr<T>> {
    using type = T;
};

/// Moves to the next value, reading it the way T wants: typed reads for
/// strings, booleans, doubles, bytes and signed integers, so that their
/// conversions (such as `"12"` to 12) happen in the reader. Returns false
/// at the end of the input.
template <typename T>
bool advance_for(JsonReader& reader) {
    constexpr type_category category = category_of<T>;
    if constexpr (category == type_category::nullable) {
        return advance_for<typename nullable_value<T>::type>(reader);
    } else {
        if constexpr (std::same_as<T, bool>) {
            (void)reader.ReadAsBoolean();
        } else if constexpr (std::same_as<T, std::string> || std::same_as<T, char>) {
            // Before the integers: char is an integral type.
            (void)reader.ReadAsString();
        } else if constexpr (std::same_as<T, int>) {
            (void)reader.ReadAsInt32();
        } else if constexpr (std::signed_integral<T>) {
            (void)reader.ReadAsInt64();
        } else if constexpr (std::floating_point<T>) {
            (void)reader.ReadAsDouble();
        } else if constexpr (category == type_category::bytes) {
            (void)reader.ReadAsBytes();
        } else {
            return read_skipping_comments(reader);
        }
        return reader.TokenType() != JsonToken::None;
    }
}

template <typename T>
void read_current(JsonReader& reader, T& out);

/// Reads the next value into `out`.
template <typename T>
void read_value(JsonReader& reader, T& out) {
    if (!advance_for<T>(reader)) {
        throw_serialization_error(reader, "Unexpected end when deserializing value.");
    }
    read_current(reader, out);
}

template <typename T>
bool in_range(const TokenValue& value, T& out) {
    if (const auto* i = std::get_if<std::int64_t>(&value)) {
        if (std::in_range<T>(*i)) {
            out = static_cast<T>(*i);
            return true;
        }
    } else if (const auto* u = std::get_if<std::uint64_t>(&value)) {
        if (std::in_range<T>(*u)) {
            out = static_cast<T>(*u);
            return true;
        }
    }
    return false;
}

template <typename T>
void read_integer(JsonReader& reader, T& out) {
    if (reader.TokenType() == JsonToken::Integer && in_range(reader.Value(), out)) {
        return;
    }
    if (reader.TokenType() == JsonToken::String) {
        // Strings hold integers too, written in decimal.
        const auto& text = std::get<std::string>(reader.Value());
        T parsed{};
        const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
        if (result.ec == std::errc() && result.ptr == text.data() + text.size() && !text.empty()) {
            out = parsed;
            return;
        }
    }
    throw_conversion_error<T>(reader);
}

inline bool equals_ignoring_ascii_case(std::string_view a, std::string_view b) noexcept {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return lower(x) == lower(y);
    });
}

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

template <typename E>
void read_enum(JsonReader& reader, E& out) {
    using U = std::underlying_type_t<E>;
    U number{};
    if (reader.TokenType() == JsonToken::Integer && in_range(reader.Value(), number)) {
        out = static_cast<E>(number);
        return;
    }
    if (reader.TokenType() == JsonToken::String) {
        // A name, matched exactly first and then ignoring case, or a number.
        const auto& text = std::get<std::string>(reader.Value());
        for (const auto& entry : enum_entries<E>) {
            if (text == entry.name) {
                out = entry.value;
                return;
            }
        }
        for (const auto& entry : enum_entries<E>) {
            if (equals_ignoring_ascii_case(text, entry.name)) {
                out = entry.value;
                return;
            }
        }
        const auto result = std::from_chars(text.data(), text.data() + text.size(), number);
        if (!text.empty() && result.ec == std::errc() && result.ptr == text.data() + text.size()) {
            out = static_cast<E>(number);
            return;
        }
    }
    throw_conversion_error<E>(reader);
}

/// A property name and the index of its member in the contract.
struct name_entry {
    const char* name;
    std::size_t length;
    std::size_t index;
};

/// The members' names sorted, for a binary search.
template <typename T>
inline constexpr auto sorted_member_names = [] consteval {
    std::vector<name_entry> entries;
    std::size_t index = 0;
    for (const std::meta::info member : object_contract<T>::members) {
        const std::string_view name = property_name_of(member);
        entries.push_back({std::define_static_string(name), name.size(), index++});
    }
    std::ranges::sort(entries, [](const name_entry& a, const name_entry& b) {
        return std::string_view(a.name, a.length) < std::string_view(b.name, b.length);
    });
    return std::define_static_array(entries);
}();

/// The index of the member for a property name: an exact match first,
/// then one that differs only in ASCII case.
template <typename T>
std::optional<std::size_t> find_member(std::string_view name) {
    constexpr auto& entries = sorted_member_names<T>;
    const auto it = std::ranges::lower_bound(entries, name, {},
                                             [](const name_entry& e) { return std::string_view(e.name, e.length); });
    if (it != entries.end() && std::string_view(it->name, it->length) == name) {
        return it->index;
    }
    for (const auto& entry : entries) {
        if (equals_ignoring_ascii_case(std::string_view(entry.name, entry.length), name)) {
            return entry.index;
        }
    }
    return std::nullopt;
}

/// Reads the value after a property name into member I of `object`.
template <typename T, std::size_t I>
void read_member(JsonReader& reader, T& object) {
    constexpr std::meta::info member = object_contract<T>::members[I];
    if constexpr (!is_writable_member(member)) {
        // Const and reference members are written but never read.
        reader.Skip();
    } else if constexpr (std::meta::is_bit_field(member)) {
        // A bit-field can't bind to a reference: read into a temporary.
        typename[:std::meta::type_of(member):] value{};
        read_value(reader, value);
        object.[:member:] = value;
    } else {
        read_value(reader, object.[:member:]);
    }
}

template <typename T>
using member_reader = void (*)(JsonReader&, T&);

/// A reader function per member, indexed like the contract.
template <typename T>
inline constexpr auto member_readers = []<std::size_t... I>(std::index_sequence<I...>) {
    return std::array<member_reader<T>, sizeof...(I)>{&read_member<T, I>...};
}(std::make_index_sequence<object_contract<T>::members.size()>());

template <typename T>
void read_object(JsonReader& reader, T& out) {
    if (reader.TokenType() != JsonToken::StartObject) {
        if (reader.TokenType() == JsonToken::StartArray) {
            throw_serialization_error(reader, std::string("Cannot deserialize the current JSON array (e.g. [1,2,3]) "
                                                          "into type '") +
                                                  type_name<T> +
                                                  "' because the type requires a JSON object (e.g. "
                                                  "{\"name\":\"value\"}) to deserialize correctly.");
        }
        throw_conversion_error<T>(reader);
    }
    while (read_skipping_comments(reader)) {
        if (reader.TokenType() == JsonToken::EndObject) {
            return;
        }
        const auto& name = std::get<std::string>(reader.Value());
        if (const auto index = find_member<T>(name)) {
            member_readers<T>[*index](reader, out);
        } else {
            // Properties without a member are skipped.
            reader.Skip();
        }
    }
    throw_serialization_error(reader, "Unexpected end when deserializing object.");
}

/// Converts the reader's current token, and for containers everything up
/// to their end, into `out`.
template <typename T>
void read_current(JsonReader& reader, T& out) {
    constexpr type_category category = category_of<T>;
    const JsonToken token = reader.TokenType();
    if constexpr (category == type_category::nullable) {
        static_assert(!std::is_pointer_v<T>, "reflect_json: raw pointers can't be deserialized; use a smart pointer "
                                             "or std::optional");
        using V = typename nullable_value<T>::type;
        if (token == JsonToken::Null || token == JsonToken::Undefined) {
            out = T();
            return;
        }
        if constexpr (std::same_as<T, std::optional<V>>) {
            out.emplace();
            read_current(reader, *out);
        } else if constexpr (std::same_as<T, std::shared_ptr<V>>) {
            auto value = std::make_shared<V>();
            read_current(reader, *value);
            out = std::move(value);
        } else {
            auto value = std::make_unique<V>();
            read_current(reader, *value);
            out = std::move(value);
        }
        return;
    } else {
        if (token == JsonToken::Null || token == JsonToken::Undefined) {
            throw_conversion_error<T>(reader);
        }
        if constexpr (std::same_as<T, bool>) {
            if (token != JsonToken::Boolean) {
                throw_conversion_error<T>(reader);
            }
            out = std::get<bool>(reader.Value());
        } else if constexpr (std::floating_point<T>) {
            out = static_cast<T>(std::get<double>(reader.Value()));
        } else if constexpr (std::same_as<T, BigInteger>) {
            const TokenValue& value = reader.Value();
            if (const auto* big = std::get_if<BigInteger>(&value)) {
                out = *big;
            } else if (const auto* i = std::get_if<std::int64_t>(&value)) {
                out = BigInteger::Parse(std::to_string(*i));
            } else if (const auto* u = std::get_if<std::uint64_t>(&value)) {
                out = BigInteger::Parse(std::to_string(*u));
            } else if (const auto* s = std::get_if<std::string>(&value)) {
                try {
                    out = BigInteger::Parse(*s);
                } catch (const std::invalid_argument&) {
                    throw_conversion_error<T>(reader);
                }
            } else {
                throw_conversion_error<T>(reader);
            }
        } else if constexpr (category == type_category::primitive) {
            read_integer(reader, out);
        } else if constexpr (std::same_as<T, std::string>) {
            out = std::get<std::string>(reader.Value());
        } else if constexpr (std::same_as<T, char>) {
            const auto& text = std::get<std::string>(reader.Value());
            if (text.size() != 1) {
                throw_conversion_error<T>(reader);
            }
            out = text.front();
        } else if constexpr (category == type_category::string) {
            static_assert(always_false_reading<T>, "reflect_json: views and C strings can't be deserialized into; "
                                                   "use std::string");
        } else if constexpr (category == type_category::bytes) {
            const auto& bytes = std::get<std::vector<std::uint8_t>>(reader.Value());
            out.assign(reinterpret_cast<const typename T::value_type*>(bytes.data()),
                       reinterpret_cast<const typename T::value_type*>(bytes.data() + bytes.size()));
        } else if constexpr (category == type_category::enumeration) {
            read_enum(reader, out);
        } else if constexpr (category == type_category::object) {
            static_assert(std::is_default_constructible_v<T>,
                          "reflect_json: deserializing a class needs a default constructor");
            read_object(reader, out);
        } else {
            static_assert(always_false_reading<T>, "reflect_json: this type can't be deserialized");
        }
    }
}

} // namespace reflect_json::detail
