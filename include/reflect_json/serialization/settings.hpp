// Settings for a whole serialization call.
#pragma once

#include <reflect_json/core/json_writer.hpp>
#include <reflect_json/serialization/setting.hpp>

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
};

namespace detail {

/// The function behind JsonConvert::DefaultSettings(); empty by default.
inline std::function<JsonSerializerSettings()>& default_settings() {
    static std::function<JsonSerializerSettings()> function;
    return function;
}

} // namespace detail

} // namespace reflect_json
