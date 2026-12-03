// A method and a data member with one JSON name.
#include <reflect_json/json_convert.hpp>

#include <string>

using namespace reflect_json;

struct Thing {
    int A = 0;
    [[=JsonGetter{.PropertyName = str("A")}]] int x() const { return 0; }
};

auto json = JsonConvert::SerializeObject(Thing{});
