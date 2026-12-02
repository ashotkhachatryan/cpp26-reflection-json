// A map whose key can't become a property name: a compile error.
#include <reflect_json/json_convert.hpp>

#include <map>

struct Key {
    int a;
    auto operator<=>(const Key&) const = default;
};

auto text = reflect_json::JsonConvert::SerializeObject(std::map<Key, int>{});
