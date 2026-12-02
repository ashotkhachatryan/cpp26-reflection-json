// Two alternatives written with the same JSON shape can't be told apart.
#include <reflect_json/json_convert.hpp>

#include <variant>

using namespace reflect_json;

auto value = JsonConvert::DeserializeObject<std::variant<int, long>>("1");
