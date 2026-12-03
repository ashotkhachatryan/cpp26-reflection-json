// Names of types.
#pragma once

#include <cstddef>
#include <meta>
#include <string>
#include <string_view>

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

} // namespace reflect_json::detail
