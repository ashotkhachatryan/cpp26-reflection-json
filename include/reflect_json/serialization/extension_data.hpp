// The member that holds an object's JSON properties without a member.
#pragma once

#include <reflect_json/serialization/contract.hpp>
#include <reflect_json/serialization/type_category.hpp>

#include <meta>
#include <string>
#include <type_traits>

namespace reflect_json::detail {

/// The last JsonExtensionData member of a class, or of its public bases if
/// it has none itself, or a null reflection.
consteval std::meta::info find_extension_data(std::meta::info type) {
    const auto ctx = std::meta::access_context::unchecked();
    std::meta::info found{};
    for (const std::meta::info member : std::meta::nonstatic_data_members_of(type, ctx)) {
        if (has_annotation<JsonExtensionData>(member)) {
            found = member;
        }
    }
    if (found == std::meta::info{}) {
        for (const std::meta::info base : std::meta::bases_of(type, ctx)) {
            if (std::meta::is_public(base)) {
                if (const std::meta::info inner = find_extension_data(std::meta::type_of(base));
                    inner != std::meta::info{}) {
                    found = inner;
                }
            }
        }
    }
    return found;
}

template <typename T>
inline constexpr std::meta::info extension_data_of = find_extension_data(^^T);

/// Whether M is a map with string keys.
template <typename M>
inline constexpr bool is_extension_map = [] {
    if constexpr (category_of<M> == type_category::map) {
        return std::is_same_v<typename M::key_type, std::string>;
    } else {
        return false;
    }
}();

} // namespace reflect_json::detail
