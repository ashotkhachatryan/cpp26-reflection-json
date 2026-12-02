// Annotations that change how a class is serialized, written as C++26
// annotations: [[=JsonProperty{.PropertyName = str("id")}]].
//
// Every annotation type is a structural aggregate, so designated
// initializers work. Strings go through str(), which gives them static
// storage, as annotation values must.
#pragma once

#include <reflect_json/serialization/json_converter.hpp>
#include <reflect_json/serialization/setting.hpp>
#include <reflect_json/serialization/setting_enums.hpp>
#include <reflect_json/serialization/settings.hpp>

#include <concepts>
#include <meta>
#include <type_traits>
#include <string_view>
#include <vector>

namespace reflect_json {

/// Gives a string literal static storage so that an annotation can hold it:
/// `JsonProperty{.PropertyName = str("full_name")}`.
consteval const char* str(std::string_view text) { return std::define_static_string(text); }

/// Sets how one member is serialized. Fields left out don't change the
/// defaults.
struct JsonProperty {
    /// The JSON name, in place of the member's own name. (A setting rather
    /// than a pointer that may be null: sanitizer builds can't compare a
    /// static string's address with null at compile time.)
    detail::setting<const char*> PropertyName = {};
    detail::setting<reflect_json::Required> Required = {};
    /// Where the member goes in the output; members without an order come first.
    detail::setting<int> Order = {};
    detail::setting<reflect_json::NullValueHandling> NullValueHandling = {};
    detail::setting<reflect_json::DefaultValueHandling> DefaultValueHandling = {};
    detail::setting<reflect_json::ObjectCreationHandling> ObjectCreationHandling = {};
};

/// Leaves a member out of serialization entirely.
struct JsonIgnore {};

/// Makes a member required: it must be present and not null.
struct JsonRequired {};

/// Picks the constructor that reading creates the class with, when it has
/// more than one or has a default constructor too. It must be public.
struct JsonConstructor {};

/// The value a member counts as having by default, for DefaultValueHandling.
template <typename T>
struct DefaultValue {
    T Value;
};

/// Sets how a whole class is serialized.
struct JsonObject {
    detail::setting<reflect_json::MemberSerialization> MemberSerialization = {};
    /// A naming strategy type for the class's property names, as `^^Type`.
    std::meta::info NamingStrategy = {};
    /// Whether every member is required, and how.
    detail::setting<reflect_json::Required> ItemRequired = {};
    /// The NullValueHandling for every member without its own.
    detail::setting<reflect_json::NullValueHandling> ItemNullValueHandling = {};
    /// What happens to a JSON property that matches no member, in place
    /// of the call's setting.
    detail::setting<reflect_json::MissingMemberHandling> MissingMemberHandling = {};
};

namespace detail {

template <typename A>
consteval std::vector<std::meta::info> annotations_of_type(std::meta::info target) {
    return std::meta::annotations_of_with_type(target, ^^A);
}

/// Whether `target` carries an annotation of type A.
template <typename A>
consteval bool has_annotation(std::meta::info target) {
    return !annotations_of_type<A>(target).empty();
}

/// The member's JsonProperty annotation, or a default one. (object_contract
/// rejects a member with more than one.)
consteval JsonProperty json_property_of(std::meta::info member) {
    const auto found = annotations_of_type<JsonProperty>(member);
    return found.empty() ? JsonProperty{} : std::meta::extract<JsonProperty>(found[0]);
}

/// The name of the first annotation type that appears more than once on
/// `member`, or empty.
consteval std::string_view repeated_annotation(std::meta::info member) {
    if (annotations_of_type<JsonProperty>(member).size() > 1) {
        return "JsonProperty";
    }
    if (annotations_of_type<JsonIgnore>(member).size() > 1) {
        return "JsonIgnore";
    }
    if (annotations_of_type<JsonRequired>(member).size() > 1) {
        return "JsonRequired";
    }
    return {};
}

/// The class's JsonObject annotation, or a default one.
consteval JsonObject json_object_of(std::meta::info type) {
    const auto found = annotations_of_type<JsonObject>(type);
    return found.empty() ? JsonObject{} : std::meta::extract<JsonObject>(found[0]);
}

/// The JsonConverterAttribute on `target` (a type or member), or a null
/// reflection.
consteval std::meta::info converter_annotation(std::meta::info target) {
    for (const std::meta::info annotation : std::meta::annotations_of(target)) {
        const std::meta::info type = std::meta::remove_cv(std::meta::type_of(annotation));
        if (std::meta::has_template_arguments(type) && std::meta::template_of(type) == ^^JsonConverterAttribute) {
            return annotation;
        }
    }
    return {};
}

/// The JsonItemConverter on a member, or a null reflection.
consteval std::meta::info item_converter_annotation(std::meta::info member) {
    for (const std::meta::info annotation : std::meta::annotations_of(member)) {
        const std::meta::info type = std::meta::remove_cv(std::meta::type_of(annotation));
        if (std::meta::has_template_arguments(type) && std::meta::template_of(type) == ^^JsonItemConverter) {
            return annotation;
        }
    }
    return {};
}

/// Whether T, a class or enum, has a JsonConverterAttribute.
template <typename T>
inline constexpr bool has_type_converter = [] consteval {
    if constexpr (std::is_class_v<T> || std::is_enum_v<T>) {
        return converter_annotation(^^T) != std::meta::info{};
    } else {
        return false;
    }
}();

/// The converter named by an annotation, checked to convert T.
template <typename T, typename Attribute>
const JsonConverter<T>& converter_from() {
    using Converter = typename converter_of<Attribute>::type;
    static_assert(std::derived_from<Converter, JsonConverter<T>>,
                  "reflect_json: a JsonConverterAttribute names a converter that doesn't derive from "
                  "JsonConverter<T> for the type it is attached to");
    return converter_of<Attribute>::instance();
}

/// T's own converter.
template <typename T>
const JsonConverter<T>& type_converter() {
    return converter_from<T, std::remove_cv_t<typename[:std::meta::type_of(converter_annotation(^^T)):]>>();
}

/// The serializer to hand converters.
inline const JsonSerializer& serializer_of(const serialization_context& context) {
    return context.serializer != nullptr ? *context.serializer : default_serializer();
}

/// Whether the member is left out with JsonIgnore.
consteval bool is_ignored(std::meta::info member) { return has_annotation<JsonIgnore>(member); }

/// Whether the member is marked JsonRequired.
consteval bool is_marked_required(std::meta::info member) { return has_annotation<JsonRequired>(member); }

} // namespace detail

} // namespace reflect_json
