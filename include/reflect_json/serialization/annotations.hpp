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
    detail::setting<reflect_json::ReferenceLoopHandling> ReferenceLoopHandling = {};
    detail::setting<reflect_json::TypeNameHandling> TypeNameHandling = {};
    /// The TypeNameHandling for the elements of a collection.
    detail::setting<reflect_json::TypeNameHandling> ItemTypeNameHandling = {};
    /// The ReferenceLoopHandling for the elements of a collection.
    detail::setting<reflect_json::ReferenceLoopHandling> ItemReferenceLoopHandling = {};
    /// Whether what a std::shared_ptr points to is written with an "$id" the
    /// first time, and as {"$ref":...} after that.
    detail::setting<bool> IsReference = {};
    /// The same for the elements of a collection.
    detail::setting<bool> ItemIsReference = {};
};

/// Leaves a member out of serialization entirely.
struct JsonIgnore {};

/// Marks the map that holds an object's JSON properties without a member:
/// `[[=JsonExtensionData{}]] std::map<std::string, std::unique_ptr<JToken>> Rest;`
/// The map's keys are strings; its values can have any type the JSON fits.
/// The member may be private. A derived class's is used rather than a
/// base's.
struct JsonExtensionData {
    /// Whether the map's entries are written, after the other properties.
    bool WriteData = true;
    /// Whether properties without a member are read into the map.
    bool ReadData = true;
};

/// Makes a member required: it must be present and not null.
struct JsonRequired {};

/// Picks the constructor that reading creates the class with, when it has
/// more than one or has a default constructor too. It must be public.
struct JsonConstructor {};

/// The name an enumerator is written and read with, in place of its
/// identifier: `Red [[=EnumMember{.Value = str("red")}]]`.
struct EnumMember {
    detail::setting<const char*> Value = {};
};

/// Marks an enum whose values combine with `|`. Its names are written as
/// "A, B" by StringEnumConverter.
struct Flags {};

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
    /// Whether objects in a std::shared_ptr are written with an "$id" the
    /// first time, and as {"$ref":...} after that. A member's JsonProperty
    /// setting wins.
    detail::setting<bool> IsReference = {};
    /// A function that creates the class for reading, as `^^make_thing`:
    /// it takes no arguments and returns the class. Reading then fills the
    /// new value in, in place of choosing a constructor.
    std::meta::info Factory = {};
    /// Whether public const methods without parameters are properties, read
    /// through setters found by name: `T x() const` with `void x(T)`, and
    /// `T get_x() const` with `void set_x(T)`. A JsonIgnore on a getter leaves
    /// it out. Methods marked JsonGetter or JsonSetter are properties either
    /// way.
    bool Accessors = false;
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

/// Whether Converter converts T through member templates
/// `WriteJson<T>` and `ReadJson<T>`, as converters for many types do.
template <typename Converter, typename T>
concept converts_generically = requires(const Converter& converter, JsonWriter& writer, JsonReader& reader,
                                        const T& value, const JsonSerializer& serializer) {
    converter.template WriteJson<T>(writer, value, serializer);
    { converter.template ReadJson<T>(reader, &value, serializer) } -> std::same_as<T>;
};

/// A JsonConverter<T> that forwards to a converter for many types.
template <typename T, typename Converter>
class generic_converter final : public JsonConverter<T> {
public:
    explicit generic_converter(const Converter& converter) : converter_(converter) {}
    void WriteJson(JsonWriter& writer, const T& value, const JsonSerializer& serializer) const override {
        converter_.template WriteJson<T>(writer, value, serializer);
    }
    T ReadJson(JsonReader& reader, const T* existingValue, const JsonSerializer& serializer) const override {
        return converter_.template ReadJson<T>(reader, existingValue, serializer);
    }
    [[nodiscard]] bool CanRead() const override {
        if constexpr (requires { converter_.CanRead(); }) {
            return converter_.CanRead();
        } else {
            return true;
        }
    }
    [[nodiscard]] bool CanWrite() const override {
        if constexpr (requires { converter_.CanWrite(); }) {
            return converter_.CanWrite();
        } else {
            return true;
        }
    }

private:
    const Converter& converter_;
};

/// The converter named by an annotation, checked to convert T.
template <typename T, typename Attribute>
const JsonConverter<T>& converter_from() {
    using Converter = typename converter_of<Attribute>::type;
    if constexpr (std::derived_from<Converter, JsonConverter<T>>) {
        return converter_of<Attribute>::instance();
    } else if constexpr (converts_generically<Converter, T>) {
        static const generic_converter<T, Converter> adapter(converter_of<Attribute>::instance());
        return adapter;
    } else {
        static_assert(converts_generically<Converter, T>,
                      "reflect_json: a converter annotation names a converter that can't convert the type it is "
                      "attached to (it must derive from JsonConverter<T>, or have WriteJson<T> and ReadJson<T>)");
        return converter_of<Attribute>::instance();
    }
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

/// Whether the member isn't a JSON property: it has JsonIgnore, or holds
/// extension data.
consteval bool is_ignored(std::meta::info member) {
    return has_annotation<JsonIgnore>(member) || has_annotation<JsonExtensionData>(member);
}

/// Whether the member is marked JsonRequired.
consteval bool is_marked_required(std::meta::info member) { return has_annotation<JsonRequired>(member); }

} // namespace detail

} // namespace reflect_json
