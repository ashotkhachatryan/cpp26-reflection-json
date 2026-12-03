#include <reflect_json/core/json_reader.hpp>

#include "base64.hpp"
#include "double_parsing.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <stdexcept>

namespace reflect_json {

using detail::container_type;

namespace {

container_type container_for_end_token(JsonToken token) noexcept {
    switch (token) {
    case JsonToken::EndObject: return container_type::object;
    case JsonToken::EndArray: return container_type::array;
    default: return container_type::constructor;
    }
}

} // namespace

void JsonReader::Close() {
    current_state_ = State::Closed;
    token_type_ = JsonToken::None;
    value_ = std::monostate{};
}

void JsonReader::Skip() {
    if (token_type_ == JsonToken::PropertyName) {
        Read();
    }
    if (detail::is_start_token(token_type_)) {
        const int depth = Depth();
        while (Read() && depth < Depth()) {
        }
    }
}

namespace {

// The text of a primitive value, or nothing for other values.
std::optional<std::string> primitive_text(const TokenValue& value) {
    return std::visit(
        []<typename V>(const V& v) -> std::optional<std::string> {
            if constexpr (std::is_same_v<V, std::string>) {
                return v;
            } else if constexpr (std::is_same_v<V, bool>) {
                return v ? "true" : "false";
            } else if constexpr (std::is_same_v<V, std::int64_t> || std::is_same_v<V, std::uint64_t>) {
                return std::to_string(v);
            } else if constexpr (std::is_same_v<V, BigInteger> || std::is_same_v<V, Decimal>) {
                return v.ToString();
            } else if constexpr (std::is_same_v<V, DateTime>) {
                return v.ToString();
            } else if constexpr (std::is_same_v<V, double>) {
                if (std::isnan(v)) {
                    return "NaN";
                }
                if (std::isinf(v)) {
                    return v > 0 ? "Infinity" : "-Infinity";
                }
                return std::format("{}", v);
            } else {
                return std::nullopt;
            }
        },
        value);
}

// Whether a number value is zero. NaN is not.
bool is_zero(const TokenValue& value) {
    return std::visit(
        []<typename V>(const V& v) {
            if constexpr (std::is_same_v<V, BigInteger> || std::is_same_v<V, Decimal>) {
                return v.Sign() == 0;
            } else if constexpr (std::is_arithmetic_v<V>) {
                return v == 0;
            } else {
                return false;
            }
        },
        value);
}

// The value of an Integer or Float token as an integer in [min, max]. Floats
// round to the nearest integer, ties to even.
std::optional<std::int64_t> integer_in_range(const TokenValue& value, std::int64_t min, std::int64_t max) {
    return std::visit(
        [&]<typename V>(const V& v) -> std::optional<std::int64_t> {
            if constexpr (std::is_same_v<V, std::int64_t>) {
                return v >= min && v <= max ? std::optional(v) : std::nullopt;
            } else if constexpr (std::is_same_v<V, std::uint64_t>) {
                return v <= static_cast<std::uint64_t>(max) ? std::optional(static_cast<std::int64_t>(v))
                                                            : std::nullopt;
            } else if constexpr (std::is_same_v<V, double>) {
                const double rounded = std::nearbyint(v);
                // max + 1 is a power of two, so it is exact as a double.
                if (!(rounded >= static_cast<double>(min) && rounded < static_cast<double>(max) + 1.0)) {
                    return std::nullopt;
                }
                return static_cast<std::int64_t>(rounded);
            } else if constexpr (std::is_same_v<V, Decimal>) {
                const std::string text = v.Round().ToString();
                std::int64_t integer = 0;
                const auto error = std::from_chars(text.data(), text.data() + text.size(), integer).ec;
                return error == std::errc{} && integer >= min && integer <= max ? std::optional(integer)
                                                                                : std::nullopt;
            } else {
                return std::nullopt; // a BigInteger is always outside 64 bits
            }
        },
        value);
}

// `text` without leading and trailing whitespace and NUL characters.
std::string_view trim(std::string_view text) {
    constexpr std::string_view space = " \t\n\v\f\r";
    constexpr std::string_view space_or_nul = std::string_view(" \t\n\v\f\r\0", 7);
    const std::size_t first = text.find_first_not_of(space);
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(space_or_nul);
    return text.substr(first, last - first + 1);
}

bool equals_ignoring_case(std::string_view text, std::string_view lower) {
    if (text.size() != lower.size()) {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i] >= 'A' && text[i] <= 'Z' ? static_cast<char>(text[i] - 'A' + 'a') : text[i];
        if (c != lower[i]) {
            return false;
        }
    }
    return true;
}

// `text` without thousands separators: commas after a digit, before the
// decimal point or exponent.
std::string without_thousands_separators(std::string_view text) {
    std::string number;
    bool in_integer_part = true;
    for (const char c : text) {
        if (c == '.' || c == 'e' || c == 'E') {
            in_integer_part = false;
        }
        if (c == ',' && in_integer_part && !number.empty() && number.back() >= '0' && number.back() <= '9') {
            continue;
        }
        number += c;
    }
    return number;
}

// Parses trimmed text as a double: an optional sign, then NaN or Infinity in
// any case, or digits with thousands separators before an optional decimal
// point and exponent.
std::optional<double> parse_double(std::string_view text) {
    const bool negative = text.starts_with('-');
    if (negative || text.starts_with('+')) {
        text.remove_prefix(1);
    }
    if (equals_ignoring_case(text, "nan")) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    if (equals_ignoring_case(text, "infinity")) {
        return negative ? -std::numeric_limits<double>::infinity() : std::numeric_limits<double>::infinity();
    }
    if (text.empty() || !(text.front() == '.' || (text.front() >= '0' && text.front() <= '9'))) {
        return std::nullopt;
    }
    const std::string number = without_thousands_separators(text);
    double value = 0;
    const char* const last = number.data() + number.size();
    const auto [end, error] = std::from_chars(number.data(), last, value);
    if (end != last || (error != std::errc{} && error != std::errc::result_out_of_range)) {
        return std::nullopt;
    }
    if (error == std::errc::result_out_of_range) {
        value = detail::out_of_range_double(number);
    }
    return negative ? -value : value;
}

// The nearest double to an Integer or Float token's value.
double to_double(const TokenValue& value) {
    return std::visit(
        []<typename V>(const V& v) -> double {
            if constexpr (std::is_same_v<V, BigInteger>) {
                return detail::to_double(v.ToString());
            } else if constexpr (std::is_same_v<V, Decimal>) {
                return v.ToDouble();
            } else if constexpr (std::is_arithmetic_v<V>) {
                return static_cast<double>(v);
            } else {
                return 0.0; // not a number token
            }
        },
        value);
}

} // namespace

