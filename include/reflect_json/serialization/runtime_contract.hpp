// The runtime description of a class: one entry per JSON property, built
// once per type from the compile-time contract. Settings act on this table,
// and later resolvers and naming strategies will edit copies of it.
#pragma once

#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/core/json_writer.hpp>
#include <reflect_json/serialization/accessors.hpp>
#include <reflect_json/serialization/conditional.hpp>
#include <reflect_json/serialization/extension_data.hpp>
#include <reflect_json/serialization/annotations.hpp>
#include <reflect_json/serialization/contract.hpp>
#include <reflect_json/serialization/settings.hpp>
#include <reflect_json/serialization/type_category.hpp>
#include <reflect_json/serialization/type_name.hpp>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace reflect_json::detail {

/// Whether two names are equal ignoring ASCII case.
constexpr bool equals_ignoring_ascii_case(std::string_view a, std::string_view b) noexcept {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return std::ranges::equal(a, b, {}, lower, lower);
}

/// An object being written, or about to be, and its type's name.
struct written_reference {
    ObjectReference object;
    const char* type_name = "";
    /// Whether a std::shared_ptr points to it, so that it may be shared.
    bool shared = false;
    /// Whether it is written as a JSON array.
    bool array = false;
    /// The class's own IsReference.
    setting<bool> is_reference;
};

/// One JSON property of a class.
struct runtime_property {
    /// The name in JSON.
    std::string property_name;
    /// The C++ member's own name.
    std::string_view underlying_name;
    /// Whether an annotation gives the JSON name.
    bool specified_name = false;
    /// Whether the class has its own naming strategy.
    bool class_naming_strategy = false;
    /// The property's type.
    const std::type_info* value_type = nullptr;
    /// The address of the value, given the address for the functions below.
    /// Null if it has none (bit-fields and accessors).
    const void* (*value_address)(const void* address) = nullptr;
    /// What a contract resolver added.
    std::shared_ptr<const JsonConverter<>> converter;
    std::function<bool(const void*)> predicate;
    std::function<bool(const void*)> should_deserialize;
    /// The member's index in object_contract<T>::members.
    std::size_t member_index = 0;
    /// Whether reading may set the member (false for const and reference
    /// members, whose properties are skipped when read).
    bool writable = true;
    /// Whether reading may set the constructor parameter for the member.
    bool writable_parameter = true;
    /// The settings from the member's annotations; JsonRequired counts as
    /// Required::Always, and a class's JsonObject Item settings (ItemRequired,
    /// ItemNullValueHandling) fill in those its members leave unset.
    setting<Required> required;
    setting<int> order;
    setting<NullValueHandling> null_value_handling;
    setting<DefaultValueHandling> default_value_handling;
    setting<ObjectCreationHandling> object_creation_handling;
    setting<ReferenceLoopHandling> reference_loop_handling;
    setting<TypeNameHandling> type_name_handling;
    setting<TypeNameHandling> item_type_name_handling;
    setting<ReferenceLoopHandling> item_reference_loop_handling;
    setting<bool> is_reference;
    setting<bool> item_is_reference;
    /// Where the functions below look, from the start of the object: the
    /// member's own offset when they are shared by every member of its
    /// type, or 0 when they belong to this member and take the object.
    /// Pass them address_in(object).
    std::size_t offset = 0;

    /// Writes the member. Null for a setter without a getter.
    void (*write)(JsonWriter& writer, const void* address, const serialization_context& context) = nullptr;
    /// Reads the value after the property name into the member, following
    /// this property's settings.
    void (*read)(JsonReader& reader, void* address, const runtime_property& property,
                 const serialization_context& context) = nullptr;
    /// Whether the member holds null: an empty optional or smart pointer.
    /// Always false for other types.
    bool (*is_null)(const void* address) = nullptr;
    /// Whether the member equals its default value. Always false for types
    /// without `==`.
    bool (*equals_default)(const void* address) = nullptr;
    /// Sets the member to its default value; does nothing for members that
    /// can't be read into.
    void (*set_default)(void* address) = nullptr;

