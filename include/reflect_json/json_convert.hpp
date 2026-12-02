// The simplest way in: one call to turn a value into JSON text.
#pragma once

#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/serialization/serializer.hpp>

#include <string>

namespace reflect_json {

/// Converts between C++ values and JSON text.
class JsonConvert {
public:
    JsonConvert() = delete;

    /// Serializes `value` to JSON text with the given formatting.
    template <typename T>
    [[nodiscard]] static std::string SerializeObject(const T& value,
                                                     reflect_json::Formatting formatting = Formatting::None) {
        std::string out;
        JsonTextWriter writer(out);
        writer.Formatting(formatting);
        JsonSerializer().Serialize(writer, value);
        writer.Close();
        return out;
    }

    /// Deserializes JSON text into a T. Properties without a member are
    /// skipped, members without a property keep their default value, and
    /// property names match members exactly or, failing that, ignoring
    /// ASCII case. Anything but comments after the value throws
    /// JsonSerializationException.
    template <typename T>
    [[nodiscard]] static T DeserializeObject(std::string_view json) {
        JsonTextReader reader(json);
        T result = JsonSerializer().Deserialize<T>(reader);
        detail::check_additional_content(reader);
        return result;
    }

    /// Fills an existing value from JSON text (see JsonSerializer::Populate):
    /// properties set members or map entries, array elements are added to
    /// a sequence, and everything the JSON doesn't mention stays as it was.
    template <typename T>
    static void PopulateObject(std::string_view json, T& target) {
        JsonTextReader reader(json);
        JsonSerializer().Populate(reader, target);
        detail::check_additional_content(reader);
    }
};

} // namespace reflect_json
