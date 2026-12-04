// Creating values while reading, including classes that have no default
// constructor. Included at the end of deserializer.hpp.
#pragma once

#include <reflect_json/core/json_text_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/serialization/deserializer.hpp>

#include <array>
#include <cstddef>
#include <meta>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace reflect_json::detail {

/// A constructor reading may use: not a copy or move constructor, and not
/// deleted.
consteval bool is_candidate_constructor(std::meta::info member) {
    return std::meta::is_constructor(member) && !std::meta::is_copy_constructor(member) &&
           !std::meta::is_move_constructor(member) && !std::meta::is_deleted(member);
}

/// The constructor reading creates a class with, or a null reflection to
/// default-construct it; or why there is none.
struct constructor_choice {
    std::meta::info constructor;
    std::string error;
};

/// Picks a class's constructor: the one marked JsonConstructor, else the
/// default constructor, else its only public constructor.
consteval constructor_choice choose_constructor(std::meta::info type) {
    const std::string name(std::meta::display_string_of(type));
    const std::string not_public = "reflect_json: the constructor of '" + name +
                                   "' that reading would use isn't public; make it public, or create the type "
                                   "with a factory function in a JsonConverter";
    std::vector<std::meta::info> marked;
    std::vector<std::meta::info> candidates;
    bool any_not_public = false;
    for (const std::meta::info member : std::meta::members_of(type, std::meta::access_context::unchecked())) {
        if (!is_candidate_constructor(member)) {
            continue;
        }
        if (has_annotation<JsonConstructor>(member)) {
            marked.push_back(member);
        }
        if (std::meta::is_public(member)) {
            candidates.push_back(member);
        } else {
            any_not_public = true;
        }
    }
    std::meta::info chosen{};
    if (marked.size() > 1) {
        return {{}, "reflect_json: more than one constructor of '" + name + "' is marked JsonConstructor"};
    }
    if (marked.size() == 1) {
        if (!std::meta::is_public(marked[0])) {
            return {{}, not_public};
        }
        chosen = marked[0];
    } else if (std::meta::is_default_constructible_type(type)) {
        return {};
    } else if (candidates.size() == 1) {
        chosen = candidates[0];
    } else if (candidates.empty() && any_not_public) {
        return {{}, not_public};
    } else {
        return {{}, "reflect_json: unable to find a constructor to use for type '" + name +
                        "'. A class should either have a default constructor, one constructor with arguments or a "
                        "constructor marked with the JsonConstructor annotation"};
    }
    if (std::meta::parameters_of(chosen).empty()) {
        return {};
    }
    for (const std::meta::info parameter : std::meta::parameters_of(chosen)) {
        if (!std::meta::has_identifier(parameter)) {
            return {{}, "reflect_json: every parameter of the constructor reading uses for '" + name +
                            "' needs a name (and the same name in every declaration)"};
        }
    }
    return {chosen, {}};
}

/// Why T can't be created while reading, or an empty string.
template <typename T>
inline constexpr const char* constructor_error = std::define_static_string(choose_constructor(^^T).error);

/// Whether reading creates T through a constructor with parameters.
template <typename T>
inline constexpr bool uses_constructor = choose_constructor(^^T).constructor != std::meta::info{};

/// The parameters of the constructor reading creates T with.
template <typename T>
inline constexpr auto constructor_parameters =
    std::define_static_array(std::meta::parameters_of(choose_constructor(^^T).constructor));

/// No member: the parameter matches none.
inline constexpr std::size_t no_member = static_cast<std::size_t>(-1);

/// What reading needs to know about one constructor parameter.
struct parameter_entry {
    /// The JSON name the parameter reads.
    const char* name;
    /// The member it sets, by index in object_contract<T>::members, or
    /// no_member.
    std::size_t member;
};

