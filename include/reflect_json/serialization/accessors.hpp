// Properties reached through member functions rather than data members.
#pragma once

#include <reflect_json/serialization/callbacks.hpp>
#include <reflect_json/serialization/contract.hpp>

#include <cstddef>
#include <meta>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace reflect_json {

/// Marks a const method without parameters whose result is written as a
/// property. The name is PropertyName, or else the method's name without a
/// leading `get_`. The method may be private.
struct JsonGetter {
    detail::setting<const char*> PropertyName = {};
};

/// Marks a method with one parameter that is called with the value read for
/// a property. The name is PropertyName, or else the method's name without a
/// leading `set_`. The method may be private.
struct JsonSetter {
    detail::setting<const char*> PropertyName = {};
};

namespace detail {

/// One property made of methods. Any of them may be a null reflection.
struct accessor {
    std::meta::info getter{};
    std::meta::info setter{};
    /// A non-const method returning a reference, whose value is read in place.
    std::meta::info filler{};
    /// The name in C++, and in JSON.
    const char* underlying_name = nullptr;
    const char* name = nullptr;
    /// Whether an annotation gives the JSON name.
    bool specified = false;
};

consteval bool is_plain_method(std::meta::info method) {
    return std::meta::is_function(method) && std::meta::has_identifier(method) &&
           !std::meta::is_static_member(method) && !std::meta::is_constructor(method) &&
           !std::meta::is_destructor(method) && !is_ignored(method);
}

consteval bool is_getter(std::meta::info method) {
    return is_plain_method(method) && std::meta::is_const(method) && std::meta::parameters_of(method).empty() &&
           std::meta::return_type_of(method) != (^^void) &&
           !std::meta::identifier_of(method).starts_with("ShouldSerialize");
}

consteval bool is_setter(std::meta::info method) {
    return is_plain_method(method) && !std::meta::is_const(method) && std::meta::parameters_of(method).size() == 1 &&
           std::meta::return_type_of(method) == ^^void;
}

consteval bool is_filler(std::meta::info method) {
    if (!is_plain_method(method) || std::meta::is_const(method) || !std::meta::parameters_of(method).empty()) {
        return false;
    }
    const std::meta::info type = std::meta::return_type_of(method);
    return std::meta::is_lvalue_reference_type(type) && !std::meta::is_const(std::meta::remove_reference(type));
}

/// A method's name without `prefix`.
consteval std::string_view without_prefix(std::meta::info method, std::string_view prefix) {
    std::string_view name = std::meta::identifier_of(method);
    if (name.size() > prefix.size() && name.starts_with(prefix)) {
        name.remove_prefix(prefix.size());
    }
    return name;
}

/// A JsonGetter or JsonSetter's PropertyName, or else the C++ name.
template <typename A>
consteval std::string_view annotated_name(std::meta::info method, std::string_view name) {
    const A annotation = std::meta::extract<A>(annotations_of_type<A>(method)[0]);
    return annotation.PropertyName.has_value ? std::string_view(annotation.PropertyName.value) : name;
}

struct accessor_list {
    std::vector<accessor> accessors;
    std::string error;
};

/// Adds the accessors of `type` and its public bases, bases first. One with
/// the C++ name of a base's takes its place.
template <typename Strategy>
consteval void collect_accessors(std::meta::info type, bool by_name, MemberSerialization mode,
                                 const Strategy& strategy, accessor_list& out) {
    const auto ctx = std::meta::access_context::unchecked();
    for (const std::meta::info base : std::meta::bases_of(type, ctx)) {
        if (std::meta::is_public(base)) {
            collect_accessors(std::meta::type_of(base), by_name, mode, strategy, out);
        }
    }
    std::vector<std::meta::info> methods;
    for (const std::meta::info member : std::meta::members_of(type, ctx)) {
        if (is_plain_method(member)) {
            methods.push_back(member);
        }
    }
    const auto fail = [&](std::meta::info method, std::string_view problem) {
        if (out.error.empty()) {
            out.error = "reflect_json: '" + std::string(std::meta::identifier_of(method)) + "' of '" +
                        std::string(std::meta::display_string_of(type)) + "' " + std::string(problem);
        }
    };
    // The setter for a property: an annotated one with its name, or else the
    // one found by name.
    const auto find_setter = [&](std::meta::info getter, std::string_view cpp_name, std::string_view key) {
        std::meta::info found{};
        for (const std::meta::info method : methods) {
            if (has_annotation<JsonSetter>(method) &&
                annotated_name<JsonSetter>(method, without_prefix(method, "set_")) == key) {
                return method;
            }
        }
        const bool prefixed = cpp_name.size() != std::meta::identifier_of(getter).size();
        const std::string wanted = (prefixed ? "set_" : "") + std::string(cpp_name);
        for (const std::meta::info method : methods) {
            if (is_setter(method) && !has_annotation<JsonSetter>(method) &&
                (std::meta::is_public(method)) && std::meta::identifier_of(method) == wanted) {
                if (found != std::meta::info{}) {
                    fail(method, "has more than one setter; mark one JsonSetter");
                }
                found = method;
            }
        }
        return found;
    };
    const auto add = [&](const accessor& entry) {
        for (accessor& other : out.accessors) {
            if (std::string_view(other.name) == std::string_view(entry.name)) {
                const std::meta::info mine = entry.getter != std::meta::info{} ? entry.getter : entry.setter;
                const std::meta::info theirs = other.getter != std::meta::info{} ? other.getter : other.setter;
                if (std::meta::parent_of(mine) == std::meta::parent_of(theirs)) {
                    fail(mine, "is a property whose JSON name is used twice");
                }
                other = entry;
                return;
            }
        }
        out.accessors.push_back(entry);
    };
    for (const std::meta::info method : methods) {
        const bool marked = has_annotation<JsonGetter>(method);
        const bool property = has_annotation<JsonProperty>(method);
        if (marked && !is_getter(method)) {
            fail(method, "can't be a JsonGetter: it must be const, take no arguments and return a value");
            continue;
        }
        const bool named = by_name && is_getter(method) && std::meta::is_public(method) &&
                           (mode != MemberSerialization::OptIn || property);
        if (!marked && !named) {
            continue;
        }
        const std::string_view cpp_name = without_prefix(method, "get_");
        const std::string_view key = marked ? annotated_name<JsonGetter>(method, cpp_name) : cpp_name;
        const JsonProperty annotation = json_property_of(method);
        const bool specified = annotation.PropertyName.has_value ||
                               (marked && std::meta::extract<JsonGetter>(annotations_of_type<JsonGetter>(method)[0])
                                              .PropertyName.has_value);
        accessor entry;
        entry.getter = method;
        entry.setter = find_setter(method, cpp_name, key);
        if (entry.setter == std::meta::info{}) {
            for (const std::meta::info other : methods) {
                if (is_filler(other) && std::meta::is_public(other) &&
                    std::meta::identifier_of(other) == std::meta::identifier_of(method)) {
                    entry.filler = other;
                }
            }
        }
        entry.specified = specified;
        entry.underlying_name = std::define_static_string(cpp_name);
        entry.name = std::define_static_string(strategy.GetPropertyName(
            annotation.PropertyName.has_value ? std::string_view(annotation.PropertyName.value) : key, specified));
        add(entry);
    }
    // Setters without a getter.
    for (const std::meta::info method : methods) {
        if (!has_annotation<JsonSetter>(method)) {
            continue;
        }
        if (!is_setter(method)) {
            fail(method, "can't be a JsonSetter: it must take one argument and return void");
            continue;
        }
        bool used = false;
        for (const accessor& entry : out.accessors) {
            used = used || entry.setter == method;
        }
        if (!used) {
            const std::string_view cpp_name = without_prefix(method, "set_");
            const std::string_view key = annotated_name<JsonSetter>(method, cpp_name);
            accessor entry;
            entry.setter = method;
            entry.underlying_name = std::define_static_string(cpp_name);
            entry.name = std::define_static_string(strategy.GetPropertyName(key, key != cpp_name));
            add(entry);
        }
    }
}

struct resolved_accessors {
    std::span<const accessor> accessors;
    const char* error;
};

template <typename T>
inline constexpr resolved_accessors accessors_of = [] consteval -> resolved_accessors {
    constexpr JsonObject object = json_object_of(^^T);
    accessor_list list;
    collect_accessors(^^T, object.Accessors, object.MemberSerialization.value_or(MemberSerialization::OptOut),
                      naming_strategy_of<T>(), list);
    for (const accessor& entry : list.accessors) {
        for (const char* name : object_contract<T>::names) {
            if (list.error.empty() && std::string_view(name) == std::string_view(entry.name)) {
                list.error = duplicate_member_message(^^T, name);
            }
        }
    }
    return {std::define_static_array(list.accessors), std::define_static_string(list.error)};
}();

/// The method that stands for accessor I of T: the one with its annotations.
template <typename T, std::size_t I>
inline constexpr std::meta::info accessor_method = accessors_of<T>.accessors[I].getter != std::meta::info{}
                                                       ? accessors_of<T>.accessors[I].getter
                                                       : accessors_of<T>.accessors[I].setter;

/// Calls getter I. (A pointer to the method reaches private ones too.)
template <typename T, std::size_t I>
decltype(auto) call_getter(const void* object) {
    constexpr auto method = &[:accessors_of<T>.accessors[I].getter:];
    return (static_cast<const T*>(object)->*method)();
}

/// The type setter I's parameter is read as.
template <typename T, std::size_t I>
using setter_value_t =
    std::remove_cvref_t<typename[:std::meta::type_of(std::meta::parameters_of(accessors_of<T>.accessors[I].setter)[0]):]>;

template <typename T, std::size_t I>
void call_setter(void* object, setter_value_t<T, I>&& value) {
    constexpr auto method = &[:accessors_of<T>.accessors[I].setter:];
    if constexpr (requires { (static_cast<T*>(object)->*method)(std::move(value)); }) {
        (static_cast<T*>(object)->*method)(std::move(value));
    } else {
        (static_cast<T*>(object)->*method)(value); // takes a non-const reference
    }
}

} // namespace detail

} // namespace reflect_json
