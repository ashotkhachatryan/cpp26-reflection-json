// What the serializer reads and writes for a class, worked out at compile time.
#pragma once

#include <reflect_json/serialization/annotations.hpp>
#include <reflect_json/serialization/naming_strategy.hpp>

#include <algorithm>
#include <meta>
#include <span>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace reflect_json::detail {

/// The JSON property name of a member under `strategy`: its JsonProperty
/// PropertyName or its own name, renamed as the strategy says.
template <typename Strategy>
consteval std::string property_name_of(const Strategy& strategy, std::meta::info member) {
    const JsonProperty property = json_property_of(member);
    if (property.PropertyName.has_value) {
        return strategy.GetPropertyName(property.PropertyName.value, true);
    }
    return strategy.GetPropertyName(std::meta::identifier_of(member), false);
}

/// The naming strategy T's JsonObject names: a strategy type with its
/// defaults, or a strategy value from std::meta::reflect_constant; or else
/// DefaultNamingStrategy.
template <typename T>
consteval auto naming_strategy_of() {
    constexpr std::meta::info strategy = json_object_of(^^T).NamingStrategy;
    if constexpr (strategy == std::meta::info{}) {
        return DefaultNamingStrategy{};
    } else if constexpr (std::meta::is_type(strategy)) {
        return typename[:strategy:]{};
    } else {
        return std::meta::extract<std::remove_cv_t<typename[:std::meta::type_of(strategy):]>>(strategy);
    }
}

/// Whether a member is serialized under `mode`. JsonIgnore always leaves it
/// out; JsonProperty or JsonRequired always take it in, even when it isn't
/// public; otherwise OptOut takes public members, OptIn none and Fields all.
consteval bool is_selected(std::meta::info member, MemberSerialization mode) {
    if (!std::meta::has_identifier(member) || is_ignored(member)) {
        return false;
    }
    if (mode == MemberSerialization::Fields || has_annotation<JsonProperty>(member) || is_marked_required(member)) {
        return true;
    }
    return mode == MemberSerialization::OptOut && std::meta::is_public(member);
}

/// The named, non-static data members of `type` and of its public bases
/// that `mode` selects, bases first and each class in declaration order.
consteval void collect_members(std::meta::info type, MemberSerialization mode, std::vector<std::meta::info>& out) {
    const auto ctx = std::meta::access_context::unchecked();
    for (const std::meta::info base : std::meta::bases_of(type, ctx)) {
        if (std::meta::is_public(base)) {
            collect_members(std::meta::type_of(base), mode, out);
        }
    }
    for (const std::meta::info member : std::meta::nonstatic_data_members_of(type, ctx)) {
        if (is_selected(member, mode)) {
            out.push_back(member);
        }
    }
}

/// Copies text into a std::string one character at a time. Constructing a
/// std::string from a static string's address compares the address with
/// null, which sanitizer builds can't evaluate at compile time.
consteval std::string copy_to_string(std::string_view text) {
    std::string out;
    for (const char c : text) {
        out += c;
    }
    return out;
}

/// The result of checking member names: the members to serialize, and the
/// first name two unrelated members share, if any.
struct member_list {
    std::vector<std::meta::info> members;
    std::vector<std::string> names;
    std::string duplicate_name;
};

/// A member hides another with its name when its class derives from the
/// other's. Two members with one name where neither hides the other are a
/// duplicate. Sorting by name keeps this O(n log n).
consteval member_list resolve_member_names(std::vector<std::meta::info> members, std::vector<std::string> names) {
    // Sort plain (name, index) pairs: a comparator that touched reflections
    // would have to be consteval, which the algorithms don't allow.
    std::vector<std::pair<std::string_view, std::size_t>> sorted;
    for (std::size_t i = 0; i < members.size(); ++i) {
        sorted.emplace_back(names[i], i);
    }
    std::ranges::sort(sorted);
    std::vector<std::size_t> order;
    for (const auto& entry : sorted) {
        order.push_back(entry.second);
    }

    std::vector<bool> hidden(members.size(), false);
    std::string duplicate;
    for (std::size_t start = 0; start < order.size();) {
        std::size_t end = start + 1;
        while (end < order.size() && sorted[end].first == sorted[start].first) {
            ++end;
        }
        // The group's most derived member must derive from every other.
        std::size_t winner = order[start];
        for (std::size_t k = start + 1; k < end; ++k) {
            const std::size_t candidate = order[k];
            const auto winner_class = std::meta::parent_of(members[winner]);
            const auto candidate_class = std::meta::parent_of(members[candidate]);
            if (std::meta::is_base_of_type(winner_class, candidate_class) && winner_class != candidate_class) {
                winner = candidate;
            }
        }
        for (std::size_t k = start; k < end; ++k) {
            const std::size_t other = order[k];
            if (other == winner) {
                continue;
            }
            const auto winner_class = std::meta::parent_of(members[winner]);
            const auto other_class = std::meta::parent_of(members[other]);
            if (winner_class != other_class && std::meta::is_base_of_type(other_class, winner_class)) {
                hidden[other] = true;
            } else if (duplicate.empty()) {
                duplicate = copy_to_string(sorted[start].first);
            }
        }
        start = end;
    }

    member_list result;
    result.duplicate_name = duplicate;
    for (std::size_t i = 0; i < members.size(); ++i) {
        if (!hidden[i]) {
            result.members.push_back(members[i]);
            result.names.push_back(names[i]);
        }
    }
    return result;
}

