// Text for floating-point numbers. An implementation detail of the library.
#pragma once

#include <array>
#include <charconv>
#include <algorithm>
#include <cmath>
#include <string>
#include <system_error>

namespace reflect_json::detail {

// The shortest text that reads back as `value`, in the general format:
// fixed notation unless the decimal exponent is below -4 or above the
// larger of the digit count and `precision` (15 for double, 7 for float);
// then `d.dddE+XX` with at least two exponent digits. Whole numbers keep
// a `.0` unless `keep_decimal_point` is false. NaN and the infinities give
// `NaN`, `Infinity` and `-Infinity`.
template <typename T>
std::string format_float(T value, int precision, bool keep_decimal_point = true) {
    if (std::isnan(value)) {
        return "NaN";
    }
    if (std::isinf(value)) {
        return value > 0 ? "Infinity" : "-Infinity";
    }
    // Shortest round-trip digits in scientific form: -d.ddde+XX.
    std::array<char, 40> buffer{};
    const auto result =
        std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::scientific);
    const std::string_view text(buffer.data(), result.ptr);
    const bool negative = text.front() == '-';
    const std::size_t e = text.find('e');
    std::string digits;
    for (const char c : text.substr(negative ? 1 : 0, e - (negative ? 1 : 0))) {
        if (c != '.') {
            digits += c;
        }
    }
    int exponent = 0;
    std::from_chars(text.data() + e + 1 + (text[e + 1] == '+' ? 1 : 0), text.data() + text.size(), exponent);

    std::string out = negative ? "-" : "";
    const int count = static_cast<int>(digits.size());
    const int scale = exponent + 1; // digits before the decimal point
    if (value == 0 || (scale <= std::max(count, precision) && scale >= -3)) {
        if (scale <= 0) {
            out += "0.";
            out.append(static_cast<std::size_t>(-scale), '0');
            out += digits;
        } else if (scale >= count) {
            out += digits;
            out.append(static_cast<std::size_t>(scale - count), '0');
            if (keep_decimal_point) {
                out += ".0";
            }
        } else {
            out += digits.substr(0, static_cast<std::size_t>(scale));
            out += '.';
            out += digits.substr(static_cast<std::size_t>(scale));
        }
        return out;
    }
    out += digits.front();
    if (count > 1) {
        out += '.';
        out += digits.substr(1);
    }
    out += exponent < 0 ? "E-" : "E+";
    const int magnitude = exponent < 0 ? -exponent : exponent;
    if (magnitude < 10) {
        out += '0';
    }
    out += std::to_string(magnitude);
    return out;
}

inline std::string format_double(double value, bool keep_decimal_point = true) {
    return format_float(value, 15, keep_decimal_point);
}
inline std::string format_single(float value, bool keep_decimal_point = true) {
    return format_float(value, 7, keep_decimal_point);
}

} // namespace reflect_json::detail
