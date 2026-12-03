// Writing and parsing dates by a custom pattern.
#include <reflect_json/core/date_time.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <stdexcept>
#include <vector>

namespace reflect_json {

namespace {

using namespace std::chrono;

constexpr std::array<std::string_view, 12> month_names = {"January",   "February", "March",    "April",
                                                          "May",       "June",     "July",     "August",
                                                          "September", "October",  "November", "December"};
constexpr std::array<std::string_view, 7> day_names = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                                       "Thursday", "Friday", "Saturday"};

// A part of a pattern: a letter that stands for a field, with how often it
// is repeated, or literal text (letter 0).
struct part {
    char letter = 0;
    std::size_t count = 0;
    std::string text;
};

[[noreturn]] void bad_pattern(std::string_view pattern) {
    throw std::invalid_argument(std::format("'{}' is not a supported date format.", pattern));
}

std::string_view standard_pattern(std::string_view pattern) {
    switch (pattern.front()) {
    case 'o':
    case 'O': return "yyyy-MM-dd'T'HH:mm:ss.fffffffK";
    case 's': return "yyyy-MM-dd'T'HH:mm:ss";
    case 'u': return "yyyy-MM-dd HH:mm:ss'Z'";
    default: bad_pattern(pattern);
    }
}

std::vector<part> split(std::string_view pattern) {
    const std::string_view whole = pattern;
    if (pattern.size() == 1) {
        pattern = standard_pattern(pattern);
    }
    std::vector<part> parts;
    const auto literal = [&](char c) {
        if (parts.empty() || parts.back().letter != 0) {
            parts.emplace_back();
        }
        parts.back().text += c;
    };
    for (std::size_t i = 0; i < pattern.size();) {
        const char c = pattern[i];
        if (c == '\'' || c == '"') {
            const std::size_t end = pattern.find(c, i + 1);
            if (end == std::string_view::npos) {
                bad_pattern(whole);
            }
            for (++i; i < end; ++i) {
                literal(pattern[i]);
            }
            ++i;
        } else if (c == '\\') {
            if (i + 1 == pattern.size()) {
                bad_pattern(whole);
            }
            literal(pattern[i + 1]);
            i += 2;
        } else if (c == '%') {
            // Marks a single letter as a field; the letter follows.
            if (i + 1 == pattern.size() || pattern[i + 1] == '%') {
                bad_pattern(whole);
            }
            ++i;
        } else if (std::string_view("yMdHhmsfFtzKg").contains(c)) {
            std::size_t count = 1;
            while (c != 'K' && i + count < pattern.size() && pattern[i + count] == c) {
                ++count;
            }
            if ((c == 'f' || c == 'F') && count > 9) {
                bad_pattern(whole);
            }
            parts.push_back({c, count, {}});
            i += count;
        } else {
            literal(c);
            ++i;
        }
    }
    return parts;
}

std::string_view shortened(std::string_view name, std::size_t count) { return count == 3 ? name.substr(0, 3) : name; }

std::string offset_text(minutes offset, std::size_t count) {
    const char sign = offset.count() < 0 ? '-' : '+';
    const auto value = abs(offset).count();
    if (count == 1) {
        return std::format("{}{}", sign, value / 60);
    }
    return count == 2 ? std::format("{}{:02}", sign, value / 60)
                      : std::format("{}{:02}:{:02}", sign, value / 60, value % 60);
}

// Reads text from the front; every function says whether it could.
class pattern_scanner {
public:
    explicit pattern_scanner(std::string_view text) noexcept : text_(text) {}

    [[nodiscard]] bool done() const noexcept { return text_.empty(); }
    [[nodiscard]] char peek() const noexcept { return text_.empty() ? '\0' : text_.front(); }

    [[nodiscard]] bool literal(std::string_view expected) noexcept {
        if (!text_.starts_with(expected)) {
            return false;
        }
        text_.remove_prefix(expected.size());
        return true;
    }

