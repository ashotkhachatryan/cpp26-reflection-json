// An exact decimal number, kept as decimal text.
#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

namespace reflect_json {

/// A decimal number with every digit it was written with.
///
/// It holds the value's decimal text, without an exponent and with the
/// trailing zeros it was written with: "1.10" stays "1.10". Two values are
/// equal when the numbers are: 1.10 equals 1.1. There is no arithmetic; the
/// value can be read with ToString() and converted by the caller.
class Decimal {
public:
    /// The longest text ToString() may have, sign and point included.
    static constexpr std::size_t max_length = 400;

    /// Zero.
    Decimal() = default;

    /// Parses an optional sign, digits with an optional decimal point, and an
    /// optional exponent. Throws std::invalid_argument for any other text,
    /// and std::out_of_range for a number longer than max_length.
    [[nodiscard]] static Decimal Parse(std::string_view text);

    /// The decimal text: `-` for a negative value, then digits without
    /// needless leading zeros, and the fraction if it has one.
    [[nodiscard]] const std::string& ToString() const noexcept { return text_; }

    /// -1 for a negative value, 0 for zero, 1 for a positive value.
    [[nodiscard]] int Sign() const noexcept;

    /// The nearest integer, ties to even.
    [[nodiscard]] Decimal Round() const;

    /// The nearest double.
    [[nodiscard]] double ToDouble() const noexcept;

    friend bool operator==(const Decimal& a, const Decimal& b) noexcept { return a.significant() == b.significant(); }

private:
    friend struct std::hash<Decimal>;

    /// The text without trailing zeros in the fraction.
    [[nodiscard]] std::string_view significant() const noexcept;

    std::string text_ = "0";
};

} // namespace reflect_json

/// Equal values have equal hashes.
template <>
struct std::hash<reflect_json::Decimal> {
    std::size_t operator()(const reflect_json::Decimal& value) const noexcept {
        return std::hash<std::string_view>{}(value.significant());
    }
};
