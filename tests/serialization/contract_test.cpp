// M3.2: the members the serializer sees in a class.
#include <reflect_json/serialization/contract.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <string>
#include <string_view>

using namespace reflect_json;
using detail::object_contract;

namespace {

template <typename T>
consteval std::size_t member_count() {
    return object_contract<T>::members.size();
}

template <typename T, std::size_t I>
consteval std::string_view member_name() {
    return detail::property_name_of(object_contract<T>::members[I]);
}

int global = 0;

struct Simple {
    int b;
    std::string a;
    double c;
};

class WithPrivate {
public:
    int visible = 1;
    static inline int counter = 0;

private:
    int hidden = 2;
};

struct Entity {
    int id;
};
struct Named {
    std::string name;
};
struct User : Entity, Named {
    std::string email;
};

struct Base {
    int x;
    int y;
};
struct Derived : Base {
    int x; // hides Base::x
    int z;
};
struct MoreDerived : Derived {
    int x; // hides both
};

struct ProtectedBase {
    int secret;
};
struct UsesProtected : protected ProtectedBase {
    int open;
};

struct Odd {
    unsigned flags : 3;
    unsigned : 5; // unnamed bit-field
    const int version = 2;
    int& ref = global;
    union {
        int i;
        float f;
    };
    int arr[2];
};

} // namespace

TEST_CASE("members in declaration order", "[contract]") {
    STATIC_REQUIRE(member_count<Simple>() == 3);
    STATIC_REQUIRE(member_name<Simple, 0>() == "b");
    STATIC_REQUIRE(member_name<Simple, 1>() == "a");
    STATIC_REQUIRE(member_name<Simple, 2>() == "c");
}

TEST_CASE("only public non-static members", "[contract]") {
    STATIC_REQUIRE(member_count<WithPrivate>() == 1);
    STATIC_REQUIRE(member_name<WithPrivate, 0>() == "visible");
}

TEST_CASE("base class members come first", "[contract]") {
    STATIC_REQUIRE(member_count<User>() == 3);
    STATIC_REQUIRE(member_name<User, 0>() == "id");
    STATIC_REQUIRE(member_name<User, 1>() == "name");
    STATIC_REQUIRE(member_name<User, 2>() == "email");
}

TEST_CASE("a member hides a base member with its name", "[contract]") {
    STATIC_REQUIRE(member_count<Derived>() == 3);
    STATIC_REQUIRE(member_name<Derived, 0>() == "y");
    STATIC_REQUIRE(member_name<Derived, 1>() == "x");
    STATIC_REQUIRE(member_name<Derived, 2>() == "z");
    STATIC_REQUIRE(std::meta::parent_of(object_contract<Derived>::members[1]) == ^^Derived);

    STATIC_REQUIRE(member_count<MoreDerived>() == 3);
    STATIC_REQUIRE(member_name<MoreDerived, 2>() == "x");
    STATIC_REQUIRE(std::meta::parent_of(object_contract<MoreDerived>::members[2]) == ^^MoreDerived);
}

TEST_CASE("members of non-public bases are left out", "[contract]") {
    STATIC_REQUIRE(member_count<UsesProtected>() == 1);
    STATIC_REQUIRE(member_name<UsesProtected, 0>() == "open");
}

TEST_CASE("unnamed members are left out; const and reference members are read-only", "[contract]") {
    STATIC_REQUIRE(member_count<Odd>() == 4);
    STATIC_REQUIRE(member_name<Odd, 0>() == "flags");
    STATIC_REQUIRE(member_name<Odd, 1>() == "version");
    STATIC_REQUIRE(member_name<Odd, 2>() == "ref");
    STATIC_REQUIRE(member_name<Odd, 3>() == "arr");
    STATIC_REQUIRE(detail::is_writable_member(object_contract<Odd>::members[0]));
    STATIC_REQUIRE(!detail::is_writable_member(object_contract<Odd>::members[1]));
    STATIC_REQUIRE(!detail::is_writable_member(object_contract<Odd>::members[2]));
    STATIC_REQUIRE(detail::is_writable_member(object_contract<Odd>::members[3]));
}

TEST_CASE("an empty class has no members", "[contract]") {
    struct Empty {};
    STATIC_REQUIRE(member_count<Empty>() == 0);
}
