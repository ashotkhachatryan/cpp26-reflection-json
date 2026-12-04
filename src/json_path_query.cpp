// JSONPath: the conditions in [?(...)].
#include "json_path.hpp"

#include <reflect_json/core/exceptions.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <regex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace reflect_json::detail {

namespace {

bool is_number(const JValue& value) {
    return value.Type() == JTokenType::Integer || value.Type() == JTokenType::Float;
}

bool is_null(const JValue& value) {
    return value.Type() == JTokenType::Null || value.Type() == JTokenType::Undefined;
}

/// Compares floats, as equal when within a rounding error.
std::partial_ordering compare_floats(double a, double b) {
    const double tolerance = (std::abs(a) + std::abs(b) + 10.0) * std::numeric_limits<double>::epsilon();
    if (std::isfinite(a) && std::isfinite(b) && std::abs(a - b) < tolerance) {
        return std::partial_ordering::equivalent;
    }
    return a <=> b;
}

/// Compares integers in decimal, without leading zeros.
std::partial_ordering compare_digits(const std::string& a, const std::string& b) {
    const bool negative = a[0] == '-';
    if (negative != (b[0] == '-')) {
        return negative ? std::partial_ordering::less : std::partial_ordering::greater;
    }
    const std::strong_ordering size = a.size() <=> b.size();
    const std::strong_ordering order = size != 0 ? size : a.compare(b) <=> 0;
    return negative ? 0 <=> order : order;
}

/// Compares the values as `type`. Throws a std exception if one can't be
/// converted to it.
std::partial_ordering compare_as(JTokenType type, const JValue& a, const JValue& b) {
    switch (type) {
    case JTokenType::Integer:
        if (a.Type() != JTokenType::Float && b.Type() != JTokenType::Float) {
            return compare_digits(a.Value<BigInteger>().ToString(), b.Value<BigInteger>().ToString());
        }
        [[fallthrough]];
    case JTokenType::Float: return compare_floats(a.Value<double>(), b.Value<double>());
    case JTokenType::String:
    case JTokenType::Raw: return a.Value<std::string>() <=> b.Value<std::string>();
    case JTokenType::Boolean: return a.Value<bool>() <=> b.Value<bool>();
    case JTokenType::Date: {
        const auto x = a.Value<DateTime>();
        const auto y = b.Value<DateTime>();
        const auto seconds = x.ToLocalTime<std::chrono::seconds>() <=> y.ToLocalTime<std::chrono::seconds>();
        return seconds != 0 ? seconds : x.Fraction() <=> y.Fraction();
    }
    case JTokenType::Bytes:
        if (b.Type() == JTokenType::Bytes) {
            return a.Value<std::vector<std::uint8_t>>() <=> b.Value<std::vector<std::uint8_t>>();
        }
        return std::partial_ordering::unordered;
    default: return std::partial_ordering::unordered;
    }
}

/// The order of two values: null comes first, and text is converted to the
/// other's type. Values that can't be compared are unordered.
std::partial_ordering compare(const JValue& a, const JValue& b) {
    if (is_null(a) || is_null(b)) {
        return is_null(b) <=> is_null(a);
    }
    try {
        return compare_as(a.Type() == JTokenType::String ? b.Type() : a.Type(), a, b);
    } catch (const std::logic_error&) {
        return std::partial_ordering::unordered;
    } catch (const std::runtime_error&) {
        return std::partial_ordering::unordered;
    }
}

bool strictly_equal(const JValue& a, const JValue& b) {
    if (a.Type() != b.Type()) {
        return is_number(a) && is_number(b) && compare(a, b) == std::partial_ordering::equivalent;
    }
    return JToken::DeepEquals(a, b);
}

/// Equality where a date or bytes also equals its text.
bool loosely_equal(const JValue& a, const JValue& b) {
    if (strictly_equal(a, b)) {
        return true;
    }
    if (b.Type() != JTokenType::String) {
        return false;
    }
    if (a.Type() == JTokenType::Date) {
        return a.Value<DateTime>().ToString() == b.Value<std::string>();
    }
    return a.Type() == JTokenType::Bytes && a.Value<std::string>() == b.Value<std::string>();
}

bool regex_found(const std::string& text, const std::regex& regex) {
    return std::regex_search(text, regex);
}

/// Whether a comparison holds for two nodes.
bool matches(path_operator op, const JToken& left, const JToken& right) {
    const auto* const a = dynamic_cast<const JValue*>(&left);
    const auto* const b = dynamic_cast<const JValue*>(&right);
    if (a == nullptr || b == nullptr) {
        // Only values can be equal.
        return op == path_operator::not_equals;
    }
    switch (op) {
    case path_operator::equals: return loosely_equal(*a, *b);
    case path_operator::not_equals: return !loosely_equal(*a, *b);
    case path_operator::strict_equals: return strictly_equal(*a, *b);
    case path_operator::strict_not_equals: return !strictly_equal(*a, *b);
    case path_operator::less: return compare(*a, *b) < 0;
    case path_operator::less_or_equal: return compare(*a, *b) <= 0;
    case path_operator::greater: return compare(*a, *b) > 0;
    case path_operator::greater_or_equal: return compare(*a, *b) >= 0;
    default:
        // A regex from a node.
        return a->Type() == JTokenType::String && b->Type() == JTokenType::String &&
               regex_found(a->Value<std::string>(), compile_path_regex(b->Value<std::string>()));
    }
}

/// The nodes an operand stands for; `value` isn't a node of the tree.
token_list nodes_of(const path_operand& operand, const JToken& root, const JToken& token) {
    if (const auto* const steps = std::get_if<path_steps>(&operand)) {
        return evaluate_path(*steps, root, token, {});
    }
    if (const auto* const value = std::get_if<JValue>(&operand)) {
        return {value};
    }
    return {};
}

bool comparison_holds(const path_comparison& comparison, const JToken& root, const JToken& token) {
    const token_list left = nodes_of(comparison.left, root, token);
    if (comparison.op == path_operator::exists) {
        return !left.empty();
    }
    if (const auto* const regex = std::get_if<std::regex>(&comparison.right)) {
        return comparison.op == path_operator::regex_match && std::ranges::any_of(left, [&](const JToken* node) {
                   return node->Type() == JTokenType::String && regex_found(node->Value<std::string>(), *regex);
               });
    }
    const token_list right = nodes_of(comparison.right, root, token);
    return std::ranges::any_of(left, [&](const JToken* a) {
        return std::ranges::any_of(right, [&](const JToken* b) { return matches(comparison.op, *a, *b); });
    });
}

/// Makes `.` match newlines too.
std::string with_dot_for_all(std::string_view pattern) {
    std::string result;
    bool in_class = false;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        const char c = pattern[i];
        if (c == '\\' && i + 1 < pattern.size()) {
            result += c;
            result += pattern[++i];
        } else if (c == '.' && !in_class) {
            result += "[\\s\\S]";
        } else {
            in_class = c == '[' || (in_class && c != ']');
            result += c;
        }
    }
    return result;
}

} // namespace

