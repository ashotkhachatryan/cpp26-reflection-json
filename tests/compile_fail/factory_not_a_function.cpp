// A Factory is a function.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Thing;
extern int counter;

struct [[=JsonObject{.Factory = ^^counter}]] Thing {
    int Size = 0;
};

int counter = 0;

auto value = JsonConvert::DeserializeObject<Thing>("{}");
