// The abstract base class of every JSON reader.
#pragma once

#include <reflect_json/core/big_integer.hpp>
#include <reflect_json/core/date_time.hpp>
#include <reflect_json/core/decimal.hpp>
#include <reflect_json/core/detail/json_position.hpp>
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_token.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <typeinfo>
#include <variant>
#include <vector>

namespace reflect_json {

/// The value of the current token.
///
/// - no value (`std::monostate`): structural tokens, `Null`, `Undefined`;
/// - `bool`: `Boolean`;
/// - `std::int64_t`, `std::uint64_t` above `INT64_MAX`, or BigInteger
///   outside 64 bits: `Integer`;
/// - `double`, or Decimal when reading exact decimals: `Float`;
/// - `std::string` (UTF-8): `String`, `PropertyName`, `Comment`, `Raw`, and the
///   name of a `StartConstructor`;
/// - `std::vector<std::uint8_t>`: `Bytes`;
/// - DateTime: `Date`.
using TokenValue = std::variant<std::monostate, bool, std::int64_t, std::uint64_t, BigInteger, double,
                                std::string, std::vector<std::uint8_t>, Decimal,
                                DateTime>;

/// What a number with a decimal point or an exponent is read as.
enum class FloatParseHandling {
    Double = 0,  ///< The nearest double.
    Decimal = 1, ///< A Decimal, with every digit. NaN and the infinities are errors.
};

/// Whether strings that look like dates are read as dates.
enum class DateParseHandling {
    None = 0,     ///< They are strings.
    DateTime = 1, ///< They are Date tokens, holding a DateTime.
};

/// Reads JSON one token at a time, forward only.
///
/// Subclasses implement `Read()` and report each token with `SetToken()`; this
/// class keeps track of depth, path and state, and checks that containers are
/// closed by the matching token.
class JsonReader {
public:
    /// Where the reader is in the JSON.
    enum class State {
        Start,            ///< Before the first token, or between values with SupportMultipleContent.
        Complete,         ///< Reading has finished.
        Property,         ///< After a property name.
        ObjectStart,      ///< After `{`.
        Object,           ///< Inside an object.
        ArrayStart,       ///< After `[`.
        Array,            ///< Inside an array.
        Closed,           ///< Close() has been called.
        PostValue,        ///< After a value inside a container.
        ConstructorStart, ///< After the start of a constructor.
        Constructor,      ///< Inside a constructor.
        Error,            ///< An error stopped the reader.
        Finished,         ///< The root value has been read.
    };

    virtual ~JsonReader() = default;

    /// Reads the next token. Returns false when there are no more tokens.
    virtual bool Read() = 0;

    /// Changes the state to Closed and clears the current token.
    virtual void Close();

    /// Skips the children of the current token.
    ///
    /// On a PropertyName, first reads onto the property's value. If the
    /// current token then starts an object, array or constructor, reads until
    /// its matching end token, which becomes the current token. On any other
    /// token, and before the first Read(), does nothing.
    void Skip();

    /// Reads the next value as a string.
    ///
    /// Comments are skipped. A String token gives its text; Integer, Float
    /// and Boolean tokens are converted to text and the current token becomes
    /// a String. Null, the end of an array or object and the end of the input
    /// give no value. Any other token throws JsonReaderException.
    virtual std::optional<std::string> ReadAsString();

    /// Reads the next value as a boolean.
    ///
    /// Comments are skipped. A number is true when it isn't zero. A string
    /// is parsed as `true` or `false`, ignoring case and surrounding
    /// whitespace; an empty string gives no value and becomes a Null token,
    /// and any other string throws. The current token becomes a Boolean.
    /// Null, the end of an array or object and the end of the input give no
    /// value. Any other token throws JsonReaderException.
    virtual std::optional<bool> ReadAsBoolean();

    /// Reads the next value as a 32-bit integer.
    ///
    /// Comments are skipped. An Integer token in range gives its value; a
    /// Float is rounded to the nearest integer, ties to even. A string is
    /// parsed as a decimal integer with an optional sign and surrounding
    /// whitespace; an empty string gives no value and becomes a Null token.
    /// The current token becomes an Integer holding an `int64_t`. Null, the
    /// end of an array or object and the end of the input give no value.
    /// A value out of range, a string that isn't an integer and any other
    /// token throw JsonReaderException.
    virtual std::optional<int> ReadAsInt32();

