// A callback that has parameters.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Thing {
    int A = 0;
    [[=OnSerialized{}]] void f(int) const {}
};

auto json = JsonConvert::SerializeObject(Thing{});
