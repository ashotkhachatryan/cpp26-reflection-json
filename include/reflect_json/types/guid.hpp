// A globally unique identifier, written as a JSON string.
#pragma once

#include <reflect_json/serialization/text_conversion.hpp>

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace reflect_json {

/// A 128-bit identifier (a UUID): `00112233-4455-6677-8899-aabbccddeeff`.
class Guid {
public:
    /// All zeros.
    constexpr Guid() = default;

    /// From bytes in the order they are written.
    constexpr explicit Guid(const std::array<std::uint8_t, 16>& bytes) noexcept : bytes_(bytes) {}

    /// The bytes in the order they are written.
    [[nodiscard]] constexpr const std::array<std::uint8_t, 16>& Bytes() const noexcept { return bytes_; }

    /// Parses 32 hexadecimal digits in groups of 8-4-4-4-12 or without
    /// hyphens, and either in braces or parentheses. Gives no value for any
    /// other text.
    [[nodiscard]] static constexpr std::optional<Guid> TryParse(std::string_view text) noexcept {
        if (text.size() == 38 && ((text.front() == '{' && text.back() == '}') ||
                                  (text.front() == '(' && text.back() == ')'))) {
            text = text.substr(1, 36);
            if (text[8] != '-') {
                return std::nullopt;
            }
        }
        const bool hyphens = text.size() == 36;
        if (!hyphens && text.size() != 32) {
            return std::nullopt;
        }
        Guid result;
        std::size_t position = 0;
        for (std::size_t i = 0; i < 16; ++i) {
            if (hyphens && (i == 4 || i == 6 || i == 8 || i == 10) && text[position++] != '-') {
                return std::nullopt;
            }
            const int high = digit(text[position]);
            const int low = digit(text[position + 1]);
            if (high < 0 || low < 0) {
                return std::nullopt;
            }
            result.bytes_[i] = static_cast<std::uint8_t>(high * 16 + low);
            position += 2;
        }
        return result;
    }

    /// As TryParse(), but throws std::invalid_argument.
    [[nodiscard]] static constexpr Guid Parse(std::string_view text) {
        if (const auto value = TryParse(text)) {
            return *value;
        }
        throw std::invalid_argument("Guid::Parse: not a GUID.");
    }

    /// Lowercase digits in groups of 8-4-4-4-12.
    [[nodiscard]] constexpr std::string ToString() const {
        std::string text;
        for (std::size_t i = 0; i < 16; ++i) {
            if (i == 4 || i == 6 || i == 8 || i == 10) {
                text += '-';
            }
            text += "0123456789abcdef"[bytes_[i] / 16];
            text += "0123456789abcdef"[bytes_[i] % 16];
        }
        return text;
    }

    friend constexpr auto operator<=>(const Guid&, const Guid&) = default;

private:
    static constexpr int digit(char c) noexcept {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + 10;
        }
        return c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    }

    std::array<std::uint8_t, 16> bytes_{};
};

template <>
struct text_conversion<Guid> {
    static std::string to_text(const Guid& value) { return value.ToString(); }
    static std::optional<Guid> from_text(std::string_view text) { return Guid::TryParse(text); }
};

} // namespace reflect_json

template <>
struct std::hash<reflect_json::Guid> {
    std::size_t operator()(const reflect_json::Guid& value) const noexcept {
        const auto& bytes = value.Bytes();
        return std::hash<std::string_view>{}({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
    }
};
