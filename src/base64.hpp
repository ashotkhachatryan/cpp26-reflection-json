// Base64 and GUID text to bytes. Internal to the core library.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace reflect_json::detail {

// Appends `bytes` as base64 with padding.
inline void encode_base64(std::span<const std::uint8_t> bytes, std::string& out) {
    constexpr std::string_view digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::size_t i = 0;
    for (; i + 3 <= bytes.size(); i += 3) {
        const std::uint32_t group = (std::uint32_t{bytes[i]} << 16) | (std::uint32_t{bytes[i + 1]} << 8) | bytes[i + 2];
        out += digits[(group >> 18) & 63];
        out += digits[(group >> 12) & 63];
        out += digits[(group >> 6) & 63];
        out += digits[group & 63];
    }
    const std::size_t rest = bytes.size() - i;
    if (rest > 0) {
        std::uint32_t group = std::uint32_t{bytes[i]} << 16;
        if (rest == 2) {
            group |= std::uint32_t{bytes[i + 1]} << 8;
        }
        out += digits[(group >> 18) & 63];
        out += digits[(group >> 12) & 63];
        out += rest == 2 ? digits[(group >> 6) & 63] : '=';
        out += '=';
    }
}

// The value of a base64 digit, or -1.
constexpr int base64_digit(char c) noexcept {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

// Decodes base64 text. Spaces, tabs and line breaks are ignored; the rest
// must be groups of four digits, the last of which may end in one or two
// '=' characters. Returns nothing for any other text.
inline std::optional<std::vector<std::uint8_t>> decode_base64(std::string_view text) {
    std::vector<int> digits;
    digits.reserve(text.size());
    std::size_t padding = 0;
    for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            continue;
        }
        if (c == '=') {
            ++padding;
            continue;
        }
        const int digit = base64_digit(c);
        if (digit < 0 || padding > 0) {
            return std::nullopt; // not a digit, or a digit after padding
        }
        digits.push_back(digit);
    }
    if (padding > 2 || (digits.size() + padding) % 4 != 0 || (padding > 0 && digits.size() % 4 + padding != 4)) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> bytes;
    bytes.reserve(digits.size() * 3 / 4);
    std::uint32_t buffer = 0;
    int bits = 0;
    for (const int digit : digits) {
        buffer = (buffer << 6) | static_cast<std::uint32_t>(digit);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<std::uint8_t>(buffer >> bits));
        }
    }
    return bytes;
}

// The 16 bytes of a GUID written as 00000000-0000-0000-0000-000000000000
// (hex digits in either case), in the order the first three groups are
// stored little-endian. Returns nothing for any other text.
inline std::optional<std::vector<std::uint8_t>> guid_bytes(std::string_view text) {
    if (text.size() != 36 || text[8] != '-' || text[13] != '-' || text[18] != '-' || text[23] != '-') {
        return std::nullopt;
    }
    std::array<std::uint8_t, 16> in_text_order{};
    std::size_t count = 0;
    for (std::size_t i = 0; i < text.size(); i += 2) {
        if (text[i] == '-') {
            --i; // step over the hyphen: the next pair starts one later
            continue;
        }
        auto hex = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        const int high = hex(text[i]);
        const int low = hex(text[i + 1]);
        if (high < 0 || low < 0) {
            return std::nullopt;
        }
        in_text_order[count++] = static_cast<std::uint8_t>(high * 16 + low);
    }
    constexpr std::array<std::size_t, 16> order{3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15};
    std::vector<std::uint8_t> bytes(16);
    for (std::size_t i = 0; i < 16; ++i) {
        bytes[i] = in_text_order[order[i]];
    }
    return bytes;
}

} // namespace reflect_json::detail
