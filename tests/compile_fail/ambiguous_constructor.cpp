// Two public constructors and no default one: reading can't choose.
#include <reflect_json/json_convert.hpp>

using namespace reflect_json;

struct Ambiguous {
    explicit Ambiguous(int a) : A(a) {}
    Ambiguous(int a, int b) : A(a + b) {}
    int A;
};

auto value = JsonConvert::DeserializeObject<Ambiguous>("{}");
