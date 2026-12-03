// The text of dates without a time, times of day and durations.
#pragma once

#include <reflect_json/core/date_time.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <ratio>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

namespace reflect_json::detail {

/// `yyyy-MM-dd`. Throws std::out_of_range for a date that doesn't exist or
/// is outside the years 1 to 9999.
[[nodiscard]] std::string date_text(std::chrono::year_month_day date);

/// Parses `yyyy-MM-dd`, or takes the date of a DateTime's text.
[[nodiscard]] std::optional<std::chrono::year_month_day> parse_date(std::string_view text) noexcept;

/// A length of time in whole seconds, rounded down, and the rest.
struct split_duration {
    std::chrono::seconds seconds{0};
    std::chrono::nanoseconds fraction{0};

    /// Throws std::out_of_range if the duration doesn't fit in seconds.
    template <typename Rep, typename Period>
    static split_duration of(std::chrono::duration<Rep, Period> value) {
        using namespace std::chrono;
        if constexpr (std::is_floating_point_v<Rep>) {
            const auto whole = duration<long double>(value).count();
            if (!(whole > -9.2e18L && whole < 9.2e18L)) {
                throw std::out_of_range("The duration is too long.");
            }
        } else if constexpr (std::ratio_greater_v<Period, std::ratio<1>>) {
            using wide = duration<std::int64_t, Period>;
            if (value > floor<wide>(std::chrono::seconds::max()) || value < ceil<wide>(std::chrono::seconds::min())) {
                throw std::out_of_range("The duration is too long.");
            }
        }
        const auto whole = floor<std::chrono::seconds>(value);
        return {whole, duration_cast<nanoseconds>(value - whole)};
    }

    /// The duration as another type; nothing if it doesn't fit.
    template <typename Duration>
    [[nodiscard]] std::optional<Duration> to() const {
        try {
            return from_seconds<Duration>(seconds, fraction);
        } catch (const std::out_of_range&) {
            return std::nullopt;
        }
    }
};

/// `[-][d.]hh:mm:ss[.fffffff]`: seven digits of a second, or nine if needed.
[[nodiscard]] std::string duration_text(split_duration value);

/// Parses `[-][d.]hh:mm[:ss[.f]]`, or a number of days.
[[nodiscard]] std::optional<split_duration> parse_duration(std::string_view text) noexcept;

/// `hh:mm:ss[.f]`, with as many digits of a second as needed. Throws
/// std::out_of_range outside a day.
[[nodiscard]] std::string time_of_day_text(split_duration value);

/// Parses `hh:mm[:ss[.f]]`, or takes the time of a DateTime's text.
[[nodiscard]] std::optional<split_duration> parse_time_of_day(std::string_view text) noexcept;

} // namespace reflect_json::detail
