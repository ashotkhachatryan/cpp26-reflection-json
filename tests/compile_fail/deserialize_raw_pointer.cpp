// Deserializing into a raw pointer would leave nobody owning the value.
#include <reflect_json/json_convert.hpp>

auto value = reflect_json::JsonConvert::DeserializeObject<int*>("1");
