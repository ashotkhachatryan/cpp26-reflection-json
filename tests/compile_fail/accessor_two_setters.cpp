// A property with two setters.
#include <reflect_json/json_convert.hpp>

#include <string>

using namespace reflect_json;

struct [[=JsonObject{.Accessors = true}]] Thing {
    int x() const { return 0; }
    void x(int) {}
    void x(double) {}
};

auto json = JsonConvert::SerializeObject(Thing{});
