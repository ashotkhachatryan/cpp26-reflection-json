// M5.4: converters in the settings.
#include <reflect_json/json_convert.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace reflect_json;

namespace {

struct Money {
    long long Cents = 0;
};

/// Money as "12.34".
class MoneyConverter : public JsonConverter<Money> {
public:
    void WriteJson(JsonWriter& writer, const Money& value, const JsonSerializer&) const override {
        writer.WriteValue(std::to_string(value.Cents / 100) + "." + (value.Cents % 100 < 10 ? "0" : "") +
                          std::to_string(value.Cents % 100));
    }
    Money ReadJson(JsonReader& reader, const Money*, const JsonSerializer&) const override {
        const auto& text = std::get<std::string>(reader.Value());
        const auto dot = text.find('.');
        return {std::stoll(text.substr(0, dot)) * 100 + std::stoll(text.substr(dot + 1))};
    }
};

/// Money as a number of cents.
class CentsConverter : public JsonConverter<Money> {
public:
    void WriteJson(JsonWriter& writer, const Money& value, const JsonSerializer&) const override {
        writer.WriteValue(static_cast<std::int64_t>(value.Cents));
    }
    Money ReadJson(JsonReader& reader, const Money*, const JsonSerializer&) const override {
        return {std::get<std::int64_t>(reader.Value())};
    }
};

/// Ints as strings; adds to the existing value when there is one.
class IntAsStringConverter : public JsonConverter<int> {
public:
    void WriteJson(JsonWriter& writer, const int& value, const JsonSerializer&) const override {
        writer.WriteValue(std::to_string(value));
    }
    int ReadJson(JsonReader& reader, const int* existingValue, const JsonSerializer&) const override {
        const int read = std::stoi(std::get<std::string>(reader.Value()));
        return existingValue != nullptr ? *existingValue * 1000 + read : read;
    }
};

/// Writes only.
class WriteOnlyMoney : public CentsConverter {
public:
    [[nodiscard]] bool CanRead() const override { return false; }
};

/// Claims every type, but only converts Money.
class GreedyConverter : public CentsConverter {
public:
    [[nodiscard]] bool CanConvert(const std::type_info&) const override { return true; }
};

class OwnConverter;

class [[=JsonConverterAttribute<OwnConverter>{}]] OwnMoney {
public:
    long long Cents = 0;
};

class OwnConverter : public JsonConverter<OwnMoney> {
public:
    void WriteJson(JsonWriter& writer, const OwnMoney& value, const JsonSerializer&) const override {
        writer.WriteValue(static_cast<std::int64_t>(value.Cents));
    }
    OwnMoney ReadJson(JsonReader&, const OwnMoney*, const JsonSerializer&) const override { return {}; }
};

class OwnCentsConverter : public JsonConverter<OwnMoney> {
public:
    void WriteJson(JsonWriter& writer, const OwnMoney&, const JsonSerializer&) const override {
        writer.WriteValue("settings");
    }
    OwnMoney ReadJson(JsonReader&, const OwnMoney*, const JsonSerializer&) const override { return {}; }
};

struct Wallet {
    Money Cash = {};
    [[=JsonConverterAttribute<CentsConverter>{}]] Money Card = {};
    std::optional<Money> Savings = {};
    std::vector<Money> History = {};
    int Count = 0;
};

JsonSerializerSettings with(std::vector<std::shared_ptr<const JsonConverter<>>> converters) {
    return JsonSerializerSettings{.Converters = std::move(converters)};
}

} // namespace

