// Reading values out of nodes: indexers and Value<T>().
#include <reflect_json/dom/jtoken.hpp>

#include "base64.hpp"

#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>

namespace reflect_json {

namespace {

std::string_view trim(std::string_view text) noexcept {
    const auto is_space = [](char c) { return c == ' ' || (c >= '\t' && c <= '\r'); };
    while (!text.empty() && is_space(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && is_space(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

/// The node itself, or a property's value.
const JToken& target_of(const JToken& token) noexcept {
    return token.Type() == JTokenType::Property ? static_cast<const JProperty&>(token).Value() : token;
}

[[noreturn]] void cannot_convert(const JToken& token, std::string_view type) {
    throw std::invalid_argument("Can not convert " + ToString(target_of(token).Type()) + " to " + std::string(type) +
                                ".");
}

[[noreturn]] void overflow(std::string_view type) {
    throw std::overflow_error("Value was either too large or too small for " + std::string(type) + ".");
}

[[noreturn]] void bad_format() { throw std::invalid_argument("Input string was not in a correct format."); }

/// The JValue to convert, if the node's type is one of `allowed`.
const JValue& value_for(const JToken& token, std::initializer_list<JTokenType> allowed, std::string_view type) {
    const JToken& target = target_of(token);
    for (const JTokenType kind : allowed) {
        if (target.Type() == kind) {
            return static_cast<const JValue&>(target);
        }
    }
    cannot_convert(token, type);
}

constexpr std::initializer_list<JTokenType> number_types = {JTokenType::Integer, JTokenType::Float,
                                                            JTokenType::String,  JTokenType::Comment,
                                                            JTokenType::Raw,     JTokenType::Boolean};

/// A number read from text, as from Integer.Parse: optional whitespace and
/// sign. Throws for anything else.
template <typename N>
N parse_integer(std::string_view text, std::string_view type) {
    text = trim(text);
    if (!text.empty() && text.front() == '+') {
        text.remove_prefix(1);
        if (!text.empty() && text.front() == '-') {
            bad_format();
        }
    }
    N value{};
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ptr != text.data() + text.size() || text.empty()) {
        bad_format();
    }
    if (result.ec == std::errc::result_out_of_range) {
        overflow(type);
    }
    if (result.ec != std::errc()) {
        bad_format();
    }
    return value;
}

double parse_double(std::string_view text) {
    text = trim(text);
    if (text == "Infinity" || text == "+Infinity") {
        return std::numeric_limits<double>::infinity();
    }
    if (text == "-Infinity") {
        return -std::numeric_limits<double>::infinity();
    }
    if (text == "NaN") {
        return std::numeric_limits<double>::quiet_NaN();
    }
    if (!text.empty() && text.front() == '+') {
        text.remove_prefix(1);
    }
    double value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || result.ptr != text.data() + text.size()) {
        bad_format();
    }
    if (result.ec == std::errc::result_out_of_range) {
        // Too large: infinity; too small: zero, with the sign.
        const bool negative = text.front() == '-';
        const auto exponent = text.find_first_of("eE");
        const bool tiny = exponent != std::string_view::npos && exponent + 1 < text.size() &&
                          text[exponent + 1] == '-';
        const double magnitude = tiny ? 0.0 : std::numeric_limits<double>::infinity();
        return negative ? -magnitude : magnitude;
    }
    return value;
}

/// A double rounded to an integer, ties to even, if it fits [min, max].
template <typename N>
N round_to(double value, N min, N max, std::string_view type) {
    if (std::isnan(value)) {
        overflow(type);
    }
    const double rounded = std::nearbyint(value);
    if (rounded < static_cast<double>(min) || rounded >= std::ldexp(static_cast<double>(max / 2 + 1), 1)) {
        overflow(type);
    }
    const auto result = static_cast<N>(rounded);
    if (result > max) {
        overflow(type);
    }
    return result;
}

} // namespace

// Indexers

JToken& JToken::operator[](std::string_view key) {
    return const_cast<JToken&>(static_cast<const JToken&>(*this)[key]);
}

const JToken& JToken::operator[](std::string_view key) const {
    switch (Type()) {
    case JTokenType::Object: {
        const JToken* value = static_cast<const JObject&>(*this).GetValue(key);
        if (value == nullptr) {
            throw std::out_of_range("Property '" + std::string(key) + "' not found on JObject.");
        }
        return *value;
    }
    case JTokenType::Array:
        throw std::invalid_argument("Accessed JArray values with invalid key value: \"" + std::string(key) +
                                    "\". Int32 array index expected.");
    case JTokenType::Constructor:
        throw std::invalid_argument("Accessed JConstructor values with invalid key value: \"" + std::string(key) +
                                    "\". Argument position index expected.");
    default:
        throw std::logic_error("Cannot access child value on " + std::string(class_name_of(*this)) + ".");
    }
}

JToken& JToken::operator[](std::size_t index) {
    return const_cast<JToken&>(static_cast<const JToken&>(*this)[index]);
}

const JToken& JToken::operator[](std::size_t index) const {
    switch (Type()) {
    case JTokenType::Constructor:
    case JTokenType::Array: {
        const auto& array = static_cast<const JContainer&>(*this);
        if (index >= array.Count()) {
            throw std::out_of_range("Index " + std::to_string(index) + " is out of range for a " +
                                    std::string(class_name_of(*this)) + " of " +
                                    std::to_string(array.Count()) + " items.");
        }
        return array.begin()[static_cast<std::ptrdiff_t>(index)];
    }
    case JTokenType::Object:
        throw std::invalid_argument("Accessed JObject values with invalid key value: " + std::to_string(index) +
                                    ". Object property name expected.");
    default:
        throw std::logic_error("Cannot access child value on " + std::string(class_name_of(*this)) + ".");
    }
}

namespace detail {

bool token_is_null(const JToken& token) noexcept {
    const JTokenType type = target_of(token).Type();
    return type == JTokenType::Null || type == JTokenType::Undefined;
}

bool token_to_bool(const JToken& token) {
    const JValue& value = value_for(token, number_types, "bool");
    return std::visit(
        [](const auto& held) -> bool {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, std::string>) {
                const std::string_view text = trim(held);
                const auto same = [&](std::string_view word) {
                    if (text.size() != word.size()) {
                        return false;
                    }
                    for (std::size_t i = 0; i < word.size(); ++i) {
                        const char c = text[i] >= 'A' && text[i] <= 'Z' ? static_cast<char>(text[i] + 32) : text[i];
                        if (c != word[i]) {
                            return false;
                        }
                    }
                    return true;
                };
                if (same("true")) {
                    return true;
                }
                if (same("false")) {
                    return false;
                }
                throw std::invalid_argument("String '" + held + "' was not recognized as a valid Boolean.");
            } else if constexpr (std::same_as<H, BigInteger>) {
                return held.ToString() != "0";
            } else if constexpr (std::same_as<H, Decimal>) {
                return held.Sign() != 0;
            } else if constexpr (std::same_as<H, bool>) {
                return held;
            } else if constexpr (std::same_as<H, std::int64_t> || std::same_as<H, std::uint64_t> ||
                                 std::same_as<H, double>) {
                return held != 0;
            } else {
                throw std::invalid_argument("Can not convert to bool.");
            }
        },
        value.Value());
}

std::int64_t token_to_signed(const JToken& token, std::int64_t min, std::int64_t max, const char* type) {
    const JValue& value = value_for(token, number_types, type);
    const std::int64_t result = std::visit(
        [&](const auto& held) -> std::int64_t {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, std::int64_t>) {
                return held;
            } else if constexpr (std::same_as<H, std::uint64_t>) {
                if (held > static_cast<std::uint64_t>(max)) {
                    overflow(type);
                }
                return static_cast<std::int64_t>(held);
            } else if constexpr (std::same_as<H, BigInteger>) {
                return parse_integer<std::int64_t>(held.ToString(), type);
            } else if constexpr (std::same_as<H, Decimal>) {
                return parse_integer<std::int64_t>(held.Round().ToString(), type);
            } else if constexpr (std::same_as<H, double>) {
                return round_to<std::int64_t>(held, min, max, type);
            } else if constexpr (std::same_as<H, bool>) {
                return held ? 1 : 0;
            } else if constexpr (std::same_as<H, std::string>) {
                return parse_integer<std::int64_t>(held, type);
            } else {
                cannot_convert(token, type);
            }
        },
        value.Value());
    if (result < min || result > max) {
        overflow(type);
    }
    return result;
}

std::uint64_t token_to_unsigned(const JToken& token, std::uint64_t max, const char* type) {
    const JValue& value = value_for(token, number_types, type);
    const std::uint64_t result = std::visit(
        [&](const auto& held) -> std::uint64_t {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, std::int64_t>) {
                if (held < 0) {
                    overflow(type);
                }
                return static_cast<std::uint64_t>(held);
            } else if constexpr (std::same_as<H, std::uint64_t>) {
                return held;
            } else if constexpr (std::same_as<H, BigInteger>) {
                return parse_integer<std::uint64_t>(held.ToString(), type);
            } else if constexpr (std::same_as<H, Decimal>) {
                if (held.Round().Sign() < 0) {
                    overflow(type);
                }
                return parse_integer<std::uint64_t>(held.Round().ToString(), type);
            } else if constexpr (std::same_as<H, double>) {
                return round_to<std::uint64_t>(held, 0, max, type);
            } else if constexpr (std::same_as<H, bool>) {
                return held ? 1 : 0;
            } else if constexpr (std::same_as<H, std::string>) {
                const std::string_view text = trim(held);
                if (!text.empty() && text.front() == '-') {
                    if (parse_integer<std::int64_t>(text, type) == 0) {
                        return 0;
                    }
                    overflow(type);
                }
                return parse_integer<std::uint64_t>(text, type);
            } else {
                cannot_convert(token, type);
            }
        },
        value.Value());
    if (result > max) {
        overflow(type);
    }
    return result;
}

double token_to_double(const JToken& token, const char* type) {
    const JValue& value = value_for(token, number_types, type);
    return std::visit(
        [&](const auto& held) -> double {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, std::int64_t> || std::same_as<H, std::uint64_t> ||
                          std::same_as<H, double>) {
                return static_cast<double>(held);
            } else if constexpr (std::same_as<H, BigInteger>) {
                return parse_double(held.ToString());
            } else if constexpr (std::same_as<H, Decimal>) {
                return held.ToDouble();
            } else if constexpr (std::same_as<H, bool>) {
                return held ? 1.0 : 0.0;
            } else if constexpr (std::same_as<H, std::string>) {
                return parse_double(held);
            } else {
                cannot_convert(token, type);
            }
        },
        value.Value());
}

