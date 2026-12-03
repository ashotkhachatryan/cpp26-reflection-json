// A version number, written as a JSON string.
#pragma once

#include <reflect_json/serialization/text_conversion.hpp>

#include <array>
#include <charconv>
#include <compare>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace reflect_json {

/// A version with two to four numbers: `1.2`, `1.2.3` or `1.2.3.4`.
class Version {
public:
    /// 0.0.
    constexpr Version() = default;

    /// Throws std::invalid_argument for a negative number, or a revision
    /// without a build.
    constexpr Version(int major, int minor, std::optional<int> build = {}, std::optional<int> revision = {})
        : parts_{major, minor, build.value_or(-1), revision.value_or(-1)} {
        if (major < 0 || minor < 0 || build.value_or(0) < 0 || revision.value_or(0) < 0 || (revision && !build)) {
            throw std::invalid_argument("Version: the numbers can't be negative, and a revision needs a build.");
        }
    }

    [[nodiscard]] constexpr int Major() const noexcept { return parts_[0]; }
    [[nodiscard]] constexpr int Minor() const noexcept { return parts_[1]; }
    /// -1 if the version doesn't have one.
    [[nodiscard]] constexpr int Build() const noexcept { return parts_[2]; }
    /// -1 if the version doesn't have one.
    [[nodiscard]] constexpr int Revision() const noexcept { return parts_[3]; }

    /// Parses two to four numbers with points between them. Gives no value
    /// for any other text.
    [[nodiscard]] static std::optional<Version> TryParse(std::string_view text) noexcept {
        Version result;
        result.parts_ = {-1, -1, -1, -1};
        const char* position = text.data();
        const char* const last = position + text.size();
        for (std::size_t i = 0; i < result.parts_.size(); ++i) {
            if (position == last || *position == '-') {
                return std::nullopt;
            }
            const auto [end, error] = std::from_chars(position, last, result.parts_[i]);
            if (error != std::errc{}) {
                return std::nullopt;
            }
            if (end == last) {
                return i == 0 ? std::nullopt : std::optional(result);
            }
            if (*end != '.') {
                return std::nullopt;
            }
            position = end + 1;
        }
        return std::nullopt; // more than four numbers
    }

    /// As TryParse(), but throws std::invalid_argument.
    [[nodiscard]] static Version Parse(std::string_view text) {
        if (const auto value = TryParse(text)) {
            return *value;
        }
        throw std::invalid_argument("Version::Parse: not a version.");
    }

    [[nodiscard]] std::string ToString() const {
        std::string text = std::to_string(parts_[0]) + "." + std::to_string(parts_[1]);
        for (const std::size_t i : {2u, 3u}) {
            if (parts_[i] >= 0) {
                text += "." + std::to_string(parts_[i]);
            }
        }
        return text;
    }

    /// A missing number comes before 0.
    friend constexpr auto operator<=>(const Version&, const Version&) = default;

private:
    std::array<int, 4> parts_{0, 0, -1, -1};
};

template <>
struct text_conversion<Version> {
    static std::string to_text(const Version& value) { return value.ToString(); }
    static std::optional<Version> from_text(std::string_view text) { return Version::TryParse(text); }
};

} // namespace reflect_json
