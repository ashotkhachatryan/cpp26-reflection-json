// Enum names: the names enumerators are written with, parsing text into
// an enum, and formatting an enum as text. The work is done on a runtime
// description of the enum, so that converters chosen at runtime can use it.
#pragma once

#include <reflect_json/serialization/annotations.hpp>
#include <reflect_json/serialization/runtime_contract.hpp>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <meta>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

namespace reflect_json::detail {

/// An enum value as 64 bits: sign-extended for signed enums.
template <typename E>
constexpr std::uint64_t enum_bits(E value) {
    using U = std::underlying_type_t<E>;
    if constexpr (std::is_signed_v<U>) {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<U>(value)));
    } else {
        return static_cast<std::uint64_t>(static_cast<U>(value));
    }
}

/// The enum value with the given bits (truncated to the enum's size).
template <typename E>
constexpr E enum_from_bits(std::uint64_t bits) {
    return static_cast<E>(static_cast<std::underlying_type_t<E>>(bits));
}

/// One enumerator, as runtime code sees it.
struct enum_item {
    std::uint64_t bits;
    /// The name it is written with: its EnumMember Value, or its identifier.
    const char* name;
    /// Its identifier.
    const char* identifier;
    /// Whether the name comes from EnumMember.
    bool specified;
};

/// An enum, as runtime code sees it.
struct enum_description {
    /// Whether it is annotated with Flags.
    bool flags;
    /// Whether its underlying type is signed.
    bool is_signed;
    /// The range of its underlying type.
    std::int64_t min;
    std::uint64_t max;
    /// Its enumerators, in declaration order.
    std::span<const enum_item> items;
    /// Indices into `items` by bits, smallest first (and in declaration
    /// order among equal values).
    std::span<const std::size_t> order;
};

/// The EnumMember annotation on an enumerator, or a default one.
consteval EnumMember enum_member_of(std::meta::info enumerator) {
    const auto found = annotations_of_type<EnumMember>(enumerator);
    return found.empty() ? EnumMember{} : std::meta::extract<EnumMember>(found[0]);
}

template <typename E>
consteval std::vector<enum_item> make_enum_items() {
    std::vector<enum_item> items;
    std::vector<std::string> names;
    for (const std::meta::info e : std::meta::enumerators_of(^^E)) {
        const EnumMember member = enum_member_of(e);
        const std::string identifier(std::meta::identifier_of(e));
        const std::string name = member.Value.has_value ? copy_to_string(member.Value.value) : identifier;
        if (std::ranges::find(names, name) != names.end()) {
            throw std::meta::exception("reflect_json: enum name '" + name + "' already exists on enum '" +
                                           std::string(std::meta::display_string_of(^^E)) + "'",
                                       ^^E);
        }
        names.push_back(name);
        items.push_back({enum_bits(std::meta::extract<E>(e)), std::define_static_string(name),
                         std::define_static_string(identifier), member.Value.has_value});
    }
    return items;
}

template <typename E>
inline constexpr auto enum_items = std::define_static_array(make_enum_items<E>());

