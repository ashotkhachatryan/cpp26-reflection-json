// Self-test for add_compile_fail_test: this compiles, so a compile-fail test
// on it must report a failure. The test is registered with WILL_COMPILE.
#include <meta>

struct Point {
    int x;
};

static_assert(std::meta::identifier_of(^^Point) == "Point");
