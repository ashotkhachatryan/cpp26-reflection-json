// M4.3: the runtime contract table.
#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/json_convert.hpp>
#include <reflect_json/serialization/runtime_contract.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace reflect_json;
using detail::runtime_contract_of;
using detail::runtime_property;

namespace {

struct Base {
    int Id = 0;
};

struct Item : Base {
    [[=JsonProperty{.PropertyName = str("item_name"), .Order = -1}]] std::string Name;
    [[=JsonRequired{}]] int Count = 0;
    [[=JsonProperty{.Required = Required::AllowNull,
                    .NullValueHandling = NullValueHandling::Ignore,
                    .DefaultValueHandling = DefaultValueHandling::Populate,
                    .ObjectCreationHandling = ObjectCreationHandling::Replace}]] std::vector<int> Values;
    [[=JsonIgnore{}]] int Hidden = 0;
    const int Fixed = 7;
    unsigned Flags : 4 = 0;
};

// Names that differ only in case.
struct CaseTwins {
    int value = 0;
    int Value = 0;
};

std::vector<std::string> names(const detail::runtime_object_contract& contract) {
    std::vector<std::string> out;
    for (const runtime_property& property : contract.properties()) {
        out.push_back(property.property_name);
    }
    return out;
}

} // namespace

TEST_CASE("the table lists the JSON properties in write order", "[runtime_contract]") {
    const auto& contract = runtime_contract_of<Item>();
    CHECK(names(contract) == std::vector<std::string>{"Id", "item_name", "Count", "Values", "Fixed", "Flags"});
    const auto& properties = contract.properties();
    CHECK(properties[1].underlying_name == "Name");
    CHECK(properties[0].underlying_name == "Id");
    CHECK(properties[1].writable);
    CHECK(!properties[4].writable);
    CHECK(properties[5].writable);
}

TEST_CASE("the table carries the annotation settings", "[runtime_contract]") {
    const auto& properties = runtime_contract_of<Item>().properties();
    CHECK(!properties[0].required.has_value);
    CHECK(!properties[0].order.has_value);
    CHECK(properties[1].order.value_or(0) == -1);
    // JsonRequired means Required::Always.
    CHECK(properties[2].required.has_value);
    CHECK(properties[2].required.value == Required::Always);
    const runtime_property& values = properties[3];
    CHECK(values.required.value == Required::AllowNull);
    CHECK(values.null_value_handling.value == NullValueHandling::Ignore);
    CHECK(values.default_value_handling.value == DefaultValueHandling::Populate);
    CHECK(values.object_creation_handling.value == ObjectCreationHandling::Replace);
    CHECK(!properties[4].null_value_handling.has_value);
}

TEST_CASE("the table is built once per type", "[runtime_contract]") {
    CHECK(&runtime_contract_of<Item>() == &runtime_contract_of<Item>());
    CHECK(static_cast<const void*>(&runtime_contract_of<Item>()) !=
          static_cast<const void*>(&runtime_contract_of<Base>()));
}

TEST_CASE("find matches exactly first, then ignoring ASCII case", "[runtime_contract]") {
    const auto& contract = runtime_contract_of<Item>();
    CHECK(contract.find("item_name") == &contract.properties()[1]);
    CHECK(contract.find("ITEM_NAME") == &contract.properties()[1]);
    CHECK(contract.find("Name") == nullptr);
    CHECK(contract.find("Hidden") == nullptr);
    CHECK(contract.find("") == nullptr);

    const auto& twins = runtime_contract_of<CaseTwins>();
    CHECK(twins.find("value")->underlying_name == "value");
    CHECK(twins.find("Value")->underlying_name == "Value");
    // Neither matches exactly: the first in write order wins.
    CHECK(twins.find("VALUE")->underlying_name == "value");
    CHECK(JsonConvert::DeserializeObject<CaseTwins>(R"({"VALUE":1,"Value":2})").value == 1);
}

