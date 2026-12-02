#include <reflect_json/core/json_text_reader.hpp>

#include "double_parsing.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <format>
#include <istream>

namespace reflect_json {

namespace {

// The name of a state Read() can't continue from.
std::string_view stopped_state_name(JsonReader::State state) noexcept {
    switch (state) {
    case JsonReader::State::Closed: return "Closed";
    case JsonReader::State::Complete: return "Complete";
    default: return "Error";
    }
}

constexpr char32_t replacement_character = 0xFFFD;

bool is_high_surrogate(char32_t c) noexcept { return c >= 0xD800 && c <= 0xDBFF; }
bool is_low_surrogate(char32_t c) noexcept { return c >= 0xDC00 && c <= 0xDFFF; }

// Appends a code point (never a surrogate) as UTF-8.
void append_utf8(std::string& out, char32_t c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

int hex_digit(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Characters that may appear in a number's text. The scan takes all of them
// and the grammar is checked afterwards.
bool is_number_character(char c) noexcept {
    switch (c) {
    case '-':
    case '+':
    case '.':
    case 'x':
    case 'X': return true;
    default:
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    }
}

// The longest integer text, sign included, that is read as a BigInteger.
constexpr std::size_t max_integer_length = 380;

bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }

// Skips the digits at the front of `text` and returns how many there were.
std::size_t skip_digits(std::string_view& text) noexcept {
    std::size_t count = 0;
    while (count < text.size() && is_digit(text[count])) {
        ++count;
    }
    text.remove_prefix(count);
    return count;
}

enum class number_kind { invalid, integer, floating };

// Checks the strict JSON number grammar,
// -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?, and tells an integer
// (no fraction or exponent) from a float.
number_kind classify_number(std::string_view text) noexcept {
    if (text.starts_with('-')) {
        text.remove_prefix(1);
    }
    const bool leading_zero = text.starts_with('0');
    const std::size_t integer_digits = skip_digits(text);
    if (integer_digits == 0 || (leading_zero && integer_digits > 1)) {
        return number_kind::invalid;
    }
    number_kind kind = number_kind::integer;
    if (text.starts_with('.')) {
        text.remove_prefix(1);
        if (skip_digits(text) == 0) {
            return number_kind::invalid;
        }
        kind = number_kind::floating;
    }
    if (text.starts_with('e') || text.starts_with('E')) {
        text.remove_prefix(1);
        if (text.starts_with('+') || text.starts_with('-')) {
            text.remove_prefix(1);
        }
        if (skip_digits(text) == 0) {
            return number_kind::invalid;
        }
        kind = number_kind::floating;
    }
    return text.empty() ? kind : number_kind::invalid;
}

struct utf8_sequence {
    std::size_t length; // bytes in the character, or in the bad part if !valid
    bool valid;
};

// Checks the UTF-8 sequence at `pos` against Unicode's well-formed table
// (Table 3-7). An invalid sequence's length is its maximal subpart: the lead
// byte and the continuation bytes that fit, never less than 1.
utf8_sequence check_utf8(std::string_view text, std::size_t pos) noexcept {
    const auto lead = static_cast<unsigned char>(text[pos]);
    if (lead < 0x80) {
        return {1, true};
    }
    std::size_t continuation = 0;
    unsigned char low = 0x80;  // allowed range of the second byte
    unsigned char high = 0xBF;
    if (lead >= 0xC2 && lead <= 0xDF) {
        continuation = 1;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        continuation = 2;
        if (lead == 0xE0) low = 0xA0;  // no overlong forms
        if (lead == 0xED) high = 0x9F; // no surrogates
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        continuation = 3;
        if (lead == 0xF0) low = 0x90;  // no overlong forms
        if (lead == 0xF4) high = 0x8F; // nothing above U+10FFFF
    } else {
        return {1, false};
    }
    for (std::size_t i = 1; i <= continuation; ++i) {
        if (pos + i >= text.size()) {
            return {i, false};
        }
        const auto byte = static_cast<unsigned char>(text[pos + i]);
        if (byte < low || byte > high) {
            return {i, false};
        }
        low = 0x80;
        high = 0xBF;
    }
    return {continuation + 1, true};
}

} // namespace

JsonTextReader::JsonTextReader(std::istream& stream)
    : stream_(&stream), buffer_(std::make_unique<std::string>()), checked_byte_order_mark_(false) {}

bool JsonTextReader::fill_more() const {
    if (stream_ == nullptr || stream_ended_) {
        return false;
    }
    // Wait for one byte, then take whatever else is ready without waiting.
    const auto first = stream_->get();
    if (first == std::istream::traits_type::eof()) {
        stream_ended_ = true;
        return false;
    }
    buffer_->push_back(static_cast<char>(first));
    char chunk[4096];
    while (true) {
        const std::streamsize count = stream_->readsome(chunk, sizeof chunk);
        if (count <= 0) {
            break;
        }
        buffer_->append(chunk, static_cast<std::size_t>(count));
    }
    text_ = *buffer_;
    return true;
}

bool JsonTextReader::ensure_until(std::size_t end) const {
    while (text_.size() < end) {
        if (!fill_more()) {
            return false;
        }
    }
    return true;
}

void JsonTextReader::skip_byte_order_mark() {
    checked_byte_order_mark_ = true;
    constexpr std::string_view byte_order_mark = "\xEF\xBB\xBF";
    if (ensure(1) && text_.front() == byte_order_mark.front() && ensure(3) && text_.starts_with(byte_order_mark)) {
        buffer_->erase(0, byte_order_mark.size());
        text_ = *buffer_;
    }
}

bool JsonTextReader::Read() {
    // A typed read changes how the next token is parsed; the reads after it,
    // such as the items of an array read as bytes, are plain.
    const read_type_scope scope{read_type_};
    if (!checked_byte_order_mark_) {
        skip_byte_order_mark();
    }
    while (true) {
        switch (CurrentState()) {
        case State::Start:
        case State::Property:
        case State::Array:
        case State::ArrayStart:
        case State::Constructor:
        case State::ConstructorStart: return parse_value();
        case State::Object:
        case State::ObjectStart: return parse_object();
        case State::PostValue:
            if (parse_post_value()) {
                return true;
            }
            break;
        case State::Finished:
            eat_whitespace();
            if (at_end()) {
                SetToken(JsonToken::None);
                return false;
            }
            throw CreateException(
                std::format("Additional text encountered after finished reading JSON content: {}.",
                            character_at(pos_)));
        default:
            throw CreateException(std::format("Unexpected state: {}.", stopped_state_name(CurrentState())));
        }
    }
}

int JsonTextReader::LineNumber() const noexcept {
    if (CurrentState() == State::Start && LinePosition() == 0 && TokenType() != JsonToken::Comment) {
        return 0;
    }
    return line_number_;
}

int JsonTextReader::LinePosition() const noexcept {
    // Count UTF-16 code units: one per UTF-8 lead byte, two for 4-byte sequences.
    int position = 0;
    const std::size_t end = pos_ < text_.size() ? pos_ : text_.size();
    for (std::size_t i = line_start_; i < end; ++i) {
        const auto byte = static_cast<unsigned char>(text_[i]);
        if ((byte & 0xC0) != 0x80) {
            position += (byte & 0xF8) == 0xF0 ? 2 : 1;
        }
    }
    return position;
}

bool JsonTextReader::parse_value() {
    while (true) {
        if (at_end()) {
            if (CurrentState() == State::Start && SupportMultipleContent()) {
                return false;
            }
            throw_unexpected_end();
        }
        const char c = text_[pos_];
        switch (c) {
        case '"': parse_string(); return true;
        case '-':
        case '.':
        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
            if (read_type_ == read_type::as_bytes) {
                throw_unexpected_character_in_typed_read();
            }
            parse_number();
            return true;
        case 't':
        case 'f':
            if (reading_integer() || read_type_ == read_type::as_double || read_type_ == read_type::as_bytes) {
                throw_unexpected_character_in_typed_read();
            }
            if (c == 't') {
                parse_literal("true", JsonToken::Boolean, true, "Error parsing boolean value.");
            } else {
                parse_literal("false", JsonToken::Boolean, false, "Error parsing boolean value.");
            }
            return true;
        case 'n':
            if (!ensure(2)) {
                ++pos_;
                throw_unexpected_end();
            }
            if (text_[pos_ + 1] != 'u') {
                if (read_type_ != read_type::read) {
                    // A typed read reports the character after the 'n'.
                    pos_ += 2;
                    throw_unexpected_character(pos_ - 1);
                }
                throw_unexpected_character(pos_);
            }
            parse_literal("null", JsonToken::Null, {}, "Error parsing null value.");
            return true;
        case '{':
            if (read_type_ != read_type::read && read_type_ != read_type::as_bytes) {
                throw_unexpected_character_in_typed_read();
            }
            ++pos_;
            SetToken(JsonToken::StartObject);
            return true;
        case '[':
            if (read_type_ != read_type::read && read_type_ != read_type::as_bytes) {
                throw_unexpected_character_in_typed_read();
            }
            ++pos_;
            SetToken(JsonToken::StartArray);
            return true;
        case ']':
            // Strict: only an empty array may end where a value is expected.
            if (CurrentState() != State::ArrayStart) {
                if (read_type_ != read_type::read) {
                    throw_unexpected_character_in_typed_read();
                }
                throw_unexpected_character(pos_);
            }
            ++pos_;
            SetToken(JsonToken::EndArray);
            return true;
        case ' ':
        case '\t': ++pos_; break;
        case '\n': process_line_feed(); break;
        case '\r': process_carriage_return(); break;
        case ',':
            if (read_type_ != read_type::read) {
                // An empty slot: it becomes an Undefined token and the comma
                // is read again as the separator after it, so a typed read
                // can go on after the error.
                SetToken(JsonToken::Undefined);
                ++pos_;
                const JsonReaderException error =
                    CreateException("Unexpected character encountered while parsing value: ,.");
                --pos_;
                throw error;
            }
            throw_unexpected_character(pos_);
        default:
            if (read_type_ != read_type::read) {
                throw_unexpected_character_in_typed_read();
            }
            throw_unexpected_character(pos_);
        }
    }
}

bool JsonTextReader::parse_object() {
    while (true) {
        if (at_end()) {
            throw_unexpected_end();
        }
        switch (text_[pos_]) {
        case '}':
            // Strict: after a comma another property must follow.
            if (CurrentState() != State::ObjectStart) {
                return parse_property();
            }
            SetToken(JsonToken::EndObject);
            ++pos_;
            return true;
        case ' ':
        case '\t': ++pos_; break;
        case '\n': process_line_feed(); break;
        case '\r': process_carriage_return(); break;
        default: return parse_property();
        }
    }
}

bool JsonTextReader::parse_property() {
    if (text_[pos_] != '"') {
        throw CreateException(
            std::format("Invalid property identifier character: {}.", character_at(pos_)));
    }
    ++pos_;
    std::string name = read_string('"');

    eat_whitespace();
    if (at_end()) {
        throw_unexpected_end();
    }
    if (text_[pos_] != ':') {
        throw CreateException(
            std::format("Invalid character after parsing property name. Expected ':' but got: {}.",
                        character_at(pos_)));
    }
    ++pos_;
    SetToken(JsonToken::PropertyName, std::move(name));
    QuoteChar('"');
    return true;
}

bool JsonTextReader::parse_post_value() {
    while (true) {
        if (at_end()) {
            if (Depth() > 0) {
                throw_unexpected_end();
            }
            CurrentState(State::Finished);
            return false;
        }
        const char c = text_[pos_];
        switch (c) {
        case '}':
            ++pos_;
            SetToken(JsonToken::EndObject);
            return true;
        case ']':
            ++pos_;
            SetToken(JsonToken::EndArray);
            return true;
        case ',':
            ++pos_;
            SetStateBasedOnCurrent();
            return false;
        case ' ':
        case '\t': ++pos_; break;
        case '\n': process_line_feed(); break;
        case '\r': process_carriage_return(); break;
        default:
            // With multiple content, root values need no comma between them.
            if (SupportMultipleContent() && Depth() == 0) {
                SetStateBasedOnCurrent();
                return false;
            }
            throw CreateException(
                std::format("After parsing a value an unexpected character was encountered: {}.",
                            character_at(pos_)));
        }
    }
}

void JsonTextReader::parse_string() {
    ++pos_;
    std::string value = read_string('"');
    SetToken(JsonToken::String, std::move(value));
    QuoteChar('"');
}

void JsonTextReader::parse_number() {
    const std::size_t start = pos_;
    while (!at_end() && is_number_character(text_[pos_])) {
        ++pos_;
    }
    // A number also ends at ')' and '/'; what follows is then checked as the
    // text after a value.
    if (!at_end() && !is_separator(text_[pos_]) && text_[pos_] != ')' && text_[pos_] != '/') {
        throw CreateException(std::format("Unexpected character encountered while parsing number: {}.",
                                          character_at(pos_)));
    }

    const std::string_view number = text_.substr(start, pos_ - start);
    const number_kind kind = classify_number(number);
    if (kind == number_kind::invalid) {
        throw_invalid_number(std::format("Input string '{}' is not a valid {}.", number, number_type_name()));
    }
    if (read_type_ == read_type::as_double) {
        SetToken(JsonToken::Float, detail::to_double(number));
        return;
    }

    if (read_type_ == read_type::as_string) {
        SetToken(JsonToken::String, std::string(number));
        return;
    }
    if (reading_integer()) {
        parse_integer(number, kind == number_kind::floating);
        return;
    }

    const char* const first = number.data();
    const char* const last = first + number.size();
    if (kind == number_kind::floating) {
        SetToken(JsonToken::Float, detail::to_double(number));
        return;
    }
    std::int64_t signed_value = 0;
    if (std::from_chars(first, last, signed_value).ec == std::errc{}) {
        SetToken(JsonToken::Integer, signed_value);
        return;
    }
    std::uint64_t unsigned_value = 0;
    if (number.front() != '-' && std::from_chars(first, last, unsigned_value).ec == std::errc{}) {
        SetToken(JsonToken::Integer, unsigned_value);
        return;
    }
    if (number.size() > max_integer_length) {
        throw_invalid_number(std::format("JSON integer {} is too large to parse.", number));
    }
    SetToken(JsonToken::Integer, BigInteger::Parse(number));
}

std::string_view JsonTextReader::number_type_name() const noexcept {
    if (reading_integer()) {
        return "integer";
    }
    return read_type_ == read_type::as_double ? "double" : "number";
}

void JsonTextReader::parse_integer(std::string_view number, bool has_fraction_or_exponent) {
    if (has_fraction_or_exponent) {
        throw_invalid_number(std::format("Input string '{}' is not a valid integer.", number));
    }
    const bool int32 = read_type_ == read_type::as_int32;
    std::int64_t value = 0;
    const auto error = std::from_chars(number.data(), number.data() + number.size(), value).ec;
    if (error != std::errc{} ||
        (int32 && (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()))) {
        throw_invalid_number(std::format("JSON integer {} is too large or small for an {}.", number,
                                         int32 ? "Int32" : "Int64"));
    }
    SetToken(JsonToken::Integer, value);
}

void JsonTextReader::throw_invalid_number(std::string_view message) {
    // The number is consumed and the token becomes Undefined, so reading can
    // go on after the error.
    SetToken(JsonToken::Undefined);
    throw CreateException(message);
}

std::string JsonTextReader::read_string(char quote) {
    std::string value;
    std::size_t run_start = pos_; // start of the text not yet copied to `value`
    while (true) {
        if (at_end()) {
            throw CreateException(std::format("Unterminated string. Expected delimiter: {}.", quote));
        }
        const char c = text_[pos_];
        if (c == quote) {
            value.append(text_.substr(run_start, pos_ - run_start));
            ++pos_;
            return value;
        }
        if (c == '\\') {
            value.append(text_.substr(run_start, pos_ - run_start));
            ++pos_;
            read_escape(value);
            run_start = pos_;
            continue;
        }
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20) {
            throw CreateException(std::format("Invalid control character in string: U+{:04X}.",
                                              static_cast<unsigned>(byte)));
        }
        if (byte < 0x80) {
            ++pos_;
            continue;
        }
        (void)ensure(4); // the longest UTF-8 sequence
        const auto sequence = check_utf8(text_, pos_);
        if (!sequence.valid) {
            std::string bytes;
            for (std::size_t i = 0; i < sequence.length; ++i) {
                std::format_to(std::back_inserter(bytes), "{}0x{:02X}", i == 0 ? "" : " ",
                               static_cast<unsigned char>(text_[pos_ + i]));
            }
            throw CreateException(std::format("Invalid UTF-8 sequence in string: {}.", bytes));
        }
        pos_ += sequence.length;
    }
}

void JsonTextReader::read_escape(std::string& out) {
    // pos_ is just after the backslash.
    if (at_end()) {
        throw CreateException("Unterminated string. Expected delimiter: \".");
    }
    const char c = text_[pos_];
    switch (c) {
    case '"':
    case '\\':
    case '/': out += c; ++pos_; return;
    case 'b': out += '\b'; ++pos_; return;
    case 'f': out += '\f'; ++pos_; return;
    case 'n': out += '\n'; ++pos_; return;
    case 'r': out += '\r'; ++pos_; return;
    case 't': out += '\t'; ++pos_; return;
    case 'u': break;
    default: {
        const std::string shown = character_at(pos_);
        pos_ += check_utf8(text_, pos_).length;
        throw CreateException(std::format("Bad JSON escape sequence: \\{}.", shown));
    }
    }

    ++pos_;
    char32_t code = read_hex4();
    if (is_low_surrogate(code)) {
        // A low surrogate with no high surrogate before it.
        code = replacement_character;
    } else if (is_high_surrogate(code)) {
        while (true) {
            // Look for "\u" plus at least one more character.
            if (ensure(3) && text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
                pos_ += 2;
                const char32_t next = read_hex4();
                if (is_low_surrogate(next)) {
                    code = 0x10000 + ((code - 0xD800) << 10) + (next - 0xDC00);
                    break;
                }
                // The high surrogate has no low surrogate after it.
                append_utf8(out, replacement_character);
                code = next;
                if (!is_high_surrogate(next)) {
                    break;
                }
            } else {
                code = replacement_character;
                break;
            }
        }
    }
    append_utf8(out, code);
}

char32_t JsonTextReader::read_hex4() {
    // Require one more character after the four digits; a string always has
    // at least its closing quote there.
    if (!ensure(5)) {
        throw CreateException("Unexpected end while parsing Unicode escape sequence.");
    }
    char32_t code = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        const int digit = hex_digit(text_[pos_ + i]);
        if (digit < 0) {
            std::string shown;
            for (std::size_t j = 0, at = pos_; j < 4 && at < text_.size(); ++j) {
                shown += character_at(at);
                at += check_utf8(text_, at).length;
            }
            throw CreateException(std::format("Invalid Unicode escape sequence: \\u{}.", shown));
        }
        code = code * 16 + static_cast<char32_t>(digit);
    }
    pos_ += 4;
    return code;
}