/// For each parameter: its JSON name and the member it matches. A
/// parameter matches a member of the same type whose name is the same
/// ignoring ASCII case, and then reads that member's JSON name. Otherwise
/// its name comes from its own JsonProperty, or from its identifier, through
/// the class's naming strategy.
template <typename T>
consteval std::vector<parameter_entry> make_parameter_entries() {
    constexpr auto strategy = naming_strategy_of<T>();
    std::vector<parameter_entry> entries;
    for (const std::meta::info parameter : constructor_parameters<T>) {
        const std::string_view identifier = std::meta::identifier_of(parameter);
        std::size_t member = no_member;
        for (std::size_t j = 0; j < object_contract<T>::members.size(); ++j) {
            const std::meta::info candidate = object_contract<T>::members[j];
            if (equals_ignoring_ascii_case(std::meta::identifier_of(candidate), identifier) &&
                std::meta::remove_cvref(std::meta::type_of(candidate)) ==
                    std::meta::remove_cvref(std::meta::type_of(parameter))) {
                member = j;
                break;
            }
        }
        const JsonProperty annotation = json_property_of(parameter);
        std::string name;
        if (annotation.PropertyName.has_value) {
            name = strategy.GetPropertyName(annotation.PropertyName.value, true);
        } else if (member != no_member) {
            name = copy_to_string(object_contract<T>::names[member]);
        } else {
            name = strategy.GetPropertyName(identifier, false);
        }
        entries.push_back({std::define_static_string(name), member});
    }
    return entries;
}

template <typename T>
inline constexpr auto parameter_entries = std::define_static_array(make_parameter_entries<T>());

/// The fewest arguments a call needs: the parameters before the last run
/// of parameters with default arguments.
template <typename T>
inline constexpr std::size_t required_argument_count = [] consteval {
    std::size_t count = constructor_parameters<T>.size();
    while (count > 0 && std::meta::has_default_argument(constructor_parameters<T>[count - 1])) {
        --count;
    }
    return count;
}();

template <typename T, std::size_t I>
using parameter_type_t = std::remove_cvref_t<typename[:std::meta::type_of(constructor_parameters<T>[I]):]>;

/// A slot per parameter for the value read for it, if any.
template <typename T>
using parameter_values_t = decltype([]<std::size_t... I>(std::index_sequence<I...>) {
    return std::tuple<std::optional<parameter_type_t<T, I>>...>{};
}(std::make_index_sequence<constructor_parameters<T>.size()>()));

/// The index of the parameter that reads a JSON name: an exact match
/// first, then one that differs only in ASCII case. no_member if none.
template <typename T>
std::size_t find_parameter(std::string_view name) {
    constexpr auto& entries = parameter_entries<T>;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (std::string_view(entries[i].name) == name) {
            return i;
        }
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (equals_ignoring_ascii_case(entries[i].name, name)) {
            return i;
        }
    }
    return no_member;
}

/// Reads the value after a property name into parameter I's slot. A null
/// is skipped when the call's NullValueHandling is Ignore.
template <typename T, std::size_t I>
void read_parameter(JsonReader& reader, parameter_values_t<T>& values, const serialization_context& context) {
    using P = parameter_type_t<T, I>;
    if (!advance_for<P>(reader, context)) {
        throw_serialization_error(reader, "Unexpected end when deserializing value.");
    }
    const JsonToken token = reader.TokenType();
    if ((token == JsonToken::Null || token == JsonToken::Undefined) &&
        context.null_value_handling == NullValueHandling::Ignore) {
        return;
    }
    enter_value(context);
    std::get<I>(values).emplace(create_value<P>(reader, context));
}

template <typename T>
inline constexpr auto parameter_readers = []<std::size_t... I>(std::index_sequence<I...>) {
    return std::array<void (*)(JsonReader&, parameter_values_t<T>&, const serialization_context&), sizeof...(I)>{
        &read_parameter<T, I>...};
}(std::make_index_sequence<constructor_parameters<T>.size()>());

/// The argument for parameter I: the value read for it, or a
/// value-initialized one.
template <typename T, std::size_t I>
parameter_type_t<T, I> take_argument(parameter_values_t<T>& values) {
    auto& slot = std::get<I>(values);
    if (slot) {
        return std::move(*slot);
    }
    return parameter_type_t<T, I>{};
}

/// Calls the constructor with the first K arguments, leaving the rest to
/// their default arguments.
template <typename T, std::size_t K>
T construct_with(parameter_values_t<T>& values) {
    return [&]<std::size_t... I>(std::index_sequence<I...>) {
        return T(take_argument<T, I>(values)...);
    }(std::make_index_sequence<K>());
}

template <typename T>
inline constexpr auto constructors_by_count = []<std::size_t... K>(std::index_sequence<K...>) {
    return std::array<T (*)(parameter_values_t<T>&), sizeof...(K)>{
        &construct_with<T, required_argument_count<T> + K>...};
}(std::make_index_sequence<constructor_parameters<T>.size() - required_argument_count<T> + 1>());