    /// Reads the next value as a 64-bit integer, with the same rules as
    /// ReadAsInt32().
    virtual std::optional<std::int64_t> ReadAsInt64();

    /// Reads the next value as a double.
    ///
    /// Comments are skipped. Any number gives its nearest double. A string is
    /// parsed as a decimal number with optional sign, surrounding whitespace,
    /// thousands separators (`1,112.34`) and leading or trailing decimal
    /// point, or as `NaN`, `Infinity` or `-Infinity` in any case; an empty
    /// string gives no value and becomes a Null token. The current token
    /// becomes a Float. Null, the end of an array or object and the end of
    /// the input give no value. Any other string or token throws
    /// JsonReaderException.
    virtual std::optional<double> ReadAsDouble();

    /// Reads the next value as an exact decimal.
    ///
    /// Comments are skipped. Any finite number gives its value. A string is
    /// parsed as ReadAsDouble() does, without NaN and the infinities; an
    /// empty string gives no value and becomes a Null token. The current
    /// token becomes a Float holding a Decimal. Null, the end of an array or
    /// object and the end of the input give no value. Any other string or
    /// token throws JsonReaderException.
    virtual std::optional<Decimal> ReadAsDecimal();

    /// Reads the next value as a date and time.
    ///
    /// Comments are skipped. A string is parsed as DateTime::TryParse() does,
    /// or else by DateFormatString(); an empty string gives no value and becomes a Null token. The date is
    /// converted as DateTimeZoneHandling() says. The current token becomes a
    /// Date. Null, the end of an array or object and the end
    /// of the input give no value. Any other string or token throws
    /// JsonReaderException.
    virtual std::optional<DateTime> ReadAsDateTime();

    /// The date in `text`, by DateTime::TryParse() or DateFormatString(),
    /// converted as DateTimeZoneHandling() says; nothing if it isn't a date.
    [[nodiscard]] std::optional<DateTime> ParseDate(std::string_view text) const;

    /// Reads the next value as bytes.
    ///
    /// Comments are skipped. A string is decoded as base64 (whitespace is
    /// ignored), or as a GUID if it has the form
    /// `00000000-0000-0000-0000-000000000000`; an empty string gives no
    /// bytes. An array of integers from 0 to 255 gives those bytes. An object
    /// `{"$type": "System.Byte[]...", "$value": ...}` gives the bytes of its
    /// `$value`. The current token becomes Bytes. Null, the end of an array
    /// or object and the end of the input give no value. Any other value
    /// throws JsonReaderException.
    virtual std::optional<std::vector<std::uint8_t>> ReadAsBytes();

    /// The type of the current token.
    [[nodiscard]] JsonToken TokenType() const noexcept { return token_type_; }

    /// The value of the current token; see TokenValue.
    [[nodiscard]] const TokenValue& Value() const noexcept { return value_; }

    /// The type held by Value(), or `typeid(void)` when there is no value.
    [[nodiscard]] const std::type_info& ValueType() const noexcept;

    /// How deeply nested the current token is. A container's start and end
    /// tokens have the depth of the container itself; its items are one deeper.
    [[nodiscard]] int Depth() const noexcept;

    /// The path of the current token, such as `items[2].name`.
    [[nodiscard]] virtual std::string Path() const;

    /// The quote character of the last string or property name read, or
    /// `'\0'` before the first one.
    [[nodiscard]] char QuoteChar() const noexcept { return quote_char_; }

    /// What numbers with a decimal point or an exponent are read as. The
    /// default is FloatParseHandling::Double.
    [[nodiscard]] reflect_json::FloatParseHandling FloatParseHandling() const noexcept { return float_parse_handling_; }
    void FloatParseHandling(reflect_json::FloatParseHandling value) noexcept { float_parse_handling_ = value; }

    /// Whether Read() gives Date tokens for strings that are dates by
    /// DateTime::TryParse() or DateFormatString(). The default is
    /// DateParseHandling::DateTime. Typed reads such as ReadAsString() don't
    /// look for dates.
    [[nodiscard]] reflect_json::DateParseHandling DateParseHandling() const noexcept { return date_parse_handling_; }
    void DateParseHandling(reflect_json::DateParseHandling value) noexcept { date_parse_handling_ = value; }

    /// What dates are converted to. The default is
    /// DateTimeZoneHandling::RoundtripKind: they stay as they are.
    [[nodiscard]] reflect_json::DateTimeZoneHandling DateTimeZoneHandling() const noexcept {
        return date_time_zone_handling_;
    }
    void DateTimeZoneHandling(reflect_json::DateTimeZoneHandling value) noexcept { date_time_zone_handling_ = value; }

