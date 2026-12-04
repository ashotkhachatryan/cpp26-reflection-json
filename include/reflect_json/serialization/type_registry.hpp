// The types that JSON can name with "$type".
#pragma once

#include <reflect_json/serialization/registered_types.hpp>
#include <reflect_json/serialization/serializer.hpp>
#include <reflect_json/serialization/type_name.hpp>

#include <cstddef>
#include <meta>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <vector>

namespace reflect_json {

namespace detail {

template <typename T>
void write_registered(JsonWriter& writer, const void* object, const serialization_context& context) {
    write_value(writer, *static_cast<const T*>(object), context);
}

template <typename T>
void* create_registered(JsonReader& reader, const serialization_context& context) {
    return new T(create_value<T>(reader, context));
}

template <typename T>
void populate_registered(JsonReader& reader, void* object, const serialization_context& context) {
    read_current(reader, *static_cast<T*>(object), context);
}

template <typename T, typename B>
void* upcast(void* object) {
    return static_cast<B*>(static_cast<T*>(object));
}

consteval void collect_bases(std::meta::info type, std::vector<std::meta::info>& out) {
    for (const std::meta::info base : std::meta::bases_of(type, std::meta::access_context::unchecked())) {
        if (std::meta::is_public(base)) {
            const std::meta::info base_type = std::meta::dealias(std::meta::type_of(base));
            bool known = false;
            for (const std::meta::info other : out) {
                known = known || other == base_type;
            }
            if (!known) {
                out.push_back(base_type);
            }
            collect_bases(base_type, out);
        }
    }
}

template <typename T>
inline constexpr auto public_bases = [] consteval {
    std::vector<std::meta::info> found;
    if constexpr (std::is_class_v<T>) {
        collect_bases(^^T, found);
    }
    return std::define_static_array(found);
}();

/// Adds B to a type's bases, unless T has it more than once.
template <typename T, typename B>
void add_base(registered_type& type) {
    if constexpr (std::is_convertible_v<T*, B*>) {
        type.bases.push_back({typeid(B), &upcast<T, B>});
    }
}

template <typename T>
registered_type make_registered_type(std::string name) {
    static_assert(!std::is_reference_v<T> && !std::is_const_v<T> && !std::is_pointer_v<T>,
                  "reflect_json: RegisterType needs a type that isn't const, a pointer or a reference");
    static_assert(!std::is_abstract_v<T>, "reflect_json: an abstract class can't be registered");
    registered_type type{std::move(name), typeid(T), {}, &write_registered<T>, &create_registered<T>,
                         can_make<T>() ? &make_object<T> : nullptr, &populate_registered<T>,
                         [](void* object) { delete static_cast<T*>(object); }};
    type.bases.push_back({typeid(T), &upcast<T, T>});
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (add_base<T, typename[:public_bases<T>[I]:]>(type), ...);
    }(std::make_index_sequence<public_bases<T>.size()>());
    return type;
}

consteval void collect_derived(std::meta::info scope, std::meta::info base, std::vector<std::meta::info>& out) {
    for (const std::meta::info member : std::meta::members_of(scope, std::meta::access_context::unchecked())) {
        if (std::meta::is_namespace(member)) {
            collect_derived(member, base, out);
        } else if (std::meta::is_type(member) && !std::meta::is_type_alias(member) &&
                   std::meta::is_class_type(member) && std::meta::is_complete_type(member) &&
                   std::meta::is_base_of_type(base, member) && !std::meta::is_abstract_type(member)) {
            out.push_back(member);
        }
    }
}

template <std::meta::info Namespace, typename Base>
inline constexpr auto derived_types = [] consteval {
    std::vector<std::meta::info> found;
    collect_derived(Namespace, ^^Base, found);
    return std::define_static_array(found);
}();

} // namespace detail

/// Lets JSON name T with "$type", as `name`, and pointers to T's public
/// bases be read and written as a T. Throws std::invalid_argument if the name
/// belongs to another type. Safe to call from several threads.
template <typename T>
void RegisterType(std::string name) {
    detail::type_registry::instance().add(detail::make_registered_type<T>(std::move(name)));
}

/// RegisterType() with T's default name: its qualified name with dots, such
/// as `shop.Page<shop.Item>`. Standard types go without their namespace and
/// default arguments, as in `vector<string>`.
template <typename T>
void RegisterType() {
    RegisterType<T>(detail::json_type_name<T>);
}

/// Registers, by their default names, every complete class that isn't
/// abstract, derives from Base (or is Base) and was declared so far in a
/// namespace or the namespaces in it: `RegisterNamespace<^^zoo, zoo::Animal>()`.
template <std::meta::info Namespace, typename Base>
void RegisterNamespace() {
    static_assert(std::meta::is_namespace(Namespace), "reflect_json: RegisterNamespace needs a namespace");
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (RegisterType<typename[:detail::derived_types<Namespace, Base>[I]:]>(), ...);
    }(std::make_index_sequence<detail::derived_types<Namespace, Base>.size()>());
}

} // namespace reflect_json
