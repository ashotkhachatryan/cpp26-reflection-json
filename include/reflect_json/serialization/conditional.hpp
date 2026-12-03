// Members written only when the class says so.
#pragma once

#include <reflect_json/serialization/annotations.hpp>

#include <cstddef>
#include <meta>
#include <string>
#include <string_view>
#include <vector>

namespace reflect_json::detail {

/// The public methods named ShouldSerialize... and the public bool data
/// members named ...Specified of a class and its public bases. A derived
/// class's come first.
consteval void collect_conditions(std::meta::info type, std::vector<std::meta::info>& out) {
    const auto ctx = std::meta::access_context::unchecked();
    for (const std::meta::info member : std::meta::members_of(type, ctx)) {
        if (!std::meta::has_identifier(member) || !std::meta::is_public(member)) {
            continue;
        }
        const std::string_view name = std::meta::identifier_of(member);
        const bool method = std::meta::is_function(member) && name.starts_with("ShouldSerialize") &&
                            std::meta::parameters_of(member).empty() && std::meta::return_type_of(member) == ^^bool;
        const bool flag = std::meta::is_nonstatic_data_member(member) && name.ends_with("Specified") &&
                          std::meta::type_of(member) == (^^bool) && !std::meta::is_bit_field(member);
        if (method || flag) {
            out.push_back(member);
        }
    }
    for (const std::meta::info base : std::meta::bases_of(type, ctx)) {
        if (std::meta::is_public(base)) {
            collect_conditions(std::meta::type_of(base), out);
        }
    }
}

template <typename T>
inline constexpr auto conditions = [] consteval {
    std::vector<std::meta::info> found;
    collect_conditions(^^T, found);
    return std::define_static_array(found);
}();

/// The condition of T with the name `prefix` + `name` + `suffix`, or a null
/// reflection.
template <typename T>
consteval std::meta::info find_condition(std::string_view prefix, std::string_view name, std::string_view suffix) {
    for (const std::meta::info condition : conditions<T>) {
        const std::string_view candidate = std::meta::identifier_of(condition);
        if (candidate.size() == prefix.size() + name.size() + suffix.size() && candidate.starts_with(prefix) &&
            candidate.ends_with(suffix) && candidate.substr(prefix.size(), name.size()) == name) {
            return condition;
        }
    }
    return {};
}

/// Calls the ShouldSerialize method `Method` of the T at `object`.
template <typename T, std::meta::info Method>
bool call_should_serialize(const void* object) {
    static_assert(std::meta::is_static_member(Method) || std::meta::is_const(Method),
                  "reflect_json: a ShouldSerialize method must be const");
    return static_cast<const T*>(object)->[:Method:]();
}

/// The Specified flag `Member` of the T at `object`.
template <typename T, std::meta::info Member>
bool get_specified(const void* object) {
    return static_cast<const T*>(object)->[:Member:];
}

template <typename T, std::meta::info Member>
void set_specified(void* object) {
    static_cast<T*>(object)->[:Member:] = true;
}

} // namespace reflect_json::detail