char token_to_char(const JToken& token) {
    const JValue& value = value_for(
        token, {JTokenType::Integer, JTokenType::Float, JTokenType::String, JTokenType::Comment, JTokenType::Raw},
        "char");
    if (const auto* text = std::get_if<std::string>(&value.Value())) {
        if (text->size() != 1) {
            throw std::invalid_argument("String must be exactly one character long.");
        }
        return text->front();
    }
    if (value.Type() == JTokenType::Float) {
        throw std::invalid_argument("Invalid cast from 'double' to 'char'.");
    }
    return static_cast<char>(token_to_unsigned(token, 255, "char"));
}

std::string token_to_string(const JToken& token) {
    const JToken& target = target_of(token);
    switch (target.Type()) {
    case JTokenType::Object:
    case JTokenType::Array:
    case JTokenType::Property:
    case JTokenType::Constructor:
        cannot_convert(token, "std::string");
    default:
        return static_cast<const JValue&>(target).ToString();
    }
}

BigInteger token_to_big_integer(const JToken& token) {
    const JValue& value = value_for(token, number_types, "BigInteger");
    return std::visit(
        [&](const auto& held) -> BigInteger {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, std::int64_t> || std::same_as<H, std::uint64_t>) {
                return BigInteger::Parse(std::to_string(held));
            } else if constexpr (std::same_as<H, BigInteger>) {
                return held;
            } else if constexpr (std::same_as<H, double>) {
                if (!std::isfinite(held)) {
                    overflow("BigInteger");
                }
                char buffer[400];
                const auto result = std::to_chars(buffer, buffer + sizeof buffer, std::trunc(held),
                                                  std::chars_format::fixed, 0);
                return BigInteger::Parse(std::string_view(buffer, result.ptr));
            } else if constexpr (std::same_as<H, Decimal>) {
                return BigInteger::Parse(held.ToString().substr(0, held.ToString().find('.')));
            } else if constexpr (std::same_as<H, bool>) {
                return BigInteger::Parse(held ? "1" : "0");
            } else if constexpr (std::same_as<H, std::string>) {
                try {
                    return BigInteger::Parse(trim(held));
                } catch (const std::invalid_argument&) {
                    bad_format();
                }
            } else {
                cannot_convert(token, "BigInteger");
            }
        },
        value.Value());
}

