// Enum names: the names enumerators are written with, parsing text into
// an enum, and formatting an enum as text.
#pragma once

#include <reflect_json/serialization/annotations.hpp>
#include <reflect_json/serialization/runtime_contract.hpp>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace reflect_json::detail {

/// An enumerator's value and names, in a form that can reach runtime code.
template <typename E>
struct enum_entry {
    E value;
    /// The name it is written with: its EnumMember Value, or its identifier.
    const char* name;
    /// Its identifier.
    const char* identifier;
    /// Whether the name comes from EnumMember.
    bool specified;
};

/// The EnumMember annotation on an enumerator, or a default one.
consteval EnumMember enum_member_of(std::meta::info enumerator) {
    const auto found = annotations_of_type<EnumMember>(enumerator);
    return found.empty() ? EnumMember{} : std::meta::extract<EnumMember>(found[0]);
}

template <typename E>
consteval std::vector<enum_entry<E>> make_enum_entries() {
    std::vector<enum_entry<E>> entries;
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
        entries.push_back({std::meta::extract<E>(e), std::define_static_string(name),
                           std::define_static_string(identifier), member.Value.has_value});
    }
    return entries;
}

/// Every enumerator of E, in declaration order.
template <typename E>
inline constexpr auto enum_entries = std::define_static_array(make_enum_entries<E>());

/// Whether E is annotated with Flags.
template <typename E>
inline constexpr bool is_flags_enum = has_annotation<Flags>(^^E);

/// An enum value as an unsigned number, for combining flags.
template <typename E>
constexpr std::uint64_t enum_bits(E value) {
    using U = std::underlying_type_t<E>;
    return static_cast<std::uint64_t>(static_cast<std::make_unsigned_t<U>>(static_cast<U>(value)));
}

/// The indices of enum_entries<E> by value, smallest first (and in
/// declaration order among equal values).
template <typename E>
inline constexpr auto enum_order = [] consteval {
    std::vector<std::pair<std::uint64_t, std::size_t>> order;
    for (std::size_t i = 0; i < enum_entries<E>.size(); ++i) {
        order.emplace_back(enum_bits(enum_entries<E>[i].value), i);
    }
    std::ranges::stable_sort(order, [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<std::size_t> indices;
    for (const auto& entry : order) {
        indices.push_back(entry.second);
    }
    return std::define_static_array(indices);
}();

/// The names an enum is written and read with: entry i's name, as given.
/// Other name sources have the same `name<E>(i)`, returning a string or a
/// string_view.
struct plain_enum_names {
    template <typename E>
    [[nodiscard]] std::string_view name(std::size_t i) const {
        return enum_entries<E>[i].name;
    }
};

/// The text for an enum value: its name, or for a Flags enum, the names
/// of the flags it combines separated by ", " (the name of a zero value
/// for zero). No text if the value has no name or isn't a combination of
/// named flags. `names` gives each entry's name.
template <typename E, typename Names = plain_enum_names>
std::optional<std::string> enum_to_string(E value, const Names& names = {}) {
    constexpr auto& order = enum_order<E>;
    if constexpr (!is_flags_enum<E>) {
        for (const std::size_t i : order) {
            if (enum_entries<E>[i].value == value) {
                return std::string(names.template name<E>(i));
            }
        }
        return std::nullopt;
    } else {
        std::uint64_t rest = enum_bits(value);
        const std::uint64_t original = rest;
        std::string text;
        for (std::size_t k = order.size(); k-- > 0;) {
            const std::uint64_t bits = enum_bits(enum_entries<E>[order[k]].value);
            if (k == 0 && bits == 0) {
                break;
            }
            if ((rest & bits) == bits) {
                rest -= bits;
                text.insert(0, text.empty() ? std::string(names.template name<E>(order[k]))
                                            : std::string(names.template name<E>(order[k])) + ", ");
            }
        }
        if (rest != 0) {
            return std::nullopt;
        }
        if (original == 0) {
            if (!order.empty() && enum_bits(enum_entries<E>[order[0]].value) == 0) {
                return std::string(names.template name<E>(order[0]));
            }
            return std::nullopt;
        }
        return text;
    }
}

/// Parses an enum from text: a name, an integer (surrounding whitespace
/// and a leading `+` allowed, unless `allow_numbers` is off), or names
/// separated by commas, whose values are combined with `|`. Names match
/// the written names, then the identifiers, exactly and then ignoring ASCII
/// case. Values without a name are kept as they are. No value if the text
/// matches none of these.
template <typename E, typename Names = plain_enum_names>
std::optional<E> parse_enum(std::string_view text, const Names& names = {}, bool allow_numbers = true) {
    using U = std::underlying_type_t<E>;
    constexpr auto& entries = enum_entries<E>;
    const auto find = [&](std::string_view part, bool ignore_case) -> std::optional<E> {
        const auto same = [&](std::string_view a, std::string_view b) {
            return ignore_case ? equals_ignoring_ascii_case(a, b) : a == b;
        };
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (same(part, std::string_view(names.template name<E>(i)))) {
                return entries[i].value;
            }
        }
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (same(part, entries[i].identifier)) {
                return entries[i].value;
            }
        }
        return std::nullopt;
    };
    const auto find_whole = [&](bool ignore_case) -> std::optional<E> {
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const auto& name = names.template name<E>(i);
            if (ignore_case ? equals_ignoring_ascii_case(text, name) : text == std::string_view(name)) {
                return entries[i].value;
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
        U number{};
        const auto result = std::from_chars(digits.data(), digits.data() + digits.size(), number);
        if (!digits.empty() && result.ec == std::errc() && result.ptr == digits.data() + digits.size()) {
            if (!allow_numbers) {
                return std::nullopt;
            }
            return static_cast<E>(number);
        }
    }
    std::make_unsigned_t<U> combined = 0;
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
        combined |= static_cast<std::make_unsigned_t<U>>(static_cast<U>(*found));
        start = end + 1;
    }
    return static_cast<E>(static_cast<U>(combined));
}

} // namespace reflect_json::detail
