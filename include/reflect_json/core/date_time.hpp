// A date and time, with what is known about its time zone.
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <ratio>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace reflect_json {

namespace detail {

/// A duration from whole seconds and a part of a second, rounded down.
/// Throws std::out_of_range if it doesn't fit.
template <typename Duration>
[[nodiscard]] Duration from_seconds(std::chrono::seconds whole, std::chrono::nanoseconds fraction) {
    using namespace std::chrono;
    using rep = typename Duration::rep;
    if constexpr (std::is_floating_point_v<rep>) {
        return duration_cast<Duration>(whole) + duration_cast<Duration>(fraction);
    } else if constexpr (std::ratio_less_v<typename Duration::period, std::ratio<1>>) {
        if (whole >= duration_cast<seconds>(Duration::max()) || whole < duration_cast<seconds>(Duration::min())) {
            throw std::out_of_range("The time doesn't fit the type.");
        }
        return duration_cast<Duration>(whole) + floor<Duration>(fraction);
    } else {
        const auto result = floor<duration<std::int64_t, typename Duration::period>>(whole);
        if (!std::in_range<rep>(result.count())) {
            throw std::out_of_range("The time doesn't fit the type.");
        }
        return Duration(static_cast<rep>(result.count()));
    }
}

} // namespace detail

/// What is known about the time zone of a DateTime.
enum class DateTimeKind {
    Unspecified = 0, ///< Nothing: a time on some wall clock.
    Utc = 1,         ///< UTC.
    Local = 2,       ///< An offset from UTC.
};

/// How dates are written.
enum class DateFormatHandling {
    IsoDateFormat = 0,       ///< ISO 8601: `"2000-12-31T23:59:59Z"`.
    MicrosoftDateFormat = 1, ///< Milliseconds since 1970 in UTC: `"\/Date(978307199000)\/"`.
};

/// What dates are converted to when they are read or written.
enum class DateTimeZoneHandling {
    Local = 0,         ///< The machine's time zone. An Unspecified time is taken to be in it.
    Utc = 1,           ///< UTC. An Unspecified time is taken to be in UTC.
    Unspecified = 2,   ///< The same time on the wall clock, without its zone.
    RoundtripKind = 3, ///< Dates stay as they are.
};

/// A date and time between the years 1 and 9999, to the nanosecond: what a
/// wall clock shows, and how that relates to UTC.
///
/// Two values are equal when they show the same time, with the same kind and
/// offset.
class DateTime {
public:
    /// Midnight on 0001-01-01, Unspecified.
    DateTime() = default;

    /// A time in UTC. Throws std::out_of_range outside the years 1 to 9999.
    template <typename Duration>
    explicit DateTime(std::chrono::sys_time<Duration> time)
        : DateTime(std::chrono::local_time<Duration>(time.time_since_epoch()), DateTimeKind::Utc,
                   std::chrono::minutes(0)) {}

    /// A time on an unspecified wall clock. Throws std::out_of_range outside
    /// the years 1 to 9999.
    template <typename Duration>
    explicit DateTime(std::chrono::local_time<Duration> time)
        : DateTime(time, DateTimeKind::Unspecified, std::chrono::minutes(0)) {}

    /// A time on a wall clock that is `offset` ahead of UTC. Throws
    /// std::out_of_range if the time, there or in UTC, is outside the years
    /// 1 to 9999, or if the offset is a day or more.
    template <typename Duration>
    DateTime(std::chrono::local_time<Duration> time, std::chrono::minutes offset)
        : DateTime(time, DateTimeKind::Local, offset) {}

    [[nodiscard]] DateTimeKind Kind() const noexcept { return kind_; }

    /// How far the wall clock is ahead of UTC. Zero unless the kind is Local.
    [[nodiscard]] std::chrono::minutes Offset() const noexcept { return offset_; }

    /// The time on the wall clock, rounded down to `Duration`. Throws
    /// std::out_of_range if it doesn't fit.
    template <typename Duration = std::chrono::seconds>
    [[nodiscard]] std::chrono::local_time<Duration> ToLocalTime() const {
        return std::chrono::local_time<Duration>(detail::from_seconds<Duration>(seconds_.time_since_epoch(), fraction_));
    }

    /// The time in UTC, rounded down to `Duration`; an Unspecified time is
    /// taken to be in UTC. Throws std::out_of_range if it doesn't fit.
    template <typename Duration = std::chrono::seconds>
    [[nodiscard]] std::chrono::sys_time<Duration> ToSysTime() const {
        return std::chrono::sys_time<Duration>(detail::from_seconds<Duration>(seconds_.time_since_epoch() - offset_, fraction_));
    }

    /// The part of a second.
    [[nodiscard]] std::chrono::nanoseconds Fraction() const noexcept { return fraction_; }

    /// The date converted as `handling` says. Throws std::out_of_range if
    /// the result is outside the years 1 to 9999, and std::runtime_error if
    /// the machine's time zone isn't known.
    [[nodiscard]] DateTime WithZone(DateTimeZoneHandling handling) const;

    /// Parses ISO 8601: `2000-12-31T23:59:59`, then up to nine digits of a
    /// second, then `Z` or an offset (`+02:00`, `+0200` or `+02`) for a time
    /// that isn't Unspecified. The hour may be 24 at midnight. Also parses
    /// `/Date(978307199000)/`, milliseconds since 1970 in UTC, with an
    /// optional offset (`+0200` or `+02`) before the parenthesis. Gives no
    /// value for any other text.
    [[nodiscard]] static std::optional<DateTime> TryParse(std::string_view text) noexcept;

    /// As TryParse(), but throws std::invalid_argument.
    [[nodiscard]] static DateTime Parse(std::string_view text);

    /// The ISO 8601 text, with as many digits of a second as needed.
    [[nodiscard]] std::string ToString() const;

    /// The text in the given format. In MicrosoftDateFormat it is
    /// `/Date(978307199000)/`, with an offset for a Local time; parts of a
    /// millisecond are dropped, and an Unspecified time is written as UTC.
    [[nodiscard]] std::string ToString(DateFormatHandling format) const;

    /// The text by a pattern. An empty pattern gives ISO 8601. The parts are:
    ///
    /// - `yyyy` `yy` year, `MM` `M` month, `MMMM` `MMM` its English name,
    ///   `dd` `d` day, `dddd` `ddd` the weekday's English name;
    /// - `HH` `H` hour, `hh` `h` hour from 1 to 12, `tt` `t` AM or PM,
    ///   `mm` `m` minute, `ss` `s` second;
    /// - `f` to `fffffffff` digits of a second, `F` to `FFFFFFFFF` the same
    ///   without trailing zeros, nor a point before them if none are left;
    /// - `zzz` `zz` `z` offset, `K` the offset, `Z` or nothing by the kind;
    /// - `g` the era, `A.D.`;
    /// - text in quotes, a character after `\`, and any other character:
    ///   itself. `%` before a single letter makes it a part.
    ///
    /// The single letters `o`, `s` and `u` are the round-trip, sortable and
    /// universal patterns. Any other single letter, an unfinished quote and
    /// more than nine digits throw std::invalid_argument.
    [[nodiscard]] std::string ToString(std::string_view format) const;

    /// Parses text that has the given pattern; see ToString(). Parts of the
    /// date that the pattern doesn't have are those of 0001-01-01, and a
    /// two-digit year is from 1950 to 2049. Gives no value for any other
    /// text, and throws std::invalid_argument for a bad pattern.
    [[nodiscard]] static std::optional<DateTime> TryParseExact(std::string_view text, std::string_view format);

    friend bool operator==(const DateTime&, const DateTime&) = default;

private:
    template <typename Duration>
    DateTime(std::chrono::local_time<Duration> time, DateTimeKind kind, std::chrono::minutes offset)
        : seconds_(std::chrono::floor<std::chrono::seconds>(time)),
          fraction_(std::chrono::duration_cast<std::chrono::nanoseconds>(time - seconds_)), kind_(kind),
          offset_(offset) {
        if (!valid()) {
            throw std::out_of_range("DateTime: the time is outside the years 1 to 9999, or the offset is too large.");
        }
    }

    [[nodiscard]] bool valid() const noexcept;

    /// Parses text that starts with `/Date(`.
    [[nodiscard]] static std::optional<DateTime> parse_microsoft(std::string_view text) noexcept;

    std::chrono::local_seconds seconds_ = std::chrono::local_days(std::chrono::year(1) / 1 / 1);
    std::chrono::nanoseconds fraction_{0};
    DateTimeKind kind_ = DateTimeKind::Unspecified;
    std::chrono::minutes offset_{0};
};

} // namespace reflect_json
