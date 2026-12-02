// Two enumerators can't have the same name.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

enum class Twice { First [[=EnumMember{.Value = str("Second")}]], Second };

auto json = JsonConvert::DeserializeObject<Twice>("\"Second\"");
