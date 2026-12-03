// How the serializer treats each C++ type.
#pragma once

#include <reflect_json/core/big_integer.hpp>
#include <reflect_json/core/date_time.hpp>
#include <reflect_json/core/decimal.hpp>
#include <reflect_json/serialization/text_conversion.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

namespace reflect_json {

class JToken;

/// The way a type is written to and read from JSON.
enum class type_category {
    primitive,  ///< bool, integers, floating point, BigInteger, Decimal: a JSON literal or number.
    string,     ///< std::string, std::string_view, C strings and char: a JSON string.
    bytes,      ///< std::vector<std::uint8_t> and std::vector<std::byte>: a base64 string.
    text,       ///< A type with a text_conversion, such as chrono's durations: a JSON string.
    date,       ///< DateTime and chrono's sys_time and local_time: an ISO 8601 string.
    enumeration,///< An enum: its underlying integer by default.
    nullable,   ///< std::optional, smart pointers and pointers: null or the value.
    sequence,   ///< A range of values, such as std::vector, std::set or std::array: an array.
    map,        ///< A range of key-value pairs, such as std::map: an object.
    tuple,      ///< std::pair, std::tuple and other tuple-like types: an object with Item1, Item2...
    variant,    ///< std::variant: the active alternative, chosen by the JSON value's shape when read.
    token,      ///< A node of a tree (JObject, JArray, JValue, JRaw): its own JSON.
    object,     ///< Any other class: an object with a property per member.
    unsupported,///< None of the above, such as a union or a function.
};

/// Specialize to give a type another category, for example to write a
/// class that is a range as an object:
///
///     template <> struct type_category_override<Matrix> {
///         static constexpr type_category value = type_category::object;
///     };
template <typename T>
struct type_category_override {};

namespace detail {

template <typename T>
struct is_optional : std::false_type {};
template <typename T>
struct is_optional<std::optional<T>> : std::true_type {};

template <typename T>
struct is_smart_pointer : std::false_type {};
template <typename T, typename D>
struct is_smart_pointer<std::unique_ptr<T, D>> : std::true_type {};
template <typename T>
struct is_smart_pointer<std::shared_ptr<T>> : std::true_type {};

template <typename T>
concept has_category_override = requires {
    { type_category_override<T>::value } -> std::convertible_to<type_category>;
};

template <typename T>
struct is_date : std::is_same<T, DateTime> {};
template <typename D>
struct is_date<std::chrono::sys_time<D>> : std::true_type {};
template <typename D>
struct is_date<std::chrono::local_time<D>> : std::true_type {};

template <typename T>
concept is_char_type = std::same_as<T, char> || std::same_as<T, char8_t>;

} // namespace detail

/// bool, any integer but the character types, floating point, BigInteger and Decimal.
template <typename T>
concept json_primitive = std::same_as<T, bool> || std::same_as<T, BigInteger> || std::same_as<T, Decimal> ||
                         std::floating_point<T> ||
                         (std::integral<T> && !detail::is_char_type<T> && !std::same_as<T, wchar_t> &&
                          !std::same_as<T, char16_t> && !std::same_as<T, char32_t>);

/// Text: std::string, std::string_view, a C string, a char array (up to its
/// first NUL) or a single char.
template <typename T>
concept json_string = std::same_as<T, std::string> || std::same_as<T, std::string_view> ||
                      std::same_as<T, const char*> || std::same_as<T, char*> || std::same_as<T, char> ||
                      (std::is_bounded_array_v<T> && std::same_as<std::remove_cv_t<std::remove_extent_t<T>>, char>);

/// A vector of bytes, written as base64.
template <typename T>
concept json_bytes = std::same_as<T, std::vector<std::uint8_t>> || std::same_as<T, std::vector<std::byte>>;

/// A date and time: DateTime, std::chrono::sys_time or
/// std::chrono::local_time.
template <typename T>
concept json_date = detail::is_date<T>::value;

/// std::optional, std::unique_ptr, std::shared_ptr or a pointer.
template <typename T>
concept json_nullable = detail::is_optional<T>::value || detail::is_smart_pointer<T>::value ||
                        (std::is_pointer_v<T> && !json_string<T> && !std::is_function_v<std::remove_pointer_t<T>>);

/// A range whose elements are key-value pairs and that has a key and a
/// mapped type, such as std::map and std::unordered_map.
template <typename T>
concept json_map = std::ranges::range<T> && requires {
    typename T::key_type;
    typename T::mapped_type;
};

/// Any other range, such as std::vector, std::list, std::set or std::array.
template <typename T>
concept json_sequence = std::ranges::range<T> && !json_map<T> && !json_string<T> && !json_bytes<T>;

/// A tuple-like type that is not a range: std::pair and std::tuple.
template <typename T>
concept json_tuple = !std::ranges::range<T> && requires { std::tuple_size<T>::value; };

namespace detail {

template <typename T>
struct is_variant : std::false_type {};
template <typename... Ts>
struct is_variant<std::variant<Ts...>> : std::true_type {};

} // namespace detail

/// A std::variant.
template <typename T>
concept json_variant = detail::is_variant<T>::value;

/// A node of a tree.
template <typename T>
concept json_token_node = std::is_class_v<T> && std::is_base_of_v<JToken, T>;

namespace detail {

template <typename T>
consteval type_category detect_category() {
    if constexpr (json_token_node<T>) {
        return type_category::token;
    } else if constexpr (json_primitive<T>) {
        return type_category::primitive;
    } else if constexpr (json_string<T>) {
        return type_category::string;
    } else if constexpr (json_bytes<T>) {
        return type_category::bytes;
    } else if constexpr (json_text<T>) {
        return type_category::text;
    } else if constexpr (json_date<T>) {
        return type_category::date;
    } else if constexpr (std::is_enum_v<T>) {
        return type_category::enumeration;
    } else if constexpr (json_nullable<T>) {
        return type_category::nullable;
    } else if constexpr (json_map<T>) {
        return type_category::map;
    } else if constexpr (json_sequence<T>) {
        return type_category::sequence;
    } else if constexpr (json_tuple<T>) {
        return type_category::tuple;
    } else if constexpr (json_variant<T>) {
        return type_category::variant;
    } else if constexpr (std::is_class_v<T>) {
        return type_category::object;
    } else {
        return type_category::unsupported;
    }
}

} // namespace detail

/// The category of `T`, ignoring const and volatile: the override if there
/// is one, otherwise the first concept above that `T` meets, in the order
/// the enumerators are declared.
template <typename T>
inline constexpr type_category category_of = [] {
    using U = std::remove_cv_t<T>;
    if constexpr (detail::has_category_override<U>) {
        return type_category_override<U>::value;
    } else {
        return detail::detect_category<U>();
    }
}();

} // namespace reflect_json
