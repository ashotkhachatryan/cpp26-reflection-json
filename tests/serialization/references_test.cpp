// M10.5: shared objects, by id.
#include <reflect_json/json_convert.hpp>
#include <reflect_json/serialization/type_registry.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace reflect_json;
using Catch::Matchers::StartsWith;

namespace references_test {

struct Node {
    int Id = 0;
    std::shared_ptr<Node> Next;
};
struct Pair {
    std::shared_ptr<Node> A;
    std::shared_ptr<Node> B;
};
using List = std::vector<int>;
struct Collections {
    std::shared_ptr<List> L1, L2;
    std::shared_ptr<std::map<std::string, int>> M1, M2;
};
struct Members {
    [[=JsonProperty{.IsReference = true}]] std::shared_ptr<Node> A;
    [[=JsonProperty{.IsReference = true}]] std::shared_ptr<Node> B;
    std::shared_ptr<Node> C;
    [[=JsonProperty{.ItemIsReference = true}]] std::vector<std::shared_ptr<Node>> D;
};
struct [[=JsonObject{.IsReference = true}]] Always {
    int X = 1;
};
struct AlwaysPair {
    std::shared_ptr<Always> A, B;
    [[=JsonProperty{.IsReference = false}]] std::shared_ptr<Always> C;
};
struct Built {
    explicit Built(int x) : X(x) {}
    int X;
};
struct Base {
    virtual ~Base() = default;
    std::shared_ptr<Base> Self;
};
struct Derived : Base {
    int D = 0;
};
struct Unique {
    std::unique_ptr<Node> A;
    Node B;
};
struct Loops {
    [[=JsonProperty{.ItemReferenceLoopHandling = ReferenceLoopHandling::Ignore}]] std::vector<std::shared_ptr<Loops>> L;
    int X = 0;
};

} // namespace references_test

using namespace references_test;

namespace {

JsonSerializerSettings preserving(PreserveReferencesHandling handling = PreserveReferencesHandling::All) {
    JsonSerializerSettings settings;
    settings.PreserveReferencesHandling = handling;
    return settings;
}

const std::string shared_json = R"({"A":{"$id":"1","Id":4,"Next":null},"B":{"$ref":"1"}})";

} // namespace

TEST_CASE("shared objects are written once", "[references]") {
    Pair pair;
    pair.A = pair.B = std::make_shared<Node>(Node{4, nullptr});
    CHECK(JsonConvert::SerializeObject(pair, preserving()) == shared_json);
    CHECK(JsonConvert::SerializeObject(pair) == R"({"A":{"Id":4,"Next":null},"B":{"Id":4,"Next":null}})");
    // Ids start again with each call.
    CHECK(JsonConvert::SerializeObject(pair, preserving()) == shared_json);
}

TEST_CASE("references are read whatever the settings", "[references]") {
    const auto pair = JsonConvert::DeserializeObject<Pair>(shared_json);
    CHECK(pair.A == pair.B);
    CHECK(pair.A->Id == 4);
    CHECK(pair.A.use_count() == 2);
}

TEST_CASE("loops are kept with references", "[references]") {
    const auto node = std::make_shared<Node>(Node{1, nullptr});
    node->Next = std::make_shared<Node>(Node{2, node});
    const std::string json = R"({"$id":"1","Id":1,"Next":{"$id":"2","Id":2,"Next":{"$ref":"1"}}})";
    CHECK(JsonConvert::SerializeObject(node, preserving()) == json);
    CHECK_THROWS_AS(JsonConvert::SerializeObject(node, preserving(PreserveReferencesHandling::Arrays)),
                    JsonSerializationException);
    const auto back = JsonConvert::DeserializeObject<std::shared_ptr<Node>>(json);
    CHECK(back->Next->Next == back);
    back->Next->Next = nullptr;
    node->Next->Next = nullptr;
}

TEST_CASE("collections can be shared", "[references]") {
    Collections value;
    value.L1 = value.L2 = std::make_shared<List>(List{1, 2});
    value.M1 = value.M2 = std::make_shared<std::map<std::string, int>>();
    (*value.M1)["a"] = 1;
    const std::string json = R"({"L1":{"$id":"1","$values":[1,2]},"L2":{"$ref":"1"},)"
                             R"("M1":{"$id":"2","a":1},"M2":{"$ref":"2"}})";
    CHECK(JsonConvert::SerializeObject(value, preserving()) == json);
    CHECK(JsonConvert::SerializeObject(value, preserving(PreserveReferencesHandling::Objects)) ==
          R"({"L1":[1,2],"L2":[1,2],"M1":{"$id":"1","a":1},"M2":{"$ref":"1"}})");
    const auto back = JsonConvert::DeserializeObject<Collections>(json);
    CHECK(back.L1 == back.L2);
    CHECK(*back.L1 == List{1, 2});
    CHECK(back.M1 == back.M2);
    CHECK(back.M1->size() == 1);
    CHECK((PreserveReferencesHandling::Objects | PreserveReferencesHandling::Arrays) ==
          PreserveReferencesHandling::All);
}

TEST_CASE("members choose for themselves and their elements", "[references]") {
    Members value;
    value.A = value.B = value.C = std::make_shared<Node>();
    value.D = {value.A, std::make_shared<Node>()};
    CHECK(JsonConvert::SerializeObject(value) ==
          R"({"A":{"$id":"1","Id":0,"Next":null},"B":{"$ref":"1"},"C":{"Id":0,"Next":null},)"
          R"("D":[{"$ref":"1"},{"$id":"2","Id":0,"Next":null}]})");
}

