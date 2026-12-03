// The abstract base class of every JSON writer.
#pragma once

#include <reflect_json/core/big_integer.hpp>
#include <reflect_json/core/date_time.hpp>
#include <reflect_json/core/decimal.hpp>
#include <reflect_json/core/detail/json_position.hpp>
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/core/json_token.hpp>

#include <concepts>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace reflect_json {

/// How a writer lays out its output.
enum class Formatting {
    None = 0,     ///< No extra whitespace.
    Indented = 1, ///< Each item on its own line, indented by depth.
};

/// How a writer writes NaN and the infinities.
enum class FloatFormatHandling {
    String = 0,       ///< As strings: `"NaN"`, `"Infinity"`, `"-Infinity"`.
    Symbol = 1,       ///< As bare symbols: `NaN`, `Infinity`, `-Infinity` (not valid JSON).
    DefaultValue = 2, ///< As `0.0`, or as `null` when written from an optional.
};

/// Which characters of a string a writer escapes. Quotes, backslashes and
/// control characters are always escaped.
enum class StringEscapeHandling {
    Default = 0,        ///< Only what must be escaped.
    EscapeNonAscii = 1, ///< Also every non-ASCII character, as `\uXXXX`.
    EscapeHtml = 2,     ///< Also `<`, `>`, `&`, `'` and `"`, as `\uXXXX`.
};

/// What a writer can write next.
enum class WriteState {
    Error = 0,       ///< An error happened; nothing more can be written.
    Closed = 1,      ///< Close() has been called.
    Object = 2,      ///< Inside an object, before a property name.
    Array = 3,       ///< Inside an array.
    Constructor = 4, ///< Inside a constructor.
    Property = 5,    ///< After a property name, before its value.
    Start = 6,       ///< Nothing has been written yet, or a root value is complete.
};

class JsonWriter;

namespace detail {

/// The number of a writer's open containers.
int open_containers(const JsonWriter& writer) noexcept;

} // namespace detail

/// Writes JSON one token at a time, forward only.
///
/// This class checks that the tokens make valid JSON and keeps track of the
/// path and the open containers. Subclasses produce the output: they
/// override the Write* methods, call the base version first, and then write
/// the token; the protected hooks write the separators and indentation the
/// base class asks for. A subclass that overrides the `WriteEnd(JsonToken)`
/// hook should add `using JsonWriter::WriteEnd;` so that the public
/// `WriteEnd()` stays visible.
class JsonWriter {
public:
    JsonWriter() = default;
    JsonWriter(const JsonWriter&) = default;
    JsonWriter(JsonWriter&&) noexcept = default;
    JsonWriter& operator=(const JsonWriter&) = default;
    JsonWriter& operator=(JsonWriter&&) noexcept = default;
    virtual ~JsonWriter() = default;

    /// Writes any buffered output.
    virtual void Flush() = 0;

    /// Ends the open containers if AutoCompleteOnClose() is set, then
    /// changes the state to Closed; writing anything after that throws.
    virtual void Close();

    /// Starts an object.
    virtual void WriteStartObject();
    /// Ends the innermost open object, ending any containers inside it first.
    virtual void WriteEndObject();
    /// Starts an array.
    virtual void WriteStartArray();
    /// Ends the innermost open array, ending any containers inside it first.
    virtual void WriteEndArray();
    /// Starts a constructor call, `new Name(`.
    virtual void WriteStartConstructor(std::string_view name);
    /// Ends the innermost open constructor.
    virtual void WriteEndConstructor();
    /// Writes a property name inside an object.
    virtual void WritePropertyName(std::string_view name);
    /// Ends the innermost open container.
    virtual void WriteEnd();
    /// Writes a null value.
    virtual void WriteNull();
    /// Writes an undefined value.
    virtual void WriteUndefined();

    /// Writes a comment, `/*text*/`. Comments don't count as values, so no
    /// separator is written before them.
    virtual void WriteComment(std::optional<std::string_view> text);

    /// Writes `json` as it is, without changing the writer's state.
    virtual void WriteRaw(std::string_view json);

