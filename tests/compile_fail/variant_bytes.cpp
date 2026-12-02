// A base64 byte vector can't be told from a string in a variant.
#include <reflect_json/json_convert.hpp>

#include <cstdint>
#include <variant>
#include <vector>

using namespace reflect_json;

auto value = JsonConvert::DeserializeObject<std::variant<int, std::vector<std::uint8_t>>>("1");
