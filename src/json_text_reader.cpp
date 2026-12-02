#include <reflect_json/core/json_text_reader.hpp>

#include <format>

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

// The length of the UTF-8 sequence that starts with `lead`, or 1 if invalid.
std::size_t utf8_length(unsigned char lead) noexcept {
    if (lead >= 0xF0 && lead < 0xF8) return 4;
    if (lead >= 0xE0) return lead < 0xF0 ? 3 : 1;
    if (lead >= 0xC0) return 2;
    return 1;
}

} // namespace

bool JsonTextReader::Read() {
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
        case 't': parse_literal("true", JsonToken::Boolean, true, "Error parsing boolean value."); return true;
        case 'f': parse_literal("false", JsonToken::Boolean, false, "Error parsing boolean value."); return true;
        case 'n':
            if (pos_ + 1 >= text_.size()) {
                ++pos_;
                throw_unexpected_end();
            }
            if (text_[pos_ + 1] != 'u') {
                throw_unexpected_character(pos_);
            }
            parse_literal("null", JsonToken::Null, {}, "Error parsing null value.");
            return true;
        case '{':
            ++pos_;
            SetToken(JsonToken::StartObject);
            return true;
        case '[':
            ++pos_;
            SetToken(JsonToken::StartArray);
            return true;
        case ']':
            // Strict: only an empty array may end where a value is expected.
            if (CurrentState() != State::ArrayStart) {
                throw_unexpected_character(pos_);
            }
            ++pos_;
            SetToken(JsonToken::EndArray);
            return true;
        case ' ':
        case '\t': ++pos_; break;
        case '\n': process_line_feed(); break;
        case '\r': process_carriage_return(); break;
        default: throw_unexpected_character(pos_);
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

std::string JsonTextReader::read_string(char quote) {
    const std::size_t start = pos_;
    while (true) {
        if (at_end()) {
            throw CreateException(std::format("Unterminated string. Expected delimiter: {}.", quote));
        }
        const char c = text_[pos_];
        if (c == quote) {
            std::string value(text_.substr(start, pos_ - start));
            ++pos_;
            return value;
        }
        if (c == '\\') {
            // Escape sequences are read from M1.3 on.
            throw CreateException(std::format("Bad JSON escape sequence: \\{}.",
                                              pos_ + 1 < text_.size() ? character_at(pos_ + 1) : ""));
        }
        if (static_cast<unsigned char>(c) < 0x20) {
            throw CreateException(std::format("Invalid control character in string: U+{:04X}.",
                                              static_cast<unsigned>(c)));
        }
        ++pos_;
    }
}

void JsonTextReader::parse_literal(std::string_view literal, JsonToken token, TokenValue value,
                                   std::string_view error) {
    if (text_.size() - pos_ < literal.size()) {
        pos_ = text_.size();
        throw_unexpected_end();
    }
    for (std::size_t i = 0; i < literal.size(); ++i) {
        if (text_[pos_ + i] != literal[i]) {
            pos_ += i;
            throw CreateException(error);
        }
    }
    pos_ += literal.size();
    if (!at_end() && !is_separator(text_[pos_])) {
        throw CreateException(error);
    }
    SetToken(token, std::move(value));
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
    if (pos >= text_.size()) {
        return {};
    }
    const auto byte = static_cast<unsigned char>(text_[pos]);
    if (byte < 0x20 || byte == 0x7F) {
        return std::format("\\u{:04x}", static_cast<unsigned>(byte));
    }
    return std::string(text_.substr(pos, utf8_length(byte)));
}

void JsonTextReader::throw_unexpected_character(std::size_t pos) const {
    throw CreateException(
        std::format("Unexpected character encountered while parsing value: {}.", character_at(pos)));
}

void JsonTextReader::throw_unexpected_end() const {
    throw CreateException("Unexpected end when reading JSON.");
}

} // namespace reflect_json
