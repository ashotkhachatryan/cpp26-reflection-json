#include <reflect_json/core/date_time.hpp>

#include <cstddef>
#include <format>

namespace reflect_json {

namespace {

using namespace std::chrono;

constexpr local_seconds min_time = local_days(year(1) / 1 / 1);
constexpr local_seconds end_time = local_days(year(10000) / 1 / 1);

// Reads text from the front.
class scanner {
public:
    explicit scanner(std::string_view text) noexcept : text_(text) {}

    [[nodiscard]] bool done() const noexcept { return text_.empty(); }

    [[nodiscard]] bool accept(char c) noexcept {
        if (text_.empty() || text_.front() != c) {
            return false;
        }
        text_.remove_prefix(1);
        return true;
    }

    // A number of exactly `count` digits, or -1.
    [[nodiscard]] int number(std::size_t count) noexcept {
        if (text_.size() < count) {
            return -1;
        }
        int value = 0;
        for (std::size_t i = 0; i < count; ++i) {
            if (!digit(text_[i])) {
                return -1;
            }
            value = value * 10 + (text_[i] - '0');
        }
        text_.remove_prefix(count);
        return value;
    }

    // One to nine digits of a fraction, in billionths, or -1.
    [[nodiscard]] int fraction() noexcept {
        int value = 0;
        std::size_t count = 0;
        while (count < text_.size() && digit(text_[count])) {
            if (count == 9) {
                return -1;
            }
            value = value * 10 + (text_[count] - '0');
            ++count;
        }
        if (count == 0) {
            return -1;
        }
        text_.remove_prefix(count);
        for (; count < 9; ++count) {
            value *= 10;
        }
        return value;
    }

private:
    static bool digit(char c) noexcept { return c >= '0' && c <= '9'; }

    std::string_view text_;
};

} // namespace

bool DateTime::valid() const noexcept {
    const local_seconds utc = seconds_ - offset_;
    return seconds_ >= min_time && seconds_ < end_time && utc >= min_time && utc < end_time &&
           abs(offset_) < days(1);
}

std::optional<DateTime> DateTime::TryParse(std::string_view text) noexcept {
    scanner in(text);
    const int y = in.number(4);
    if (y < 1 || !in.accept('-')) {
        return std::nullopt;
    }
    const int mo = in.number(2);
    if (mo < 1 || !in.accept('-')) {
        return std::nullopt;
    }
    const int d = in.number(2);
    if (d < 1 || !in.accept('T')) {
        return std::nullopt;
    }
    const year_month_day date(year(y), month(static_cast<unsigned>(mo)), day(static_cast<unsigned>(d)));
    if (!date.ok()) {
        return std::nullopt;
    }
    const int h = in.number(2);
    if (h < 0 || !in.accept(':')) {
        return std::nullopt;
    }
    const int mi = in.number(2);
    if (mi < 0 || !in.accept(':')) {
        return std::nullopt;
    }
    const int s = in.number(2);
    if (s < 0 || h > 24 || mi > 59 || s > 59) {
        return std::nullopt;
    }
    int fraction = 0;
    if (in.accept('.')) {
        fraction = in.fraction();
        if (fraction < 0) {
            return std::nullopt;
        }
    }
    if (h == 24 && (mi != 0 || s != 0 || fraction != 0)) {
        return std::nullopt;
    }

    DateTime result;
    result.seconds_ = local_days(date) + hours(h) + minutes(mi) + seconds(s);
    result.fraction_ = nanoseconds(fraction);
    if (in.accept('Z') || in.accept('z')) {
        result.kind_ = DateTimeKind::Utc;
    } else if (!in.done()) {
        const bool west = in.accept('-');
        if (!west && !in.accept('+')) {
            return std::nullopt;
        }
        const int offset_hours = in.number(2);
        int offset_minutes = 0;
        if (in.accept(':') || !in.done()) {
            offset_minutes = in.number(2);
        }
        if (offset_hours < 0 || offset_minutes < 0 || offset_minutes > 59) {
            return std::nullopt;
        }
        const minutes offset = hours(offset_hours) + minutes(offset_minutes);
        result.kind_ = DateTimeKind::Local;
        result.offset_ = west ? -offset : offset;
    }
    return in.done() && result.valid() ? std::optional(result) : std::nullopt;
}

DateTime DateTime::Parse(std::string_view text) {
    if (const auto value = TryParse(text)) {
        return *value;
    }
    throw std::invalid_argument("DateTime::Parse: not an ISO 8601 date and time.");
}

std::string DateTime::ToString() const {
    const local_days date = floor<days>(seconds_);
    const year_month_day ymd(date);
    const hh_mm_ss<seconds> time(seconds_ - date);
    std::string text = std::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}", static_cast<int>(ymd.year()),
                                   static_cast<unsigned>(ymd.month()), static_cast<unsigned>(ymd.day()),
                                   time.hours().count(), time.minutes().count(), time.seconds().count());
    if (fraction_.count() != 0) {
        std::string digits = std::format(".{:09}", fraction_.count());
        digits.resize(digits.find_last_not_of('0') + 1);
        text += digits;
    }
    if (kind_ == DateTimeKind::Utc) {
        text += 'Z';
    } else if (kind_ == DateTimeKind::Local) {
        const auto offset = abs(offset_).count();
        text += std::format("{}{:02}:{:02}", offset_.count() < 0 ? '-' : '+', offset / 60, offset % 60);
    }
    return text;
}

} // namespace reflect_json
