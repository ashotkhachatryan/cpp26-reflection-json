// A union has no members the serializer can see: a compile error.
#include <reflect_json/json_convert.hpp>

union Number {
    int i;
    float f;
};

auto text = reflect_json::JsonConvert::SerializeObject(Number{});
