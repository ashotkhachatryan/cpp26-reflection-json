// Comparing nodes by content.
#include <reflect_json/dom/jtoken.hpp>

#include <algorithm>
#include <cmath>
#include <concepts>
#include <functional>
#include <limits>
#include <ranges>
#include <string>
#include <type_traits>
#include <variant>

namespace reflect_json {

namespace {

/// Whether two doubles are the same within a rounding error.
bool floats_equal(double a, double b) noexcept {
    if (a == b || (std::isnan(a) && std::isnan(b))) {
        return true;
    }
    if (!std::isfinite(a) || !std::isfinite(b)) {
        return false;
    }
    const double tolerance = (std::abs(a) + std::abs(b) + 10.0) * std::numeric_limits<double>::epsilon();
    return std::abs(a - b) < tolerance;
}

/// An integer's digits, whichever type holds it.
std::string integer_text(const JValueData& value) {
    return std::visit(
        [](const auto& held) -> std::string {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, std::int64_t> || std::same_as<H, std::uint64_t>) {
                return std::to_string(held);
            } else if constexpr (std::same_as<H, BigInteger>) {
                return held.ToString();
            } else {
                return {};
            }
        },
        value);
}

bool values_equal(const JValue& a, const JValue& b) {
    if (a.Type() == JTokenType::Float) {
        const auto* decimal_x = std::get_if<Decimal>(&a.Value());
        const auto* decimal_y = std::get_if<Decimal>(&b.Value());
        if (decimal_x != nullptr && decimal_y != nullptr) {
            return *decimal_x == *decimal_y;
        }
        if (decimal_x != nullptr || decimal_y != nullptr) {
            return floats_equal(a.Value<double>(), b.Value<double>());
        }
        const auto* x = std::get_if<double>(&a.Value());
        const auto* y = std::get_if<double>(&b.Value());
        return x != nullptr && y != nullptr && floats_equal(*x, *y);
    }
    if (a.Type() == JTokenType::Integer && a.Value().index() != b.Value().index()) {
        return integer_text(a.Value()) == integer_text(b.Value());
    }
    return a.Value() == b.Value();
}

std::size_t combine(std::size_t seed, std::size_t hash) noexcept {
    return seed ^ (hash + 0x9e3779b97f4a7c15u + (seed << 6) + (seed >> 2));
}

std::size_t value_hash(const JValue& value) {
    if (value.Type() == JTokenType::Integer) {
        return std::hash<std::string>{}(integer_text(value.Value()));
    }
    return std::visit(
        [](const auto& held) -> std::size_t {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, double>) {
                // Every NaN, and both zeros, are equal.
                return std::isnan(held) ? 1 : std::hash<double>{}(held == 0 ? 0.0 : held);
            } else if constexpr (std::same_as<H, Decimal>) {
                // A Decimal may equal a double.
                const double number = held.ToDouble();
                return std::hash<double>{}(number == 0 ? 0.0 : number);
            } else if constexpr (std::same_as<H, DateTime>) {
                return std::hash<std::string>{}(held.ToString());
            } else if constexpr (std::same_as<H, std::string> || std::same_as<H, bool>) {
                return std::hash<H>{}(held);
            } else if constexpr (std::same_as<H, std::vector<std::uint8_t>>) {
                std::size_t hash = held.size();
                for (const std::uint8_t byte : held) {
                    hash = combine(hash, byte);
                }
                return hash;
            } else {
                return 0;
            }
        },
        value.Value());
}

} // namespace

bool JToken::DeepEquals(const JToken* a, const JToken* b) {
    return a == b || (a != nullptr && b != nullptr && DeepEquals(*a, *b));
}

bool JToken::DeepEquals(const JToken& a, const JToken& b) {
    if (&a == &b) {
        return true;
    }
    if (a.Type() != b.Type()) {
        return false;
    }
    switch (a.Type()) {
    case JTokenType::Object: {
        const auto& x = static_cast<const JObject&>(a);
        const auto& y = static_cast<const JObject&>(b);
        return x.Count() == y.Count() && std::ranges::all_of(x.Properties(), [&](const JProperty& property) {
                   return DeepEquals(&property.Value(), y.GetValue(property.Name()));
               });
    }
    case JTokenType::Property:
        return static_cast<const JProperty&>(a).Name() == static_cast<const JProperty&>(b).Name() &&
               DeepEquals(static_cast<const JProperty&>(a).Value(), static_cast<const JProperty&>(b).Value());
    case JTokenType::Constructor:
        if (static_cast<const JConstructor&>(a).Name() != static_cast<const JConstructor&>(b).Name()) {
            return false;
        }
        [[fallthrough]];
    case JTokenType::Array:
        return std::ranges::equal(a.Children(), b.Children(),
                                  [](const JToken& x, const JToken& y) { return DeepEquals(x, y); });
    default:
        return values_equal(static_cast<const JValue&>(a), static_cast<const JValue&>(b));
    }
}

std::size_t JTokenEqualityComparer::GetHashCode(const JToken& token) const {
    const auto type = static_cast<std::size_t>(token.Type());
    switch (token.Type()) {
    case JTokenType::Object: {
        // The order of properties doesn't matter.
        std::size_t hash = type;
        for (const JToken& property : token.Children()) {
            hash += GetHashCode(property);
        }
        return hash;
    }
    case JTokenType::Property: {
        const auto& property = static_cast<const JProperty&>(token);
        return combine(std::hash<std::string>{}(property.Name()), GetHashCode(property.Value()));
    }
    case JTokenType::Constructor:
    case JTokenType::Array: {
        std::size_t hash = type;
        if (token.Type() == JTokenType::Constructor) {
            hash = combine(hash, std::hash<std::string>{}(static_cast<const JConstructor&>(token).Name()));
        }
        for (const JToken& item : token.Children()) {
            hash = combine(hash, GetHashCode(item));
        }
        return hash;
    }
    default:
        return combine(type, value_hash(static_cast<const JValue&>(token)));
    }
}

} // namespace reflect_json
