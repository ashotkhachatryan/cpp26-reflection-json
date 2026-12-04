// What was deserialized is written the same after it is read again.
#include <reflect_json/json_convert.hpp>
#include <reflect_json/serialization/type_registry.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

using namespace reflect_json;

namespace sample {

enum class Color { Red, Green };

struct Base {
    virtual ~Base() = default;
    int Id = 0;
};
struct Derived : Base {
    std::string Text;
};
struct Built {
    explicit Built(int x) : X(x) {}
    int X;
};

struct Sample {
    bool Flag = false;
    int Int = 0;
    std::uint64_t Big = 0;
    double Real = 0;
    char Letter = 'a';
    std::string Text;
    Color Shade = Color::Red;
    std::optional<int> Maybe;
    std::vector<Sample> Children;
    std::map<std::string, std::variant<int, std::string, bool>> Map;
    std::tuple<int, std::string> Tuple;
    std::shared_ptr<Base> Shared;
    std::unique_ptr<Built> Constructed;
    [[=JsonProperty{.PropertyName = str("renamed"), .Required = Required::DisallowNull}]] std::string Named;
    [[=JsonExtensionData{}]] std::map<std::string, std::string> Rest;
};

/// Whether a map has a key that would be metadata if it came first. Maps are
/// written sorted, so such a key doesn't have to stay where it was.
bool has_metadata_key(const Sample& value) {
    return std::ranges::any_of(value.Map, [](const auto& item) { return item.first.starts_with('$'); }) ||
           std::ranges::any_of(value.Children, has_metadata_key);
}

} // namespace sample

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    static const bool registered = [] {
        RegisterNamespace<^^sample, sample::Base>();
        return true;
    }();
    (void)registered;
    JsonSerializerSettings settings;
    settings.TypeNameHandling = TypeNameHandling::Auto;
    settings.ReferenceLoopHandling = ReferenceLoopHandling::Ignore;
    sample::Sample value;
    try {
        value = JsonConvert::DeserializeObject<sample::Sample>(
            std::string_view(reinterpret_cast<const char*>(data), size), settings);
    } catch (const JsonException&) {
        return 0;
    }
    if (sample::has_metadata_key(value)) {
        return 0;
    }
    const std::string text = JsonConvert::SerializeObject(value, settings);
    const std::string again =
        JsonConvert::SerializeObject(JsonConvert::DeserializeObject<sample::Sample>(text, settings), settings);
    if (again != text) {
        std::cerr << "not the same: " << text << '\n' << again << '\n';
        std::abort();
    }
    return 0;
}
