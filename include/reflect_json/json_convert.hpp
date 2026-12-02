// The simplest way in: one call to turn a value into JSON text.
#pragma once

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
};

} // namespace reflect_json
