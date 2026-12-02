// A member's converter must convert the member's type.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

class IntConverter : public JsonConverter<int> {
public:
    void WriteJson(JsonWriter& writer, const int& value, const JsonSerializer&) const override {
        writer.WriteValue(static_cast<std::int64_t>(value));
    }
    int ReadJson(JsonReader&, const int*, const JsonSerializer&) const override { return 0; }
};

struct Holder {
    [[=JsonConverterAttribute<IntConverter>{}]] double Value = 0;
};

auto json = JsonConvert::SerializeObject(Holder{});