/// Reads a JSON object into a new T through its constructor. Properties
/// that name parameters become arguments; trailing parameters without a
/// value keep their default arguments, and others get value-initialized
/// values. Properties for other members are kept as JSON text and read
/// into the new object after it is constructed (so errors in them report
/// positions within that value).
template <typename T>
T read_with_constructor(JsonReader& reader, const serialization_context& context) {
    if (!is_at_object(reader, context)) {
        if (reader.TokenType() == JsonToken::StartArray) {
            throw_serialization_error(reader, std::string("Cannot deserialize the current JSON array (e.g. [1,2,3]) "
                                                          "into type '") +
                                                  type_name<T> +
                                                  "' because the type requires a JSON object (e.g. "
                                                  "{\"name\":\"value\"}) to deserialize correctly.");
        }
        throw_conversion_error<T>(reader);
    }
    constexpr std::size_t parameter_count = constructor_parameters<T>.size();
    const runtime_object_contract& contract = runtime_contract_of<T>(context);
    const auto& properties = contract.properties();
    // The property each parameter sets, if any.
    std::array<std::size_t, parameter_count> parameter_property{};
    std::vector<bool> set_by_parameter(properties.size(), false);
    for (std::size_t i = 0; i < parameter_count; ++i) {
        parameter_property[i] = no_member;
        for (std::size_t p = 0; p < properties.size(); ++p) {
            if (properties[p].member_index == parameter_entries<T>[i].member ||
                (parameter_entries<T>[i].member == no_member &&
                 (properties[p].property_name == parameter_entries<T>[i].name ||
                  properties[p].underlying_name == parameter_entries<T>[i].name))) {
                parameter_property[i] = p;
                set_by_parameter[p] = true;
            }
        }
    }

    parameter_values_t<T> values;
    std::size_t argument_count = 0;
    std::vector<presence> presences(properties.size(), presence::none);
    std::vector<std::pair<const runtime_property*, std::string>> later;
    // And the properties for the extension data, with their names.
    std::vector<std::pair<std::string, std::string>> extension;
    bool ended = false;
    bool more = begin_object<T>(reader, context);
    const int depth = property_depth(reader);
    T* const none = nullptr; // there is no object until it is constructed
    for (; more; more = read_skipping_comments(reader)) {
        if (reader.TokenType() == JsonToken::EndObject) {
            ended = true;
            break;
        }
        const std::string name = std::get<std::string>(reader.Value());
        try {
            std::size_t parameter = find_parameter<T>(name);
            if (context.resolver != nullptr) {
                // The names may have changed.
                const runtime_property* const named = contract.find(name);
                if (named != nullptr) {
                    parameter = no_member;
                    for (std::size_t i = 0; named->writable_parameter && i < parameter_count; ++i) {
                        if (parameter_property[i] == static_cast<std::size_t>(named - properties.data())) {
                            parameter = i;
                        }
                    }
                } else if (parameter != no_member && parameter_property[parameter] != no_member) {
                    parameter = no_member;
                }
            }
            if (parameter != no_member) {
                parameter_readers<T>[parameter](reader, values, context);
                argument_count = std::max(argument_count, parameter + 1);
                if (parameter_property[parameter] != no_member) {
                    const JsonToken token = reader.TokenType();
                    presences[parameter_property[parameter]] =
                        token == JsonToken::Null || token == JsonToken::Undefined ? presence::null : presence::value;
                }
            } else if (const runtime_property* property = contract.find(name)) {
                if (!reader.Read()) {
                    throw_serialization_error(reader, "Unexpected end when deserializing object.");
                }
                const JsonToken token = reader.TokenType();
                presences[static_cast<std::size_t>(property - properties.data())] =
                    token == JsonToken::Null || token == JsonToken::Undefined ? presence::null : presence::value;
                std::string text;
                JsonTextWriter writer(text);
                writer.WriteToken(reader);
                writer.Close();
                later.emplace_back(property, std::move(text));
            } else if (contract.resolved_missing_member_handling(context) == MissingMemberHandling::Error) {
                throw_serialization_error(reader, "Could not find member '" + name + "' on object of type '" +
                                                      type_name<T> + "'");
            } else if (contract.read_extension_data != nullptr) {
                if (!reader.Read()) {
                    throw_serialization_error(reader, "Unexpected end when deserializing object.");
                }
                std::string text;
                JsonTextWriter writer(text);
                writer.WriteToken(reader);
                writer.Close();
                extension.emplace_back(name, std::move(text));
            } else {
                reader.Skip();
            }
        } catch (...) {
            if (!handle_read_error(reader, none, name, context)) {
                throw;
            }
            skip_failed_value(reader, depth);
        }
    }
    if (!ended) {
        throw_serialization_error(reader, "Unexpected end when deserializing object.");
    }

    const std::size_t count = std::max(argument_count, required_argument_count<T>);
    T result = constructors_by_count<T>[count - required_argument_count<T>](values);
    call_callbacks<OnDeserializing>(result);
    for (const auto& [property, text] : later) {
        JsonTextReader value_reader(text);
        try {
            read_property(value_reader, &result, *property, context);
        } catch (...) {
            if (!handle_read_error(value_reader, &result, property->property_name, context)) {
                throw;
            }
        }
    }
    for (const auto& [name, text] : extension) {
        JsonTextReader value_reader(text);
        try {
            contract.read_extension_data(value_reader, &result, name, context);
        } catch (...) {
            if (!handle_read_error(value_reader, &result, name, context)) {
                throw;
            }
        }
    }
    for (std::size_t i = 0; i < properties.size(); ++i) {
        try {
            end_property(reader, result, properties[i], presences[i], context, !set_by_parameter[i]);
        } catch (...) {
            if (!handle_read_error(reader, &result, properties[i].property_name, context)) {
                throw;
            }
        }
        if (properties[i].set_is_specified != nullptr && presences[i] != presence::none) {
            properties[i].set_is_specified(&result);
        }
    }
    call_callbacks<OnDeserialized>(result);
    return result;
}