    // From `min` to `max` digits; also gives how many there were.
    [[nodiscard]] bool number(std::size_t min, std::size_t max, int& value, std::size_t* digits = nullptr) noexcept {
        std::size_t count = 0;
        value = 0;
        while (count < max && count < text_.size() && text_[count] >= '0' && text_[count] <= '9') {
            value = value * 10 + (text_[count] - '0');
            ++count;
        }
        if (digits != nullptr) {
            *digits = count;
        }
        text_.remove_prefix(count);
        return count >= min;
    }

    // One of `names` in any case, the first `length` characters of it or all.
    template <std::size_t N>
    [[nodiscard]] bool name(const std::array<std::string_view, N>& names, std::size_t count, int& index) noexcept {
        for (std::size_t i = 0; i < N; ++i) {
            const std::string_view expected = shortened(names[i], count);
            if (text_.size() >= expected.size() && std::ranges::equal(text_.substr(0, expected.size()), expected,
                                                                      [](char a, char b) { return lower(a) == lower(b); })) {
                text_.remove_prefix(expected.size());
                index = static_cast<int>(i);
                return true;
            }
        }
        return false;
    }

private:
    static char lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

    std::string_view text_;
};

// The fields found while parsing; -1 is a field the pattern doesn't have.
struct fields {
    int year = 1;
    int month = 1;
    int day = 1;
    int weekday = -1;
    int hour = 0;
    bool twelve_hours = false;
    int afternoon = -1;
    int minute = 0;
    int second = 0;
    int nanoseconds = 0;
    DateTimeKind kind = DateTimeKind::Unspecified;
    minutes offset{0};
};

bool parse_offset(pattern_scanner& in, std::size_t count, fields& out) {
    const bool west = in.literal("-");
    if (!west && !in.literal("+")) {
        return false;
    }
    int hours_part = 0;
    int minutes_part = 0;
    if (!in.number(count == 1 ? 1 : 2, 2, hours_part) ||
        (count >= 3 && (!in.literal(":") || !in.number(2, 2, minutes_part) || minutes_part > 59))) {
        return false;
    }
    out.kind = DateTimeKind::Local;
    out.offset = hours(hours_part) + minutes(minutes_part);
    if (west) {
        out.offset = -out.offset;
    }
    return true;
}

bool parse_fraction(pattern_scanner& in, const part& p, fields& out) {
    std::size_t digits = 0;
    if (!in.number(p.letter == 'f' ? p.count : 0, p.count, out.nanoseconds, &digits)) {
        return false;
    }
    for (; digits < 9; ++digits) {
        out.nanoseconds *= 10;
    }
    return true;
}

bool parse_part(pattern_scanner& in, const part& p, const part* next, fields& out) {
    const std::size_t digits = std::min<std::size_t>(p.count, 2);
    switch (p.letter) {
    case 0:
        if (next != nullptr && next->letter == 'F' && p.text.ends_with('.')) {
            // The point goes with the optional fraction.
            if (!in.literal(std::string_view(p.text).substr(0, p.text.size() - 1))) {
                return false;
            }
            (void)in.literal(".");
            return true;
        }
        return in.literal(p.text);
    case 'y':
        if (p.count <= 2) {
            if (!in.number(digits, 2, out.year)) {
                return false;
            }
            out.year += out.year < 50 ? 2000 : 1900;
            return true;
        }
        return in.number(std::min<std::size_t>(p.count, 4), 4, out.year);
    case 'M':
        if (p.count >= 3) {
            const bool found = in.name(month_names, p.count, out.month);
            ++out.month;
            return found;
        }
        return in.number(digits, 2, out.month);
    case 'd':
        return p.count >= 3 ? in.name(day_names, p.count, out.weekday) : in.number(digits, 2, out.day);
    case 'H': return in.number(digits, 2, out.hour);
    case 'h': out.twelve_hours = true; return in.number(digits, 2, out.hour);
    case 'm': return in.number(digits, 2, out.minute);
    case 's': return in.number(digits, 2, out.second);
    case 'f':
    case 'F': return parse_fraction(in, p, out);
    case 't': {
        static constexpr std::array<std::string_view, 2> names = {"AM", "PM"};
        static constexpr std::array<std::string_view, 2> letters = {"A", "P"};
        return in.name(p.count == 1 ? letters : names, p.count, out.afternoon);
    }
    case 'z': return parse_offset(in, p.count, out);
    case 'K':
        if (in.literal("Z")) {
            out.kind = DateTimeKind::Utc;
            return true;
        }
        return (in.peek() != '+' && in.peek() != '-') || parse_offset(in, 3, out);
    default: return in.literal("A.D."); // g
    }
}

} // namespace

