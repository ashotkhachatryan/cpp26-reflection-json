#include <reflect_json/core/json_reader.hpp>

#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <type_traits>
#include <stdexcept>

namespace reflect_json {

using detail::container_type;

namespace {

container_type container_for_end_token(JsonToken token) noexcept {
    switch (token) {
    case JsonToken::EndObject: return container_type::object;
    case JsonToken::EndArray: return container_type::array;
    default: return container_type::constructor;
    }
}

} // namespace

void JsonReader::Close() {
    current_state_ = State::Closed;
    token_type_ = JsonToken::None;
    value_ = std::monostate{};
}

void JsonReader::Skip() {
    if (token_type_ == JsonToken::PropertyName) {
        Read();
    }
    if (detail::is_start_token(token_type_)) {
        const int depth = Depth();
        while (Read() && depth < Depth()) {
        }
    }
}

namespace {

// The text of a primitive value, or nothing for other values.
std::optional<std::string> primitive_text(const TokenValue& value) {
    return std::visit(
        []<typename V>(const V& v) -> std::optional<std::string> {
            if constexpr (std::is_same_v<V, std::string>) {
                return v;
            } else if constexpr (std::is_same_v<V, bool>) {
                return v ? "true" : "false";
            } else if constexpr (std::is_same_v<V, std::int64_t> || std::is_same_v<V, std::uint64_t>) {
                return std::to_string(v);
            } else if constexpr (std::is_same_v<V, BigInteger>) {
                return v.ToString();
            } else if constexpr (std::is_same_v<V, double>) {
                if (std::isnan(v)) {
                    return "NaN";
                }
                if (std::isinf(v)) {
                    return v > 0 ? "Infinity" : "-Infinity";
                }
                return std::format("{}", v);
            } else {
                return std::nullopt;
            }
        },
        value);
}

} // namespace

JsonToken JsonReader::ReadContentToken() {
    do {
        if (!Read()) {
            SetToken(JsonToken::None);
            return JsonToken::None;
        }
    } while (token_type_ == JsonToken::Comment);
    return token_type_;
}

std::optional<std::string> JsonReader::ReadAsString() {
    const JsonToken token = ReadContentToken();
    switch (token) {
    case JsonToken::None:
    case JsonToken::Null:
    case JsonToken::EndArray: return std::nullopt;
    case JsonToken::String: return std::get<std::string>(value_);
    default: break;
    }
    if (detail::is_primitive_token(token)) {
        if (auto text = primitive_text(value_)) {
            SetToken(JsonToken::String, *text, false);
            return text;
        }
    }
    throw CreateException(std::format("Error reading string. Unexpected token: {}.", token));
}

const std::type_info& JsonReader::ValueType() const noexcept {
    return std::visit(
        []<typename V>(const V&) -> const std::type_info& {
            if constexpr (std::is_same_v<V, std::monostate>) {
                return typeid(void);
            } else {
                return typeid(V);
            }
        },
        value_);
}

int JsonReader::Depth() const noexcept {
    const auto depth = static_cast<int>(stack_.size());
    if (detail::is_start_token(token_type_) || current_position_.type == container_type::none) {
        return depth;
    }
    return depth + 1;
}

std::string JsonReader::Path() const {
    if (current_position_.type == container_type::none) {
        return {};
    }
    // Right after a container starts, the path is the container's own path.
    const bool inside_container = current_state_ != State::ArrayStart &&
                                  current_state_ != State::ConstructorStart &&
                                  current_state_ != State::ObjectStart;
    return detail::build_path(stack_, inside_container ? &current_position_ : nullptr);
}

void JsonReader::MaxDepth(std::optional<int> value) {
    if (value && *value <= 0) {
        throw std::invalid_argument("Value must be positive.");
    }
    max_depth_ = value;
}

JsonReaderException JsonReader::CreateException(std::string_view message) const {
    std::optional<detail::LineInfo> line;
    if (HasLineInfo()) {
        line = detail::LineInfo{LineNumber(), LinePosition()};
    }
    return JsonReaderException::Create(message, Path(), line);
}

void JsonReader::SetToken(JsonToken newToken, TokenValue value, bool updateIndex) {
    token_type_ = newToken;
    value_ = std::move(value);

    switch (newToken) {
    case JsonToken::StartObject:
        current_state_ = State::ObjectStart;
        push(container_type::object);
        break;
    case JsonToken::StartArray:
        current_state_ = State::ArrayStart;
        push(container_type::array);
        break;
    case JsonToken::StartConstructor:
        current_state_ = State::ConstructorStart;
        push(container_type::constructor);
        break;
    case JsonToken::EndObject:
    case JsonToken::EndArray:
    case JsonToken::EndConstructor:
        validate_end(newToken);
        break;
    case JsonToken::PropertyName:
        current_state_ = State::Property;
        current_position_.property_name = std::get<std::string>(value_);
        break;
    case JsonToken::Undefined:
    case JsonToken::Integer:
    case JsonToken::Float:
    case JsonToken::Boolean:
    case JsonToken::Null:
    case JsonToken::Date:
    case JsonToken::String:
    case JsonToken::Raw:
    case JsonToken::Bytes:
        set_post_value_state(updateIndex);
        break;
    case JsonToken::None:
    case JsonToken::Comment:
        break;
    }
}

void JsonReader::SetStateBasedOnCurrent() noexcept {
    switch (current_position_.type) {
    case container_type::object: current_state_ = State::Object; break;
    case container_type::array: current_state_ = State::Array; break;
    case container_type::constructor: current_state_ = State::Constructor; break;
    case container_type::none: set_finished(); break;
    }
}

void JsonReader::push(container_type type) {
    update_scope_with_finished_value();

    if (current_position_.type == container_type::none) {
        current_position_ = detail::json_position(type);
        return;
    }

    stack_.push_back(std::move(current_position_));
    current_position_ = detail::json_position(type);

    // The check runs after the token is set, so the reader stays usable, and
    // only once until the depth drops back within the limit.
    if (max_depth_ && Depth() + 1 > *max_depth_ && !has_exceeded_max_depth_) {
        has_exceeded_max_depth_ = true;
        throw CreateException(
            std::format("The reader's MaxDepth of {} has been exceeded.", *max_depth_));
    }
}

container_type JsonReader::pop() {
    const container_type old_type = current_position_.type;
    if (!stack_.empty()) {
        current_position_ = std::move(stack_.back());
        stack_.pop_back();
    } else {
        current_position_ = detail::json_position();
    }

    if (max_depth_ && Depth() <= *max_depth_) {
        has_exceeded_max_depth_ = false;
    }
    return old_type;
}

void JsonReader::validate_end(JsonToken endToken) {
    const container_type current = pop();
    if (container_for_end_token(endToken) != current) {
        throw CreateException(std::format("JsonToken {} is not valid for closing JsonType {}.",
                                          endToken, detail::to_string(current)));
    }

    if (current_position_.type != container_type::none || support_multiple_content_) {
        current_state_ = State::PostValue;
    } else {
        set_finished();
    }
}

void JsonReader::set_post_value_state(bool updateIndex) {
    if (current_position_.type != container_type::none || support_multiple_content_) {
        current_state_ = State::PostValue;
    } else {
        set_finished();
    }
    if (updateIndex) {
        update_scope_with_finished_value();
    }
}

void JsonReader::update_scope_with_finished_value() noexcept {
    if (current_position_.has_index()) {
        ++current_position_.position;
    }
}

void JsonReader::set_finished() noexcept {
    current_state_ = support_multiple_content_ ? State::Start : State::Finished;
}

} // namespace reflect_json