template <typename E>
inline constexpr auto enum_order = [] consteval {
    std::vector<std::pair<std::uint64_t, std::size_t>> order;
    for (std::size_t i = 0; i < enum_items<E>.size(); ++i) {
        order.emplace_back(enum_items<E>[i].bits, i);
    }
    std::ranges::stable_sort(order, [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<std::size_t> indices;
    for (const auto& entry : order) {
        indices.push_back(entry.second);
    }
    return std::define_static_array(indices);
}();

template <typename E>
inline constexpr enum_description enum_description_of = {
    .flags = has_annotation<Flags>(^^E),
    .is_signed = std::is_signed_v<std::underlying_type_t<E>>,
    .min = static_cast<std::int64_t>(std::numeric_limits<std::underlying_type_t<E>>::min()),
    .max = static_cast<std::uint64_t>(std::numeric_limits<std::underlying_type_t<E>>::max()),
    .items = enum_items<E>,
    .order = enum_order<E>,
};

/// The names an enum is written and read with: the items' own names, or
/// `renamed` (one per item) when given.
class enum_names {
public:
    explicit enum_names(const enum_description& description, const std::vector<std::string>* renamed = nullptr)
        : description_(description), renamed_(renamed) {}
    [[nodiscard]] std::string_view operator[](std::size_t i) const {
        return renamed_ != nullptr ? std::string_view((*renamed_)[i]) : std::string_view(description_.items[i].name);
    }

private:
    const enum_description& description_;
    const std::vector<std::string>* renamed_;
};

/// The text for an enum value: its name, or for a Flags enum, the names
/// of the flags it combines separated by ", " (the name of a zero value
/// for zero). No text if the value has no name or isn't a combination of
/// named flags.
inline std::optional<std::string> enum_to_string(const enum_description& description, std::uint64_t bits,
                                                 const enum_names& names) {
    const auto& items = description.items;
    const auto& order = description.order;
    if (!description.flags) {
        for (const std::size_t i : order) {
            if (items[i].bits == bits) {
                return std::string(names[i]);
            }
        }
        return std::nullopt;
    }
    std::uint64_t rest = bits;
    std::string text;
    for (std::size_t k = order.size(); k-- > 0;) {
        const std::uint64_t item = items[order[k]].bits;
        if (k == 0 && item == 0) {
            break;
        }
        if ((rest & item) == item) {
            rest -= item;
            text.insert(0, text.empty() ? std::string(names[order[k]]) : std::string(names[order[k]]) + ", ");
        }
    }
    if (rest != 0) {
        return std::nullopt;
    }
    if (bits == 0) {
        if (!order.empty() && items[order[0]].bits == 0) {
            return std::string(names[order[0]]);
        }
        return std::nullopt;
    }
    return text;
}

/// Parses an enum from text: a name, an integer (surrounding whitespace
/// and a leading `+` allowed, unless `allow_numbers` is off), or names
/// separated by commas, whose values are combined with `|`. Names match
/// the written names, then the identifiers, exactly and then ignoring ASCII
/// case. Values without a name are kept as they are. No value if the text
/// matches none of these.
inline std::optional<std::uint64_t> parse_enum(const enum_description& description, std::string_view text,
                                               const enum_names& names, bool allow_numbers = true) {
    const auto& items = description.items;
    const auto find = [&](std::string_view part, bool ignore_case) -> std::optional<std::uint64_t> {
        const auto same = [&](std::string_view a, std::string_view b) {
            return ignore_case ? equals_ignoring_ascii_case(a, b) : a == b;
        };
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (same(part, names[i])) {
                return items[i].bits;
            }
        }
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (same(part, items[i].identifier)) {
                return items[i].bits;
            }
        }
        return std::nullopt;
    };
    const auto find_whole = [&](bool ignore_case) -> std::optional<std::uint64_t> {
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (ignore_case ? equals_ignoring_ascii_case(text, names[i]) : text == names[i]) {
                return items[i].bits;
            }
        }
        return std::nullopt;
    };
    const auto is_space = [](char c) { return c == ' ' || (c >= '\t' && c <= '\r'); };
    const auto trim = [&](std::string_view part) {
        while (!part.empty() && is_space(part.front())) {
            part.remove_prefix(1);
        }
        while (!part.empty() && is_space(part.back())) {
            part.remove_suffix(1);
        }
        return part;
    };
    if (const auto whole = find_whole(false)) {
        return whole;
    }
    const std::string_view trimmed = trim(text);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    if ((trimmed.front() >= '0' && trimmed.front() <= '9') || trimmed.front() == '-' || trimmed.front() == '+') {
        std::string_view digits = trimmed;
        if (digits.front() == '+') {
            digits.remove_prefix(1);
        }
        const char* const end = digits.data() + digits.size();
        std::optional<std::uint64_t> number;
        if (description.is_signed) {
            std::int64_t value = 0;
            const auto result = std::from_chars(digits.data(), end, value);
            if (result.ec == std::errc() && result.ptr == end && value >= description.min &&
                (value < 0 || static_cast<std::uint64_t>(value) <= description.max)) {
                number = static_cast<std::uint64_t>(value);
            }
        } else {
            std::uint64_t value = 0;
            const auto result = std::from_chars(digits.data(), end, value);
            if (result.ec == std::errc() && result.ptr == end && value <= description.max) {
                number = value;
            }
        }
        if (number) {
            if (!allow_numbers) {
                return std::nullopt;
            }
            return number;
        }
    }
    std::uint64_t combined = 0;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find(',', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        const std::string_view part = trim(text.substr(start, end - start));
        auto found = find(part, false);
        if (!found) {
            found = find(part, true);
        }
        if (!found) {
            return find_whole(true);
        }
        combined |= *found;
        start = end + 1;
    }
    return combined;
}

/// enum_to_string for an enum value, with its own names.
template <typename E>
std::optional<std::string> enum_to_string(E value) {
    return enum_to_string(enum_description_of<E>, enum_bits(value), enum_names(enum_description_of<E>));
}

/// parse_enum for E, with its own names.
template <typename E>
std::optional<E> parse_enum(std::string_view text) {
    if (const auto bits = parse_enum(enum_description_of<E>, text, enum_names(enum_description_of<E>))) {
        return enum_from_bits<E>(*bits);
    }
    return std::nullopt;
}

/// Access to a value of an enum type, or of an optional enum, through an
/// untyped pointer: for converters chosen at runtime.
struct enum_access {
    const enum_description* description;
    /// The C++ name of the type, for error messages.
    const char* type_name;
    /// Whether the type is an optional enum.
    bool nullable;
    bool (*has_value)(const void* value);
    std::uint64_t (*load)(const void* value);
    void (*store)(void* value, std::uint64_t bits);
    void (*reset)(void* value);
};

/// Enum types the serializer has met, so that converters chosen at
/// runtime can tell what a type_info is.
class enum_registry {
public:
    static void add(const std::type_info& type, const enum_access& access) {
        const std::scoped_lock lock(mutex());
        entries().emplace_back(&type, &access);
    }
    static const enum_access* find(const std::type_info& type) {
        const std::scoped_lock lock(mutex());
        for (const auto& [known, access] : entries()) {
            if (*known == type) {
                return access;
            }
        }
        return nullptr;
    }

private:
    static std::mutex& mutex() {
        static std::mutex instance;
        return instance;
    }
    static std::vector<std::pair<const std::type_info*, const enum_access*>>& entries() {
        static std::vector<std::pair<const std::type_info*, const enum_access*>> instance;
        return instance;
    }
};

} // namespace reflect_json::detail