void JsonTextReader::parse_literal(std::string_view literal, JsonToken token, TokenValue value,
                                   std::string_view error) {
    if (!ensure(literal.size())) {
        pos_ = text_.size();
        throw_unexpected_end();
    }
    // In a typed read a bad true or false is reported as an unexpected
    // character; read as a string, they become text.
    const bool typed = read_type_ != read_type::read && token == JsonToken::Boolean;
    const bool as_text = read_type_ == read_type::as_string && token == JsonToken::Boolean;
    for (std::size_t i = 0; i < literal.size(); ++i) {
        if (text_[pos_ + i] != literal[i]) {
            pos_ += i;
            if (typed) {
                throw_unexpected_character(pos_);
            }
            throw CreateException(error);
        }
    }
    pos_ += literal.size();
    if (!at_end() && !is_separator(text_[pos_])) {
        if (typed) {
            throw_unexpected_character(pos_);
        }
        throw CreateException(error);
    }
    if (as_text) {
        SetToken(JsonToken::String, std::string(literal));
    } else {
        SetToken(token, std::move(value));
    }
}

std::optional<std::string> JsonTextReader::ReadAsString() {
    read_type_ = read_type::as_string;
    const read_type_scope scope{read_type_};
    return JsonReader::ReadAsString();
}

