// Methods called before and after a class is written or read.
#pragma once

#include <reflect_json/serialization/annotations.hpp>

#include <cstddef>
#include <meta>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace reflect_json {

/// Marks a method called before its object is written. It must be a
/// non-virtual const method without parameters that returns void, and may
/// be private. A base class's methods are called first.
struct OnSerializing {};

/// Marks a method called after its object is written; see OnSerializing.
struct OnSerialized {};

/// Marks a method called before its object's members are read: after the
/// object is created. It must be a non-virtual method without parameters
/// that returns void, and may be private. A base class's methods are called
/// first.
struct OnDeserializing {};

/// Marks a method called after its object's members are read; see
/// OnDeserializing.
struct OnDeserialized {};

namespace detail {

/// The methods of a class and its public bases that have annotations, bases
/// first.
consteval void collect_annotated_methods(std::meta::info type, std::vector<std::meta::info>& out) {
    const auto ctx = std::meta::access_context::unchecked();
    for (const std::meta::info base : std::meta::bases_of(type, ctx)) {
        if (std::meta::is_public(base)) {
            collect_annotated_methods(std::meta::type_of(base), out);
        }
    }
    for (const std::meta::info member : std::meta::members_of(type, ctx)) {
        if (std::meta::is_function(member) && !std::meta::is_constructor(member) &&
            !std::meta::is_destructor(member) && !std::meta::annotations_of(member).empty()) {
            out.push_back(member);
        }
    }
}

template <typename T>
inline constexpr auto annotated_methods = [] consteval {
    std::vector<std::meta::info> found;
    collect_annotated_methods(^^T, found);
    return std::define_static_array(found);
}();

/// T's methods with annotation A.
template <typename T, typename A>
inline constexpr auto callbacks = [] consteval {
    std::vector<std::meta::info> found;
    for (const std::meta::info method : annotated_methods<T>) {
        if (has_annotation<A>(method)) {
            found.push_back(method);
        }
    }
    return std::define_static_array(found);
}();

/// Why a method can't be a callback, or an empty string.
consteval const char* callback_error(std::meta::info method, bool must_be_const) {
    const char* problem = nullptr;
    if (std::meta::is_static_member(method)) {
        problem = "can't be static";
    } else if (std::meta::is_virtual(method)) {
        problem = "can't be virtual";
    } else if (!std::meta::parameters_of(method).empty()) {
        problem = "can't have parameters";
    } else if (std::meta::return_type_of(method) != ^^void) {
        problem = "must return void";
    } else if (must_be_const && !std::meta::is_const(method)) {
        problem = "must be const";
    } else {
        return std::define_static_string(std::string_view());
    }
    return std::define_static_string("reflect_json: the callback '" +
                                     std::string(std::meta::display_string_of(method)) + "' " + problem);
}

template <std::meta::info Method, typename T>
void call_callback(T& object) {
    static_assert(callback_error(Method, std::is_const_v<T>)[0] == '\0',
                  std::string_view(callback_error(Method, std::is_const_v<T>)));
    // A pointer to the method reaches private ones too.
    constexpr auto method = &[:Method:];
    (object.*method)();
}

/// Calls the methods of `object` with annotation A.
template <typename A, typename T>
void call_callbacks(T& object) {
    using C = std::remove_const_t<T>;
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (call_callback<callbacks<C, A>[I]>(object), ...);
    }(std::make_index_sequence<callbacks<C, A>.size()>());
}

} // namespace detail

} // namespace reflect_json
