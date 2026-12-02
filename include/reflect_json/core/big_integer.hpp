// An integer of any size, kept as decimal text.
#pragma once

#include <string>
#include <string_view>

namespace reflect_json {

/// An integer too large for 64 bits, as read from JSON.
///
/// It holds the value's decimal text: an optional `-` and digits without
/// leading zeros. Two values are equal when their text is. There is no
/// arithmetic; the value can be read with ToString() and converted by the
/// caller.
class BigInteger {
public:
    /// Zero.
    BigInteger() = default;

    /// Parses an optional sign followed by decimal digits.
    /// Throws std::invalid_argument for any other text.
    [[nodiscard]] static BigInteger Parse(std::string_view text);

    /// The decimal text: `-` for a negative value, then digits without
    /// leading zeros. Zero is "0".
    [[nodiscard]] const std::string& ToString() const noexcept { return text_; }

    /// -1 for a negative value, 0 for zero, 1 for a positive value.
    [[nodiscard]] int Sign() const noexcept {
        if (text_.front() == '-') {
            return -1;
        }
        return text_ == "0" ? 0 : 1;
    }

    friend bool operator==(const BigInteger&, const BigInteger&) = default;

private:
    std::string text_ = "0";
};

} // namespace reflect_json
