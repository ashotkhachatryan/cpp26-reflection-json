// An OnError method that isn't one.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Thing {
    int A = 0;
    [[=OnError{}]] void f(int) {}
};

auto value = JsonConvert::DeserializeObject<Thing>("{}");