/// T's members and their JSON names. The class's own MemberSerialization
/// and naming strategy apply to its base members too.
template <typename T>
consteval member_list member_list_of() {
    std::vector<std::meta::info> members;
    collect_members(^^T, json_object_of(^^T).MemberSerialization.value_or(MemberSerialization::OptOut), members);
    constexpr auto strategy = naming_strategy_of<T>();
    std::vector<std::string> names;
    for (const std::meta::info member : members) {
        names.push_back(property_name_of(strategy, member));
    }
    return resolve_member_names(std::move(members), std::move(names));
}

/// A message for the first annotation misuse among T's data members, or
/// empty: an annotation type repeated on one member.
consteval std::string annotation_misuse(std::meta::info type) {
    const auto ctx = std::meta::access_context::unchecked();
    for (const std::meta::info base : std::meta::bases_of(type, ctx)) {
        if (std::string message = annotation_misuse(std::meta::type_of(base)); !message.empty()) {
            return message;
        }
    }
    for (const std::meta::info member : std::meta::nonstatic_data_members_of(type, ctx)) {
        if (const std::string_view repeated = repeated_annotation(member); !repeated.empty()) {
            return "reflect_json: the member '" + std::string(std::meta::identifier_of(member)) + "' of '" +
                   std::string(std::meta::display_string_of(type)) + "' has more than one " + std::string(repeated) +
                   " annotation";
        }
    }
    return {};
}

consteval std::string duplicate_member_message(std::meta::info type, const char* name) {
    return "reflect_json: the JSON property name '" + copy_to_string(name) + "' is used twice in '" +
           std::string(std::meta::display_string_of(type)) + "'";
}

/// member_list in a form a constexpr variable can hold.
struct resolved_members {
    std::span<const std::meta::info> members;
    std::span<const char* const> names;
    const char* duplicate_name;
};

template <typename T>
consteval resolved_members resolve_members() {
    const member_list list = member_list_of<T>();
    std::vector<const char*> names;
    for (const std::string& name : list.names) {
        names.push_back(std::define_static_string(name));
    }
    return {std::define_static_array(list.members), std::define_static_array(names),
            std::define_static_string(list.duplicate_name)};
}

/// The members of class `T` that the serializer reads and writes.
///
/// Two members that would write the same property name are a compile
/// error, except that a member hides one with its name in a base class.
template <typename T>
struct object_contract {
    static_assert(std::is_class_v<T>, "reflect_json: object_contract needs a class type");
    static_assert(annotation_misuse(^^T).empty(), annotation_misuse(^^T));
    static constexpr resolved_members resolved = resolve_members<T>();
    static_assert(resolved.duplicate_name[0] == '\0', duplicate_member_message(^^T, resolved.duplicate_name));

    /// The members, bases first, each class in declaration order.
    static constexpr std::span<const std::meta::info> members = resolved.members;
    /// Their JSON names, after renaming and naming strategies.
    static constexpr std::span<const char* const> names = resolved.names;
};

/// 0, 1, ... for each member of T. Expanding over indices and looking each
/// member up in a constexpr variable keeps the consteval-only member list
/// out of runtime code, which sanitizer builds otherwise reject.
template <typename T>
inline constexpr auto member_indices =
    std::define_static_array(std::views::iota(std::size_t{0}, object_contract<T>::members.size()));

/// Whether a member can be read into: not const and not a reference.
consteval bool is_writable_member(std::meta::info member) {
    const auto type = std::meta::type_of(member);
    return !std::meta::is_const(type) && !std::meta::is_reference_type(type);
}


} // namespace reflect_json::detail
