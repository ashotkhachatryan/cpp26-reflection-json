// The exceptions thrown by reflect_json. Every error is a JsonException
// (decision D4); the reader, writer and serializer each throw a subclass that
// says where in the JSON the error happened.
#pragma once

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace reflect_json {

namespace detail {

/// A 1-based line number and position in the JSON text.
struct LineInfo {
    int LineNumber = 0;
    int LinePosition = 0;
};

/// Builds an error message the way Newtonsoft.Json does:
/// `"<message>. Path '<path>', line <l>, position <p>."`.
///
/// The message is trimmed and gets a full stop if it lacks one. When it ends
/// with a newline it is kept as it is and the path follows on the next line.
/// The line and position part is left out when `line` is empty.
std::string format_message(std::string_view message, std::string_view path,
                           std::optional<LineInfo> line);

} // namespace detail

/// The base class of every exception reflect_json throws.
///
/// To wrap another exception, throw with `std::throw_with_nested` and read it
/// back with `std::rethrow_if_nested` (Newtonsoft's InnerException).
class JsonException : public std::runtime_error {
public:
    /// Creates an exception with the message exactly as given.
    explicit JsonException(const std::string& message);

    /// The error message; the same text as `what()`.
    [[nodiscard]] std::string_view Message() const noexcept;
};

/// Thrown when the JSON text can't be read: invalid syntax, an unexpected
/// token, or a value that can't be converted to the requested type.
class JsonReaderException : public JsonException {
public:
    /// Creates an exception with the message exactly as given, an empty path
    /// and no line information.
    explicit JsonReaderException(const std::string& message);

    /// Creates an exception with the message exactly as given and the
    /// position of the error.
    JsonReaderException(const std::string& message, std::string path, int lineNumber,
                        int linePosition);

    /// Creates an exception whose message ends with the path and, if known,
    /// the line and position (see `detail::format_message`).
    [[nodiscard]] static JsonReaderException Create(std::string_view message, std::string_view path,
                                                    std::optional<detail::LineInfo> line);

    /// The path to the JSON value where the error happened, e.g. `items[2].name`.
    [[nodiscard]] const std::string& Path() const noexcept;

    /// The 1-based line of the error, or 0 if unknown.
    [[nodiscard]] int LineNumber() const noexcept;

    /// The 1-based position on the line of the error, or 0 if unknown.
    [[nodiscard]] int LinePosition() const noexcept;

private:
    std::string path_;
    int line_number_ = 0;
    int line_position_ = 0;
};

/// Thrown when a write would produce invalid JSON, such as a property name
/// inside an array.
class JsonWriterException : public JsonException {
public:
    /// Creates an exception with the message exactly as given and an empty path.
    explicit JsonWriterException(const std::string& message);

    /// Creates an exception with the message exactly as given and the path
    /// of the container being written.
    JsonWriterException(const std::string& message, std::string path);

    /// Creates an exception whose message ends with the path (see
    /// `detail::format_message`). Writers have no line information.
    [[nodiscard]] static JsonWriterException Create(std::string_view message, std::string_view path);

    /// The path of the container being written when the error happened.
    [[nodiscard]] const std::string& Path() const noexcept;

private:
    std::string path_;
};

/// Thrown when a value can't be serialized or deserialized: a required
/// property is missing, a type doesn't match, and similar errors.
class JsonSerializationException : public JsonException {
public:
    /// Creates an exception with the message exactly as given, an empty path
    /// and no line information.
    explicit JsonSerializationException(const std::string& message);

    /// Creates an exception with the message exactly as given and the
    /// position of the error.
    JsonSerializationException(const std::string& message, std::string path, int lineNumber,
                               int linePosition);

    /// Creates an exception whose message ends with the path and, if known,
    /// the line and position (see `detail::format_message`).
    [[nodiscard]] static JsonSerializationException Create(std::string_view message,
                                                           std::string_view path,
                                                           std::optional<detail::LineInfo> line);

    /// The path to the JSON value where the error happened.
    [[nodiscard]] const std::string& Path() const noexcept;

    /// The 1-based line of the error, or 0 if unknown.
    [[nodiscard]] int LineNumber() const noexcept;

    /// The 1-based position on the line of the error, or 0 if unknown.
    [[nodiscard]] int LinePosition() const noexcept;

private:
    std::string path_;
    int line_number_ = 0;
    int line_position_ = 0;
};

} // namespace reflect_json