DateTime token_to_date_time(const JToken& token) {
    const JValue& value =
        value_for(token, {JTokenType::Date, JTokenType::String, JTokenType::Comment, JTokenType::Raw}, "DateTime");
    if (const auto* date = std::get_if<DateTime>(&value.Value())) {
        return *date;
    }
    if (const auto* text = std::get_if<std::string>(&value.Value())) {
        if (const auto date = DateTime::TryParse(trim(*text))) {
            return *date;
        }
        throw std::invalid_argument("String '" + *text + "' was not recognized as a valid DateTime.");
    }
    cannot_convert(token, "DateTime");
}

Decimal token_to_decimal(const JToken& token) {
    const JValue& value = value_for(token, number_types, "Decimal");
    const auto parse = [](std::string_view text) {
        try {
            return Decimal::Parse(text);
        } catch (const std::invalid_argument&) {
            bad_format();
        } catch (const std::out_of_range&) {
            overflow("Decimal");
        }
    };
    return std::visit(
        [&](const auto& held) -> Decimal {
            using H = std::decay_t<decltype(held)>;
            if constexpr (std::same_as<H, Decimal>) {
                return held;
            } else if constexpr (std::same_as<H, std::int64_t> || std::same_as<H, std::uint64_t>) {
                return Decimal::Parse(std::to_string(held));
            } else if constexpr (std::same_as<H, BigInteger>) {
                return parse(held.ToString());
            } else if constexpr (std::same_as<H, double>) {
                if (!std::isfinite(held)) {
                    overflow("Decimal");
                }
                char buffer[32];
                const auto result = std::to_chars(buffer, buffer + sizeof buffer, held);
                return parse(std::string_view(buffer, result.ptr));
            } else if constexpr (std::same_as<H, bool>) {
                return Decimal::Parse(held ? "1" : "0");
            } else if constexpr (std::same_as<H, std::string>) {
                return parse(trim(held));
            } else {
                cannot_convert(token, "Decimal");
            }
        },
        value.Value());
}

std::vector<std::uint8_t> token_to_bytes(const JToken& token) {
    const JValue& value = value_for(token,
                                    {JTokenType::Bytes, JTokenType::String, JTokenType::Comment, JTokenType::Raw,
                                     JTokenType::Null, JTokenType::Undefined},
                                    "std::vector<std::uint8_t>");
    if (const auto* bytes = std::get_if<std::vector<std::uint8_t>>(&value.Value())) {
        return *bytes;
    }
    if (const auto* text = std::get_if<std::string>(&value.Value())) {
        if (auto decoded = decode_base64(*text)) {
            return std::move(*decoded);
        }
        throw std::invalid_argument("The input is not a valid Base-64 string.");
    }
    return {};
}

} // namespace detail

} // namespace reflect_json
