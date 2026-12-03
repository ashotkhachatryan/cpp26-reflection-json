// A callback that isn't const.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Thing {
    int A = 0;
    [[=OnSerializing{}]] void f() {}
};

auto json = JsonConvert::SerializeObject(Thing{});
