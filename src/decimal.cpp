#include <reflect_json/core/decimal.hpp>

#include "double_parsing.hpp"

#include <charconv>
#include <stdexcept>
#include <system_error>

namespace reflect_json {

namespace {

// Takes the digits at the front of `text`.
std::string_view take_digits(std::string_view& text) {
    std::size_t count = 0;
    while (count < text.size() && text[count] >= '0' && text[count] <= '9') {
        ++count;
    }
    const std::string_view digits = text.substr(0, count);
    text.remove_prefix(count);
    return digits;
}

[[noreturn]] void invalid() { throw std::invalid_argument("Decimal::Parse: not a decimal number."); }

[[noreturn]] void too_long() { throw std::out_of_range("Decimal::Parse: the number is too long."); }

} // namespace

Decimal Decimal::Parse(std::string_view text) {
    bool negative = false;
    if (text.starts_with('-') || text.starts_with('+')) {
        negative = text.front() == '-';
        text.remove_prefix(1);
    }
    const std::string_view whole = take_digits(text);
    std::string_view fraction;
    if (text.starts_with('.')) {
        text.remove_prefix(1);
        fraction = take_digits(text);
    }
    if (whole.empty() && fraction.empty()) {
        invalid();
    }
    long long exponent = 0;
    if (text.starts_with('e') || text.starts_with('E')) {
        text.remove_prefix(1);
        if (text.starts_with('+')) {
            text.remove_prefix(1);
            if (text.starts_with('-')) {
                invalid();
            }
        }
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), exponent);
        if (error == std::errc::invalid_argument || end != text.data() + text.size()) {
            invalid();
        }
        if (error != std::errc{}) {
            too_long();
        }
        text = {};
    }
    if (!text.empty()) {
        invalid();
    }
    if (whole.size() > max_length || fraction.size() > max_length) {
        too_long();
    }

    std::string digits(whole);
    digits += fraction;
    const bool zero = digits.find_first_not_of('0') == std::string::npos;
    if (zero && exponent > 0) {
        exponent = 0; // 0e500 is just 0
    }
    constexpr auto limit = static_cast<long long>(max_length);
    if (exponent > limit || exponent < -limit) {
        too_long();
    }
    // Where the point goes: before the digit with this index.
    long long point = static_cast<long long>(whole.size()) + exponent;
    if (point <= 0) {
        digits.insert(0, static_cast<std::size_t>(1 - point), '0');
        point = 1;
    } else if (point > static_cast<long long>(digits.size())) {
        digits.append(static_cast<std::size_t>(point) - digits.size(), '0');
    }
    const auto whole_size = static_cast<std::size_t>(point);
    std::size_t first = 0;
    while (first + 1 < whole_size && digits[first] == '0') {
        ++first;
    }
    Decimal result;
    result.text_ = negative && !zero ? "-" : "";
    result.text_.append(digits, first, whole_size - first);
    if (digits.size() > whole_size) {
        result.text_ += '.';
        result.text_.append(digits, whole_size);
    }
    if (result.text_.size() > max_length) {
        too_long();
    }
    return result;
}

int Decimal::Sign() const noexcept {
    if (text_.front() == '-') {
        return -1;
    }
    return text_.find_first_not_of("0.") == std::string::npos ? 0 : 1;
}

Decimal Decimal::Round() const {
    const std::size_t point = text_.find('.');
    if (point == std::string::npos) {
        return *this;
    }
    std::string whole = text_.substr(0, point);
    const std::string_view fraction = std::string_view(text_).substr(point + 1);
    const bool odd = (whole.back() - '0') % 2 == 1;
    const bool above_half = fraction.front() > '5' ||
                            (fraction.front() == '5' && fraction.find_first_not_of('0', 1) != std::string_view::npos);
    if (above_half || (fraction.front() == '5' && odd)) {
        std::size_t i = whole.size();
        const std::size_t first = whole.front() == '-' ? 1 : 0;
        while (i > first && whole[i - 1] == '9') {
            whole[--i] = '0';
        }
        if (i == first) {
            whole.insert(first, 1, '1');
        } else {
            ++whole[i - 1];
        }
    }
    return Parse(whole);
}

double Decimal::ToDouble() const noexcept { return detail::to_double(text_); }

std::string_view Decimal::significant() const noexcept {
    std::string_view text = text_;
    if (text.find('.') == std::string_view::npos) {
        return text;
    }
    text = text.substr(0, text.find_last_not_of('0') + 1);
    if (text.ends_with('.')) {
        text.remove_suffix(1);
    }
    return text;
}

} // namespace reflect_json
