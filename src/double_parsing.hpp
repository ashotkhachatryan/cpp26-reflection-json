// Converting number text to double. Internal to the core library.
#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <string_view>
#include <system_error>

namespace reflect_json::detail {

// The value of a valid JSON float that is outside the range of double:
// infinity if it is too large, zero if it is too small, with its sign.
inline double out_of_range_double(std::string_view text) noexcept {
    const bool negative = text.starts_with('-');
    if (negative) {
        text.remove_prefix(1);
    }
    const std::size_t e = text.find_first_of("eE");
    const std::string_view mantissa = text.substr(0, e);

    // The decimal exponent of the first significant digit, plus one.
    std::int64_t magnitude = 0;
    const std::size_t point = std::min(mantissa.find('.'), mantissa.size());
    const std::size_t first = mantissa.find_first_of("123456789");
    if (first != std::string_view::npos) {
        magnitude = first < point ? static_cast<std::int64_t>(point - first)
                                  : -static_cast<std::int64_t>(first - point - 1);
        if (e != std::string_view::npos) {
            std::string_view exponent = text.substr(e + 1);
            const bool negative_exponent = exponent.starts_with('-');
            if (exponent.starts_with('+') || negative_exponent) {
                exponent.remove_prefix(1);
            }
            // Exponents beyond this bound are all the same here.
            constexpr std::int64_t bound = 1'000'000'000;
            std::int64_t value = bound;
            const auto result = std::from_chars(exponent.data(), exponent.data() + exponent.size(), value);
            if (result.ec != std::errc{} || value > bound) {
                value = bound;
            }
            magnitude += negative_exponent ? -value : value;
        }
    }
    const double result = magnitude > 0 ? std::numeric_limits<double>::infinity() : 0.0;
    return negative ? -result : result;
}

// The double nearest to `text`, a number in the JSON grammar or with a
// fraction or exponent alone (`.5`, `5.`). Infinity if it is too large and
// zero if it is too small, with its sign.
inline double to_double(std::string_view text) noexcept {
    double value = 0;
    if (std::from_chars(text.data(), text.data() + text.size(), value).ec != std::errc{}) {
        value = out_of_range_double(text);
    }
    return value;
}

} // namespace reflect_json::detail