bool path_condition::holds(const JToken& root, const JToken& token) const {
    bool result = false;
    for (const path_comparison& comparison : comparisons_) {
        result = comparison_holds(comparison, root, token);
        // The rest can change the result only of `true && rest` and
        // `false || rest`.
        if (result != comparison.and_next) {
            break;
        }
    }
    return result;
}

std::regex compile_path_regex(std::string_view text) {
    const std::size_t end = text.rfind('/');
    if (text.empty() || text[0] != '/' || end == 0 || end == std::string_view::npos) {
        throw JsonException("'" + std::string(text) + "' isn't a regex: it must be /pattern/flags.");
    }
    std::string pattern(text.substr(1, end - 1));
    std::regex::flag_type flags = std::regex::ECMAScript;
#ifdef __GLIBCXX__
    // Takes polynomial time, without recursion that grows with the text.
    flags |= std::regex_constants::__polynomial;
#endif
    for (const char flag : text.substr(end + 1)) {
        if (flag == 'i') {
            flags |= std::regex::icase;
        } else if (flag == 'm') {
            flags |= std::regex::multiline;
        } else if (flag == 's') {
            pattern = with_dot_for_all(pattern);
        }
    }
    try {
        return std::regex(pattern, flags);
    } catch (const std::regex_error& error) {
        throw JsonException("The regex '" + std::string(text) + "' isn't valid: " + error.what());
    }
}

} // namespace reflect_json::detail
