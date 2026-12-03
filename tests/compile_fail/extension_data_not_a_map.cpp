// Extension data that isn't a map.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Thing {
    [[=JsonExtensionData{}]] int Rest = 0;
};

auto json = JsonConvert::SerializeObject(Thing{});
