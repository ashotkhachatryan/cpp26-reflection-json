// What the serializer reads and writes for a class, worked out at compile time.
#pragma once

#include <reflect_json/serialization/annotations.hpp>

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

/// The JSON property name of a member: its JsonProperty PropertyName, or
/// else its own name.
consteval std::string_view property_name_of(std::meta::info member) {
    const JsonProperty property = json_property_of(member);
    return property.PropertyName.has_value ? std::string_view(property.PropertyName.value)
                                           : std::meta::identifier_of(member);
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
    std::string duplicate_name;
};

/// A member hides another with its name when its class derives from the
/// other's. Two members with one name where neither hides the other are a
/// duplicate. Sorting by name keeps this O(n log n).
consteval member_list resolve_member_names(std::vector<std::meta::info> members) {
    // Sort plain (name, index) pairs: a comparator that touched reflections
    // would have to be consteval, which the algorithms don't allow.
    std::vector<std::pair<std::string_view, std::size_t>> sorted;
    for (std::size_t i = 0; i < members.size(); ++i) {
        sorted.emplace_back(property_name_of(members[i]), i);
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
        }
    }
    return result;
}

consteval member_list member_list_of(std::meta::info type) {
    std::vector<std::meta::info> members;
    // The class's own MemberSerialization applies to its base members too.
    collect_members(type, json_object_of(type).MemberSerialization.value_or(MemberSerialization::OptOut), members);
    return resolve_member_names(std::move(members));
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

template <typename T>
consteval std::string duplicate_member_message() {
    return "reflect_json: the JSON property name '" + member_list_of(^^T).duplicate_name + "' is used twice in '" +
           std::string(std::meta::display_string_of(^^T)) + "'";
}

/// member_list in a form a constexpr variable can hold.
struct resolved_members {
    std::span<const std::meta::info> members;
    const char* duplicate_name;
};

consteval resolved_members resolve_members(std::meta::info type) {
    const member_list list = member_list_of(type);
    return {std::define_static_array(list.members), std::define_static_string(list.duplicate_name)};
}

/// The members of class `T` that the serializer reads and writes.
///
/// Two members that would write the same property name are a compile
/// error, except that a member hides one with its name in a base class.
template <typename T>
struct object_contract {
    static_assert(std::is_class_v<T>, "reflect_json: object_contract needs a class type");
    static_assert(annotation_misuse(^^T).empty(), annotation_misuse(^^T));
    static constexpr resolved_members resolved = resolve_members(^^T);
    static_assert(resolved.duplicate_name[0] == '\0', duplicate_member_message<T>());

    /// The members, bases first, each class in declaration order.
    static constexpr std::span<const std::meta::info> members = resolved.members;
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
