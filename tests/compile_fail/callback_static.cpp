// A callback that is static.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Thing {
    int A = 0;
    [[=OnSerialized{}]] static void f() {}
};

auto json = JsonConvert::SerializeObject(Thing{});
