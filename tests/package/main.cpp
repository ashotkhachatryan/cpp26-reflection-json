#include <reflect_json/json_convert.hpp>
#include <reflect_json/version.hpp>

static_assert(REFLECT_JSON_VERSION ==
              REFLECT_JSON_VERSION_MAJOR * 10000 + REFLECT_JSON_VERSION_MINOR * 100 + REFLECT_JSON_VERSION_PATCH);

struct Point {
    int X = 0;
    int Y = 0;
};

int main() {
    const auto point = reflect_json::JsonConvert::DeserializeObject<Point>(R"({"X":1,"Y":2})");
    return reflect_json::JsonConvert::SerializeObject(point) == R"({"X":1,"Y":2})" ? 0 : 1;
}