    /// Writes `json` as it is, in place of a value: the state changes as if
    /// a value had been written.
    virtual void WriteRawValue(std::string_view json);

    /// Writes whitespace as it is. Throws JsonWriterException if `ws` has
    /// anything but spaces, tabs, carriage returns and line feeds.
    virtual void WriteWhitespace(std::string_view ws);

    /// Writes a boolean value.
    virtual void WriteValue(bool value);
    /// Writes a single character as a string value.
    virtual void WriteValue(char value);
    /// Writes a signed integer value. Narrower signed types come here too.
    virtual void WriteValue(std::int64_t value);
    /// Writes an unsigned integer value. Narrower unsigned types come here too.
    virtual void WriteValue(std::uint64_t value);
    /// Writes a float value.
    virtual void WriteValue(float value);
    /// Writes a double value.
    virtual void WriteValue(double value);
    /// Writes a string value.
    virtual void WriteValue(std::string_view value);
    /// Writes an integer of any size.
    virtual void WriteValue(const BigInteger& value);
    /// Writes a date and time, as a string in JSON text; see DateFormatHandling().
    virtual void WriteValue(const DateTime& value);
    /// Writes an exact decimal, with a decimal point: 1 as `1.0`.
    virtual void WriteValue(const Decimal& value);
    /// Writes bytes, as base64 in JSON text.
    virtual void WriteValue(std::span<const std::uint8_t> value);

    /// Writes a C string value, or null for a null pointer.
    void WriteValue(const char* value) {
        if (value == nullptr) {
            WriteNull();
        } else {
            WriteValue(std::string_view(value));
        }
    }

    /// Writes an integer of any other width through the 64-bit overloads.
    template <std::integral T>
        requires(!std::same_as<T, bool> && !std::same_as<T, char> && !std::same_as<T, std::int64_t> &&
                 !std::same_as<T, std::uint64_t>)
    void WriteValue(T value) {
        if constexpr (std::is_signed_v<T>) {
            WriteValue(static_cast<std::int64_t>(value));
        } else {
            WriteValue(static_cast<std::uint64_t>(value));
        }
    }

    /// Writes the value, or null when there is none. For a NaN or infinity
    /// with FloatFormatHandling::DefaultValue, a text writer writes null.
    virtual void WriteValue(std::optional<double> value);
    /// As the std::optional<double> overload, for a float.
    virtual void WriteValue(std::optional<float> value);

    /// Writes the value, or null when there is none.
    template <typename T>
    void WriteValue(const std::optional<T>& value) {
        if (value) {
            WriteValue(*value);
        } else {
            WriteNull();
        }
    }

    /// Writes a token with its value, as a reader reports it: a string for
    /// a property name, constructor name, comment or raw JSON; a number for
    /// Integer and Float; and so on. An empty value writes null for String,
    /// and nothing extra for tokens that have no value. A value that doesn't
    /// fit the token throws std::invalid_argument.
    void WriteToken(JsonToken token, const TokenValue& value);

    /// Writes the reader's current token. With `writeChildren`, a start
    /// token is written with everything up to its end, and the reader is
    /// left on that end token. A reader before its first token is copied to
    /// its end. Throws JsonWriterException if the reader ends inside the
    /// token being copied.
    void WriteToken(JsonReader& reader, bool writeChildren = true);

    /// What can be written next.
    [[nodiscard]] reflect_json::WriteState WriteState() const noexcept;

    /// The path of the token being written, such as `a.b[2]`.
    [[nodiscard]] std::string Path() const;

    /// The path of the container being written, without the property or
    /// index inside it: `a.b` while writing `a.b[2]`. Empty outside any
    /// container and inside the outermost one.
    [[nodiscard]] std::string ContainerPath() const;

    /// How the output is laid out. The default is Formatting::None.
    [[nodiscard]] reflect_json::Formatting Formatting() const noexcept { return formatting_; }
    void Formatting(reflect_json::Formatting value) noexcept { formatting_ = value; }

    /// How NaN and the infinities are written. The default is
    /// FloatFormatHandling::String.
    [[nodiscard]] reflect_json::FloatFormatHandling FloatFormatHandling() const noexcept {
        return float_format_handling_;
    }
    void FloatFormatHandling(reflect_json::FloatFormatHandling value) noexcept { float_format_handling_ = value; }

