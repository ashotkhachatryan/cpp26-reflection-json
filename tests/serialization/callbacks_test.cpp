// M9.1: methods called before and after a class is written or read.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace reflect_json;

namespace {

std::vector<std::string> events;

struct Base {
    int A = 0;

    [[=OnSerializing{}]] void before_write() const { events.push_back("serializing " + std::to_string(A)); }
    [[=OnSerialized{}]] void after_write() const { events.push_back("serialized"); }
    [[=OnDeserializing{}]] void before_read() {
        events.push_back("deserializing " + std::to_string(A));
        A = -1;
    }
    [[=OnDeserialized{}]] void after_read() { events.push_back("deserialized " + std::to_string(A)); }
    void ordinary() {}
};

class Derived : public Base {
public:
    int B = 0;

private:
    [[=OnSerializing{}]] void before_write() const { events.push_back("serializing derived"); }
    [[=OnDeserialized{}, =OnDeserializing{}]] void on_read() { events.push_back("read derived"); }
};

class Built {
public:
    explicit Built(int a) : A(a) {}

    int A;
    int B = 0;

private:
    [[=OnDeserializing{}]] void before() { events.push_back("before " + std::to_string(A) + std::to_string(B)); }
    [[=OnDeserialized{}]] void after() { events.push_back("after " + std::to_string(A) + std::to_string(B)); }
};

struct Totals {
    std::vector<int> Items;
    [[=JsonIgnore{}]] int Sum = 0;

    [[=OnDeserialized{}]] void add_up() {
        for (const int item : Items) {
            Sum += item;
        }
    }
};

struct Failing {
    int A = 0;
    [[=OnDeserialized{}]] void check() {
        if (A < 0) {
            throw std::invalid_argument("negative");
        }
    }
};

std::vector<std::string> take_events() { return std::exchange(events, {}); }

using list = std::vector<std::string>;

} // namespace

TEST_CASE("callbacks are called when writing", "[callbacks]") {
    take_events();
    CHECK(JsonConvert::SerializeObject(Base{3}) == R"({"A":3})");
    CHECK(take_events() == list{"serializing 3", "serialized"});
}

TEST_CASE("callbacks are called when reading", "[callbacks]") {
    take_events();
    CHECK(JsonConvert::DeserializeObject<Base>(R"({"A":3})").A == 3);
    CHECK(take_events() == list{"deserializing 0", "deserialized 3"});
    CHECK(JsonConvert::DeserializeObject<Base>("{}").A == -1);
    take_events();
    Base existing{7};
    JsonConvert::PopulateObject("{}", existing);
    CHECK(take_events() == list{"deserializing 7", "deserialized -1"});
}

TEST_CASE("a base class's callbacks are called first", "[callbacks]") {
    take_events();
    const Derived value;
    (void)JsonConvert::SerializeObject(std::vector{value});
    CHECK(take_events() == list{"serializing 0", "serializing derived", "serialized"});
    (void)JsonConvert::DeserializeObject<Derived>("{}");
    CHECK(take_events() == list{"deserializing 0", "read derived", "deserialized -1", "read derived"});
}

TEST_CASE("callbacks are called after a constructor", "[callbacks]") {
    take_events();
    CHECK(JsonConvert::DeserializeObject<Built>(R"({"B":2,"A":1})").B == 2);
    CHECK(take_events() == list{"before 10", "after 12"});
}

TEST_CASE("callbacks can work out members and fail", "[callbacks]") {
    CHECK(JsonConvert::DeserializeObject<Totals>(R"({"Items":[1,2,3]})").Sum == 6);
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<Failing>(R"({"A":-1})"), std::invalid_argument);
}
