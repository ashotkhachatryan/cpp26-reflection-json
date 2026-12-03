#include <reflect_json/core/time_text.hpp>

#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>

namespace reflect_json::detail {

namespace {

using namespace std::chrono;

// Takes digits from the front of `text`: at least one and at most `max`.
std::optional<std::int64_t> take_number(std::string_view& text, std::size_t max) noexcept {
    std::int64_t value = 0;
    std::size_t count = 0;
    while (count < max && count < text.size() && text[count] >= '0' && text[count] <= '9') {
        value = value * 10 + (text[count] - '0');
        ++count;
    }
    if (count == 0) {
        return std::nullopt;
    }
    text.remove_prefix(count);
    return value;
}

bool take(std::string_view& text, char c) noexcept {
    if (!text.starts_with(c)) {
        return false;
    }
    text.remove_prefix(1);
    return true;
}

// `hh:mm[:ss[.f]]` up to the end of the text, less than a day.
std::optional<split_duration> parse_clock(std::string_view text) noexcept {
    const auto hour = take_number(text, 2);
    if (!hour || *hour > 23 || !take(text, ':')) {
        return std::nullopt;
    }
    const auto minute = take_number(text, 2);
    if (!minute || *minute > 59) {
        return std::nullopt;
    }
    split_duration result{hours(*hour) + minutes(*minute), {}};
    if (take(text, ':')) {
        const auto second = take_number(text, 2);
        if (!second || *second > 59) {
            return std::nullopt;
        }
        result.seconds += seconds(*second);
        if (take(text, '.')) {
            const std::size_t before = text.size();
            auto fraction = take_number(text, 9);
            if (!fraction) {
                return std::nullopt;
            }
            for (std::size_t digits = before - text.size(); digits < 9; ++digits) {
                *fraction *= 10;
            }
            result.fraction = nanoseconds(*fraction);
        }
    }
    return text.empty() ? std::optional(result) : std::nullopt;
}

std::string clock_text(seconds time) {
    const hh_mm_ss<seconds> parts(time);
    return std::format("{:02}:{:02}:{:02}", parts.hours().count(), parts.minutes().count(), parts.seconds().count());
}

} // namespace

std::string date_text(year_month_day date) {
    if (!date.ok() || date.year() < year(1) || date.year() > year(9999)) {
        throw std::out_of_range("The date doesn't exist or is outside the years 1 to 9999.");
    }
    return std::format("{:04}-{:02}-{:02}", static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                       static_cast<unsigned>(date.day()));
}

std::optional<year_month_day> parse_date(std::string_view text) noexcept {
    const std::string_view whole = text;
    const auto y = text.size() == 10 ? take_number(text, 4) : std::nullopt;
    if (y && take(text, '-')) {
        const auto m = take_number(text, 2);
        if (m && take(text, '-')) {
            const auto d = take_number(text, 2);
            const year_month_day date(year(static_cast<int>(*y)), month(static_cast<unsigned>(*m)),
                                      day(static_cast<unsigned>(d.value_or(0))));
            if (text.empty() && *y > 0 && date.ok()) {
                return date;
            }
        }
        return std::nullopt;
    }
    if (const auto date = DateTime::TryParse(whole)) {
        return year_month_day(floor<days>(date->ToLocalTime()));
    }
    return std::nullopt;
}

std::string duration_text(split_duration value) {
    // The absolute value, in unsigned arithmetic: the shortest duration has
    // no positive counterpart.
    const bool negative = value.seconds.count() < 0;
    auto total = static_cast<std::uint64_t>(value.seconds.count());
    auto fraction = value.fraction.count();
    if (negative) {
        total = 0 - total;
        if (fraction != 0) {
            --total;
            fraction = 1'000'000'000 - fraction;
        }
    }
    constexpr std::uint64_t seconds_per_day = 86'400;
    std::string text = negative ? "-" : "";
    if (total >= seconds_per_day) {
        text += std::format("{}.", total / seconds_per_day);
    }
    text += clock_text(seconds(static_cast<std::int64_t>(total % seconds_per_day)));
    if (fraction != 0) {
        text += fraction % 100 == 0 ? std::format(".{:07}", fraction / 100) : std::format(".{:09}", fraction);
    }
    return text;
}

std::optional<split_duration> parse_duration(std::string_view text) noexcept {
    const bool negative = take(text, '-');
    std::string_view rest = text;
    std::int64_t day_count = 0;
    if (const auto number = take_number(rest, 9)) {
        if (rest.empty()) {
            day_count = *number;
            text = "00:00";
        } else if (take(rest, '.')) {
            day_count = *number;
            text = rest;
        }
    }
    auto result = parse_clock(text);
    if (!result) {
        return std::nullopt;
    }
    result->seconds += days(day_count);
    if (negative) {
        result->seconds = -result->seconds;
        if (result->fraction.count() != 0) {
            result->seconds -= seconds(1);
            result->fraction = seconds(1) - result->fraction;
        }
    }
    return result;
}

std::string time_of_day_text(split_duration value) {
    if (value.seconds < seconds(0) || value.seconds >= days(1)) {
        throw std::out_of_range("The time of day is outside a day.");
    }
    std::string text = clock_text(value.seconds);
    if (value.fraction.count() != 0) {
        text += std::format(".{:09}", value.fraction.count());
        text.resize(text.find_last_not_of('0') + 1);
    }
    return text;
}

std::optional<split_duration> parse_time_of_day(std::string_view text) noexcept {
    if (const auto time = parse_clock(text)) {
        return time;
    }
    if (const auto date = DateTime::TryParse(text)) {
        const auto local = date->ToLocalTime();
        return split_duration{local - floor<days>(local), date->Fraction()};
    }
    return std::nullopt;
}

} // namespace reflect_json::detail
