// M9.7: pointers that lead back to an object being written.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

using namespace reflect_json;

namespace {

struct Node {
    int Id = 0;
    Node* Next = nullptr;
    std::vector<Node*> Many = {};
    std::map<std::string, Node*> Named = {};
};

struct First {
    int A = 1;
};

/// The first member has its owner's address, but isn't it.
struct Holder {
    First Value;
    const First* Pointer = nullptr;
};

struct Pair {
    std::tuple<Pair*, int> Items{nullptr, 1};
};

struct Base {
    virtual ~Base() = default;
    Base* Self = nullptr;
};
struct Derived : First, Base {};

struct Parent;
struct Child {
    [[=JsonProperty{.ReferenceLoopHandling = ReferenceLoopHandling::Ignore}]] Parent* Owner = nullptr;
    int B = 2;
};
struct Parent {
    std::shared_ptr<Child> Only = std::make_shared<Child>();
};

class [[=JsonObject{.Accessors = true}]] Getter {
public:
    const Getter* me() const { return this; }
    int x() const { return 1; }
};

/// Its loop ends after two rounds.
struct Counting {
    Counting* Again = nullptr;
    [[=JsonIgnore{}]] mutable int rounds = 0;
    bool ShouldSerializeAgain() const { return rounds++ < 2; }
};

JsonSerializerSettings ignoring() {
    JsonSerializerSettings settings;
    settings.ReferenceLoopHandling = ReferenceLoopHandling::Ignore;
    return settings;
}

} // namespace

TEST_CASE("a loop is an error by default", "[loops]") {
    Node node{.Id = 1};
    node.Next = &node;
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(node),
                      Catch::Matchers::Matches("Self referencing loop detected for property 'Next' with type "
                                               "'Node'\\. Path ''\\."));
    Node other{.Id = 2, .Next = &node};
    node.Next = &other;
    CHECK_THROWS_AS(JsonConvert::SerializeObject(node), JsonSerializationException);
    Node many{.Id = 3};
    many.Many.push_back(&many);
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(many), Catch::Matchers::StartsWith("Self referencing loop detected with type"));
}

TEST_CASE("loops can be left out", "[loops]") {
    Node node{.Id = 1};
    node.Next = &node;
    Node leaf{.Id = 2};
    node.Many = {&node, &leaf};
    node.Named = {{"a", &node}, {"b", nullptr}};
    CHECK(JsonConvert::SerializeObject(node, ignoring()) ==
          R"({"Id":1,"Many":[{"Id":2,"Next":null,"Many":[],"Named":{}}],"Named":{"b":null}})");
}

TEST_CASE("an object may be written twice if it isn't a loop", "[loops]") {
    Node leaf{.Id = 2};
    Node node{.Id = 1, .Next = &leaf};
    node.Many = {&leaf, &leaf};
    const std::string inner = R"({"Id":2,"Next":null,"Many":[],"Named":{}})";
    CHECK(JsonConvert::SerializeObject(node) ==
          R"({"Id":1,"Next":)" + inner + R"(,"Many":[)" + inner + "," + inner + R"(],"Named":{}})");
    Holder holder;
    holder.Pointer = &holder.Value;
    CHECK(JsonConvert::SerializeObject(holder) == R"({"Value":{"A":1},"Pointer":{"A":1}})");
}

TEST_CASE("loops through tuples", "[loops]") {
    Pair pair;
    std::get<0>(pair.Items) = &pair;
    CHECK_THROWS_AS(JsonConvert::SerializeObject(pair), JsonSerializationException);
    CHECK(JsonConvert::SerializeObject(pair, ignoring()) == R"({"Items":{"Item2":1}})");
}

TEST_CASE("a pointer to a base class is the same object", "[loops]") {
    Derived derived;
    derived.Self = &derived;
    CHECK(JsonConvert::SerializeObject(derived, ignoring()) == R"({"A":1})");
}

TEST_CASE("a member's setting wins", "[loops]") {
    Parent parent;
    parent.Only->Owner = &parent;
    CHECK(JsonConvert::SerializeObject(parent) == R"({"Only":{"B":2}})");
}

TEST_CASE("loops through methods", "[loops]") {
    CHECK(JsonConvert::SerializeObject(Getter{}, ignoring()) == R"({"x":1})");
}

TEST_CASE("a loop can be written until something ends it", "[loops]") {
    JsonSerializerSettings settings;
    settings.ReferenceLoopHandling = ReferenceLoopHandling::Serialize;
    Counting counting;
    counting.Again = &counting;
    CHECK(JsonConvert::SerializeObject(counting, settings) == R"({"Again":{"Again":{}}})");
    JsonSerializer serializer = JsonSerializer::Create(settings);
    CHECK(serializer.ReferenceLoopHandling() == ReferenceLoopHandling::Serialize);
    serializer.ReferenceLoopHandling(ReferenceLoopHandling::Error);
    CHECK(serializer.ReferenceLoopHandling() == ReferenceLoopHandling::Error);
}

TEST_CASE("raw pointers are written but only null is read", "[loops]") {
    Node leaf{.Id = 2};
    Node node{.Id = 1, .Next = &leaf};
    CHECK(JsonConvert::DeserializeObject<Node>(R"({"Id":3,"Next":null,"Many":[null]})").Many.size() == 1);
    CHECK_THROWS_WITH(JsonConvert::DeserializeObject<Node>(JsonConvert::SerializeObject(node)),
                      Catch::Matchers::StartsWith("Raw pointers can't be read: '"));
}

TEST_CASE("a loop's error can be handled", "[loops]") {
    Node node{.Id = 1};
    node.Next = &node;
    JsonSerializerSettings settings;
    settings.Error = [](ErrorEventArgs& args) { args.ErrorContext.Handled = true; };
    CHECK(JsonConvert::SerializeObject(node, settings) == R"({"Id":1,"Many":[],"Named":{}})");
}
