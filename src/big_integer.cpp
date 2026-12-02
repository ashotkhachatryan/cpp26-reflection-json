#include <reflect_json/core/big_integer.hpp>

#include <stdexcept>
#include <string>

namespace reflect_json {

BigInteger BigInteger::Parse(std::string_view text) {
    bool negative = false;
    if (text.starts_with('-') || text.starts_with('+')) {
        negative = text.front() == '-';
        text.remove_prefix(1);
    }
    if (text.empty()) {
        throw std::invalid_argument("BigInteger::Parse: no digits.");
    }
    for (const char c : text) {
        if (c < '0' || c > '9') {
            throw std::invalid_argument("BigInteger::Parse: not a decimal digit.");
        }
    }
    const std::size_t first = text.find_first_not_of('0');
    BigInteger result;
    if (first != std::string_view::npos) {
        result.text_ = negative ? "-" : "";
        result.text_ += text.substr(first);
    }
    return result;
}

} // namespace reflect_json
