// Two JsonProperty annotations on one member contradict each other.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Twice {
    [[=JsonProperty{.PropertyName = str("a")}, =JsonProperty{.PropertyName = str("b")}]] int value = 0;
};

auto text = JsonConvert::SerializeObject(Twice{});
