// Settings for a whole serialization call.
#pragma once

#include <reflect_json/core/json_writer.hpp>
#include <reflect_json/serialization/setting.hpp>
#include <reflect_json/serialization/setting_enums.hpp>

#include <functional>
#include <optional>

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
};

class JsonSerializer;

namespace detail {

/// The settings of one serialization call, resolved, as the read and write
/// functions see them.
struct serialization_context {
    /// The serializer converters get, if the call has one.
    const JsonSerializer* serializer = nullptr;
    reflect_json::NullValueHandling null_value_handling = reflect_json::NullValueHandling::Include;
    reflect_json::DefaultValueHandling default_value_handling = reflect_json::DefaultValueHandling::Include;
    reflect_json::MissingMemberHandling missing_member_handling = reflect_json::MissingMemberHandling::Ignore;
};

/// Whether `value` includes `flag` (Ignore or Populate).
constexpr bool has_flag(DefaultValueHandling value, DefaultValueHandling flag) noexcept {
    return (static_cast<int>(value) & static_cast<int>(flag)) == static_cast<int>(flag);
}

/// The function behind JsonConvert::DefaultSettings(); empty by default.
inline std::function<JsonSerializerSettings()>& default_settings() {
    static std::function<JsonSerializerSettings()> function;
    return function;
}

} // namespace detail

} // namespace reflect_json
