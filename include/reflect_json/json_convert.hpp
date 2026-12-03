// The simplest way in: one call to turn a value into JSON text and back.
#pragma once

#include <reflect_json/converters/custom_creation_converter.hpp>
#include <reflect_json/converters/string_enum_converter.hpp>
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/serialization/serializer.hpp>
#include <reflect_json/serialization/settings.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace reflect_json {

/// Converts between C++ values and JSON text.
///
/// Every call starts from DefaultSettings(), if set, and then applies the
/// fields that are set in the settings it is given.
class JsonConvert {
public:
    JsonConvert() = delete;

    /// The function that gives the settings every call starts from, or an
    /// empty function (the default) for none. It is called once per call.
    [[nodiscard]] static const std::function<JsonSerializerSettings()>& DefaultSettings() {
        return detail::default_settings();
    }

    /// Sets DefaultSettings(). Setting it while another thread serializes
    /// is a data race.
    static void DefaultSettings(std::function<JsonSerializerSettings()> function) {
        detail::default_settings() = std::move(function);
    }

    /// Serializes `value` to JSON text.
    template <typename T>
    [[nodiscard]] static std::string SerializeObject(const T& value) {
        return serialize(value, JsonSerializer::CreateDefault());
    }

    /// Serializes `value` to JSON text with the given formatting, which
    /// wins over the formatting in DefaultSettings().
    template <typename T>
    [[nodiscard]] static std::string SerializeObject(const T& value, reflect_json::Formatting formatting) {
        JsonSerializer serializer = JsonSerializer::CreateDefault();
        serializer.Formatting(formatting);
        return serialize(value, serializer);
    }

    /// Serializes `value` to JSON text with the given settings.
    template <typename T>
    [[nodiscard]] static std::string SerializeObject(const T& value, const JsonSerializerSettings& settings) {
        return serialize(value, JsonSerializer::CreateDefault(settings));
    }

    /// Serializes `value` to JSON text with the given settings and
    /// formatting; the formatting wins over the settings'.
    template <typename T>
    [[nodiscard]] static std::string SerializeObject(const T& value, reflect_json::Formatting formatting,
                                                     const JsonSerializerSettings& settings) {
        JsonSerializer serializer = JsonSerializer::CreateDefault(settings);
        serializer.Formatting(formatting);
        return serialize(value, serializer);
    }

    /// Deserializes JSON text into a T. Properties without a member are
    /// skipped, members without a property keep their default value, and
    /// property names match members exactly or, failing that, ignoring
    /// ASCII case. Anything but comments after the value throws
    /// JsonSerializationException.
    template <typename T>
    [[nodiscard]] static T DeserializeObject(std::string_view json) {
        return deserialize<T>(json, JsonSerializer::CreateDefault());
    }

    /// Deserializes JSON text into a T with the given settings. Content
    /// after the value is checked unless the settings (or the default
    /// settings) set CheckAdditionalContent to false.
    template <typename T>
    [[nodiscard]] static T DeserializeObject(std::string_view json, const JsonSerializerSettings& settings) {
        return deserialize<T>(json, JsonSerializer::CreateDefault(settings));
    }

    /// Fills an existing value from JSON text (see JsonSerializer::Populate):
    /// properties set members or map entries, array elements are added to
    /// a sequence, and everything the JSON doesn't mention stays as it was.
    /// Text after the value is not read.
    template <typename T>
    static void PopulateObject(std::string_view json, T& target) {
        JsonTextReader reader(json);
        const JsonSerializer serializer = JsonSerializer::CreateDefault();
        reader.StrictMode(serializer.strict_mode_);
        serializer.Populate(reader, target);
    }

    /// Fills an existing value from JSON text with the given settings. Text
    /// after the value is checked only when these settings (not the default
    /// settings) set CheckAdditionalContent.
    template <typename T>
    static void PopulateObject(std::string_view json, T& target, const JsonSerializerSettings& settings) {
        JsonTextReader reader(json);
        const JsonSerializer serializer = JsonSerializer::CreateDefault(settings);
        reader.StrictMode(serializer.strict_mode_);
        serializer.Populate(reader, target);
        if (settings.CheckAdditionalContent.value_or(false)) {
            detail::check_additional_content(reader);
        }
    }

private:
    template <typename T>
    static std::string serialize(const T& value, const JsonSerializer& serializer) {
        std::string out;
        JsonTextWriter writer(out);
        writer.Formatting(serializer.Formatting().value_or(Formatting::None));
        serializer.Serialize(writer, value);
        writer.Close();
        return out;
    }

    template <typename T>
    static T deserialize(std::string_view json, JsonSerializer serializer) {
        if (!serializer.check_additional_content_) {
            serializer.CheckAdditionalContent(true);
        }
        JsonTextReader reader(json);
        reader.StrictMode(serializer.strict_mode_);
        return serializer.Deserialize<T>(reader);
    }
};

} // namespace reflect_json
