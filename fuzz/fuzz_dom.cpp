// A tree that was parsed is the same after it is written and parsed again.
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

using namespace reflect_json;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    std::unique_ptr<JToken> token;
    try {
        token = JToken::Parse(std::string_view(reinterpret_cast<const char*>(data), size));
    } catch (const JsonException&) {
        return 0;
    }
    const std::string text = token->ToString(Formatting::None);
    const auto again = JToken::Parse(text);
    if (again->ToString(Formatting::None) != text || !JToken::DeepEquals(*token, *token->DeepClone())) {
        std::cerr << "not the same: " << text << '\n' << again->ToString(Formatting::None) << '\n';
        std::abort();
    }
    return 0;
}
