// The runtime description of a class: one entry per JSON property, built
// once per type from the compile-time contract. Settings act on this table,
// and later resolvers and naming strategies will edit copies of it.
#pragma once

#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/core/json_writer.hpp>
#include <reflect_json/serialization/annotations.hpp>
#include <reflect_json/serialization/contract.hpp>
#include <reflect_json/serialization/settings.hpp>
#include <reflect_json/serialization/type_category.hpp>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace reflect_json::detail {

/// Whether two names are equal ignoring ASCII case.
inline bool equals_ignoring_ascii_case(std::string_view a, std::string_view b) noexcept {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return std::ranges::equal(a, b, {}, lower, lower);
}

/// One JSON property of a class.
struct runtime_property {
    /// The name in JSON.
    std::string property_name;
    /// The C++ member's own name.
    std::string_view underlying_name;
    /// Whether reading may set the member (false for const and reference
    /// members, whose properties are skipped when read).
    bool writable = true;
    /// The settings from the member's annotations; JsonRequired counts as
    /// Required::Always, and a class's JsonObject Item settings (ItemRequired,
    /// ItemNullValueHandling) fill in those its members leave unset.
    setting<Required> required;
    setting<int> order;
    setting<NullValueHandling> null_value_handling;
    setting<DefaultValueHandling> default_value_handling;
    setting<ObjectCreationHandling> object_creation_handling;
    /// Writes the member of the object at `object` (a `const T*`).
    void (*write)(JsonWriter& writer, const void* object, const serialization_context& context) = nullptr;
    /// Reads the value after the property name into the member of the
    /// object at `object` (a `T*`), following this property's settings.
    void (*read)(JsonReader& reader, void* object, const runtime_property& property,
                 const serialization_context& context) = nullptr;
    /// Whether the member of the object at `object` holds null: an empty
    /// optional or smart pointer. Always false for other types.
    bool (*is_null)(const void* object) = nullptr;
    /// Whether the member of the object at `object` equals its default
    /// value. Always false for types without `==`.
    bool (*equals_default)(const void* object) = nullptr;
    /// Sets the member of the object at `object` to its default value.
    void (*set_default)(void* object) = nullptr;

    /// The NullValueHandling for this property: its own, else the call's.
    [[nodiscard]] reflect_json::NullValueHandling
    resolved_null_value_handling(const serialization_context& context) const noexcept {
        return null_value_handling.value_or(context.null_value_handling);
    }

    /// The DefaultValueHandling for this property: its own, else the call's.
    [[nodiscard]] reflect_json::DefaultValueHandling
    resolved_default_value_handling(const serialization_context& context) const noexcept {
        return default_value_handling.value_or(context.default_value_handling);
    }
};

/// The properties of a class, in the order they are written, with a
/// lookup by name.
class runtime_object_contract {
public:
    explicit runtime_object_contract(std::vector<runtime_property> properties)
        : properties_(std::move(properties)), by_name_(properties_.size()) {
        for (std::size_t i = 0; i < by_name_.size(); ++i) {
            by_name_[i] = i;
        }
        std::ranges::sort(by_name_, {}, [this](std::size_t i) { return std::string_view(properties_[i].property_name); });
    }

    [[nodiscard]] const std::vector<runtime_property>& properties() const noexcept { return properties_; }

    /// The class's MissingMemberHandling, if its JsonObject sets one.
    setting<MissingMemberHandling> missing_member_handling;

    /// What happens to a JSON property that matches no member: the class's
    /// setting, else the call's.
    [[nodiscard]] MissingMemberHandling resolved_missing_member_handling(const serialization_context& context) const noexcept {
        return missing_member_handling.value_or(context.missing_member_handling);
    }

    /// The property for a JSON name: an exact match first, then one that
    /// differs only in ASCII case (the first in write order). Null if none.
    [[nodiscard]] const runtime_property* find(std::string_view name) const noexcept {
        const auto key = [this](std::size_t i) { return std::string_view(properties_[i].property_name); };
        const auto it = std::ranges::lower_bound(by_name_, name, {}, key);
        if (it != by_name_.end() && key(*it) == name) {
            return &properties_[*it];
        }
        for (const runtime_property& property : properties_) {
            if (equals_ignoring_ascii_case(property.property_name, name)) {
                return &property;
            }
        }
        return nullptr;
    }

private:
    std::vector<runtime_property> properties_;
    std::vector<std::size_t> by_name_;
};

// Defined by the writer (serializer.hpp) and the reader (deserializer.hpp);
// include serializer.hpp, which brings in both.
template <typename T, std::size_t I>
void write_member(JsonWriter& writer, const void* object, const serialization_context& context);
template <typename T, std::size_t I>
void read_member(JsonReader& reader, void* object, const runtime_property& property,
                 const serialization_context& context);

/// Whether member I of the T at `object` holds null.
template <typename T, std::size_t I>
bool member_is_null(const void* object) {
    constexpr std::meta::info member = object_contract<T>::members[I];
    if constexpr (category_of<std::remove_cvref_t<typename[:std::meta::type_of(member):]>> ==
                  type_category::nullable) {
        return !static_cast<const T*>(object)->[:member:];
    } else {
        return false;
    }
}

/// The member's DefaultValue annotation, or a null reflection.
consteval std::meta::info default_value_annotation(std::meta::info member) {
    for (const std::meta::info annotation : std::meta::annotations_of(member)) {
        const std::meta::info type = std::meta::remove_cv(std::meta::type_of(annotation));
        if (std::meta::has_template_arguments(type) && std::meta::template_of(type) == ^^DefaultValue) {
            return annotation;
        }
    }
    return {};
}

