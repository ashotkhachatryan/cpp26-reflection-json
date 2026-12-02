#include <reflect_json/core/exceptions.hpp>

#include <format>
#include <utility>

namespace reflect_json {

namespace detail {

std::string format_message(std::string_view message, std::string_view path,
                           std::optional<LineInfo> line) {
    std::string result;
    if (message.ends_with('\n')) {
        result = message;
    } else {
        constexpr std::string_view whitespace = " \t\n\r\f\v";
        const auto first = message.find_first_not_of(whitespace);
        if (first != std::string_view::npos) {
            message = message.substr(first, message.find_last_not_of(whitespace) - first + 1);
        } else {
            message = {};
        }
        result = message;
        if (!result.ends_with('.')) {
            result += '.';
        }
        result += ' ';
    }

    std::format_to(std::back_inserter(result), "Path '{}'", path);
    if (line) {
        std::format_to(std::back_inserter(result), ", line {}, position {}", line->LineNumber,
                       line->LinePosition);
    }
    result += '.';
    return result;
}

} // namespace detail

JsonException::JsonException(const std::string& message) : std::runtime_error(message) {}

std::string_view JsonException::Message() const noexcept { return what(); }

JsonReaderException::JsonReaderException(const std::string& message) : JsonException(message) {}

JsonReaderException::JsonReaderException(const std::string& message, std::string path,
                                         int lineNumber, int linePosition)
    : JsonException(message), path_(std::move(path)), line_number_(lineNumber),
      line_position_(linePosition) {}

JsonReaderException JsonReaderException::Create(std::string_view message, std::string_view path,
                                                std::optional<detail::LineInfo> line) {
    const auto info = line.value_or(detail::LineInfo{});
    return {detail::format_message(message, path, line), std::string(path), info.LineNumber,
            info.LinePosition};
}

const std::string& JsonReaderException::Path() const noexcept { return path_; }
int JsonReaderException::LineNumber() const noexcept { return line_number_; }
int JsonReaderException::LinePosition() const noexcept { return line_position_; }

JsonWriterException::JsonWriterException(const std::string& message) : JsonException(message) {}

JsonWriterException::JsonWriterException(const std::string& message, std::string path)
    : JsonException(message), path_(std::move(path)) {}

JsonWriterException JsonWriterException::Create(std::string_view message, std::string_view path) {
    return {detail::format_message(message, path, std::nullopt), std::string(path)};
}

const std::string& JsonWriterException::Path() const noexcept { return path_; }

JsonSerializationException::JsonSerializationException(const std::string& message)
    : JsonException(message) {}

JsonSerializationException::JsonSerializationException(const std::string& message,
                                                       std::string path, int lineNumber,
                                                       int linePosition)
    : JsonException(message), path_(std::move(path)), line_number_(lineNumber),
      line_position_(linePosition) {}

JsonSerializationException JsonSerializationException::Create(
    std::string_view message, std::string_view path, std::optional<detail::LineInfo> line) {
    const auto info = line.value_or(detail::LineInfo{});
    return {detail::format_message(message, path, line), std::string(path), info.LineNumber,
            info.LinePosition};
}

const std::string& JsonSerializationException::Path() const noexcept { return path_; }
int JsonSerializationException::LineNumber() const noexcept { return line_number_; }
int JsonSerializationException::LinePosition() const noexcept { return line_position_; }

} // namespace reflect_json
