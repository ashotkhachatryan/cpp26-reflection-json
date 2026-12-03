// Types written as JSON strings.
#pragma once

#include <reflect_json/core/time_text.hpp>

#include <chrono>
#include <concepts>
#include <optional>
#include <string>
#include <string_view>

namespace reflect_json {

/// Specialize to write a type as a JSON string, also as a map key:
///
///     template <> struct text_conversion<Color> {
///         static std::string to_text(const Color& value);
///         static std::optional<Color> from_text(std::string_view text);
///     };
///
/// `from_text` gives no value for text that isn't a T.
template <typename T>
struct text_conversion {};

/// A type with a text_conversion.
template <typename T>
concept json_text = requires(const T& value, std::string_view text) {
    { text_conversion<T>::to_text(value) } -> std::convertible_to<std::string>;
    { text_conversion<T>::from_text(text) } -> std::same_as<std::optional<T>>;
};

/// `yyyy-MM-dd`.
template <>
struct text_conversion<std::chrono::year_month_day> {
    static std::string to_text(const std::chrono::year_month_day& value) { return detail::date_text(value); }
    static std::optional<std::chrono::year_month_day> from_text(std::string_view text) {
        return detail::parse_date(text);
    }
};

/// A time of day, `hh:mm:ss` and as many digits of a second as needed.
template <typename Duration>
struct text_conversion<std::chrono::hh_mm_ss<Duration>> {
    static std::string to_text(const std::chrono::hh_mm_ss<Duration>& value) {
        return detail::time_of_day_text(detail::split_duration::of(value.to_duration()));
    }
    static std::optional<std::chrono::hh_mm_ss<Duration>> from_text(std::string_view text) {
        return detail::parse_time_of_day(text).and_then([](const detail::split_duration& time) {
            return time.to<Duration>().transform([](Duration d) { return std::chrono::hh_mm_ss<Duration>(d); });
        });
    }
};

/// A duration, `[-][d.]hh:mm:ss[.fffffff]`.
template <typename Rep, typename Period>
struct text_conversion<std::chrono::duration<Rep, Period>> {
    using Duration = std::chrono::duration<Rep, Period>;

    static std::string to_text(const Duration& value) {
        return detail::duration_text(detail::split_duration::of(value));
    }
    static std::optional<Duration> from_text(std::string_view text) {
        return detail::parse_duration(text).and_then(
            [](const detail::split_duration& value) { return value.to<Duration>(); });
    }
};

} // namespace reflect_json
