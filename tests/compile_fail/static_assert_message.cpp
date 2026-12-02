// Self-test for add_compile_fail_test: this must fail to compile, and the
// test checks that the compiler shows our message.
template <typename T>
constexpr bool always_false = false;

template <typename T>
void reject() {
    static_assert(always_false<T>, "reflect_json compile-fail self-test");
}

template void reject<int>();
