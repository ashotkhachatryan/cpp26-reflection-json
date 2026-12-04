// The objects that "$id" and "$ref" stand for during one call.
#pragma once

#include <reflect_json/serialization/error_handling.hpp>
#include <reflect_json/serialization/registered_types.hpp>

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <typeindex>
#include <typeinfo>
#include <utility>

namespace reflect_json::detail {

/// Objects that have been written with an id. An object and its first member
/// have the same address, so the type counts too.
class written_references {
public:
    /// The id of an object, if it has been written.
    [[nodiscard]] const std::string* find(const ObjectReference& object) const {
        const auto found = ids_.find(key(object));
        return found != ids_.end() ? &found->second : nullptr;
    }

    /// Gives an object the next id.
    const std::string& add(const ObjectReference& object) {
        return ids_.insert_or_assign(key(object), std::to_string(ids_.size() + 1)).first->second;
    }

private:
    using key_type = std::pair<const void*, std::type_index>;
    static key_type key(const ObjectReference& object) { return {object.Address, std::type_index(*object.Type)}; }

    std::map<key_type, std::string> ids_;
};

/// An object that has been read, or is being read, with an id.
struct read_reference {
    std::shared_ptr<void> owner;
    /// The type it was created as, and its address as that type.
    const std::type_info* type = nullptr;
    void* address = nullptr;
    /// That type's registration, if it has one.
    const registered_type* registered = nullptr;

    /// The object's address as a V, or null if it isn't one.
    [[nodiscard]] void* as(const std::type_info& v) const {
        if (*type == v) {
            return address;
        }
        return registered != nullptr ? registered->as(v, address) : nullptr;
    }
};

using read_references = std::map<std::string, read_reference, std::less<>>;

} // namespace reflect_json::detail