JsonToken JsonReader::ReadContentToken() {
    do {
        if (!Read()) {
            SetToken(JsonToken::None);
            return JsonToken::None;
        }
    } while (token_type_ == JsonToken::Comment);
    return token_type_;
}

std::optional<std::string> JsonReader::ReadAsString() {
    const JsonToken token = ReadContentToken();
    switch (token) {
    case JsonToken::None:
    case JsonToken::Null:
    case JsonToken::EndArray:
    case JsonToken::EndObject: return std::nullopt;
    case JsonToken::String: return std::get<std::string>(value_);
    default: break;
    }
    if (detail::is_primitive_token(token)) {
        if (auto text = primitive_text(value_)) {
            SetToken(JsonToken::String, *text, false);
            return text;
        }
    }
    throw CreateException(std::format("Error reading string. Unexpected token: {}.", token));
}

std::optional<bool> JsonReader::ReadAsBoolean() {
    const JsonToken token = ReadContentToken();
    switch (token) {
    case JsonToken::None:
    case JsonToken::Null:
    case JsonToken::EndArray:
    case JsonToken::EndObject: return std::nullopt;
    case JsonToken::Boolean: return std::get<bool>(value_);
    case JsonToken::String: return read_boolean_string();
    case JsonToken::Integer:
    case JsonToken::Float: {
        const bool value = !is_zero(value_);
        SetToken(JsonToken::Boolean, value, false);
        return value;
    }
    default:
        throw CreateException(std::format("Error reading boolean. Unexpected token: {}.", token));
    }
}

