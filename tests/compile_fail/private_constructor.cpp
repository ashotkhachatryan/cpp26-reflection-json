// The only constructor is private, so reading can't create the class.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

class Hidden {
    explicit Hidden(int value) : value_(value) {}
    int value_;
};

auto value = JsonConvert::DeserializeObject<Hidden>("{}");
