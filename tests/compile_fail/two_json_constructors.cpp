// Only one constructor may be marked JsonConstructor.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Twice {
    [[=JsonConstructor{}]] explicit Twice(int a) : A(a) {}
    [[=JsonConstructor{}]] Twice(int a, int b) : A(a + b) {}
    int A;
};

auto value = JsonConvert::DeserializeObject<Twice>("{}");
