// Annotations that change how a class is serialized, written as C++26
// annotations: [[=JsonProperty{.PropertyName = str("id")}]].
//
// Every annotation type is a structural aggregate, so designated
// initializers work. Strings go through str(), which gives them static
// storage, as annotation values must.
#pragma once

#include <reflect_json/serialization/setting.hpp>
#include <reflect_json/serialization/setting_enums.hpp>

#include <meta>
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

/// Whether the member is left out with JsonIgnore.
consteval bool is_ignored(std::meta::info member) { return has_annotation<JsonIgnore>(member); }

/// Whether the member is marked JsonRequired.
consteval bool is_marked_required(std::meta::info member) { return has_annotation<JsonRequired>(member); }

} // namespace detail

} // namespace reflect_json