std::optional<bool> JsonTextReader::ReadAsBoolean() {
    read_type_ = read_type::as_boolean;
    const read_type_scope scope{read_type_};
    return JsonReader::ReadAsBoolean();
}

std::optional<int> JsonTextReader::ReadAsInt32() {
    read_type_ = read_type::as_int32;
    const read_type_scope scope{read_type_};
    return JsonReader::ReadAsInt32();
}

std::optional<std::int64_t> JsonTextReader::ReadAsInt64() {
    read_type_ = read_type::as_int64;
    const read_type_scope scope{read_type_};
    return JsonReader::ReadAsInt64();
}

std::optional<double> JsonTextReader::ReadAsDouble() {
    read_type_ = read_type::as_double;
    const read_type_scope scope{read_type_};
    return JsonReader::ReadAsDouble();
}

std::optional<std::vector<std::uint8_t>> JsonTextReader::ReadAsBytes() {
    read_type_ = read_type::as_bytes;
    const read_type_scope scope{read_type_};
    return JsonReader::ReadAsBytes();
}

bool JsonTextReader::is_separator(char c) const noexcept {
    switch (c) {
    case '}':
    case ']':
    case ',':
    case ' ':
    case '\t':
    case '\n':
    case '\r': return true;
    default: return false;
    }
}

