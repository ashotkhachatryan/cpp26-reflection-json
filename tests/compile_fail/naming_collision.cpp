// Camel case turns both members into the same JSON name.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct [[=JsonObject{.NamingStrategy = ^^CamelCaseNamingStrategy}]] Clash {
    int Value = 0;
    int value = 0;
};

auto text = JsonConvert::SerializeObject(Clash{});