/// The default value of member I of T: its DefaultValue annotation's value
/// converted to the member's type, or else the type's value-initialized
/// value.
template <typename T, std::size_t I>
const auto& member_default() {
    constexpr std::meta::info member = object_contract<T>::members[I];
    using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
    constexpr std::meta::info annotation = default_value_annotation(member);
    if constexpr (annotation == std::meta::info{}) {
        static const M value{};
        return value;
    } else {
        using A = std::remove_cv_t<typename[:std::meta::type_of(annotation):]>;
        static const M value = M(std::meta::extract<A>(annotation).Value);
        return value;
    }
}

/// Whether values of M can be compared with `==` all the way down. Library
/// containers declare `==` even when their elements have none, so ranges,
/// pairs and tuples are checked element by element.
template <typename M>
consteval bool deeply_equality_comparable() {
    if constexpr (!std::equality_comparable<M>) {
        return false;
    } else if constexpr (std::ranges::range<M>) {
        return deeply_equality_comparable<std::remove_cv_t<std::ranges::range_value_t<M>>>();
    } else if constexpr (requires { std::tuple_size<M>::value; }) {
        return []<std::size_t... K>(std::index_sequence<K...>) {
            return (deeply_equality_comparable<std::remove_cv_t<std::tuple_element_t<K, M>>>() && ...);
        }(std::make_index_sequence<std::tuple_size_v<M>>());
    } else if constexpr (requires { typename M::value_type; } && requires(const M& m) { *m; }) {
        // std::optional, where it isn't a range.
        return deeply_equality_comparable<typename M::value_type>();
    } else {
        return true;
    }
}

/// Whether member I of the T at `object` equals its default value.
template <typename T, std::size_t I>
bool member_equals_default(const void* object) {
    constexpr std::meta::info member = object_contract<T>::members[I];
    using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
    if constexpr (deeply_equality_comparable<M>()) {
        const M& current = static_cast<const T*>(object)->[:member:];
        return current == member_default<T, I>();
    } else {
        return false;
    }
}

/// Copies `value` into `target`, element by element for C arrays.
template <typename M>
void assign_copy(M& target, const M& value) {
    if constexpr (std::is_array_v<M>) {
        for (std::size_t i = 0; i < std::extent_v<M>; ++i) {
            assign_copy(target[i], value[i]);
        }
    } else {
        target = value;
    }
}

/// Sets member I of the T at `object` to its default value. Members that
/// can't be read into are left alone.
template <typename T, std::size_t I>
void set_member_default(void* object) {
    constexpr std::meta::info member = object_contract<T>::members[I];
    using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
    if constexpr (is_writable_member(member)) {
        T& target = *static_cast<T*>(object);
        if constexpr (std::is_array_v<M> || std::is_copy_assignable_v<M>) {
            if constexpr (std::meta::is_bit_field(member)) {
                target.[:member:] = member_default<T, I>();
            } else {
                assign_copy(target.[:member:], member_default<T, I>());
            }
        } else {
            static_assert(default_value_annotation(member) == std::meta::info{},
                          "reflect_json: DefaultValue needs a member type that can be copied");
            target.[:member:] = M{};
        }
    }
}

/// Builds the runtime contract of T from its compile-time contract.
template <typename T>
runtime_object_contract make_runtime_contract() {
    std::vector<runtime_property> properties;
    properties.reserve(member_indices<T>.size());
    constexpr setting<NullValueHandling> item_null_value_handling = [] consteval {
        return json_object_of(^^T).ItemNullValueHandling;
    }();
    constexpr setting<Required> item_required = [] consteval { return json_object_of(^^T).ItemRequired; }();
    constexpr setting<MissingMemberHandling> missing_member_handling = [] consteval {
        return json_object_of(^^T).MissingMemberHandling;
    }();
    template for (constexpr std::size_t index : member_indices<T>) {
        constexpr std::meta::info member = object_contract<T>::members[index];
        constexpr const char* name = std::define_static_string(property_name_of(member));
        constexpr const char* underlying = std::define_static_string(std::meta::identifier_of(member));
        constexpr JsonProperty annotation = json_property_of(member);
        runtime_property property;
        property.property_name = name;
        property.underlying_name = underlying;
        property.writable = is_writable_member(member);
        property.required = annotation.Required.has_value ? annotation.Required : item_required;
        if constexpr (is_marked_required(member)) {
            property.required = Required::Always;
        }
        property.order = annotation.Order;
        property.null_value_handling =
            annotation.NullValueHandling.has_value ? annotation.NullValueHandling : item_null_value_handling;
        property.default_value_handling = annotation.DefaultValueHandling;
        property.object_creation_handling = annotation.ObjectCreationHandling;
        property.write = &write_member<T, index>;
        property.read = &read_member<T, index>;
        property.is_null = &member_is_null<T, index>;
        property.equals_default = &member_equals_default<T, index>;
        property.set_default = &set_member_default<T, index>;
        properties.push_back(std::move(property));
    }
    runtime_object_contract contract(std::move(properties));
    contract.missing_member_handling = missing_member_handling;
    return contract;
}

/// T's runtime contract, built on first use and shared after that.
template <typename T>
const runtime_object_contract& runtime_contract_of() {
    static const runtime_object_contract contract = make_runtime_contract<T>();
    return contract;
}

} // namespace reflect_json::detail
