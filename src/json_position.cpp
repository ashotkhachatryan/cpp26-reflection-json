#include <reflect_json/core/detail/json_position.hpp>

#include <array>
#include <format>

namespace reflect_json::detail {

namespace {

// UTF-8 encodings of the line separators Newtonsoft treats as special:
// U+0085 NEXT LINE, U+2028 LINE SEPARATOR, U+2029 PARAGRAPH SEPARATOR.
constexpr std::string_view next_line = "\xC2\x85";
constexpr std::string_view line_separator = "\xE2\x80\xA8";
constexpr std::string_view paragraph_separator = "\xE2\x80\xA9";

// Newtonsoft writes a property name in the ['name'] form when it contains
// any of these characters.
bool needs_brackets(std::string_view name) {
    return name.find_first_of(".' /\"[]()\t\n\r\f\b\\") != std::string_view::npos ||
           name.find(next_line) != std::string_view::npos ||
           name.find(line_separator) != std::string_view::npos ||
           name.find(paragraph_separator) != std::string_view::npos;
}

// Escapes a name for a single-quoted JavaScript string.
void append_escaped(std::string& out, std::string_view name) {
    for (std::size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        const auto rest = name.substr(i);
        switch (c) {
        case '\'': out += "\\'"; continue;
        case '\\': out += "\\\\"; continue;
        case '\t': out += "\\t"; continue;
        case '\n': out += "\\n"; continue;
        case '\r': out += "\\r"; continue;
        case '\f': out += "\\f"; continue;
        case '\b': out += "\\b"; continue;
        default: break;
        }
        if (static_cast<unsigned char>(c) < 0x20) {
            std::format_to(std::back_inserter(out), "\\u{:04x}", static_cast<unsigned>(c));
        } else if (rest.starts_with(next_line)) {
            out += "\\u0085";
            i += next_line.size() - 1;
        } else if (rest.starts_with(line_separator)) {
            out += "\\u2028";
            i += line_separator.size() - 1;
        } else if (rest.starts_with(paragraph_separator)) {
            out += "\\u2029";
            i += paragraph_separator.size() - 1;
        } else {
            out += c;
        }
    }
}

} // namespace

std::string_view to_string(container_type type) noexcept {
    switch (type) {
    case container_type::none: return "None";
    case container_type::object: return "Object";
    case container_type::array: return "Array";
    case container_type::constructor: return "Constructor";
    }
    return "None";
}

void json_position::write_to(std::string& path) const {
    switch (type) {
    case container_type::object:
        if (needs_brackets(property_name)) {
            path += "['";
            append_escaped(path, property_name);
            path += "']";
        } else {
            if (!path.empty()) {
                path += '.';
            }
            path += property_name;
        }
        break;
    case container_type::array:
    case container_type::constructor:
        std::format_to(std::back_inserter(path), "[{}]", position);
        break;
    case container_type::none: break;
    }
}

std::string build_path(std::span<const json_position> positions, const json_position* current) {
    std::string path;
    for (const auto& position : positions) {
        position.write_to(path);
    }
    if (current != nullptr) {
        current->write_to(path);
    }
    return path;
}

} // namespace reflect_json::detail
