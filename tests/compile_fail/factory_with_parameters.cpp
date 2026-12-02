// A Factory takes no arguments.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Thing;
Thing make_thing(int size);

struct [[=JsonObject{.Factory = ^^make_thing}]] Thing {
    int Size = 0;
};

Thing make_thing(int size) { return {size}; }

auto value = JsonConvert::DeserializeObject<Thing>("{}");