    /// How dates are written. The default is
    /// DateFormatHandling::IsoDateFormat.
    [[nodiscard]] reflect_json::DateFormatHandling DateFormatHandling() const noexcept {
        return date_format_handling_;
    }
    void DateFormatHandling(reflect_json::DateFormatHandling value) noexcept { date_format_handling_ = value; }

    /// The pattern dates are written by, which wins over
    /// DateFormatHandling(); see DateTime::ToString(). Empty, the default,
    /// for none.
    [[nodiscard]] const std::string& DateFormatString() const noexcept { return date_format_string_; }
    void DateFormatString(std::string value) noexcept { date_format_string_ = std::move(value); }

    /// What dates are converted to before they are written. The default is
    /// DateTimeZoneHandling::RoundtripKind: they stay as they are.
    [[nodiscard]] reflect_json::DateTimeZoneHandling DateTimeZoneHandling() const noexcept {
        return date_time_zone_handling_;
    }
    void DateTimeZoneHandling(reflect_json::DateTimeZoneHandling value) noexcept { date_time_zone_handling_ = value; }

    /// Which characters of strings are escaped. The default is
    /// StringEscapeHandling::Default.
    [[nodiscard]] reflect_json::StringEscapeHandling StringEscapeHandling() const noexcept {
        return string_escape_handling_;
    }
    void StringEscapeHandling(reflect_json::StringEscapeHandling value) noexcept { string_escape_handling_ = value; }

    /// Whether Close() ends the open containers. The default is true.
    [[nodiscard]] bool AutoCompleteOnClose() const noexcept { return auto_complete_on_close_; }
    void AutoCompleteOnClose(bool value) noexcept { auto_complete_on_close_ = value; }

protected:
    /// The number of open containers.
    [[nodiscard]] int Top() const noexcept;

    /// Writes the end of a container: EndObject, EndArray or EndConstructor.
    virtual void WriteEnd(JsonToken token);
    /// Writes a line break and indentation before a token (Indented only).
    virtual void WriteIndent();
    /// Writes the separator between items, a comma in JSON text.
    virtual void WriteValueDelimiter();
    /// Writes the space after a property name (Indented only).
    virtual void WriteIndentSpace();

    /// Updates the state for a value about to be written; subclasses call
    /// it from their own value-writing methods.
    void InternalWriteValue(JsonToken token);

private:
    friend int detail::open_containers(const JsonWriter& writer) noexcept;

    enum class state { start, property, object_start, object, array_start, array, constructor_start, constructor,
                       closed };

    void internal_write_start(JsonToken token, detail::container_type container);
    void internal_write_end(detail::container_type container);
    void auto_complete(JsonToken token_being_written);
    void auto_complete_close(detail::container_type container);
    [[nodiscard]] int levels_to_complete(detail::container_type container) const;
    void write_end(detail::container_type container);
    void update_current_state() noexcept;
    void update_scope_with_finished_value() noexcept;
    void push(detail::container_type container);
    detail::container_type pop();
    [[nodiscard]] JsonWriterException create_exception(std::string_view message) const;
    [[nodiscard]] static std::string_view state_name(state s) noexcept;

    std::vector<detail::json_position> stack_;
    detail::json_position current_position_;
    state current_state_ = state::start;
    reflect_json::Formatting formatting_ = reflect_json::Formatting::None;
    reflect_json::DateFormatHandling date_format_handling_ = reflect_json::DateFormatHandling::IsoDateFormat;
    std::string date_format_string_;
    reflect_json::DateTimeZoneHandling date_time_zone_handling_ = reflect_json::DateTimeZoneHandling::RoundtripKind;
    reflect_json::FloatFormatHandling float_format_handling_ = reflect_json::FloatFormatHandling::String;
    reflect_json::StringEscapeHandling string_escape_handling_ = reflect_json::StringEscapeHandling::Default;
    bool auto_complete_on_close_ = true;
};

inline int detail::open_containers(const JsonWriter& writer) noexcept { return writer.Top(); }

} // namespace reflect_json