std::string DateTime::ToString(std::string_view format) const {
    if (format.empty()) {
        return ToString();
    }
    const local_days date = floor<days>(seconds_);
    const year_month_day ymd(date);
    const hh_mm_ss<seconds> time(seconds_ - date);
    const int hour = static_cast<int>(time.hours().count());
    const int hour12 = hour % 12 == 0 ? 12 : hour % 12;
    const std::string fraction = std::format("{:09}", fraction_.count());

    std::string out;
    const auto number = [&](auto value, std::size_t count) {
        out += count == 1 ? std::format("{}", value) : std::format("{:02}", value);
    };
    for (const part& p : split(format)) {
        switch (p.letter) {
        case 0: out += p.text; break;
        case 'y': {
            const int year = static_cast<int>(ymd.year());
            if (p.count <= 2) {
                number(year % 100, p.count);
            } else {
                out += std::format("{:0{}}", year, p.count);
            }
            break;
        }
        case 'M':
            if (p.count <= 2) {
                number(static_cast<unsigned>(ymd.month()), p.count);
            } else {
                out += shortened(month_names[static_cast<unsigned>(ymd.month()) - 1], p.count);
            }
            break;
        case 'd':
            if (p.count <= 2) {
                number(static_cast<unsigned>(ymd.day()), p.count);
            } else {
                out += shortened(day_names[weekday(date).c_encoding()], p.count);
            }
            break;
        case 'H': number(hour, p.count); break;
        case 'h': number(hour12, p.count); break;
        case 'm': number(time.minutes().count(), p.count); break;
        case 's': number(time.seconds().count(), p.count); break;
        case 'f': out += fraction.substr(0, p.count); break;
        case 'F': {
            std::string digits = fraction.substr(0, p.count);
            digits.resize(digits.find_last_not_of('0') + 1);
            if (digits.empty() && out.ends_with('.')) {
                out.pop_back();
            }
            out += digits;
            break;
        }
        case 't': out += std::string_view(hour < 12 ? "AM" : "PM").substr(0, p.count); break;
        case 'z': out += offset_text(offset_, p.count); break;
        case 'K':
            if (kind_ == DateTimeKind::Utc) {
                out += 'Z';
            } else if (kind_ == DateTimeKind::Local) {
                out += offset_text(offset_, 3);
            }
            break;
        default: out += "A.D."; break; // g
        }
    }
    return out;
}

std::optional<DateTime> DateTime::TryParseExact(std::string_view text, std::string_view format) {
    if (format.empty()) {
        return TryParse(text);
    }
    pattern_scanner in(text);
    fields found;
    const std::vector<part> parts = split(format);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (!parse_part(in, parts[i], i + 1 < parts.size() ? &parts[i + 1] : nullptr, found)) {
            return std::nullopt;
        }
    }
    if (!in.done()) {
        return std::nullopt;
    }
    if (found.twelve_hours) {
        if (found.hour < 1 || found.hour > 12) {
            return std::nullopt;
        }
        found.hour = found.hour % 12 + (found.afternoon == 1 ? 12 : 0);
    }
    const year_month_day date(year(found.year), month(static_cast<unsigned>(found.month)),
                              day(static_cast<unsigned>(found.day)));
    if (!date.ok() || found.hour > 23 || found.minute > 59 || found.second > 59 ||
        (found.weekday >= 0 && weekday(local_days(date)).c_encoding() != static_cast<unsigned>(found.weekday))) {
        return std::nullopt;
    }
    DateTime result;
    result.seconds_ = local_days(date) + hours(found.hour) + minutes(found.minute) + seconds(found.second);
    result.fraction_ = nanoseconds(found.nanoseconds);
    result.kind_ = found.kind;
    result.offset_ = found.offset;
    return result.valid() ? std::optional(result) : std::nullopt;
}

} // namespace reflect_json