TEST_CASE("a class can always be a reference", "[references]") {
    AlwaysPair value;
    value.A = value.B = value.C = std::make_shared<Always>();
    CHECK(JsonConvert::SerializeObject(value) == R"({"A":{"$id":"1","X":1},"B":{"$ref":"1"},"C":{"X":1}})");
}

TEST_CASE("only shared pointers are references", "[references]") {
    Unique value;
    value.A = std::make_unique<Node>();
    CHECK(JsonConvert::SerializeObject(value, preserving()) ==
          R"({"A":{"Id":0,"Next":null},"B":{"Id":0,"Next":null}})");
    const auto back = JsonConvert::DeserializeObject<Unique>(R"({"A":{"$id":"1","Id":2},"B":{"$id":1,"Id":3}})");
    CHECK(back.A->Id == 2);
    CHECK(back.B.Id == 3);
}

TEST_CASE("classes read through a constructor can be shared", "[references]") {
    const auto back = JsonConvert::DeserializeObject<std::vector<std::shared_ptr<Built>>>(
        R"([{"$id":"a","X":3},{"$ref":"a"}])");
    CHECK(back.at(0) == back.at(1));
    CHECK(back.at(0)->X == 3);
}

TEST_CASE("references work with named types", "[references]") {
    RegisterType<Derived>();
    auto settings = preserving();
    settings.TypeNameHandling = TypeNameHandling::Auto;
    std::shared_ptr<Base> value = std::make_shared<Derived>();
    value->Self = value;
    const std::string json = R"({"$id":"1","$type":"references_test.Derived","Self":{"$ref":"1"},"D":0})";
    CHECK(JsonConvert::SerializeObject(value, settings) == json);
    const auto back = JsonConvert::DeserializeObject<std::shared_ptr<Base>>(json, settings);
    CHECK(dynamic_cast<const Derived*>(back.get()) != nullptr);
    CHECK(back->Self == back);
    back->Self = nullptr;
    value->Self = nullptr;
    // An object already there, of the named type.
    std::shared_ptr<Base> existing = std::make_shared<Derived>();
    JsonConvert::PopulateObject(R"({"Self":{"$id":"1","$type":"references_test.Derived","D":5}})", *existing, settings);
    const auto inner = existing->Self;
    JsonConvert::PopulateObject(R"({"Self":{"$id":"1","$type":"references_test.Derived","D":6}})", *existing, settings);
    CHECK(existing->Self == inner);
    CHECK(dynamic_cast<const Derived&>(*inner).D == 6);
}

TEST_CASE("references that can't be used are errors", "[references]") {
    const auto read = [](const std::string& json) { return JsonConvert::DeserializeObject<Pair>(json); };
    CHECK_THROWS_WITH(read(R"({"A":{"$ref":1}})"),
                      StartsWith("JSON reference $ref property must have a string or null value. Path 'A.$ref'"));
    CHECK_THROWS_WITH(read(R"({"A":{"$ref":"1","Id":2}})"),
                      StartsWith("Additional content found in JSON reference object. A JSON reference object should only "
                                 "have a $ref property. Path 'A.Id'"));
    CHECK_THROWS_WITH(read(R"({"A":{"$id":"1","Id":1},"B":{"$id":"1","Id":2}})"),
                      StartsWith("Error reading object reference '1'. Path 'B.Id'"));
    CHECK_THROWS_AS(read(R"({"A":{"$ref":)"), JsonException);
    CHECK_THROWS_AS(read(R"({"A":{"$ref":"1")"), JsonException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Collections>(R"({"M1":{"$id":"1"},"L1":{"$ref":"1"}})"),
                    JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Collections>(R"({"L1":{"$id":"1"}})"), JsonSerializationException);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Collections>(R"({"L1":{"$values":1}})"), JsonSerializationException);
}

TEST_CASE("an unknown or null reference", "[references]") {
    CHECK(JsonConvert::DeserializeObject<Pair>(R"({"A":{"$ref":"9"}})").A == nullptr);
    CHECK(JsonConvert::DeserializeObject<Pair>(R"({"A":{"$ref":null,"Id":3}})").A->Id == 3);
    CHECK(JsonConvert::DeserializeObject<Pair>(R"({"A":{"$id":null,"Id":3}})").A->Id == 3);
}

TEST_CASE("references can be read ahead", "[references]") {
    JsonSerializerSettings settings;
    settings.MetadataPropertyHandling = MetadataPropertyHandling::ReadAhead;
    const auto pair = JsonConvert::DeserializeObject<Pair>(R"({"A":{"Id":4,"$id":"1"},"B":{"$ref":"1"}})", settings);
    CHECK(pair.A == pair.B);
    settings.MetadataPropertyHandling = MetadataPropertyHandling::Ignore;
    const auto ignored = JsonConvert::DeserializeObject<Pair>(R"({"A":{"$ref":"1"}})", settings);
    CHECK(ignored.A != nullptr);
}

TEST_CASE("elements can choose what happens to loops", "[references]") {
    const auto loop = std::make_shared<Loops>();
    loop->L = {loop, std::make_shared<Loops>()};
    CHECK(JsonConvert::SerializeObject(*loop) == R"({"L":[{"L":[],"X":0}],"X":0})");
    loop->L.clear();
}

TEST_CASE("the serializer has the setting too", "[references]") {
    JsonSerializer serializer;
    CHECK(serializer.PreserveReferencesHandling() == PreserveReferencesHandling::None);
    serializer.PreserveReferencesHandling(PreserveReferencesHandling::Objects);
    CHECK(serializer.PreserveReferencesHandling() == PreserveReferencesHandling::Objects);
}
