// A getter that isn't const.
#include <reflect_json/json_convert.hpp>

#include <string>

using namespace reflect_json;

struct Thing {
    [[=JsonGetter{}]] int x() { return 0; }
};

auto json = JsonConvert::SerializeObject(Thing{});
