// A callback that is virtual.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Thing {
    int A = 0;
    [[=OnSerialized{}]] virtual void f() const {}
};

auto json = JsonConvert::SerializeObject(Thing{});