TEST_CASE("the type-erased functions read and write one member", "[runtime_contract]") {
    const auto& properties = runtime_contract_of<Item>().properties();
    Item item;
    item.Name = "pen";
    item.Flags = 5;

    const detail::serialization_context context;
    std::string out;
    JsonTextWriter writer(out);
    writer.WriteStartArray();
    properties[1].write(writer, properties[1].address_in(&item), context);
    properties[5].write(writer, properties[5].address_in(&item), context);
    writer.WriteEndArray();
    writer.Close();
    CHECK(out == R"(["pen",5])");

    JsonTextReader reader(R"({"item_name":"ink","Flags":9,"Fixed":1})");
    REQUIRE(reader.Read());
    REQUIRE(reader.Read());
    properties[1].read(reader, properties[1].address_in(&item), properties[1], context);
    REQUIRE(reader.Read());
    properties[5].read(reader, properties[5].address_in(&item), properties[5], context);
    REQUIRE(reader.Read());
    // A const member's value is skipped.
    properties[4].read(reader, properties[4].address_in(&item), properties[4], context);
    REQUIRE(reader.Read());
    CHECK(reader.TokenType() == JsonToken::EndObject);
    CHECK(item.Name == "ink");
    CHECK(item.Flags == 9);
    CHECK(item.Fixed == 7);
}

namespace {

struct VirtualBase {
    int V = 0;
};

struct FromVirtual : virtual VirtualBase {
    int W = 0;
};

struct Mixed {
    [[=DefaultValue{4}]] std::optional<int> Opt = 4;
    unsigned Bits : 3 = 0;
    const int Fixed = 1;
    std::unique_ptr<int> Ptr{};
};

struct WithRef {
    int& R;
};

const JsonSerializerSettings ignore_defaults{.DefaultValueHandling = DefaultValueHandling::Ignore};
const JsonSerializerSettings populate_defaults{.DefaultValueHandling = DefaultValueHandling::Populate};

} // namespace

TEST_CASE("members share their type's functions where they can", "[runtime_contract]") {
    const auto& mixed = runtime_contract_of<Mixed>().properties();
    // Opt has a DefaultValue and Bits is a bit-field: both use their own functions.
    CHECK(mixed[0].offset == 0);
    CHECK(mixed[1].offset == 0);
    CHECK(mixed[3].offset == offsetof(Mixed, Ptr));
    const auto& from_virtual = runtime_contract_of<FromVirtual>().properties();
    REQUIRE(from_virtual.size() == 2);
    CHECK(from_virtual[0].underlying_name == "V");
    CHECK(from_virtual[0].offset == 0);
    CHECK(from_virtual[1].offset != 0);
}

TEST_CASE("members with their own functions follow the settings", "[runtime_contract]") {
    Mixed mixed;
    CHECK(JsonConvert::SerializeObject(mixed, ignore_defaults) == R"({"Fixed":1})");
    mixed.Opt.reset();
    CHECK(JsonConvert::SerializeObject(mixed, JsonSerializerSettings{.NullValueHandling = NullValueHandling::Ignore}) ==
          R"({"Bits":0,"Fixed":1})");
    mixed.Bits = 5;
    mixed.Ptr = std::make_unique<int>(2);
    JsonConvert::PopulateObject("{}", mixed, populate_defaults);
    CHECK(mixed.Opt == 4);
    CHECK(mixed.Bits == 0);
    CHECK(mixed.Fixed == 1);
    CHECK(!mixed.Ptr);
    JsonConvert::PopulateObject(R"({"Opt":4,"Bits":3,"Fixed":9})", mixed, ignore_defaults);
    CHECK(mixed.Bits == 3);
    CHECK(mixed.Fixed == 1);

    FromVirtual object;
    object.V = 1;
    object.W = 2;
    CHECK(JsonConvert::SerializeObject(object) == R"({"V":1,"W":2})");
    CHECK(JsonConvert::SerializeObject(FromVirtual{}, ignore_defaults) == "{}");
    const auto read = JsonConvert::DeserializeObject<FromVirtual>(R"({"V":3,"W":4})");
    CHECK(read.V == 3);
    CHECK(read.W == 4);
    FromVirtual populated;
    populated.V = 8;
    JsonConvert::PopulateObject("{}", populated, populate_defaults);
    CHECK(populated.V == 0);

    int value = 0;
    CHECK(JsonConvert::SerializeObject(WithRef{value}) == R"({"R":0})");
    CHECK(JsonConvert::SerializeObject(WithRef{value}, ignore_defaults) == "{}");
}