void JsonTextReader::eat_whitespace() {
    while (!at_end()) {
        switch (text_[pos_]) {
        case ' ':
        case '\t': ++pos_; break;
        case '\n': process_line_feed(); break;
        case '\r': process_carriage_return(); break;
        default: return;
        }
    }
}

void JsonTextReader::process_line_feed() {
    ++pos_;
    ++line_number_;
    line_start_ = pos_;
}

void JsonTextReader::process_carriage_return() {
    ++pos_;
    if (!at_end() && text_[pos_] == '\n') {
        ++pos_;
    }
    ++line_number_;
    line_start_ = pos_;
}

std::string JsonTextReader::character_at(std::size_t pos) const {
    (void)ensure_until(pos + 4); // the longest UTF-8 sequence
    if (pos >= text_.size()) {
        return {};
    }
    const auto byte = static_cast<unsigned char>(text_[pos]);
    if (byte < 0x20 || byte == 0x7F) {
        return std::format("\\u{:04x}", static_cast<unsigned>(byte));
    }
    const auto sequence = check_utf8(text_, pos);
    if (!sequence.valid) {
        // Keep invalid UTF-8 out of the message.
        return std::format("\\x{:02X}", static_cast<unsigned>(byte));
    }
    return std::string(text_.substr(pos, sequence.length));
}

void JsonTextReader::throw_unexpected_character(std::size_t pos) const {
    throw CreateException(
        std::format("Unexpected character encountered while parsing value: {}.", character_at(pos)));
}

void JsonTextReader::throw_unexpected_character_in_typed_read() {
    // A typed read reports the position after the character.
    const std::size_t at = pos_;
    (void)ensure(4); // the longest UTF-8 sequence
    pos_ += check_utf8(text_, pos_).length;
    throw_unexpected_character(at);
}

void JsonTextReader::throw_unexpected_end() const {
    throw CreateException("Unexpected end when reading JSON.");
}

} // namespace reflect_json
