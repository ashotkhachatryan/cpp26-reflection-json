// Settings for a whole serialization call.
#pragma once

#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/core/json_writer.hpp>
#include <reflect_json/serialization/contract_resolver.hpp>
#include <reflect_json/serialization/error_handling.hpp>
#include <reflect_json/serialization/setting.hpp>
#include <reflect_json/serialization/json_converter.hpp>
#include <reflect_json/serialization/references.hpp>
#include <reflect_json/serialization/serialization_binder.hpp>
#include <reflect_json/serialization/setting_enums.hpp>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace reflect_json {

/// Settings for one serialization call, given to JsonConvert or to
/// JsonSerializer::Create. Fields left unset keep the serializer's default,
/// or the value from JsonConvert::DefaultSettings() when those apply:
///
///     JsonConvert::SerializeObject(value, JsonSerializerSettings{.Formatting = Formatting::Indented});
struct JsonSerializerSettings {
    /// How the output is laid out. Unset means Formatting::None.
    std::optional<reflect_json::Formatting> Formatting = {};

    /// The most nested containers the reader may enter while reading.
    /// Unset keeps the reader's own limit (64 for a new reader);
    /// `std::nullopt` removes the limit.
    detail::setting<std::optional<int>> MaxDepth = {};

    /// Whether reading throws if anything but comments follows the value.
    /// Unset means false, except that JsonConvert::DeserializeObject checks
    /// unless this is set to false.
    std::optional<bool> CheckAdditionalContent = {};

    /// Whether null values are written, and read into members. Unset means
    /// NullValueHandling::Include. A member's JsonProperty setting wins.
    std::optional<reflect_json::NullValueHandling> NullValueHandling = {};

    /// How members equal to their default value are written and read.
    /// Unset means DefaultValueHandling::Include. A member's JsonProperty
    /// setting wins.
    std::optional<reflect_json::DefaultValueHandling> DefaultValueHandling = {};

    /// What happens to a JSON property that matches no member. Unset means
    /// MissingMemberHandling::Ignore. A class's JsonObject setting wins.
    std::optional<reflect_json::MissingMemberHandling> MissingMemberHandling = {};

    /// What happens when a pointer leads back to an object that is being
    /// written. Unset means ReferenceLoopHandling::Error. A member's
    /// JsonProperty setting wins.
    std::optional<reflect_json::ReferenceLoopHandling> ReferenceLoopHandling = {};

    /// Whether type names are written and read. Unset means
    /// TypeNameHandling::None. A member's JsonProperty setting wins.
    std::optional<reflect_json::TypeNameHandling> TypeNameHandling = {};

    /// Chooses the names of types, in place of the registered ones.
    std::shared_ptr<const reflect_json::SerializationBinder> SerializationBinder = {};

    /// How metadata properties such as "$type" are found. Unset means
    /// MetadataPropertyHandling::Default.
    std::optional<reflect_json::MetadataPropertyHandling> MetadataPropertyHandling = {};

    /// Whether shared objects are written once and then referred to. Unset
    /// means PreserveReferencesHandling::None. IsReference wins.
    std::optional<reflect_json::PreserveReferencesHandling> PreserveReferencesHandling = {};

    /// Decides what classes look like in JSON, in place of their annotations
    /// alone.
    std::shared_ptr<const DefaultContractResolver> ContractResolver = {};

    /// What numbers with a decimal point or an exponent are read as where
    /// the type doesn't say, such as in a tree. Unset keeps the reader's own.
    std::optional<reflect_json::FloatParseHandling> FloatParseHandling = {};

    /// Whether strings that look like dates are read as dates where the type
    /// doesn't say, such as in a tree. Unset keeps the reader's own.
    std::optional<reflect_json::DateParseHandling> DateParseHandling = {};

    /// How dates are written. Unset keeps the writer's own.
    std::optional<reflect_json::DateFormatHandling> DateFormatHandling = {};

    /// The pattern dates are written by, and may be read by; see
    /// DateTime::ToString(). Unset keeps the reader's and the writer's own.
    std::optional<std::string> DateFormatString = {};

    /// What dates are converted to when they are read and written. Unset
    /// keeps the reader's and the writer's own.
    std::optional<reflect_json::DateTimeZoneHandling> DateTimeZoneHandling = {};

    /// Whether JSON text must follow RFC 8259: no comments, single quotes,
    /// trailing commas and so on (see JsonTextReader). Unset means false.
    /// Used by JsonConvert, which creates the reader.
    std::optional<bool> StrictMode = {};

