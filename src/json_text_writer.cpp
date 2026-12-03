#include <reflect_json/core/json_text_writer.hpp>

#include <reflect_json/core/detail/float_format.hpp>

#include "base64.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <exception>
#include <ostream>
#include <stdexcept>

namespace reflect_json {

namespace {

constexpr std::string_view hex_digits = "0123456789abcdef";

// Writes `\uXXXX` for one UTF-16 code unit.
std::string_view unicode_escape(char32_t unit, std::array<char, 12>& buffer, std::size_t at = 0) noexcept {
    buffer[at] = '\\';
    buffer[at + 1] = 'u';
    buffer[at + 2] = hex_digits[(unit >> 12) & 15];
    buffer[at + 3] = hex_digits[(unit >> 8) & 15];
    buffer[at + 4] = hex_digits[(unit >> 4) & 15];
    buffer[at + 5] = hex_digits[unit & 15];
    return {buffer.data(), at + 6};
}

// The escape for an ASCII character, or empty when it is written as it is.
std::string_view ascii_escape(unsigned char c, char quote, StringEscapeHandling handling,
                              std::array<char, 12>& buffer) noexcept {
    switch (c) {
    case '\t': return "\\t";
    case '\n': return "\\n";
    case '\r': return "\\r";
    case '\f': return "\\f";
    case '\b': return "\\b";
    case '\\': return "\\\\";
    default: break;
    }
    if (handling == StringEscapeHandling::EscapeHtml) {
        if (c == '<' || c == '>' || c == '&' || c == '\'' || c == '"') {
            return unicode_escape(c, buffer);
        }
    } else if (c == static_cast<unsigned char>(quote)) {
        return quote == '"' ? "\\\"" : "\\'";
    }
    if (c < 0x20) {
        return unicode_escape(c, buffer);
    }
    return {};
}

// The escape for a non-ASCII character, or empty when it is written as it is.
std::string_view non_ascii_escape(char32_t c, StringEscapeHandling handling, std::array<char, 12>& buffer) noexcept {
    if (c == 0x85 || c == 0x2028 || c == 0x2029) {
        return unicode_escape(c, buffer);
    }
    if (handling != StringEscapeHandling::EscapeNonAscii) {
        return {};
    }
    if (c < 0x10000) {
        return unicode_escape(c, buffer);
    }
    const char32_t offset = c - 0x10000;
    unicode_escape(0xD800 + (offset >> 10), buffer);
    return unicode_escape(0xDC00 + (offset & 0x3FF), buffer, 6);
}

} // namespace

JsonTextWriter::JsonTextWriter(std::string& output) noexcept
    : string_(&output), uncaught_exceptions_(std::uncaught_exceptions()) {}

JsonTextWriter::JsonTextWriter(std::ostream& output) noexcept
    : stream_(&output), uncaught_exceptions_(std::uncaught_exceptions()) {}

JsonTextWriter::JsonTextWriter(JsonTextWriter&& other) noexcept
    : JsonWriter(std::move(other)), string_(other.string_), stream_(other.stream_),
      uncaught_exceptions_(std::uncaught_exceptions()) {
    other.string_ = nullptr;
    other.stream_ = nullptr;
}

JsonTextWriter::~JsonTextWriter() {
    const bool has_output = string_ != nullptr || stream_ != nullptr;
    if (!has_output || WriteState() == reflect_json::WriteState::Closed ||
        std::uncaught_exceptions() > uncaught_exceptions_) {
        return;
    }
    try {
        Close();
    } catch (...) {
        // A destructor must not throw; the output stays as it is.
    }
}

void JsonTextWriter::Flush() {
    if (stream_ != nullptr) {
        stream_->flush();
    }
}

void JsonTextWriter::Close() {
    JsonWriter::Close();
    Flush();
}

void JsonTextWriter::WriteStartObject() {
    JsonWriter::WriteStartObject();
    write('{');
}

void JsonTextWriter::WriteStartArray() {
    JsonWriter::WriteStartArray();
    write('[');
}

void JsonTextWriter::WriteStartConstructor(std::string_view name) {
    JsonWriter::WriteStartConstructor(name);
    write("new ");
    write(name);
    write('(');
}

void JsonTextWriter::WritePropertyName(std::string_view name) {
    JsonWriter::WritePropertyName(name);
    write_escaped(name, quote_name_);
    write(':');
}

void JsonTextWriter::WriteNull() {
    JsonWriter::WriteNull();
    write("null");
}

void JsonTextWriter::WriteUndefined() {
    JsonWriter::WriteUndefined();
    write("undefined");
}

void JsonTextWriter::WriteComment(std::optional<std::string_view> text) {
    JsonWriter::WriteComment(text);
    const std::string_view body = text.value_or("");
    if (body.find("*/") == std::string_view::npos) {
        write("/*");
        write(body);
        write("*/");
        return;
    }
    // A block comment can't hold "*/", so each line becomes a line comment.
    std::size_t start = 0;
    while (true) {
        const std::size_t end = body.find('\n', start);
        write("//");
        write(body.substr(start, end - start));
        write('\n');
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
}

void JsonTextWriter::WriteRaw(std::string_view json) {
    JsonWriter::WriteRaw(json);
    write(json);
}

void JsonTextWriter::WriteWhitespace(std::string_view ws) {
    JsonWriter::WriteWhitespace(ws);
    write(ws);
}

void JsonTextWriter::WriteValue(bool value) {
    JsonWriter::WriteValue(value);
    write(value ? "true" : "false");
}

void JsonTextWriter::WriteValue(char value) {
    JsonWriter::WriteValue(value);
    write_escaped(std::string_view(&value, 1));
}

void JsonTextWriter::WriteValue(std::int64_t value) {
    JsonWriter::WriteValue(value);
    std::array<char, 24> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    write(std::string_view(buffer.data(), result.ptr));
}

void JsonTextWriter::WriteValue(std::uint64_t value) {
    JsonWriter::WriteValue(value);
    std::array<char, 24> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    write(std::string_view(buffer.data(), result.ptr));
}

void JsonTextWriter::WriteValue(float value) {
    JsonWriter::WriteValue(value);
    write_float(std::isfinite(value), detail::format_single(value), false);
}

void JsonTextWriter::WriteValue(double value) {
    JsonWriter::WriteValue(value);
    write_float(std::isfinite(value), detail::format_double(value), false);
}

void JsonTextWriter::WriteValue(std::optional<double> value) {
    if (!value) {
        WriteNull();
        return;
    }
    JsonWriter::WriteValue(*value);
    write_float(std::isfinite(*value), detail::format_double(*value), true);
}

void JsonTextWriter::WriteValue(std::optional<float> value) {
    if (!value) {
        WriteNull();
        return;
    }
    JsonWriter::WriteValue(*value);
    write_float(std::isfinite(*value), detail::format_single(*value), true);
}

void JsonTextWriter::write_float(bool finite, const std::string& text, bool nullable) {
    if (finite || FloatFormatHandling() == reflect_json::FloatFormatHandling::Symbol) {
        write(text);
    } else if (FloatFormatHandling() == reflect_json::FloatFormatHandling::DefaultValue) {
        write(nullable ? "null" : "0.0");
    } else {
        write(quote_char_);
        write(text);
        write(quote_char_);
    }
}

void JsonTextWriter::WriteValue(std::string_view value) {
    JsonWriter::WriteValue(value);
    write_escaped(value);
}

void JsonTextWriter::WriteValue(const DateTime& value) {
    JsonWriter::WriteValue(value);
    const DateTime date = value.WithZone(DateTimeZoneHandling());
    if (!DateFormatString().empty()) {
        write_escaped(date.ToString(DateFormatString()));
        return;
    }
    write(quote_char_);
    if (DateFormatHandling() == reflect_json::DateFormatHandling::MicrosoftDateFormat) {
        // The slashes are escaped, so that other strings can't look the same.
        std::string text = date.ToString(reflect_json::DateFormatHandling::MicrosoftDateFormat);
        text.insert(text.size() - 1, 1, '\\');
        write('\\');
        write(text);
    } else {
        write(date.ToString());
    }
    write(quote_char_);
}

void JsonTextWriter::WriteValue(const Decimal& value) {
    JsonWriter::WriteValue(value);
    write(value.ToString());
    if (!value.ToString().contains('.')) {
        write(".0");
    }
}

void JsonTextWriter::WriteValue(const BigInteger& value) {
    JsonWriter::WriteValue(value);
    write(value.ToString());
}

void JsonTextWriter::WriteValue(std::span<const std::uint8_t> value) {
    JsonWriter::WriteValue(value);
    std::string text;
    text.reserve((value.size() + 2) / 3 * 4 + 2);
    text += quote_char_;
    detail::encode_base64(value, text);
    text += quote_char_;
    write(text);
}

void JsonTextWriter::WriteEnd(JsonToken token) {
    switch (token) {
    case JsonToken::EndObject: write('}'); break;
    case JsonToken::EndArray: write(']'); break;
    default: write(')'); break;
    }
}

void JsonTextWriter::WriteIndent() {
    write(new_line_);
    // Indentation is written in pieces of a fixed size.
    constexpr std::size_t piece = 16;
    std::array<char, piece> spaces;
    spaces.fill(indent_char_);
    auto count = static_cast<std::size_t>(Top()) * static_cast<std::size_t>(indentation_);
    while (count > 0) {
        const std::size_t n = std::min(count, piece);
        write(std::string_view(spaces.data(), n));
        count -= n;
    }
}

void JsonTextWriter::Indentation(int value) {
    if (value < 0) {
        throw std::invalid_argument("Indentation value must be greater than 0.");
    }
    indentation_ = value;
}

void JsonTextWriter::WriteValueDelimiter() { write(','); }
void JsonTextWriter::WriteIndentSpace() { write(' '); }

void JsonTextWriter::write(std::string_view text) {
    if (string_ != nullptr) {
        string_->append(text);
    } else {
        stream_->write(text.data(), static_cast<std::streamsize>(text.size()));
    }
}

void JsonTextWriter::write(char c) {
    if (string_ != nullptr) {
        string_->push_back(c);
    } else {
        stream_->put(c);
    }
}

void JsonTextWriter::write_escaped(std::string_view text, bool quote) {
    // Runs of characters that need no escape are written in one piece.
    if (quote) {
        write(quote_char_);
    }
    const auto handling = StringEscapeHandling();
    std::size_t run_start = 0;
    std::size_t pos = 0;
    std::array<char, 12> buffer{};
    while (pos < text.size()) {
        const auto c = static_cast<unsigned char>(text[pos]);
        std::string_view escape;
        std::size_t length = 1;
        if (c < 0x80) {
            escape = ascii_escape(c, quote_char_, handling, buffer);
        } else {
            const auto sequence = detail::check_utf8(text, pos);
            if (!sequence.valid) {
                throw JsonWriterException::Create("Invalid UTF-8 in string.", Path());
            }
            length = sequence.length;
            escape = non_ascii_escape(detail::decode_utf8(text, pos, length), handling, buffer);
        }
        if (!escape.empty()) {
            write(text.substr(run_start, pos - run_start));
            write(escape);
            run_start = pos + length;
        }
        pos += length;
    }
    write(text.substr(run_start));
    if (quote) {
        write(quote_char_);
    }
}

void JsonTextWriter::QuoteChar(char value) {
    if (value != '"' && value != '\'') {
        throw std::invalid_argument("Invalid JavaScript string quote character. Valid quote characters are ' and \".");
    }
    quote_char_ = value;
}

} // namespace reflect_json
