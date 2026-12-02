// A rename that collides with another member's name.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Clash {
    int id = 0;
    [[=JsonProperty{.PropertyName = str("id")}]] int other = 0;
};

auto text = JsonConvert::SerializeObject(Clash{});