    /// The pattern of dates that aren't ISO 8601; see DateTime::ToString().
    /// Empty, the default, for none.
    [[nodiscard]] const std::string& DateFormatString() const noexcept { return date_format_string_; }
    void DateFormatString(std::string value) noexcept { date_format_string_ = std::move(value); }

    /// The most nested containers allowed before Read() throws a
    /// JsonReaderException, or no limit. The default is 64.
    [[nodiscard]] std::optional<int> MaxDepth() const noexcept { return max_depth_; }

    /// Sets MaxDepth. Throws `std::invalid_argument` if the value is not positive.
    void MaxDepth(std::optional<int> value);

    /// Whether several JSON values may follow each other in the input.
    [[nodiscard]] bool SupportMultipleContent() const noexcept { return support_multiple_content_; }

    /// Sets SupportMultipleContent.
    void SupportMultipleContent(bool value) noexcept { support_multiple_content_ = value; }

    /// Whether LineNumber() and LinePosition() are available.
    [[nodiscard]] virtual bool HasLineInfo() const noexcept { return false; }

    /// The current 1-based line, or 0 if unknown.
    [[nodiscard]] virtual int LineNumber() const noexcept { return 0; }

    /// The current 1-based position on the line, or 0 if unknown.
    [[nodiscard]] virtual int LinePosition() const noexcept { return 0; }

protected:
    JsonReader() = default;
    JsonReader(const JsonReader&) = default;
    JsonReader(JsonReader&&) = default;
    JsonReader& operator=(const JsonReader&) = default;
    JsonReader& operator=(JsonReader&&) = default;

    /// The reader's current state.
    [[nodiscard]] State CurrentState() const noexcept { return current_state_; }

    /// Sets the state directly, e.g. to Finished at the end of the input.
    void CurrentState(State state) noexcept { current_state_ = state; }

    /// Sets QuoteChar.
    void QuoteChar(char quote) noexcept { quote_char_ = quote; }

    /// Sets the current token and value and updates depth, path and state.
    ///
    /// A `PropertyName` value must be a `std::string`. When `updateIndex` is
    /// false, a value doesn't advance the index of its array.
    /// Throws JsonReaderException for an end token that doesn't match its
    /// container, or when a container start exceeds MaxDepth.
    void SetToken(JsonToken newToken, TokenValue value = {}, bool updateIndex = true);

    /// Sets the state from the container the reader is in.
    void SetStateBasedOnCurrent() noexcept;

    /// Reads past comments. Returns the token reached, or None (and makes it
    /// the current token) at the end of the input.
    JsonToken ReadContentToken();

    /// A JsonReaderException for this reader's path and line information.
    [[nodiscard]] JsonReaderException CreateException(std::string_view message) const;

private:
    std::optional<bool> read_boolean_string();
    std::optional<std::int64_t> read_as_integer(std::int64_t min, std::int64_t max);
    std::optional<std::int64_t> read_integer_string(std::int64_t min, std::int64_t max);
    std::optional<double> read_double_string();
    std::optional<Decimal> read_decimal_string();
    std::vector<std::uint8_t> read_bytes_string();
    std::vector<std::uint8_t> read_array_into_bytes();
    void read_into_wrapped_bytes_object();
    void read_or_throw_unexpected_end();
    void push(detail::container_type type);
    detail::container_type pop();
    void validate_end(JsonToken endToken);
    void set_post_value_state(bool updateIndex);
    void update_scope_with_finished_value() noexcept;
    void set_finished() noexcept;

    JsonToken token_type_ = JsonToken::None;
    TokenValue value_;
    State current_state_ = State::Start;
    detail::json_position current_position_;
    std::vector<detail::json_position> stack_;
    std::optional<int> max_depth_ = 64;
    bool has_exceeded_max_depth_ = false;
    reflect_json::FloatParseHandling float_parse_handling_ = reflect_json::FloatParseHandling::Double;
    reflect_json::DateTimeZoneHandling date_time_zone_handling_ = reflect_json::DateTimeZoneHandling::RoundtripKind;
    reflect_json::DateParseHandling date_parse_handling_ = reflect_json::DateParseHandling::DateTime;
    std::string date_format_string_;
    bool support_multiple_content_ = false;
    char quote_char_ = '\0';
};

} // namespace reflect_json
