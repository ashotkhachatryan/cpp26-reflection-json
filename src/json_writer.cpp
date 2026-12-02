#include <reflect_json/core/json_writer.hpp>

#include <format>

namespace reflect_json {

using detail::container_type;

namespace {

JsonToken close_token(container_type type) noexcept {
    switch (type) {
    case container_type::object: return JsonToken::EndObject;
    case container_type::array: return JsonToken::EndArray;
    default: return JsonToken::EndConstructor;
    }
}

} // namespace

void JsonWriter::Close() {
    if (auto_complete_on_close_) {
        while (Top() > 0) {
            WriteEnd();
        }
    }
    current_state_ = state::closed;
}

void JsonWriter::WriteStartObject() { internal_write_start(JsonToken::StartObject, container_type::object); }
void JsonWriter::WriteEndObject() { internal_write_end(container_type::object); }
void JsonWriter::WriteStartArray() { internal_write_start(JsonToken::StartArray, container_type::array); }
void JsonWriter::WriteEndArray() { internal_write_end(container_type::array); }

void JsonWriter::WriteStartConstructor(std::string_view) {
    internal_write_start(JsonToken::StartConstructor, container_type::constructor);
}

void JsonWriter::WriteEndConstructor() { internal_write_end(container_type::constructor); }

void JsonWriter::WritePropertyName(std::string_view name) {
    current_position_.property_name = name;
    auto_complete(JsonToken::PropertyName);
}

void JsonWriter::WriteEnd() { write_end(current_position_.type); }
void JsonWriter::WriteNull() { InternalWriteValue(JsonToken::Null); }
void JsonWriter::WriteUndefined() { InternalWriteValue(JsonToken::Undefined); }
void JsonWriter::WriteComment(std::optional<std::string_view>) { auto_complete(JsonToken::Comment); }
void JsonWriter::WriteRaw(std::string_view) {}

void JsonWriter::WriteRawValue(std::string_view json) {
    // The state changes as for a value; Undefined stands for any value.
    InternalWriteValue(JsonToken::Undefined);
    WriteRaw(json);
}

WriteState JsonWriter::WriteState() const noexcept {
    switch (current_state_) {
    case state::closed: return WriteState::Closed;
    case state::object:
    case state::object_start: return WriteState::Object;
    case state::array:
    case state::array_start: return WriteState::Array;
    case state::constructor:
    case state::constructor_start: return WriteState::Constructor;
    case state::property: return WriteState::Property;
    case state::start: break;
    }
    return WriteState::Start;
}

std::string JsonWriter::Path() const {
    if (current_position_.type == container_type::none) {
        return {};
    }
    // Before the first item of a container the path names the container.
    const bool inside_container = current_state_ != state::array_start &&
                                  current_state_ != state::constructor_start &&
                                  current_state_ != state::object_start;
    return detail::build_path(stack_, inside_container ? &current_position_ : nullptr);
}

int JsonWriter::Top() const noexcept {
    const int depth = static_cast<int>(stack_.size());
    return current_position_.type != container_type::none ? depth + 1 : depth;
}

void JsonWriter::WriteEnd(JsonToken) {}
void JsonWriter::WriteIndent() {}
void JsonWriter::WriteValueDelimiter() {}
void JsonWriter::WriteIndentSpace() {}

void JsonWriter::InternalWriteValue(JsonToken token) {
    update_scope_with_finished_value();
    auto_complete(token);
}

void JsonWriter::internal_write_start(JsonToken token, container_type container) {
    update_scope_with_finished_value();
    auto_complete(token);
    push(container);
}

void JsonWriter::internal_write_end(container_type container) { auto_complete_close(container); }

void JsonWriter::auto_complete(JsonToken token) {
    // The state after writing `token`, or nothing if it can't follow here.
    const state current = current_state_;
    std::optional<state> next;
    const bool can_start_value = current == state::start || current == state::property ||
                                 current == state::array_start || current == state::array ||
                                 current == state::constructor_start || current == state::constructor;
    switch (token) {
    case JsonToken::StartObject:
        if (can_start_value) next = state::object_start;
        break;
    case JsonToken::StartArray:
        if (can_start_value) next = state::array_start;
        break;
    case JsonToken::StartConstructor:
        if (can_start_value) next = state::constructor_start;
        break;
    case JsonToken::PropertyName:
        if (current == state::start || current == state::object_start || current == state::object) {
            next = state::property;
        }
        break;
    case JsonToken::Comment:
        if (current == state::constructor_start) {
            next = state::constructor;
        } else if (current != state::closed) {
            next = current;
        }
        break;
    case JsonToken::Integer:
    case JsonToken::Float:
    case JsonToken::String:
    case JsonToken::Boolean:
    case JsonToken::Null:
    case JsonToken::Undefined:
    case JsonToken::Date:
    case JsonToken::Bytes:
        switch (current) {
        case state::start: next = state::start; break;
        case state::property: next = state::object; break;
        case state::array_start:
        case state::array: next = state::array; break;
        case state::constructor_start:
        case state::constructor: next = state::constructor; break;
        default: break;
        }
        break;
    default: break;
    }
    if (!next) {
        throw create_exception(std::format("Token {} in state {} would result in an invalid JSON object.", token,
                                           state_name(current)));
    }

    if ((current == state::object || current == state::array || current == state::constructor) &&
        token != JsonToken::Comment) {
        WriteValueDelimiter();
    }
    if (formatting_ == reflect_json::Formatting::Indented) {
        if (current == state::property) {
            WriteIndentSpace();
        }
        // A property name at the very start is not indented.
        if (current == state::array || current == state::array_start || current == state::constructor ||
            current == state::constructor_start || (token == JsonToken::PropertyName && current != state::start)) {
            WriteIndent();
        }
    }
    current_state_ = *next;
}

void JsonWriter::auto_complete_close(container_type container) {
    const int levels = levels_to_complete(container);
    for (int i = 0; i < levels; ++i) {
        const JsonToken token = close_token(pop());
        if (current_state_ == state::property) {
            WriteNull();
        }
        if (formatting_ == reflect_json::Formatting::Indented && current_state_ != state::object_start &&
            current_state_ != state::array_start) {
            WriteIndent();
        }
        WriteEnd(token);
        update_current_state();
    }
}

int JsonWriter::levels_to_complete(container_type container) const {
    if (current_position_.type == container) {
        return 1;
    }
    // Otherwise the search starts at the outermost container.
    const int top = Top() - 2;
    for (int i = top; i >= 0; --i) {
        const int level = top - i;
        if (stack_[static_cast<std::size_t>(level)].type == container) {
            return i + 2;
        }
    }
    throw create_exception("No token to close.");
}

void JsonWriter::write_end(container_type container) {
    switch (container) {
    case container_type::object: WriteEndObject(); break;
    case container_type::array: WriteEndArray(); break;
    case container_type::constructor: WriteEndConstructor(); break;
    case container_type::none:
        throw create_exception(std::format("Unexpected type when writing end: {}.", detail::to_string(container)));
    }
}

void JsonWriter::update_current_state() noexcept {
    switch (current_position_.type) {
    case container_type::object: current_state_ = state::object; break;
    // After a nested container ends inside a constructor the state is array.
    case container_type::array:
    case container_type::constructor: current_state_ = state::array; break;
    case container_type::none: current_state_ = state::start; break;
    }
}

void JsonWriter::update_scope_with_finished_value() noexcept {
    if (current_position_.has_index()) {
        ++current_position_.position;
    }
}

void JsonWriter::push(container_type container) {
    if (current_position_.type != container_type::none) {
        stack_.push_back(current_position_);
    }
    current_position_ = detail::json_position(container);
}

container_type JsonWriter::pop() {
    const container_type old = current_position_.type;
    if (!stack_.empty()) {
        current_position_ = std::move(stack_.back());
        stack_.pop_back();
    } else {
        current_position_ = detail::json_position();
    }
    return old;
}

JsonWriterException JsonWriter::create_exception(std::string_view message) const {
    return JsonWriterException::Create(message, Path());
}

std::string_view JsonWriter::state_name(state s) noexcept {
    switch (s) {
    case state::start: return "Start";
    case state::property: return "Property";
    case state::object_start: return "ObjectStart";
    case state::object: return "Object";
    case state::array_start: return "ArrayStart";
    case state::array: return "Array";
    case state::constructor_start: return "ConstructorStart";
    case state::constructor: return "Constructor";
    case state::closed: break;
    }
    return "Closed";
}

} // namespace reflect_json