    /// The object a pointer member leads to. Null for members that can't be
    /// part of a loop.
    written_reference (*reference)(const void* address) = nullptr;
    /// Whether the object at `object` (not address_in) wants the member
    /// written: its class's ShouldSerialize method. Null if it has none.
    bool (*should_serialize)(const void* object) = nullptr;
    /// The member's Specified flag: whether it is written, and set when it is
    /// read. Null if it has none.
    bool (*get_is_specified)(const void* object) = nullptr;
    void (*set_is_specified)(void* object) = nullptr;

    /// The address to pass the functions for the object at `object`.
    [[nodiscard]] const void* address_in(const void* object) const noexcept {
        return static_cast<const char*>(object) + offset;
    }
    [[nodiscard]] void* address_in(void* object) const noexcept { return static_cast<char*>(object) + offset; }

    /// What the property's value needs to know.
    [[nodiscard]] type_state value_state() const {
        return {.member = type_name_handling,
                .items = item_type_name_handling,
                .loop = reference_loop_handling,
                .item_loop = item_reference_loop_handling,
                .is_reference = is_reference,
                .item_is_reference = item_is_reference};
    }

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

    /// Writes the entries of the extension data of the object at `object`.
    /// Null if there are none to write.
    void (*write_extension_data)(JsonWriter& writer, const void* object, const serialization_context& context) = nullptr;
    /// Reads the value after the property name `name` into the extension
    /// data. Null if it isn't read.
    void (*read_extension_data)(JsonReader& reader, void* object, const std::string& name,
                                const serialization_context& context) = nullptr;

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
// include serializer.hpp, which brings in both. The `_at<M>` functions are
// shared by every member of type M and take the member's address; the
// `_member<T, I>` ones belong to one member and take the object's.
template <typename T, std::size_t I>
void write_member(JsonWriter& writer, const void* object, const serialization_context& context);
template <typename T, std::size_t I>
void read_member(JsonReader& reader, void* object, const runtime_property& property,
                 const serialization_context& context);
template <typename T, std::size_t I>
void write_accessor(JsonWriter& writer, const void* object, const serialization_context& context);
template <typename T, std::size_t I>
void read_accessor(JsonReader& reader, void* object, const runtime_property& property,
                   const serialization_context& context);
template <typename T>
void write_extension_data(JsonWriter& writer, const void* object, const serialization_context& context);
template <typename T>
void read_extension_data(JsonReader& reader, void* object, const std::string& name,
                         const serialization_context& context);
template <typename M>
void write_at(JsonWriter& writer, const void* address, const serialization_context& context);
template <typename M>
void read_at(JsonReader& reader, void* address, const runtime_property& property,
             const serialization_context& context);

/// Skips the value after a property name, for members that can't be read
/// into (const and reference members).
inline void skip_property_value(JsonReader& reader, void*, const runtime_property&, const serialization_context&) {
    reader.Skip();
}

/// Does nothing, for members that can't be set to their default.
inline void keep_value(void*) {}

/// Whether an M is a pointer to something that can hold the pointer.
template <typename M>
consteval bool may_loop() {
    if constexpr (category_of<M> == type_category::nullable && !is_optional<M>::value) {
        using V = std::remove_cvref_t<decltype(*std::declval<const M&>())>;
        constexpr type_category category = category_of<V>;
        return category == type_category::object || category == type_category::sequence ||
               category == type_category::map || category == type_category::tuple;
    } else {
        return false;
    }
}

template <typename M>
inline constexpr bool is_shared_ptr = false;
template <typename V>
inline constexpr bool is_shared_ptr<std::shared_ptr<V>> = true;

/// The IsReference of V's JsonObject, if V is a class with one.
template <typename V>
consteval setting<bool> class_is_reference() {
    if constexpr (category_of<V> == type_category::object) {
        return json_object_of(^^V).IsReference;
    } else {
        return {};
    }
}

/// An object's most derived address and type.
template <typename V>
ObjectReference reference_to(const V& value) {
    if constexpr (std::is_polymorphic_v<V>) {
        return {dynamic_cast<const void*>(std::addressof(value)), &typeid(value)};
    } else {
        return {static_cast<const void*>(std::addressof(value)), &typeid(V)};
    }
}

/// The object a pointer leads to, if it can be part of a loop.
template <typename M>
written_reference pointee(const M& pointer) {
    if constexpr (may_loop<M>()) {
        using V = std::remove_cvref_t<decltype(*pointer)>;
        if (pointer) {
            return {reference_to<V>(*pointer), type_name<V>, is_shared_ptr<M>, category_of<V> == type_category::sequence,
                    class_is_reference<V>()};
        }
    }
    return {};
}

template <typename M>
written_reference reference_at(const void* address) {
    return pointee(*static_cast<const M*>(address));
}

template <typename T, std::size_t I>
written_reference member_reference(const void* object) {
    constexpr std::meta::info member = object_contract<T>::members[I];
    return pointee(static_cast<const T*>(object)->[:member:]);
}

template <typename T, std::size_t I>
written_reference accessor_reference(const void* object) {
    decltype(auto) value = call_getter<T, I>(object);
    return pointee(value);
}

/// The value-initialized M: the default of a member without DefaultValue.
template <typename M>
const M& value_initialized() {
    static const M value{};
    return value;
}

/// Whether a variant holds null: std::monostate, or no value at all.
template <typename... Ts>
bool holds_null(const std::variant<Ts...>& value) {
    if (value.valueless_by_exception()) {
        return true;
    }
    if constexpr ((std::same_as<Ts, std::monostate> || ...)) {
        return std::holds_alternative<std::monostate>(value);
    } else {
        return false;
    }
}

/// Whether the M at `address` holds null.
template <typename M>
bool is_null_at(const void* address) {
    if constexpr (category_of<M> == type_category::nullable) {
        return !*static_cast<const M*>(address);
    } else if constexpr (category_of<M> == type_category::variant) {
        return holds_null(*static_cast<const M*>(address));
    } else {
        return false;
    }
}

/// Whether member I of the T at `object` holds null.
template <typename T, std::size_t I>
bool member_is_null(const void* object) {
    constexpr std::meta::info member = object_contract<T>::members[I];
    using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
    if constexpr (category_of<M> == type_category::nullable) {
        return !static_cast<const T*>(object)->[:member:];
    } else if constexpr (category_of<M> == type_category::variant) {
        return holds_null(static_cast<const T*>(object)->[:member:]);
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

/// Whether the M at `address` equals M's value-initialized value.
template <typename M>
bool equals_default_at(const void* address) {
    if constexpr (deeply_equality_comparable<M>()) {
        return *static_cast<const M*>(address) == value_initialized<M>();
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
        if constexpr (default_value_annotation(member) == std::meta::info{} && !std::is_array_v<M>) {
            target.[:member:] = M{};
        } else if constexpr (std::is_array_v<M> || std::is_copy_assignable_v<M>) {
            if constexpr (std::meta::is_bit_field(member)) {
                target.[:member:] = member_default<T, I>();
            } else {
                assign_copy(target.[:member:], member_default<T, I>());
            }
        } else {
            static_assert(false, "reflect_json: DefaultValue needs a member type that can be copied");
        }
    }
}

/// Sets the M at `address` to its value-initialized value.
template <typename M>
void set_default_at(void* address) {
    if constexpr (std::is_array_v<M>) {
        for (auto& element : *static_cast<M*>(address)) {
            set_default_at<std::remove_reference_t<decltype(element)>>(std::addressof(element));
        }
    } else {
        *static_cast<M*>(address) = M{};
    }
}

/// No offset: the member is in a virtual base, or is a bit-field.
inline constexpr std::size_t no_offset = static_cast<std::size_t>(-1);

/// The byte offset of `member` in an object of `type`, adding the offsets
/// of the bases on the way, or no_offset.
consteval std::size_t member_offset(std::meta::info type, std::meta::info member) {
    if (std::meta::is_bit_field(member)) {
        return no_offset;
    }
    if (std::meta::dealias(std::meta::parent_of(member)) == std::meta::dealias(type)) {
        return std::meta::offset_of(member).bytes;
    }
    for (const std::meta::info base : std::meta::bases_of(type, std::meta::access_context::unchecked())) {
        const std::size_t inner = member_offset(std::meta::type_of(base), member);
        if (inner != no_offset) {
            return std::meta::is_virtual(base) ? no_offset
                                               : static_cast<std::size_t>(std::meta::offset_of(base).bytes) + inner;
        }
    }
    return no_offset;
}

/// What the runtime contract needs to know about one member, worked out in
/// one constant evaluation.
struct member_summary {
    const char* name;
    const char* underlying_name;
    JsonProperty annotation;
    bool writable;
    bool marked_required;
    /// Whether the member can use the functions shared by its type: no
    /// DefaultValue, not a reference or bit-field, and at a fixed offset.
    bool shared;
    std::size_t offset;
};

consteval member_summary summarize_member(std::meta::info type, std::meta::info member, const char* name) {
    const std::size_t offset = member_offset(type, member);
    const bool shared = offset != no_offset && !std::meta::is_reference_type(std::meta::type_of(member)) &&
                        default_value_annotation(member) == std::meta::info{} &&
                        converter_annotation(member) == std::meta::info{} &&
                        item_converter_annotation(member) == std::meta::info{};
    return {.name = name,
            .underlying_name = std::define_static_string(std::meta::identifier_of(member)),
            .annotation = json_property_of(member),
            .writable = is_writable_member(member),
            .marked_required = is_marked_required(member),
            .shared = shared,
            .offset = shared ? offset : 0};
}

/// Whether T's JsonObject names a naming strategy.
template <typename T>
inline constexpr bool has_naming_strategy = [] consteval {
    return json_object_of(^^T).NamingStrategy != std::meta::info{};
}();

inline const void* same_address(const void* address) {
    return address;
}

template <typename T, std::size_t I>
const void* member_address(const void* object) {
    constexpr std::meta::info member = object_contract<T>::members[I];
    return std::addressof(static_cast<const T*>(object)->[:member:]);
}

/// The default value of getter I's property.
template <typename T, std::size_t I, typename M>
const M& accessor_default() {
    constexpr std::meta::info annotation = default_value_annotation(accessor_method<T, I>);
    if constexpr (annotation == std::meta::info{}) {
        return value_initialized<M>();
    } else {
        using A = std::remove_cv_t<typename[:std::meta::type_of(annotation):]>;
        static const M value = M(std::meta::extract<A>(annotation).Value);
        return value;
    }
}

template <typename T, std::size_t I>
bool accessor_is_null(const void* object) {
    decltype(auto) value = call_getter<T, I>(object);
    return is_null_at<std::remove_cvref_t<decltype(value)>>(std::addressof(value));
}

template <typename T, std::size_t I>
bool accessor_equals_default(const void* object) {
    using M = std::remove_cvref_t<decltype(call_getter<T, I>(object))>;
    if constexpr (deeply_equality_comparable<M>() && std::is_default_constructible_v<M>) {
        return call_getter<T, I>(object) == accessor_default<T, I, M>();
    } else {
        return false;
    }
}

template <typename T, std::size_t I>
void set_accessor_default(void* object) {
    if constexpr (accessors_of<T>.accessors[I].setter != std::meta::info{}) {
        using M = setter_value_t<T, I>;
        if constexpr (std::is_default_constructible_v<M> && std::is_copy_constructible_v<M>) {
            call_setter<T, I>(object, M(accessor_default<T, I, M>()));
        }
    }
}

/// The property for accessor I of T.
template <typename T, std::size_t I>
runtime_property make_accessor_property() {
    constexpr std::meta::info method = accessor_method<T, I>;
    constexpr bool has_getter = accessors_of<T>.accessors[I].getter != std::meta::info{};
    constexpr bool writable = accessors_of<T>.accessors[I].setter != std::meta::info{} ||
                              accessors_of<T>.accessors[I].filler != std::meta::info{};
    constexpr const char* name = accessors_of<T>.accessors[I].name;
    constexpr const char* underlying_name = accessors_of<T>.accessors[I].underlying_name;
    constexpr JsonProperty annotation = json_property_of(method);
    constexpr bool specified_name = accessors_of<T>.accessors[I].specified || annotation.PropertyName.has_value;
    constexpr bool required = is_marked_required(method);
    constexpr setting<Required> item_required = [] consteval { return json_object_of(^^T).ItemRequired; }();
    constexpr setting<NullValueHandling> item_null = [] consteval {
        return json_object_of(^^T).ItemNullValueHandling;
    }();
    runtime_property property;
    property.property_name = name;
    property.underlying_name = underlying_name;
    property.specified_name = specified_name;
    property.class_naming_strategy = has_naming_strategy<T>;
    property.member_index = object_contract<T>::members.size() + I;
    property.writable = writable;
    property.required = required ? setting<Required>(Required::Always)
                        : annotation.Required.has_value ? annotation.Required
                                                        : item_required;
    property.order = annotation.Order;
    property.null_value_handling = annotation.NullValueHandling.has_value ? annotation.NullValueHandling : item_null;
    property.default_value_handling = annotation.DefaultValueHandling;
    property.object_creation_handling = annotation.ObjectCreationHandling;
    property.reference_loop_handling = annotation.ReferenceLoopHandling;
    property.type_name_handling = annotation.TypeNameHandling;
    property.item_type_name_handling = annotation.ItemTypeNameHandling;
    property.item_reference_loop_handling = annotation.ItemReferenceLoopHandling;
    property.is_reference = annotation.IsReference;
    property.item_is_reference = annotation.ItemIsReference;
    if constexpr (has_getter) {
        property.value_type = &typeid(std::remove_cvref_t<decltype(call_getter<T, I>(nullptr))>);
        property.write = &write_accessor<T, I>;
        property.is_null = &accessor_is_null<T, I>;
        property.equals_default = &accessor_equals_default<T, I>;
        if constexpr (may_loop<std::remove_cvref_t<decltype(call_getter<T, I>(nullptr))>>()) {
            property.reference = &accessor_reference<T, I>;
        }
    }
    property.read = &read_accessor<T, I>;
    property.set_default = &set_accessor_default<T, I>;
    if constexpr (!conditions<T>.empty()) {
        constexpr std::meta::info should_serialize =
            find_condition<T>("ShouldSerialize", std::string_view(accessors_of<T>.accessors[I].underlying_name), "");
        if constexpr (should_serialize != std::meta::info{}) {
            property.should_serialize = &call_should_serialize<T, should_serialize>;
        }
    }
    return property;
}

/// Puts members with an Order after those without, which count as -1, in
/// order; equal orders keep their declaration order.
inline void sort_by_order(std::vector<runtime_property>& properties) {
    std::ranges::stable_sort(properties, {}, [](const runtime_property& p) { return p.order.value_or(-1); });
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
        constexpr member_summary summary = summarize_member(^^T, member, object_contract<T>::names[index]);
        constexpr JsonProperty annotation = summary.annotation;
        runtime_property property;
        property.property_name = summary.name;
        property.underlying_name = summary.underlying_name;
        property.specified_name = annotation.PropertyName.has_value;
        property.class_naming_strategy = has_naming_strategy<T>;
        property.value_type = &typeid(std::remove_cvref_t<typename[:std::meta::type_of(member):]>);
        property.member_index = index;
        property.writable = summary.writable;
        property.required = summary.marked_required ? setting<Required>(Required::Always)
                            : annotation.Required.has_value ? annotation.Required
                                                            : item_required;
        property.order = annotation.Order;
        property.null_value_handling =
            annotation.NullValueHandling.has_value ? annotation.NullValueHandling : item_null_value_handling;
        property.default_value_handling = annotation.DefaultValueHandling;
        property.object_creation_handling = annotation.ObjectCreationHandling;
        property.reference_loop_handling = annotation.ReferenceLoopHandling;
        property.type_name_handling = annotation.TypeNameHandling;
        property.item_type_name_handling = annotation.ItemTypeNameHandling;
        property.item_reference_loop_handling = annotation.ItemReferenceLoopHandling;
        property.is_reference = annotation.IsReference;
        property.item_is_reference = annotation.ItemIsReference;
        property.offset = summary.offset;
        if constexpr (summary.shared) {
            using M = std::remove_cv_t<typename[:std::meta::type_of(member):]>;
            property.value_address = &same_address;
            property.write = &write_at<M>;
            property.is_null = &is_null_at<M>;
            property.equals_default = &equals_default_at<M>;
            if constexpr (may_loop<M>()) {
                property.reference = &reference_at<M>;
            }
            if constexpr (summary.writable) {
                property.read = &read_at<M>;
                property.set_default = &set_default_at<M>;
            } else {
                property.read = &skip_property_value;
                property.set_default = &keep_value;
            }
        } else {
            if constexpr (!std::meta::is_bit_field(member)) {
                property.value_address = &member_address<T, index>;
            }
            property.write = &write_member<T, index>;
            property.read = &read_member<T, index>;
            property.is_null = &member_is_null<T, index>;
            property.equals_default = &member_equals_default<T, index>;
            if constexpr (may_loop<std::remove_cvref_t<typename[:std::meta::type_of(member):]>>()) {
                property.reference = &member_reference<T, index>;
            }
            property.set_default = &set_member_default<T, index>;
        }
        if constexpr (!conditions<T>.empty()) {
            constexpr std::meta::info should_serialize =
                find_condition<T>("ShouldSerialize", std::meta::identifier_of(member), "");
            if constexpr (should_serialize != std::meta::info{}) {
                property.should_serialize = &call_should_serialize<T, should_serialize>;
            }
            constexpr std::meta::info specified = find_condition<T>("", std::meta::identifier_of(member), "Specified");
            if constexpr (specified != std::meta::info{}) {
                property.get_is_specified = &get_specified<T, specified>;
                property.set_is_specified = &set_specified<T, specified>;
            }
        }
        properties.push_back(std::move(property));
    }
    static_assert(accessors_of<T>.error[0] == '\0', std::string_view(accessors_of<T>.error));
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (properties.push_back(make_accessor_property<T, I>()), ...);
    }(std::make_index_sequence<accessors_of<T>.accessors.size()>());
    sort_by_order(properties);
    runtime_object_contract contract(std::move(properties));
    contract.missing_member_handling = missing_member_handling;
    if constexpr (extension_data_of<T> != std::meta::info{}) {
        constexpr std::meta::info member = extension_data_of<T>;
        using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
        static_assert(is_extension_map<M>, "reflect_json: JsonExtensionData needs a map with std::string keys");
        constexpr JsonExtensionData data = [] consteval {
            return std::meta::extract<JsonExtensionData>(annotations_of_type<JsonExtensionData>(extension_data_of<T>)[0]);
        }();
        if constexpr (data.WriteData) {
            contract.write_extension_data = &write_extension_data<T>;
        }
        if constexpr (data.ReadData) {
            static_assert(is_writable_member(member), "reflect_json: JsonExtensionData can't be read into a const or "
                                                      "reference member; set ReadData to false");
            contract.read_extension_data = &read_extension_data<T>;
        }
    }
    return contract;
}

/// T's runtime contract, built on first use and shared after that.
template <typename T>
const runtime_object_contract& runtime_contract_of() {
    static const runtime_object_contract contract = make_runtime_contract<T>();
    return contract;
}

/// T's runtime contract, changed by the call's contract resolver.
template <typename T>
const runtime_object_contract& runtime_contract_of(const serialization_context& context) {
    const runtime_object_contract& contract = runtime_contract_of<T>();
    return context.resolver == nullptr ? contract
                                       : resolve_contract(context.resolver, typeid(T), type_name<T>, contract);
}

template <typename V>
std::optional<V> to_optional(const setting<V>& value) {
    return value.has_value ? std::optional<V>(value.value) : std::nullopt;
}
template <typename V>
setting<V> to_setting(const std::optional<V>& value) {
    return value ? setting<V>(*value) : setting<V>();
}

/// What a contract resolver may change of a property.
inline JsonContractProperty describe_property(const runtime_property& property, const std::type_info& type) {
    JsonContractProperty result;
    result.PropertyName = property.property_name;
    result.UnderlyingName = property.underlying_name;
    result.ObjectType = &type;
    result.PropertyType = property.value_type;
    result.HasSpecifiedName = property.specified_name;
    result.HasNamingStrategy = property.class_naming_strategy;
    result.Readable = property.write != nullptr;
    // A constructor may set a const member.
    result.Writable = property.writable || property.value_address != nullptr;
    result.Order = to_optional(property.order);
    result.Required = to_optional(property.required);
    result.NullValueHandling = to_optional(property.null_value_handling);
    result.DefaultValueHandling = to_optional(property.default_value_handling);
    return result;
}

/// Puts what a contract resolver changed into a property.
inline void apply_changes(runtime_property& property, const JsonContractProperty& changed, const char* type_name) {
    property.property_name = changed.PropertyName;
    property.order = to_setting(changed.Order);
    property.required = to_setting(changed.Required);
    property.null_value_handling = to_setting(changed.NullValueHandling);
    property.default_value_handling = to_setting(changed.DefaultValueHandling);
    property.converter = changed.Converter;
    property.predicate = changed.should_serialize;
    property.should_deserialize = changed.should_deserialize;
    if (property.converter != nullptr &&
        (property.value_address == nullptr || !property.converter->CanConvert(*property.value_type))) {
        throw JsonSerializationException("The converter for '" + property.property_name + "' on '" + type_name +
                                         "' can't convert it.");
    }
    if (changed.Ignored) {
        property.required = {};
    }
    if (changed.Ignored || !changed.Readable) {
        property.write = nullptr;
    }
    if (changed.Ignored || !changed.Writable) {
        property.writable = false;
        property.writable_parameter = false;
        property.read = &skip_property_value;
        property.set_default = &keep_value;
        property.set_is_specified = nullptr;
        property.converter = changed.Ignored ? nullptr : property.converter;
    }
}

/// The contract that a resolver makes of `base`, which is kept in it.
inline const runtime_object_contract& resolve_contract(const DefaultContractResolver* resolver,
                                                       const std::type_info& type, const char* type_name,
                                                       const runtime_object_contract& base) {
    {
        const std::shared_lock lock(resolver->mutex_);
        if (const auto found = resolver->contracts_.find(type); found != resolver->contracts_.end()) {
            return *found->second;
        }
    }
    JsonObjectContract changed;
    changed.UnderlyingType = &type;
    changed.MissingMemberHandling = to_optional(base.missing_member_handling);
    for (const runtime_property& property : base.properties()) {
        changed.Properties.push_back(describe_property(property, type));
        changed.Properties.back().index = changed.Properties.size() - 1;
    }
    resolver->CreateObjectContract(changed);
    std::vector<runtime_property> properties;
    std::vector<bool> used(base.properties().size(), false);
    for (const JsonContractProperty& property : changed.Properties) {
        if (property.index >= used.size() || used[property.index]) {
            throw JsonSerializationException(std::string("A contract resolver added a property to '") + type_name + "'.");
        }
        used[property.index] = true;
        properties.push_back(base.properties()[property.index]);
        apply_changes(properties.back(), property, type_name);
    }
    if (properties.size() != used.size()) {
        throw JsonSerializationException(std::string("A contract resolver removed a property from '") + type_name + "'.");
    }
    for (std::size_t i = 0; i < properties.size(); ++i) {
        for (std::size_t j = 0; j < i && !changed.Properties[i].Ignored; ++j) {
            if (!changed.Properties[j].Ignored && properties[i].property_name == properties[j].property_name) {
                throw JsonSerializationException("A member with the name '" + properties[i].property_name +
                                                 "' already exists on '" + type_name + "'.");
            }
        }
    }
    sort_by_order(properties);
    auto contract = std::make_shared<runtime_object_contract>(std::move(properties));
    contract->missing_member_handling = to_setting(changed.MissingMemberHandling);
    contract->write_extension_data = base.write_extension_data;
    contract->read_extension_data = base.read_extension_data;
    const std::unique_lock lock(resolver->mutex_);
    return *resolver->contracts_.try_emplace(type, std::move(contract)).first->second;
}

} // namespace reflect_json::detail
