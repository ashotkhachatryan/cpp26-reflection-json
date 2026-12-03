// A callback that doesn't return void.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Thing {
    int A = 0;
    [[=OnSerialized{}]] int f() const { return 1; }
};

auto json = JsonConvert::SerializeObject(Thing{});
