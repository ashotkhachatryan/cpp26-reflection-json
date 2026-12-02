// Annotations that change how a class is serialized, written as C++26
// annotations: [[=JsonProperty{.PropertyName = str("id")}]].
//
// Every annotation type is a structural aggregate, so designated
// initializers work. Strings go through str(), which gives them static
// storage, as annotation values must.
#pragma once

#include <meta>
#include <string_view>
#include <vector>

namespace reflect_json {

/// Gives a string literal static storage so that an annotation can hold it:
/// `JsonProperty{.PropertyName = str("full_name")}`.
consteval const char* str(std::string_view text) { return std::define_static_string(text); }

/// Whether a property must be present and whether it may be null.
enum class Required {
    Default = 0,      ///< Neither required nor forbidden to be null.
    AllowNull = 1,    ///< Must be present; may be null.
    Always = 2,       ///< Must be present and not null.
    DisallowNull = 3, ///< May be missing; must not be null when present.
};

/// Whether null values are written.
enum class NullValueHandling {
    Include = 0, ///< Write null values.
    Ignore = 1,  ///< Leave out properties whose value is null.
};

/// How members equal to their default value are handled.
enum class DefaultValueHandling {
    Include = 0,           ///< Write and read them as usual.
    Ignore = 1,            ///< Leave out members equal to their default when writing.
    Populate = 2,          ///< Set missing members to their default when reading.
    IgnoreAndPopulate = 3, ///< Both Ignore and Populate.
};

/// Whether reading reuses the value a member already holds.
enum class ObjectCreationHandling {
    Auto = 0,    ///< Reuse existing values, create new ones when needed.
    Reuse = 1,   ///< Always reuse existing values.
    Replace = 2, ///< Always create new values.
};

/// Which members a class serializes.
enum class MemberSerialization {
    OptOut = 0, ///< Public members, except those marked JsonIgnore.
    OptIn = 1,  ///< Only members marked JsonProperty or JsonRequired.
    Fields = 2, ///< Every data member, public or not.
};

namespace detail {

/// A setting that may be left unset, so that a wider setting applies.
template <typename T>
struct setting {
    T value{};
    bool has_value = false;

    constexpr setting() = default;
    constexpr setting(T v) : value(v), has_value(true) {} // NOLINT: implicit, for designated initializers

    [[nodiscard]] constexpr T value_or(T fallback) const { return has_value ? value : fallback; }
};

} // namespace detail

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

/// Whether the member is left out with JsonIgnore.
consteval bool is_ignored(std::meta::info member) { return has_annotation<JsonIgnore>(member); }

/// Whether the member is marked JsonRequired.
consteval bool is_marked_required(std::meta::info member) { return has_annotation<JsonRequired>(member); }

} // namespace detail

} // namespace reflect_json