/// The JsonObject Factory of T, or a null reflection.
template <typename T>
inline constexpr std::meta::info factory_of = [] consteval {
    if constexpr (std::is_class_v<T>) {
        return json_object_of(^^T).Factory;
    } else {
        return std::meta::info{};
    }
}();

/// Why T's factory can't be used, or an empty string.
template <typename T>
inline constexpr const char* factory_error = [] consteval {
    constexpr std::meta::info factory = factory_of<T>;
    std::string error;
    if (!std::meta::is_function(factory) ||
        (std::meta::is_class_member(factory) && !std::meta::is_static_member(factory))) {
        error = "reflect_json: the Factory of '" + std::string(std::meta::display_string_of(^^T)) +
                "' must be a function or a static member function";
    } else if (!std::meta::parameters_of(factory).empty() ||
               !std::meta::is_convertible_type(std::meta::return_type_of(factory), ^^T)) {
        error = "reflect_json: the Factory of '" + std::string(std::meta::display_string_of(^^T)) +
                "' must take no arguments and return the class";
    }
    return std::define_static_string(error);
}();

template <typename T>
T create_value(JsonReader& reader, const serialization_context& context) {
    if constexpr (has_type_converter<T>) {
        const JsonConverter<T>& converter = type_converter<T>();
        if (converter.CanRead()) {
            return converter.ReadJson(reader, nullptr, serializer_of(context));
        }
    } else if (const JsonConverter<>* converter = runtime_converter<T>(context);
               converter != nullptr && converter->CanRead()) {
        if constexpr (std::is_default_constructible_v<T>) {
            // Converters from the settings read into a value-initialized T.
            T value{};
            converter->read_untyped(reader, &value, false, typeid(T), serializer_of(context));
            return value;
        } else {
            // Or create it in place.
            alignas(T) unsigned char storage[sizeof(T)];
            converter->create_untyped(reader, storage, typeid(T), serializer_of(context));
            T* const created = std::launder(reinterpret_cast<T*>(storage));
            T value = std::move(*created);
            created->~T();
            return value;
        }
    }
    if constexpr (category_of<T> == type_category::variant) {
        return read_variant<T>(reader, context);
    } else if constexpr (category_of<T> == type_category::token) {
        return std::move(*read_node<T>(reader));
    } else if constexpr (category_of<T> == type_category::object && factory_of<T> != std::meta::info{}) {
        static_assert(factory_error<T>[0] == '\0', std::string_view(factory_error<T>));
        T value = [:factory_of<T>:]();
        read_current(reader, value, context);
        return value;
    } else if constexpr (category_of<T> == type_category::object) {
        static_assert(constructor_error<T>[0] == '\0', std::string_view(constructor_error<T>));
        if constexpr (uses_constructor<T>) {
            return read_with_constructor<T>(reader, context);
        } else {
            T value{};
            read_current(reader, value, context);
            return value;
        }
    } else {
        T value{};
        read_current(reader, value, context);
        return value;
    }
}

