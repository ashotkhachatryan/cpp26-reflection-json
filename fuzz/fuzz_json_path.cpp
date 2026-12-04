// Any path selects nodes or throws JsonException. The input is a path, and
// after the first line, the JSON if there is one.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <cstddef>
#include <cstdint>
#include <string_view>

using namespace reflect_json;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::string_view text(reinterpret_cast<const char*>(data), size);
    const std::size_t line = text.find('\n');
    const std::string_view json = line == std::string_view::npos
                                      ? std::string_view(R"({"a":[1,"x",null,{"b":[1.5,true]}],"c":{"d":"e"}})")
                                      : text.substr(line + 1);
    try {
        (void)JToken::Parse(json)->SelectTokens(text.substr(0, line));
    } catch (const JsonException&) {
    }
    return 0;
}