std::optional<bool> JsonReader::read_boolean_string() {
    const std::string text = std::get<std::string>(value_);
    if (text.empty()) {
        SetToken(JsonToken::Null, {}, false);
        return std::nullopt;
    }
    const std::string_view trimmed = trim(text);
    for (const bool candidate : {true, false}) {
        if (equals_ignoring_case(trimmed, candidate ? "true" : "false")) {
            SetToken(JsonToken::Boolean, candidate, false);
            return candidate;
        }
    }
    throw CreateException(std::format("Could not convert string to boolean: {}.", text));
}

std::optional<int> JsonReader::ReadAsInt32() {
    const auto value = read_as_integer(std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
    return value ? std::optional(static_cast<int>(*value)) : std::nullopt;
}

std::optional<std::int64_t> JsonReader::ReadAsInt64() {
    return read_as_integer(std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::max());
}

std::optional<std::int64_t> JsonReader::read_as_integer(std::int64_t min, std::int64_t max) {
    const JsonToken token = ReadContentToken();
    switch (token) {
    case JsonToken::None:
    case JsonToken::Null:
    case JsonToken::EndArray:
    case JsonToken::EndObject: return std::nullopt;
    case JsonToken::String: return read_integer_string(min, max);
    case JsonToken::Integer:
    case JsonToken::Float: {
        const auto value = integer_in_range(value_, min, max);
        if (!value) {
            throw CreateException(std::format("Could not convert to integer: {}.", *primitive_text(value_)));
        }
        SetToken(JsonToken::Integer, *value, false);
        return value;
    }
    default:
        throw CreateException(std::format("Error reading integer. Unexpected token: {}.", token));
    }
}

std::optional<std::int64_t> JsonReader::read_integer_string(std::int64_t min, std::int64_t max) {
    const std::string text = std::get<std::string>(value_);
    if (text.empty()) {
        SetToken(JsonToken::Null, {}, false);
        return std::nullopt;
    }
    std::string_view digits = trim(text);
    if (digits.starts_with('+')) {
        digits.remove_prefix(1);
        if (digits.starts_with('-')) {
            digits = {}; // only one sign
        }
    }
    std::int64_t value = 0;
    const char* const last = digits.data() + digits.size();
    const auto [end, error] = std::from_chars(digits.data(), last, value);
    if (digits.empty() || error != std::errc{} || end != last || value < min || value > max) {
        throw CreateException(std::format("Could not convert string to integer: {}.", text));
    }
    SetToken(JsonToken::Integer, value, false);
    return value;
}

std::optional<double> JsonReader::ReadAsDouble() {
    const JsonToken token = ReadContentToken();
    switch (token) {
    case JsonToken::None:
    case JsonToken::Null:
    case JsonToken::EndArray:
    case JsonToken::EndObject: return std::nullopt;
    case JsonToken::String: return read_double_string();
    case JsonToken::Integer:
    case JsonToken::Float: {
        const double value = to_double(value_);
        SetToken(JsonToken::Float, value, false);
        return value;
    }
    default:
        throw CreateException(std::format("Error reading double. Unexpected token: {}.", token));
    }
}

std::optional<double> JsonReader::read_double_string() {
    const std::string text = std::get<std::string>(value_);
    if (text.empty()) {
        SetToken(JsonToken::Null, {}, false);
        return std::nullopt;
    }
    const auto value = parse_double(trim(text));
    if (!value) {
        throw CreateException(std::format("Could not convert string to double: {}.", text));
    }
    SetToken(JsonToken::Float, *value, false);
    return value;
}

std::optional<Decimal> JsonReader::ReadAsDecimal() {
    const JsonToken token = ReadContentToken();
    switch (token) {
    case JsonToken::None:
    case JsonToken::Null:
    case JsonToken::EndArray:
    case JsonToken::EndObject: return std::nullopt;
    case JsonToken::String: return read_decimal_string();
    case JsonToken::Integer:
    case JsonToken::Float: {
        if (const auto* held = std::get_if<Decimal>(&value_)) {
            return *held;
        }
        const std::string text = *primitive_text(value_);
        Decimal value;
        try {
            value = Decimal::Parse(text);
        } catch (const std::logic_error&) { // NaN, an infinity, or too long
            throw CreateException(std::format("Could not convert to decimal: {}.", text));
        }
        SetToken(JsonToken::Float, value, false);
        return value;
    }
    default:
        throw CreateException(std::format("Error reading decimal. Unexpected token: {}.", token));
    }
}

std::optional<Decimal> JsonReader::read_decimal_string() {
    const std::string text = std::get<std::string>(value_);
    if (text.empty()) {
        SetToken(JsonToken::Null, {}, false);
        return std::nullopt;
    }
    Decimal value;
    try {
        value = Decimal::Parse(without_thousands_separators(trim(text)));
    } catch (const std::logic_error&) {
        throw CreateException(std::format("Could not convert string to decimal: {}.", text));
    }
    SetToken(JsonToken::Float, value, false);
    return value;
}

std::optional<DateTime> JsonReader::ParseDate(std::string_view text) const {
    auto date = DateTime::TryParse(text);
    if (!date && !date_format_string_.empty()) {
        date = DateTime::TryParseExact(text, date_format_string_);
    }
    return date ? std::optional(date->WithZone(date_time_zone_handling_)) : std::nullopt;
}

std::optional<DateTime> JsonReader::ReadAsDateTime() {
    const JsonToken token = ReadContentToken();
    switch (token) {
    case JsonToken::None:
    case JsonToken::Null:
    case JsonToken::EndArray:
    case JsonToken::EndObject: return std::nullopt;
    case JsonToken::Date: {
        const DateTime value = std::get<DateTime>(value_).WithZone(date_time_zone_handling_);
        SetToken(JsonToken::Date, value, false);
        return value;
    }
    case JsonToken::String: {
        const auto& text = std::get<std::string>(value_);
        if (text.empty()) {
            SetToken(JsonToken::Null, {}, false);
            return std::nullopt;
        }
        const auto value = ParseDate(text);
        if (!value) {
            throw CreateException(std::format("Could not convert string to DateTime: {}.", text));
        }
        SetToken(JsonToken::Date, *value, false);
        return value;
    }
    default:
        throw CreateException(std::format("Error reading date. Unexpected token: {}.", token));
    }
}

std::optional<std::vector<std::uint8_t>> JsonReader::ReadAsBytes() {
    const JsonToken token = ReadContentToken();
    switch (token) {
    case JsonToken::None:
    case JsonToken::Null:
    case JsonToken::EndArray:
    case JsonToken::EndObject: return std::nullopt;
    case JsonToken::Bytes: return std::get<std::vector<std::uint8_t>>(value_);
    case JsonToken::String: {
        auto bytes = read_bytes_string();
        SetToken(JsonToken::Bytes, bytes, false);
        return bytes;
    }
    case JsonToken::StartArray: {
        auto bytes = read_array_into_bytes();
        SetToken(JsonToken::Bytes, bytes, false);
        return bytes;
    }
    case JsonToken::StartObject: {
        read_into_wrapped_bytes_object();
        auto bytes = ReadAsBytes();
        read_or_throw_unexpected_end();
        if (token_type_ != JsonToken::EndObject) {
            throw CreateException(std::format("Error reading bytes. Unexpected token: {}.", token_type_));
        }
        SetToken(JsonToken::Bytes, bytes ? TokenValue(*bytes) : TokenValue(), false);
        return bytes;
    }
    default:
        throw CreateException(std::format("Error reading bytes. Unexpected token: {}.", token));
    }
}

std::vector<std::uint8_t> JsonReader::read_bytes_string() {
    const std::string& text = std::get<std::string>(value_);
    if (text.empty()) {
        return {};
    }
    if (auto guid = detail::guid_bytes(text)) {
        return *std::move(guid);
    }
    if (auto bytes = detail::decode_base64(text)) {
        return *std::move(bytes);
    }
    throw CreateException("The input is not a valid Base-64 string as it contains a non-base 64 character, more "
                          "than two padding characters, or an illegal character among the padding characters.");
}

std::vector<std::uint8_t> JsonReader::read_array_into_bytes() {
    std::vector<std::uint8_t> bytes;
    while (true) {
        if (!Read()) {
            SetToken(JsonToken::None);
            throw CreateException("Unexpected end when reading bytes.");
        }
        switch (token_type_) {
        case JsonToken::Integer: {
            const auto value = integer_in_range(value_, 0, 255);
            if (!value) {
                throw CreateException("Value was either too large or too small for an unsigned byte.");
            }
            bytes.push_back(static_cast<std::uint8_t>(*value));
            break;
        }
        case JsonToken::Comment: break;
        case JsonToken::EndArray: return bytes;
        default:
            throw CreateException(std::format("Unexpected token when reading bytes: {}.", token_type_));
        }
    }
}

// Reads `"$type": "System.Byte[]...", "$value":` after the opening brace.
void JsonReader::read_into_wrapped_bytes_object() {
    auto value_is = [this](auto&& check) {
        const auto* text = std::get_if<std::string>(&value_);
        return text != nullptr && check(*text);
    };
    read_or_throw_unexpected_end();
    if (value_is([](const std::string& s) { return s == "$type"; })) {
        read_or_throw_unexpected_end();
        if (value_is([](const std::string& s) { return s.starts_with("System.Byte[]"); })) {
            read_or_throw_unexpected_end();
            if (value_is([](const std::string& s) { return s == "$value"; })) {
                return;
            }
        }
    }
    throw CreateException(std::format("Error reading bytes. Unexpected token: {}.", JsonToken::StartObject));
}

void JsonReader::read_or_throw_unexpected_end() {
    if (!Read()) {
        throw CreateException("Unexpected end when reading JSON.");
    }
}

const std::type_info& JsonReader::ValueType() const noexcept {
    return std::visit(
        []<typename V>(const V&) -> const std::type_info& {
            if constexpr (std::is_same_v<V, std::monostate>) {
                return typeid(void);
            } else {
                return typeid(V);
            }
        },
        value_);
}

int JsonReader::Depth() const noexcept {
    const auto depth = static_cast<int>(stack_.size());
    if (detail::is_start_token(token_type_) || current_position_.type == container_type::none) {
        return depth;
    }
    return depth + 1;
}

std::string JsonReader::Path() const {
    if (current_position_.type == container_type::none) {
        return {};
    }
    // Right after a container starts, the path is the container's own path.
    const bool inside_container = current_state_ != State::ArrayStart &&
                                  current_state_ != State::ConstructorStart &&
                                  current_state_ != State::ObjectStart;
    return detail::build_path(stack_, inside_container ? &current_position_ : nullptr);
}

void JsonReader::MaxDepth(std::optional<int> value) {
    if (value && *value <= 0) {
        throw std::invalid_argument("Value must be positive.");
    }
    max_depth_ = value;
}

JsonReaderException JsonReader::CreateException(std::string_view message) const {
    std::optional<detail::LineInfo> line;
    if (HasLineInfo()) {
        line = detail::LineInfo{LineNumber(), LinePosition()};
    }
    return JsonReaderException::Create(message, Path(), line);
}

void JsonReader::SetToken(JsonToken newToken, TokenValue value, bool updateIndex) {
    token_type_ = newToken;
    value_ = std::move(value);

    switch (newToken) {
    case JsonToken::StartObject:
        current_state_ = State::ObjectStart;
        push(container_type::object);
        break;
    case JsonToken::StartArray:
        current_state_ = State::ArrayStart;
        push(container_type::array);
        break;
    case JsonToken::StartConstructor:
        current_state_ = State::ConstructorStart;
        push(container_type::constructor);
        break;
    case JsonToken::EndObject:
    case JsonToken::EndArray:
    case JsonToken::EndConstructor:
        validate_end(newToken);
        break;
    case JsonToken::PropertyName:
        current_state_ = State::Property;
        current_position_.property_name = std::get<std::string>(value_);
        break;
    case JsonToken::Undefined:
    case JsonToken::Integer:
    case JsonToken::Float:
    case JsonToken::Boolean:
    case JsonToken::Null:
    case JsonToken::Date:
    case JsonToken::String:
    case JsonToken::Raw:
    case JsonToken::Bytes:
        set_post_value_state(updateIndex);
        break;
    case JsonToken::None:
    case JsonToken::Comment:
        break;
    }
}

void JsonReader::SetStateBasedOnCurrent() noexcept {
    switch (current_position_.type) {
    case container_type::object: current_state_ = State::Object; break;
    case container_type::array: current_state_ = State::Array; break;
    case container_type::constructor: current_state_ = State::Constructor; break;
    case container_type::none: set_finished(); break;
    }
}

void JsonReader::push(container_type type) {
    update_scope_with_finished_value();

    if (current_position_.type == container_type::none) {
        current_position_ = detail::json_position(type);
        return;
    }

    stack_.push_back(std::move(current_position_));
    current_position_ = detail::json_position(type);

    // The check runs after the token is set, so the reader stays usable, and
    // only once until the depth drops back within the limit.
    if (max_depth_ && Depth() + 1 > *max_depth_ && !has_exceeded_max_depth_) {
        has_exceeded_max_depth_ = true;
        throw CreateException(
            std::format("The reader's MaxDepth of {} has been exceeded.", *max_depth_));
    }
}

container_type JsonReader::pop() {
    const container_type old_type = current_position_.type;
    if (!stack_.empty()) {
        current_position_ = std::move(stack_.back());
        stack_.pop_back();
    } else {
        current_position_ = detail::json_position();
    }

    if (max_depth_ && Depth() <= *max_depth_) {
        has_exceeded_max_depth_ = false;
    }
    return old_type;
}

void JsonReader::validate_end(JsonToken endToken) {
    const container_type current = pop();
    if (container_for_end_token(endToken) != current) {
        throw CreateException(std::format("JsonToken {} is not valid for closing JsonType {}.",
                                          endToken, detail::to_string(current)));
    }

    if (current_position_.type != container_type::none || support_multiple_content_) {
        current_state_ = State::PostValue;
    } else {
        set_finished();
    }
}

void JsonReader::set_post_value_state(bool updateIndex) {
    if (current_position_.type != container_type::none || support_multiple_content_) {
        current_state_ = State::PostValue;
    } else {
        set_finished();
    }
    if (updateIndex) {
        update_scope_with_finished_value();
    }
}

void JsonReader::update_scope_with_finished_value() noexcept {
    if (current_position_.has_index()) {
        ++current_position_.position;
    }
}

void JsonReader::set_finished() noexcept {
    current_state_ = support_multiple_content_ ? State::Start : State::Finished;
}

} // namespace reflect_json