/// Whether a T can be created before its JSON is read.
template <typename T>
consteval bool can_make() {
    if constexpr (category_of<T> == type_category::object) {
        if constexpr (std::is_abstract_v<T>) {
            return false;
        } else if constexpr (factory_of<T> != std::meta::info{}) {
            return true;
        } else {
            return constructor_error<T>[0] == '\0' && !uses_constructor<T>;
        }
    } else {
        return std::is_default_constructible_v<T>;
    }
}

/// Creates a T to be read into.
template <typename T>
T* make_new() {
    if constexpr (category_of<T> == type_category::object) {
        if constexpr (factory_of<T> != std::meta::info{}) {
            return new T([:factory_of<T>:]());
        } else {
            return new T{};
        }
    } else {
        return new T{};
    }
}

template <typename T>
void* make_object() {
    if constexpr (can_make<T>()) {
        return make_new<T>();
    } else {
        return nullptr;
    }
}

/// Reads an object with an id, one that refers to an id, or one that names
/// its type, into a std::shared_ptr.
template <typename T, typename V>
void read_shared_object(JsonReader& reader, T& out, const serialization_context& context) {
    if constexpr (std::same_as<T, std::shared_ptr<V>> && !std::is_const_v<V> && !std::is_array_v<V>) {
        const object_metadata metadata = read_metadata<V>(reader, context, true);
        if (metadata.reference) {
            const auto found = context.read->find(*metadata.reference);
            if (found == context.read->end()) {
                out = nullptr;
                return;
            }
            void* const object = found->second.as(typeid(V));
            if (object == nullptr) {
                throw_serialization_error(reader, "Object reference '" + *metadata.reference +
                                                      "' is not compatible with '" + type_name<V> + "'.");
            }
            out = std::shared_ptr<V>(found->second.owner, static_cast<V*>(object));
            return;
        }
        const auto remember = [&](const std::shared_ptr<V>& object, const registered_type* type) {
            if (!metadata.id) {
                return;
            }
            read_reference reference{object, &typeid(V), object.get(), type_registry::instance().find(typeid(V))};
            if constexpr (std::is_polymorphic_v<V>) {
                if (type != nullptr) {
                    reference.address = dynamic_cast<void*>(object.get());
                    reference.type = &typeid(*object);
                    reference.registered = type;
                }
            }
            if (!context.read->try_emplace(*metadata.id, std::move(reference)).second) {
                throw_serialization_error(reader, "Error reading object reference '" + *metadata.id + "'.");
            }
        };
        if constexpr (category_of<V> == type_category::sequence) {
            if (reader.TokenType() != JsonToken::PropertyName ||
                std::get<std::string>(reader.Value()) != "$values") {
                throw_needs_array(reader, type_name<V>);
            }
            read_metadata_value(reader);
            if (reader.TokenType() != JsonToken::StartArray) {
                throw_needs_array(reader, type_name<V>);
            }
            if constexpr (can_make<V>()) {
                std::shared_ptr<V> object = out ? out : std::shared_ptr<V>(make_new<V>());
                remember(object, nullptr);
                read_current(reader, *object, context);
                out = std::move(object);
            } else {
                read_unnamed_object<T, V>(reader, out, context);
                remember(out, nullptr);
            }
            read_skipping_comments(reader); // the end of the object around it
        } else {
            const started_object scope(*context.types);
            const registered_type* const other = out ? other_type_of(*out) : nullptr;
            if (metadata.type != nullptr && other != metadata.type) {
                const registered_type* const type = metadata.type;
                void* const made = type->make != nullptr ? type->make() : type->create(reader, context);
                std::shared_ptr<V> object(static_cast<V*>(type->as(typeid(V), made)),
                                          [made, destroy = type->destroy](V*) { destroy(made); });
                remember(object, type);
                if (type->make != nullptr) {
                    type->populate(reader, made, context);
                }
                out = std::move(object);
            } else if (out) {
                remember(out, other);
                read_unnamed_object<T, V>(reader, out, context);
            } else if constexpr (can_make<V>()) {
                std::shared_ptr<V> object(make_new<V>());
                remember(object, nullptr);
                read_current(reader, *object, context);
                out = std::move(object);
            } else {
                read_unnamed_object<T, V>(reader, out, context);
                remember(out, nullptr);
            }
        }
    }
}

} // namespace reflect_json::detail