TEST_CASE("a converter in the settings converts every value of its type", "[runtime_converter]") {
    const auto settings = with({std::make_shared<MoneyConverter>()});
    CHECK(JsonConvert::SerializeObject(Money{1234}, settings) == R"("12.34")");
    CHECK(JsonConvert::DeserializeObject<Money>(R"("5.06")", settings).Cents == 506);
    const Wallet wallet{.Cash = {150}, .Card = {7}, .Savings = Money{9}, .History = {{1}, {2}}, .Count = 3};
    // The member's own converter wins.
    CHECK(JsonConvert::SerializeObject(wallet, settings) ==
          R"({"Cash":"1.50","Card":7,"Savings":"0.09","History":["0.01","0.02"],"Count":3})");
    const auto read = JsonConvert::DeserializeObject<Wallet>(
        R"({"Cash":"2.00","Card":8,"Savings":"0.10","History":["0.03"],"Count":4})", settings);
    CHECK(read.Cash.Cents == 200);
    CHECK(read.Card.Cents == 8);
    REQUIRE(read.Savings);
    CHECK(read.Savings->Cents == 10);
    REQUIRE(read.History.size() == 1);
    CHECK(read.History[0].Cents == 3);
    CHECK(JsonConvert::DeserializeObject<Wallet>(R"({"Savings":null})", settings).Savings == std::nullopt);
}

TEST_CASE("the first matching converter wins", "[runtime_converter]") {
    CHECK(JsonConvert::SerializeObject(Money{5}, with({std::make_shared<CentsConverter>(),
                                                       std::make_shared<MoneyConverter>()})) == "5");
    CHECK(JsonConvert::SerializeObject(Money{5}, with({nullptr, std::make_shared<MoneyConverter>()})) ==
          R"("0.05")");
}

TEST_CASE("a type's own converter wins over the settings", "[runtime_converter]") {
    CHECK(JsonConvert::SerializeObject(OwnMoney{3}, with({std::make_shared<OwnCentsConverter>()})) == "3");
}

TEST_CASE("the call's converters come before the default settings' converters", "[runtime_converter]") {
    JsonConvert::DefaultSettings([] { return with({std::make_shared<CentsConverter>()}); });
    CHECK(JsonConvert::SerializeObject(Money{5}) == "5");
    CHECK(JsonConvert::SerializeObject(Money{5}, with({std::make_shared<MoneyConverter>()})) == R"("0.05")");
    JsonConvert::DefaultSettings({});
}

TEST_CASE("converters for primitives read the tokens as they are", "[runtime_converter]") {
    const auto settings = with({std::make_shared<IntAsStringConverter>()});
    CHECK(JsonConvert::SerializeObject(std::vector<int>{1, 2}, settings) == R"(["1","2"])");
    CHECK(JsonConvert::DeserializeObject<std::vector<int>>(R"(["3"])", settings) == std::vector<int>{3});
    // Members get the existing value.
    CHECK(JsonConvert::DeserializeObject<Wallet>(R"({"Count":"4"})", settings).Count == 4);
    Wallet wallet{.Count = 2};
    JsonConvert::PopulateObject(R"({"Count":"5"})", wallet, settings);
    CHECK(wallet.Count == 2005);
}

TEST_CASE("CanRead false leaves reading to the serializer", "[runtime_converter]") {
    const auto settings = with({std::make_shared<WriteOnlyMoney>()});
    CHECK(JsonConvert::SerializeObject(Money{5}, settings) == "5");
    CHECK(JsonConvert::DeserializeObject<Money>(R"({"Cents":6})", settings).Cents == 6);
}

TEST_CASE("a serializer's Converters can be changed", "[runtime_converter]") {
    JsonSerializer serializer;
    CHECK(serializer.Converters().empty());
    serializer.Converters().push_back(std::make_shared<MoneyConverter>());
    std::string out;
    JsonTextWriter writer(out);
    serializer.Serialize(writer, Money{100});
    writer.Close();
    CHECK(out == R"("1.00")");
    const JsonSerializer& view = serializer;
    CHECK(view.Converters().size() == 1);
    CHECK(view.Converters()[0]->CanConvert(typeid(Money)));
    CHECK_FALSE(view.Converters()[0]->CanConvert(typeid(int)));
}

TEST_CASE("a typed converter refuses other types", "[runtime_converter]") {
    const auto settings = with({std::make_shared<GreedyConverter>()});
    CHECK_THROWS_WITH(JsonConvert::SerializeObject(1, settings),
                      Catch::Matchers::StartsWith("A JsonConverter<T> was asked to convert another type"));
    CHECK_THROWS_AS(JsonConvert::DeserializeObject<int>("1", settings), JsonSerializationException);
}