    /// Called with errors. An error it marks as handled is passed over: the
    /// value that failed is skipped. Unset means errors are thrown.
    std::function<void(ErrorEventArgs&)> Error = {};

    /// Converters for the types they convert (see JsonConverter::CanConvert),
    /// checked in order. A member's or a type's own converter wins. These
    /// come before the converters in DefaultSettings().
    std::vector<std::shared_ptr<const JsonConverter<>>> Converters = {};
};

class JsonSerializer;

namespace detail {

/// What a value being read or written needs to know from where it is.
struct type_state {
    /// The TypeNameHandling of the member that holds the value.
    setting<TypeNameHandling> member = {};
    /// And that of the value's elements.
    setting<TypeNameHandling> items = {};
    /// The same for what happens to loops, and for references.
    setting<ReferenceLoopHandling> loop = {};
    setting<ReferenceLoopHandling> item_loop = {};
    setting<bool> is_reference = {};
    setting<bool> item_is_reference = {};
    /// Writing: what the value is shared as, if it is to have an id.
    ObjectReference needs_id = {};
    /// Writing: the value's type isn't the one that reading expects.
    bool differs = false;
    /// Reading: the reader has passed the start of the object and any
    /// metadata, and is on the first property or the object's end.
    bool object_started = false;
};

/// The settings of one serialization call, resolved, as the read and write
/// functions see them.
struct serialization_context {
    /// The serializer converters get, if the call has one.
    const JsonSerializer* serializer = nullptr;
    /// The serializer's Converters, if any.
    const std::vector<std::shared_ptr<const JsonConverter<>>>* converters = nullptr;
    reflect_json::NullValueHandling null_value_handling = reflect_json::NullValueHandling::Include;
    reflect_json::DefaultValueHandling default_value_handling = reflect_json::DefaultValueHandling::Include;
    reflect_json::MissingMemberHandling missing_member_handling = reflect_json::MissingMemberHandling::Ignore;
    reflect_json::ReferenceLoopHandling reference_loop_handling = reflect_json::ReferenceLoopHandling::Error;
    reflect_json::TypeNameHandling type_name_handling = reflect_json::TypeNameHandling::None;
    const reflect_json::SerializationBinder* binder = nullptr;
    reflect_json::MetadataPropertyHandling metadata_property_handling = reflect_json::MetadataPropertyHandling::Default;
    type_state* types = nullptr;
    reflect_json::PreserveReferencesHandling preserve_references_handling =
        reflect_json::PreserveReferencesHandling::None;
    const DefaultContractResolver* resolver = nullptr;
    written_references* written = nullptr;
    read_references* read = nullptr;
    /// The objects being written, outermost first. Null if not tracked.
    std::vector<ObjectReference>* writing = nullptr;
    /// The call's error handling. Null if errors are only thrown.
    error_state* errors = nullptr;
};


/// Whether `value` includes `flag` (Ignore or Populate).
constexpr bool has_flag(DefaultValueHandling value, DefaultValueHandling flag) noexcept {
    return (static_cast<int>(value) & static_cast<int>(flag)) == static_cast<int>(flag);
}

/// Whether `value` includes `flag`.
constexpr bool has_flag(TypeNameHandling value, TypeNameHandling flag) noexcept {
    return (static_cast<int>(value) & static_cast<int>(flag)) != 0;
}

/// Says where the next value is: in a member with these settings, or
/// (without any) somewhere else.
inline void enter_value(const serialization_context& context, const type_state& state = {}) {
    if (context.types != nullptr) {
        *context.types = state;
    }
}

/// The TypeNameHandling for the value being read or written.
inline TypeNameHandling type_name_handling_of(const serialization_context& context) {
    return context.types != nullptr ? context.types->member.value_or(context.type_name_handling)
                                    : context.type_name_handling;
}

/// What the elements of the value being read or written need to know.
inline type_state element_state_of(const serialization_context& context) {
    if (context.types == nullptr) {
        return {};
    }
    return {.member = context.types->items,
            .loop = context.types->item_loop,
            .is_reference = context.types->item_is_reference};
}

/// The function behind JsonConvert::DefaultSettings(); empty by default.
inline std::function<JsonSerializerSettings()>& default_settings() {
    static std::function<JsonSerializerSettings()> function;
    return function;
}

} // namespace detail

} // namespace reflect_json
