// Changing what classes look like in JSON at run time.
#pragma once

#include <reflect_json/serialization/json_converter.hpp>
#include <reflect_json/serialization/naming_strategy.hpp>
#include <reflect_json/serialization/setting_enums.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace reflect_json {

class DefaultContractResolver;

namespace detail {
class runtime_object_contract;
const runtime_object_contract& resolve_contract(const DefaultContractResolver* resolver,
                                                const std::type_info& type, const char* type_name,
                                                const runtime_object_contract& base);
} // namespace detail

/// One property of a class, as a contract resolver can change it. Unset
/// settings leave the choice to the serializer's.
struct JsonContractProperty {
    /// The name in JSON.
    std::string PropertyName;
    /// The C++ member's name.
    std::string UnderlyingName;
    /// The class whose contract this is.
    const std::type_info* ObjectType = nullptr;
    /// The property's type.
    const std::type_info* PropertyType = nullptr;
    /// Whether PropertyName was given by an annotation, not made from the
    /// member's name.
    bool HasSpecifiedName = false;
    /// Whether a JsonObject NamingStrategy made the name, so that the
    /// resolver's strategy leaves it alone.
    bool HasNamingStrategy = false;
    /// Whether the property is neither written nor read.
    bool Ignored = false;
    /// Whether the property is written.
    bool Readable = true;
    /// Whether the property is read.
    bool Writable = true;
    /// Where the property is written: those without an order count as -1.
    std::optional<int> Order;
    std::optional<reflect_json::Required> Required;
    std::optional<reflect_json::NullValueHandling> NullValueHandling;
    std::optional<reflect_json::DefaultValueHandling> DefaultValueHandling;
    /// The property's converter, in place of any other. Constructor
    /// parameters are read without it.
    std::shared_ptr<const JsonConverter<>> Converter;

    /// Writes the property only of objects for which `predicate` is true.
    /// T must be ObjectType.
    template <typename T, typename Predicate>
    void ShouldSerialize(Predicate predicate) {
        should_serialize = make_predicate<T>(std::move(predicate));
    }
    /// Reads the property only into objects for which `predicate` is true.
    template <typename T, typename Predicate>
    void ShouldDeserialize(Predicate predicate) {
        should_deserialize = make_predicate<T>(std::move(predicate));
    }

    /// Used by the serializer.
    std::size_t index = 0;
    std::function<bool(const void*)> should_serialize;
    std::function<bool(const void*)> should_deserialize;

private:
    template <typename T, typename Predicate>
    std::function<bool(const void*)> make_predicate(Predicate predicate) const {
        if (ObjectType == nullptr || *ObjectType != typeid(T)) {
            throw std::invalid_argument("The predicate takes another type than the property's class.");
        }
        return [predicate = std::move(predicate)](const void* object) -> bool {
            return predicate(*static_cast<const T*>(object));
        };
    }
};

/// A class, as a contract resolver can change it.
struct JsonObjectContract {
    /// The class.
    const std::type_info* UnderlyingType = nullptr;
    /// Its properties, in the order they are written. They can be changed
    /// and moved, but not added or removed: set Ignored instead.
    std::vector<JsonContractProperty> Properties;
    /// What happens to a JSON property that matches no member.
    std::optional<reflect_json::MissingMemberHandling> MissingMemberHandling;
};

/// Decides what classes look like in JSON, starting from their annotations.
/// Derive from it to change that. Each class is asked about once; a resolver
/// keeps the answers, so share one between calls. It may be used from several
/// threads.
class DefaultContractResolver {
public:
    DefaultContractResolver() = default;
    DefaultContractResolver(const DefaultContractResolver&) = delete;
    DefaultContractResolver& operator=(const DefaultContractResolver&) = delete;
    virtual ~DefaultContractResolver() = default;

    /// Sets the strategy that names the properties of classes without their
    /// own, dictionary keys and extension data. Set it before the resolver
    /// is used.
    template <typename Case>
    void NamingStrategy(const basic_naming_strategy<Case>& strategy) {
        property_name_ = [strategy](std::string_view name, bool specified) {
            return strategy.GetPropertyName(name, specified);
        };
        dictionary_key_ = [strategy](std::string_view key) { return strategy.GetDictionaryKey(key); };
        extension_data_name_ = [strategy](std::string_view name) { return strategy.GetExtensionDataName(name); };
    }

    /// The JSON name for a property named `name` in C++.
    [[nodiscard]] std::string GetResolvedPropertyName(std::string_view name) const { return ResolvePropertyName(name); }
    /// The JSON name for a dictionary's key.
    [[nodiscard]] std::string GetResolvedDictionaryKey(std::string_view key) const { return ResolveDictionaryKey(key); }
    /// The JSON name for an entry of extension data.
    [[nodiscard]] std::string GetResolvedExtensionDataName(std::string_view name) const {
        return extension_data_name_ ? extension_data_name_(name) : std::string(name);
    }

protected:
    /// The JSON name for a property: the strategy's.
    [[nodiscard]] virtual std::string ResolvePropertyName(std::string_view name) const {
        return property_name_ ? property_name_(name, false) : std::string(name);
    }
    /// The JSON name for a dictionary's key: the strategy's.
    [[nodiscard]] virtual std::string ResolveDictionaryKey(std::string_view key) const {
        return dictionary_key_ ? dictionary_key_(key) : std::string(key);
    }

    /// Changes one property. The default names it.
    virtual void CreateProperty(JsonContractProperty& property) const {
        if (property.HasNamingStrategy) {
            return;
        }
        if (!property.HasSpecifiedName) {
            property.PropertyName = ResolvePropertyName(property.PropertyName);
        } else if (property_name_) {
            property.PropertyName = property_name_(property.PropertyName, true);
        }
    }

    /// Changes a class. The default calls CreateProperty for each property.
    virtual void CreateObjectContract(JsonObjectContract& contract) const {
        for (JsonContractProperty& property : contract.Properties) {
            CreateProperty(property);
        }
    }

private:
    friend const detail::runtime_object_contract&
    detail::resolve_contract(const DefaultContractResolver* resolver, const std::type_info& type,
                             const char* type_name, const detail::runtime_object_contract& base);

    std::function<std::string(std::string_view, bool)> property_name_;
    std::function<std::string(std::string_view)> dictionary_key_;
    std::function<std::string(std::string_view)> extension_data_name_;
    mutable std::shared_mutex mutex_;
    mutable std::unordered_map<std::type_index, std::shared_ptr<const detail::runtime_object_contract>> contracts_;
};

/// Names properties and dictionary keys in camelCase, those with a given name
/// too.
class CamelCasePropertyNamesContractResolver : public DefaultContractResolver {
public:
    CamelCasePropertyNamesContractResolver() {
        NamingStrategy(CamelCaseNamingStrategy{
            .ProcessDictionaryKeys = true, .OverrideSpecifiedNames = true, .ProcessExtensionDataNames = false});
    }
};

} // namespace reflect_json
