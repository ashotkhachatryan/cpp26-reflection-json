// Names of types.
#pragma once

#include <cstddef>
#include <meta>
#include <string>
#include <string_view>
#include <vector>

namespace reflect_json::detail {

/// Replaces every `from` in `text` with `to`.
consteval std::string replace_all(std::string text, std::string_view from, std::string_view to) {
    for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
        text.replace(at, from.size(), to);
    }
    return text;
}

/// A type's name as people write it: `std::string` for the standard
/// library's string, no inline namespaces, no `{anonymous}::`, and `>>`.
consteval std::string readable_type_name(std::string_view name) {
    std::string text(name);
    text = replace_all(text, "std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char> >",
                       "std::string");
    text = replace_all(text, "std::__cxx11::basic_string<char>", "std::string");
    text = replace_all(text, "std::__cxx11::", "std::");
    text = replace_all(text, "{anonymous}::", "");
    text = replace_all(text, " >", ">");
    return text;
}

/// The C++ name of T, for error messages.
template <typename T>
inline constexpr const char* type_name =
    std::define_static_string(readable_type_name(std::meta::display_string_of(^^T)));

/// How many of a standard template's arguments aren't defaults that its
/// name leaves out, or all of them for other templates.
consteval std::size_t named_arguments(std::string_view name, std::size_t count) {
    constexpr std::string_view one[] = {"vector", "deque", "list", "forward_list", "set", "multiset",
                                        "unordered_set", "unordered_multiset", "unique_ptr"};
    constexpr std::string_view two[] = {"map", "multimap", "unordered_map", "unordered_multimap"};
    for (const std::string_view other : one) {
        if (name == other) {
            return 1;
        }
    }
    for (const std::string_view other : two) {
        if (name == other) {
            return 2;
        }
    }
    return count;
}

/// Whether something is declared in namespace std (or in one inside it).
consteval bool is_in_std(std::meta::info entity) {
    std::meta::info scope = entity;
    while (scope != ^^::) {
        scope = std::meta::parent_of(scope);
        if (scope == ^^std) {
            return true;
        }
    }
    return false;
}

consteval std::string make_type_name(std::meta::info type) {
    type = std::meta::dealias(type);
    if (type == std::meta::dealias(^^std::string)) {
        return "string";
    }
    if (std::meta::has_template_arguments(type)) {
        const std::meta::info primary = std::meta::template_of(type);
        const std::vector<std::meta::info> arguments = std::meta::template_arguments_of(type);
        const std::size_t count = is_in_std(primary)
                                      ? named_arguments(std::meta::identifier_of(primary), arguments.size())
                                      : arguments.size();
        std::string name = make_type_name(primary) + "<";
        for (std::size_t i = 0; i < count; ++i) {
            name += i == 0 ? "" : ",";
            name += std::meta::is_type(arguments[i]) ? make_type_name(arguments[i])
                                                     : std::string(std::meta::display_string_of(arguments[i]));
        }
        return name + ">";
    }
    if (!std::meta::has_identifier(type)) {
        return std::string(std::meta::display_string_of(type)); // a fundamental type, or one made from others
    }
    std::string name(std::meta::identifier_of(type));
    if (is_in_std(type)) {
        return name;
    }
    for (std::meta::info scope = std::meta::parent_of(type); scope != ^^::; scope = std::meta::parent_of(scope)) {
        if (std::meta::has_template_arguments(scope)) {
            return make_type_name(scope) + "." + name;
        }
        if (std::meta::has_identifier(scope)) {
            name = std::string(std::meta::identifier_of(scope)) + "." + name;
        }
    }
    return name;
}

/// T's default name in the type registry.
template <typename T>
inline constexpr const char* json_type_name = std::define_static_string(make_type_name(^^T));

} // namespace reflect_json::detail
