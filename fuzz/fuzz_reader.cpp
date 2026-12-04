// Any text reads to its end or to a JsonException, and what reads can be
// written.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

using namespace reflect_json;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    try {
        JsonTextReader reader(text);
        while (reader.Read()) {
            (void)reader.Path();
        }
    } catch (const JsonException&) {
    }
    try {
        JsonTextReader reader(text);
        std::string out;
        JsonTextWriter writer(out);
        if (reader.Read()) {
            writer.WriteToken(reader);
            writer.Close();
        }
    } catch (const JsonException&) {
    }
    return 0;
}
