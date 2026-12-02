// Two unrelated bases with a member of the same name would write the same
// property twice: a compile error that names the property and the type.
#include <reflect_json/serialization/contract.hpp>

struct Left {
    int id;
};
struct Right {
    int id;
};
struct Both : Left, Right {
    int other;
};

constexpr auto count = reflect_json::detail::object_contract<Both>::members.size();
