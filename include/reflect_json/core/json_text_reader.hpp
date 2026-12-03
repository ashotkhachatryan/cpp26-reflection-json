// Reads JSON text token by token.
#pragma once

#include <reflect_json/core/json_reader.hpp>

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace reflect_json {

/// Reads JSON from text in memory, one token at a time.
///
/// The text must stay alive while the reader uses it. Strings must be UTF-8.
///
/// By default the reader is lenient. Besides RFC 8259 JSON it accepts:
///
/// - `/* */` and `//` comments are read as Comment tokens;
/// - strings may be in single quotes, hold control characters such as line
///   breaks, and use the `\'` escape;
/// - property names may be unquoted: letters, digits, `_`, `$` and
///   characters outside ASCII;
/// - trailing commas are ignored, and an empty slot in an array is an
///   Undefined token;
/// - `undefined`, `NaN`, `Infinity` and `-Infinity` are values;
/// - numbers may be hexadecimal (`0x1F`), octal (`017`), or start or end
///   with the decimal point;
/// - `new Name(...)` is a constructor;
/// - any Unicode whitespace, and NUL characters, may separate tokens;
/// - an end inside a container: Read() returns false at the end of the
///   input wherever it is.
///
/// With StrictMode(true) it accepts RFC 8259 JSON only, and an unexpected
/// end of input throws.
///
/// Bytes inside strings must be valid UTF-8; an invalid sequence throws.
/// Escape sequences are decoded to UTF-8. A `\u` escape for half of a
/// surrogate pair that has no other half becomes U+FFFD (D15).
///
/// A number without a fraction or exponent is an Integer token: int64,
/// uint64 above INT64_MAX, or BigInteger beyond 64 bits (up to 380
/// characters). Any other number is a Float token holding a double; one too
/// large becomes infinity and one too small becomes zero.
///
/// LinePosition() counts UTF-16 code units, so a character outside the Basic
/// Multilingual Plane counts 2.
class JsonTextReader : public JsonReader {
public:
    /// Creates a reader over `json`. The text is not copied.
    explicit JsonTextReader(std::string_view json) noexcept : text_(json) {}

    /// Creates a reader over the text of `stream`, which must be UTF-8. A
    /// UTF-8 byte order mark at the start is skipped.
    ///
    /// The reader takes text from the stream only when it needs more to
    /// finish a token, so with SupportMultipleContent() it can read values
    /// from a stream that stays open. The stream must outlive the reader.
    explicit JsonTextReader(std::istream& stream);

    JsonTextReader(JsonTextReader&&) noexcept = default;
    JsonTextReader& operator=(JsonTextReader&&) noexcept = default;

    /// Whether only RFC 8259 JSON is accepted. The default is false.
    [[nodiscard]] bool StrictMode() const noexcept { return strict_; }
    void StrictMode(bool value) noexcept { strict_ = value; }

    /// Reads the next token. Returns false at the end of the input.
    /// Throws JsonReaderException for invalid JSON.
    bool Read() override;

    /// Reads the next value as a string.
    ///
    /// A string gives its text. A number gives its text as written (`1.0`
    /// stays `"1.0"`), and `true` and `false` give `"true"` and `"false"`;
    /// the current token then becomes a String. `null`, the end of an array
    /// or object and the end of the input give no value. An object or array
    /// throws, and so does a property name: call it where a value comes next.
    std::optional<std::string> ReadAsString() override;

    /// Reads the next value as a boolean, as JsonReader::ReadAsBoolean()
    /// does. An object or array throws, and so does a property name.
    std::optional<bool> ReadAsBoolean() override;

    /// Reads the next value as a 32-bit integer. Unlike the generic
    /// JsonReader::ReadAsInt32(), a number with a fraction or exponent throws
    /// (`Input string '1.0' is not a valid integer.`), and so does one out of
    /// range (`JSON integer ... is too large or small for an Int32.`); after
    /// either error the token is Undefined and reading can go on. Strings
    /// follow the generic rules.
    std::optional<int> ReadAsInt32() override;

    /// Reads the next value as a 64-bit integer, with the rules of
    /// ReadAsInt32().
    std::optional<std::int64_t> ReadAsInt64() override;

    /// Reads the next value as a double, as JsonReader::ReadAsDouble() does.
    /// A number that isn't valid JSON throws `Input string '...' is not a
    /// valid double.`, and `true`, `false`, objects and arrays throw.
    std::optional<double> ReadAsDouble() override;

    /// Reads the next value as an exact decimal, as
    /// JsonReader::ReadAsDecimal() does. A number that isn't valid JSON, or
    /// is too long, throws `Input string '...' is not a valid decimal.`, and
    /// `true`, `false`, objects and arrays throw.
    std::optional<Decimal> ReadAsDecimal() override;

    /// Reads the next value as a date and time, as
    /// JsonReader::ReadAsDateTime() does. Anything but a string or null
    /// throws as an unexpected character.
    std::optional<DateTime> ReadAsDateTime() override;

    /// Reads the next value as bytes, as JsonReader::ReadAsBytes() does. A
    /// number, `true` or `false` throws as an unexpected character.
    std::optional<std::vector<std::uint8_t>> ReadAsBytes() override;

    /// Always true: the reader knows where it is in the text.
    [[nodiscard]] bool HasLineInfo() const noexcept override { return true; }

    /// The current 1-based line. 0 before reading starts.
    [[nodiscard]] int LineNumber() const noexcept override;

    /// The number of characters read on the current line, in UTF-16 code units.
    [[nodiscard]] int LinePosition() const noexcept override;

private:
    /// What the current read is for. Typed reads change how some values are
    /// parsed and where unexpected characters are reported.
    enum class read_type { read, as_string, as_boolean, as_int32, as_int64, as_double, as_decimal, as_date_time, as_bytes };

    [[nodiscard]] bool reading_integer() const noexcept {
        return read_type_ == read_type::as_int32 || read_type_ == read_type::as_int64;
    }

    /// The name of the type being read, for "is not a valid ..." messages.
    [[nodiscard]] std::string_view number_type_name() const noexcept;

    /// Sets the read type for one typed read and restores it afterwards.
    struct read_type_scope {
        read_type& type;
        ~read_type_scope() { type = read_type::read; }
    };

    bool parse_value();
    /// Reads a value that only the lenient reader accepts. Returns false if
    /// there is none at `pos_`.
    bool parse_lenient_value(char first);
    /// Reads a comment, and makes it the current token.
    void parse_comment();
    void parse_unquoted_name(std::string& out);
    /// Reads `NaN`, `Infinity` or `-Infinity`.
    void parse_special_number(std::string_view literal, double value);
    void parse_constructor();
    /// Skips a whitespace character (any Unicode one, or NUL, when lenient).
    /// Returns false if there is none at `pos_`.
    bool skip_whitespace_character();
    bool parse_object();
    bool parse_property();
    bool parse_post_value();
    void parse_string(char quote);
    void parse_number();
    /// Reads a hexadecimal or octal number.
    void parse_other_base(std::string_view number);
    /// The length of the non-ASCII whitespace character at `pos_`, or 0.
    [[nodiscard]] std::size_t unicode_whitespace() const;
    /// Adds the character at `pos_` to `out`.
    void append_character(std::string& out);
    /// Reads `literal` and checks that a separator follows it.
    void match_literal(std::string_view literal, std::string_view error);
    void parse_integer(std::string_view number, bool has_fraction_or_exponent);
    [[noreturn]] void throw_invalid_number(std::string_view message);
    std::string read_string(char quote);
    void read_escape(std::string& out);
    char32_t read_hex4();
    void parse_literal(std::string_view literal, JsonToken token, TokenValue value,
                       std::string_view error);
    /// Whether the character at `pos_` ends a literal.
    [[nodiscard]] bool at_separator() const;
    void eat_whitespace();
    void process_line_feed();
    void process_carriage_return();
    /// Whether the input has no text at `pos_`, after taking more from the
    /// stream if there is one.
    [[nodiscard]] bool at_end() const { return pos_ >= text_.size() && !fill_more(); }

    /// Makes `count` bytes from `pos_` available if the input has them.
    [[nodiscard]] bool ensure(std::size_t count) const { return ensure_until(pos_ + count); }
    [[nodiscard]] bool ensure_until(std::size_t end) const;

    /// Takes more text from the stream. Returns false at its end, or when
    /// the reader has no stream.
    bool fill_more() const;

    /// Skips a UTF-8 byte order mark at the start of a stream.
    void skip_byte_order_mark();
    /// The character at `pos` for an error message: its UTF-8 text, a
    /// `\uXXXX` escape for a control character (a NUL would end `what()`),
    /// or `\xXX` for a byte that doesn't start valid UTF-8.
    [[nodiscard]] std::string character_at(std::size_t pos) const;
    [[noreturn]] void throw_unexpected_character(std::size_t pos) const;
    [[noreturn]] void throw_unexpected_character_in_typed_read();
    [[noreturn]] void throw_unexpected_start_in_typed_read(JsonToken token);
    [[noreturn]] void throw_unexpected_end() const;

    // When reading a stream, the text taken so far is kept in `buffer_` and
    // `text_` views it; both grow as more is taken, which reading does on
    // demand, so they are mutable.
    std::istream* stream_ = nullptr;
    mutable std::unique_ptr<std::string> buffer_;
    mutable bool stream_ended_ = false;
    bool checked_byte_order_mark_ = true;
    mutable std::string_view text_;
    std::size_t pos_ = 0;
    std::size_t line_start_ = 0;
    int line_number_ = 1;
    read_type read_type_ = read_type::read;
    bool strict_ = false;
};

} // namespace reflect_json
