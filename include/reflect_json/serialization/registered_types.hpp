// The table of types that JSON can name with "$type".
#pragma once

#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/core/json_writer.hpp>

#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace reflect_json::detail {

struct serialization_context;

/// A public base of a registered type.
struct registered_base {
    std::type_index type;
    /// The address of the base in the object at `object`.
    void* (*upcast)(void* object);
};

/// What can be done with a registered type when only its name or its
/// type_info is known.
struct registered_type {
    std::string name;
    std::type_index type;
    /// The type itself and its public bases, direct or not.
    std::vector<registered_base> bases;
    /// Writes the object at `object`.
    void (*write)(JsonWriter& writer, const void* object, const serialization_context& context);
    /// Reads a new object from the current token. Null if the type can't be
    /// created.
    void* (*create)(JsonReader& reader, const serialization_context& context);
    /// Creates an object for populate. Null if that needs the JSON.
    void* (*make)();
    /// Reads the current token into the object at `object`.
    void (*populate)(JsonReader& reader, void* object, const serialization_context& context);
    /// Deletes an object made by create.
    void (*destroy)(void* object);

    /// Whether it is, or derives from, `base`.
    [[nodiscard]] bool is(const std::type_info& base) const {
        for (const registered_base& entry : bases) {
            if (entry.type == std::type_index(base)) {
                return true;
            }
        }
        return false;
    }

    /// The address of the object as a B, or null if it isn't one.
    [[nodiscard]] void* as(const std::type_info& base, void* object) const {
        for (const registered_base& entry : bases) {
            if (entry.type == std::type_index(base)) {
                return entry.upcast(object);
            }
        }
        return nullptr;
    }
};

/// The registered types. They are never removed, so pointers to them stay
/// valid.
class type_registry {
public:
    static type_registry& instance() {
        static type_registry registry;
        return registry;
    }

    /// Adds a type under a name. A type can have several names; the last is
    /// the one written.
    void add(registered_type type) {
        const std::unique_lock lock(mutex_);
        if (const auto found = by_name_.find(type.name); found != by_name_.end()) {
            if (found->second->type != type.type) {
                throw std::invalid_argument("The type name '" + type.name + "' is already registered for another type.");
            }
            by_type_[type.type] = found->second;
            return;
        }
        const registered_type* const stored = &types_.emplace_back(std::move(type));
        by_name_.emplace(stored->name, stored);
        by_type_[stored->type] = stored;
    }

    [[nodiscard]] const registered_type* find(std::string_view name) const {
        const std::shared_lock lock(mutex_);
        const auto found = by_name_.find(name);
        return found == by_name_.end() ? nullptr : found->second;
    }

    [[nodiscard]] const registered_type* find(const std::type_info& type) const {
        const std::shared_lock lock(mutex_);
        const auto found = by_type_.find(std::type_index(type));
        return found == by_type_.end() ? nullptr : found->second;
    }

private:
    mutable std::shared_mutex mutex_;
    std::deque<registered_type> types_;
    std::map<std::string, const registered_type*, std::less<>> by_name_;
    std::unordered_map<std::type_index, const registered_type*> by_type_;
};

} // namespace reflect_json::detail
