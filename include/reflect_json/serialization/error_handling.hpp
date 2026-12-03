// What a program is told about an error, and how it handles one.
#pragma once

#include <cstddef>
#include <exception>
#include <functional>
#include <optional>
#include <string>
#include <typeinfo>
#include <utility>
#include <variant>

namespace reflect_json {

/// A value of any type, or none.
struct ObjectReference {
    const void* Address = nullptr;
    const std::type_info* Type = nullptr;

    /// The value if it is a T, or else null.
    template <typename T>
    [[nodiscard]] const T* As() const noexcept {
        return Address != nullptr && Type != nullptr && *Type == typeid(T) ? static_cast<const T*>(Address) : nullptr;
    }
};

/// An error while reading or writing. It stays the same as the error passes
/// from the value it happened in to the objects around it.
struct ErrorContext {
    /// The object whose member, element or entry failed.
    ObjectReference OriginalObject;
    /// The JSON property name or map key that failed, or the element's index.
    std::variant<std::monostate, std::string, std::size_t> Member;
    /// The JSON path where the error happened.
    std::string Path;
    /// The exception.
    std::exception_ptr Error;
    /// Set to true to carry on: the value that failed is skipped.
    bool Handled = false;

    /// The exception's message, or an empty string if it isn't a
    /// std::exception.
    [[nodiscard]] std::string Message() const {
        try {
            std::rethrow_exception(Error);
        } catch (const std::exception& error) {
            return error.what();
        } catch (...) {
            return {};
        }
    }
};

/// What JsonSerializerSettings::Error is called with: once for each object
/// the error passes through, from the inside out, until it is handled.
struct ErrorEventArgs {
    /// The object the error has reached. None outside the outermost.
    ObjectReference CurrentObject;
    reflect_json::ErrorContext& ErrorContext;
};

namespace detail {

/// The error being handled in one call, and who to tell about it.
struct error_state {
    const std::function<void(ErrorEventArgs&)>& callback;
    std::optional<ErrorContext> current = {};
};

/// Calls an object's OnError methods.
using on_error_function = void (*)(void* object, ErrorContext& error);

/// Tells the object at `object` and the callback about the exception being
/// caught. Returns whether one of them handled it.
template <typename Member, typename GetPath>
bool handle_error(error_state* state, void* object, const std::type_info& type, on_error_function on_error,
                  Member&& member, GetPath get_path) {
    if (state == nullptr) {
        return false;
    }
    const std::exception_ptr error = std::current_exception();
    const ObjectReference reference{object, object != nullptr ? &type : nullptr};
    if (!state->current || state->current->Error != error) {
        state->current = ErrorContext{reference, std::forward<Member>(member), get_path(), error, false};
    }
    if (object != nullptr && on_error != nullptr) {
        on_error(object, *state->current);
    }
    if (!state->current->Handled && state->callback) {
        ErrorEventArgs arguments{reference, *state->current};
        state->callback(arguments);
    }
    if (!state->current->Handled) {
        return false;
    }
    state->current.reset();
    return true;
}

} // namespace detail

} // namespace reflect_json
