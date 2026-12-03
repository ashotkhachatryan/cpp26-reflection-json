// Writes JSON text.
#pragma once

#include <reflect_json/core/json_writer.hpp>

#include <iosfwd>
#include <string>
#include <string_view>

namespace reflect_json {

/// Writes JSON text to a std::string or a std::ostream.
///
/// Strings must be UTF-8; invalid UTF-8 throws JsonWriterException. Quotes,
/// backslashes and control characters are escaped, and so are U+0085,
/// U+2028 and U+2029, which end lines in JavaScript; StringEscapeHandling()
/// says what else is.
///
/// The destructor calls Close(), so open containers are completed, unless
/// the writer is being destroyed by an exception; then the output is left
/// as it is.
class JsonTextWriter : public JsonWriter {
public:
    /// Creates a writer that appends to `output`, which must outlive it.
    explicit JsonTextWriter(std::string& output) noexcept;

    /// Creates a writer that writes to `output`, which must outlive it.
    explicit JsonTextWriter(std::ostream& output) noexcept;

    JsonTextWriter(JsonTextWriter&& other) noexcept;
    JsonTextWriter& operator=(JsonTextWriter&&) = delete;
    ~JsonTextWriter() override;

    /// Flushes the stream; does nothing for a string.
    void Flush() override;

    /// Completes the open containers if AutoCompleteOnClose() is set, then
    /// flushes. The stream itself stays open; the caller owns it.
    void Close() override;

    void WriteStartObject() override;
    void WriteStartArray() override;
    void WriteStartConstructor(std::string_view name) override;
    void WritePropertyName(std::string_view name) override;
    void WriteNull() override;
    void WriteUndefined() override;
    void WriteComment(std::optional<std::string_view> text) override;
    void WriteRaw(std::string_view json) override;
    void WriteWhitespace(std::string_view ws) override;

    using JsonWriter::WriteEnd;
    using JsonWriter::WriteValue;
    void WriteValue(bool value) override;
    void WriteValue(char value) override;
    void WriteValue(std::int64_t value) override;
    void WriteValue(std::uint64_t value) override;
    void WriteValue(float value) override;
    void WriteValue(double value) override;
    void WriteValue(std::optional<double> value) override;
    void WriteValue(std::optional<float> value) override;
    void WriteValue(std::string_view value) override;
    void WriteValue(const BigInteger& value) override;
    void WriteValue(const DateTime& value) override;
    void WriteValue(const Decimal& value) override;
    void WriteValue(std::span<const std::uint8_t> value) override;

    /// How many IndentChar() characters make one level of indentation, for
    /// Formatting::Indented. The default is 2. A negative value throws
    /// std::invalid_argument.
    [[nodiscard]] int Indentation() const noexcept { return indentation_; }
    void Indentation(int value);

    /// The character that indents, for Formatting::Indented. The default is
    /// a space.
    [[nodiscard]] char IndentChar() const noexcept { return indent_char_; }
    void IndentChar(char value) noexcept { indent_char_ = value; }

    /// The character that quotes strings and property names: `"` (the
    /// default) or `'`. Any other character throws std::invalid_argument.
    /// The quote character is escaped inside strings; the other one is not.
    [[nodiscard]] char QuoteChar() const noexcept { return quote_char_; }
    void QuoteChar(char value);

    /// Whether property names are quoted. The default is true.
    [[nodiscard]] bool QuoteName() const noexcept { return quote_name_; }
    void QuoteName(bool value) noexcept { quote_name_ = value; }

    /// The line break written before each indented line. The default is
    /// `\n` on every platform.
    [[nodiscard]] const std::string& NewLine() const noexcept { return new_line_; }
    void NewLine(std::string value) { new_line_ = std::move(value); }

protected:
    void WriteEnd(JsonToken token) override;
    void WriteIndent() override;
    void WriteValueDelimiter() override;
    void WriteIndentSpace() override;

private:
    void write(std::string_view text);
    void write(char c);
    void write_escaped(std::string_view text, bool quote = true);
    /// Writes a number's text, or NaN or an infinity as FloatFormatHandling
    /// says; `nullable` writes null in place of the default value.
    void write_float(bool finite, const std::string& text, bool nullable);

    std::string* string_ = nullptr;
    std::ostream* stream_ = nullptr;
    std::string new_line_ = "\n";
    int indentation_ = 2;
    char indent_char_ = ' ';
    char quote_char_ = '"';
    bool quote_name_ = true;
    // Exceptions in flight when the writer was made; more at destruction
    // means it is being unwound.
    int uncaught_exceptions_ = 0;
};

} // namespace reflect_json
