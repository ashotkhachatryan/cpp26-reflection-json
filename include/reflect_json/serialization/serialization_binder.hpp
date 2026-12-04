// How types are named in JSON.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <typeinfo>

namespace reflect_json {

/// Chooses the names of types in JSON, and which types a name may stand
/// for. Without a binder, the names are those given to RegisterType.
class SerializationBinder {
public:
    virtual ~SerializationBinder() = default;

    /// The name to write for a type, or no value for its registered or
    /// default name.
    [[nodiscard]] virtual std::optional<std::string> BindToName(const std::type_info& type) const = 0;

    /// The type a name stands for, which must be registered (by any name) or
    /// the type that is expected; or null if the name isn't allowed.
    [[nodiscard]] virtual const std::type_info* BindToType(std::string_view name) const = 0;
};

} // namespace reflect_json
