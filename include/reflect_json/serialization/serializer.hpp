// Turns C++ values into JSON tokens, using reflection for classes.
#pragma once

#include <reflect_json/core/detail/float_format.hpp>
#include <reflect_json/core/json_writer.hpp>
#include <reflect_json/dom/jtoken_reader.hpp>
#include <reflect_json/serialization/callbacks.hpp>
#include <reflect_json/serialization/contract.hpp>
#include <reflect_json/serialization/deserializer.hpp>
#include <reflect_json/serialization/settings.hpp>
#include <reflect_json/serialization/type_category.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <meta>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

namespace reflect_json {

namespace detail {

template <typename T>
constexpr bool always_false = false;

/// The property name for a map key: strings as they are, integers in
/// decimal, floating point in its shortest form without `.0`, `True` or
/// `False` for bool, and an enum's name (or its number when it has none).
template <typename K>
std::string key_to_string(const K& key) {
    if constexpr (std::same_as<K, bool>) {
        return key ? "True" : "False";
    } else if constexpr (std::same_as<K, char>) {
        return std::string(1, key);
    } else if constexpr (std::is_convertible_v<const K&, std::string_view>) {
        return std::string(std::string_view(key));
    } else if constexpr (std::same_as<K, double>) {
        return format_double(key, false);
    } else if constexpr (std::same_as<K, float>) {
        return format_single(key, false);
    } else if constexpr (std::integral<K>) {
        return std::to_string(key);
    } else if constexpr (json_text<K>) {
        return text_conversion<K>::to_text(key);
    } else if constexpr (std::is_enum_v<K>) {
        if (auto name = enum_to_string(key)) {
            return std::move(*name);
        }
        return std::to_string(static_cast<std::underlying_type_t<K>>(key));
    } else {
        static_assert(always_false<K>, "reflect_json: this map key type can't be written as a JSON property name");
    }
}

template <typename T>
void write_value(JsonWriter& writer, const T& value, const serialization_context& context);

/// Writes member I of the T at `object`.
template <typename T, std::size_t I>
void write_member(JsonWriter& writer, const void* object, const serialization_context& context) {
    constexpr std::meta::info member = object_contract<T>::members[I];
    const T& value = *static_cast<const T*>(object);
    if constexpr (converter_annotation(member) != std::meta::info{}) {
        using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
        const JsonConverter<M>& converter =
            converter_from<M, std::remove_cv_t<typename[:std::meta::type_of(converter_annotation(member)):]>>();
        if (converter.CanWrite()) {
            converter.WriteJson(writer, value.[:member:], serializer_of(context));
        } else {
            write_value(writer, value.[:member:], context);
        }
    } else if constexpr (item_converter_annotation(member) != std::meta::info{}) {
        using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
        using Attribute = std::remove_cv_t<typename[:std::meta::type_of(item_converter_annotation(member)):]>;
        constexpr type_category category = category_of<M>;
        static_assert(category == type_category::sequence || category == type_category::map,
                      "reflect_json: JsonItemConverter goes on a member that is a sequence or a map");
        const auto write_item = [&](const auto& item) {
            using E = std::remove_cvref_t<decltype(item)>;
            const JsonConverter<E>& converter = converter_from<E, Attribute>();
            if (converter.CanWrite()) {
                converter.WriteJson(writer, item, serializer_of(context));
            } else {
                write_value(writer, item, context);
            }
        };
        if constexpr (category == type_category::sequence) {
            writer.WriteStartArray();
            for (const auto& item : value.[:member:]) {
                write_item(item);
            }
            writer.WriteEndArray();
        } else {
            writer.WriteStartObject();
            for (const auto& [key, item] : value.[:member:]) {
                writer.WritePropertyName(key_to_string(key));
                write_item(item);
            }
            writer.WriteEndObject();
        }
    } else if constexpr (std::meta::is_bit_field(member)) {
        // A bit-field can't bind to a reference.
        const auto copy = value.[:member:];
        write_value(writer, copy, context);
    } else {
        write_value(writer, value.[:member:], context);
    }
}

/// Writes the M at `address`.
template <typename M>
void write_at(JsonWriter& writer, const void* address, const serialization_context& context) {
    write_value(writer, *static_cast<const M*>(address), context);
}

/// Whether the value being written gets its type's name: it may when the
/// TypeNameHandling includes `kind`.
inline bool writes_type_name(TypeNameHandling kind, const serialization_context& context) {
    const TypeNameHandling handling = type_name_handling_of(context);
    return has_flag(handling, kind) || (has_flag(handling, TypeNameHandling::Auto) && context.types != nullptr &&
                                        context.types->differs);
}

/// Writes the property "$type" for T.
template <typename T>
void write_type_name(JsonWriter& writer, const serialization_context& context) {
    writer.WritePropertyName("$type");
    if (context.binder != nullptr) {
        if (const auto name = context.binder->BindToName(typeid(T))) {
            writer.WriteValue(std::string_view(*name));
            return;
        }
    }
    const registered_type* const type = type_registry::instance().find(typeid(T));
    writer.WriteValue(type != nullptr ? std::string_view(type->name) : std::string_view(json_type_name<T>));
}

/// Counts an object as being written, for as long as the scope lasts.
class writing_scope {
public:
    template <typename T>
    writing_scope(const T& value, const serialization_context& context) : writing_(context.writing) {
        if (writing_ != nullptr) {
            writing_->push_back(reference_to(value));
        }
    }
    writing_scope(const writing_scope&) = delete;
    writing_scope& operator=(const writing_scope&) = delete;
    ~writing_scope() {
        if (writing_ != nullptr) {
            writing_->pop_back();
        }
    }

private:
    std::vector<ObjectReference>* writing_;
};

/// Whether an object gets an id, and is referred to when met again.
inline bool preserves_reference(const written_reference& reference, setting<bool> member,
                                const serialization_context& context) {
    if (!reference.shared || context.written == nullptr) {
        return false;
    }
    const int kind = static_cast<int>(reference.array ? PreserveReferencesHandling::Arrays
                                                      : PreserveReferencesHandling::Objects);
    return member.value_or(reference.is_reference.value_or(
        (static_cast<int>(context.preserve_references_handling) & kind) != 0));
}

/// The new id of the value being written, or null if it doesn't get one.
inline const std::string* take_id(const serialization_context& context) {
    if (context.types == nullptr || context.types->needs_id.Address == nullptr) {
        return nullptr;
    }
    const ObjectReference object = std::exchange(context.types->needs_id, {});
    return &context.written->add(object);
}

/// Writes the property "$id", if there is an id.
inline void write_id(JsonWriter& writer, const std::string* id) {
    if (id != nullptr) {
        writer.WritePropertyName("$id");
        writer.WriteValue(std::string_view(*id));
    }
}

/// Writes a reference in place of what a pointer leads to, if that has been
/// written. If it is to get an id, the next value written takes it.
template <typename T>
bool writes_reference(JsonWriter& writer, const T& pointer, const serialization_context& context) {
    if constexpr (is_shared_ptr<T> && may_loop<T>()) {
        using V = std::remove_cvref_t<decltype(*pointer)>;
        if constexpr (category_of<V> != type_category::tuple) {
            if (context.types == nullptr) {
                return false;
            }
            const written_reference reference = pointee(pointer);
            if (!preserves_reference(reference, context.types->is_reference, context)) {
                return false;
            }
            if (const std::string* const id = context.written->find(reference.object)) {
                writer.WriteStartObject();
                writer.WritePropertyName("$ref");
                writer.WriteValue(std::string_view(*id));
                writer.WriteEndObject();
                return true;
            }
            context.types->needs_id = reference.object;
        }
    }
    return false;
}

/// Whether to leave out a pointer because it leads back to an object that
/// is being written. Throws if that is an error.
inline bool skips_loop(const JsonWriter& writer, const written_reference& reference, const std::string* property,
                       const type_state& state, const serialization_context& context) {
    const ReferenceLoopHandling handling = state.loop.value_or(context.reference_loop_handling);
    if (reference.object.Address == nullptr || context.writing == nullptr ||
        handling == ReferenceLoopHandling::Serialize) {
        return false;
    }
    if (preserves_reference(reference, state.is_reference, context) &&
        context.written->find(reference.object) != nullptr) {
        return false; // written as a reference
    }
    const bool found = std::ranges::any_of(*context.writing, [&](const ObjectReference& other) {
        return other.Address == reference.object.Address && *other.Type == *reference.object.Type;
    });
    if (!found || handling == ReferenceLoopHandling::Ignore) {
        return found;
    }
    throw JsonSerializationException::Create("Self referencing loop detected" +
                                                 (property != nullptr ? " for property '" + *property + "'" : "") +
                                                 " with type '" + reference.type_name + "'.",
                                             writer.ContainerPath(), std::nullopt);
}

/// skips_loop() for an element or an entry.
template <typename M>
bool skips_loop(const JsonWriter& writer, const M& value, const serialization_context& context,
                const type_state& state = {}) {
    if constexpr (may_loop<M>()) {
        return skips_loop(writer, pointee(value), nullptr, state, context);
    } else {
        return false;
    }
}

/// Where a writer is. A named type, so handle_error() isn't compiled again
/// for every type that is written.
struct container_path {
    const JsonWriter& writer;
    std::string operator()() const { return writer.ContainerPath(); }
};

/// handle_error() for an error while writing `value`.
template <typename T, typename Member>
bool handle_write_error(const JsonWriter& writer, const T& value, Member&& member,
                        const serialization_context& context) {
    on_error_function on_error = nullptr;
    if constexpr (category_of<T> == type_category::object) {
        on_error = on_error_of<const T>;
    }
    return handle_error(context.errors, const_cast<void*>(static_cast<const void*>(std::addressof(value))), typeid(T),
                        on_error, std::forward<Member>(member), container_path{writer});
}

/// Completes the output after a value that failed: null for a property
/// without a value, and the ends of the containers deeper than `depth`.
inline void end_failed_value(JsonWriter& writer, int depth) {
    if (writer.WriteState() == WriteState::Property) {
        writer.WriteNull();
    }
    while (open_containers(writer) > depth) {
        writer.WriteEnd();
    }
}

template <typename T>
void write_object(JsonWriter& writer, const T& value, const serialization_context& context) {
    const writing_scope scope(value, context);
    const bool named = writes_type_name(TypeNameHandling::Objects, context);
    const std::string* const id = take_id(context);
    call_callbacks<OnSerializing>(value);
    writer.WriteStartObject();
    write_id(writer, id);
    if (named) {
        write_type_name<T>(writer, context);
    }
    const int depth = open_containers(writer);
    const runtime_object_contract& contract = runtime_contract_of<T>(context);
    for (const runtime_property& property : contract.properties()) {
        try {
            if (property.write == nullptr) {
                continue;
            }
            if ((property.should_serialize != nullptr && !property.should_serialize(&value)) ||
                (property.get_is_specified != nullptr && !property.get_is_specified(&value)) ||
                (property.predicate && !property.predicate(&value))) {
                continue;
            }
            const void* address = property.address_in(&value);
            if (property.resolved_null_value_handling(context) == NullValueHandling::Ignore && property.is_null(address)) {
                continue;
            }
            if (has_flag(property.resolved_default_value_handling(context), DefaultValueHandling::Ignore) &&
                property.equals_default(address)) {
                continue;
            }
            if (property.required.has_value && property.is_null(address)) {
                if (property.required.value == Required::Always) {
                    throw JsonSerializationException::Create("Cannot write a null value for property '" +
                                                                 property.property_name + "'. Property requires a value.",
                                                             writer.ContainerPath(), std::nullopt);
                }
                if (property.required.value == Required::DisallowNull) {
                    throw JsonSerializationException::Create("Cannot write a null value for property '" +
                                                                 property.property_name +
                                                                 "'. Property requires a non-null value.",
                                                             writer.ContainerPath(), std::nullopt);
                }
            }
            if (property.reference != nullptr &&
                skips_loop(writer, property.reference(address), &property.property_name,
                           property.value_state(), context)) {
                continue;
            }
            writer.WritePropertyName(property.property_name);
            enter_value(context, property.value_state());
            if (property.converter != nullptr && property.converter->CanWrite()) {
                property.converter->write_untyped(writer, property.value_address(address), *property.value_type,
                                                  serializer_of(context));
            } else {
                property.write(writer, address, context);
            }
        } catch (...) {
            if (!handle_write_error(writer, value, property.property_name, context)) {
                throw;
            }
            end_failed_value(writer, depth);
        }
    }
    if (const auto write = contract.write_extension_data) {
        write(writer, &value, context);
    }
    writer.WriteEndObject();
    call_callbacks<OnSerialized>(value);
}

template <typename T, std::size_t I>
void write_accessor(JsonWriter& writer, const void* object, const serialization_context& context) {
    constexpr std::meta::info annotation = converter_annotation(accessor_method<T, I>);
    decltype(auto) value = call_getter<T, I>(object);
    using M = std::remove_cvref_t<decltype(value)>;
    if constexpr (annotation != std::meta::info{}) {
        const JsonConverter<M>& converter =
            converter_from<M, std::remove_cv_t<typename[:std::meta::type_of(annotation):]>>();
        if (converter.CanWrite()) {
            converter.WriteJson(writer, value, serializer_of(context));
            return;
        }
    }
    write_value<M>(writer, value, context);
}

template <typename T>
void write_extension_data(JsonWriter& writer, const void* object, const serialization_context& context) {
    constexpr std::meta::info member = extension_data_of<T>;
    const auto strategy = naming_strategy_of<T>();
    for (const auto& [name, value] : static_cast<const T*>(object)->[:member:]) {
        writer.WritePropertyName(context.resolver != nullptr && !has_naming_strategy<T>
                                     ? context.resolver->GetResolvedExtensionDataName(name)
                                     : strategy.GetExtensionDataName(name));
        enter_value(context);
        write_value(writer, value, context);
    }
}

template <typename M>
void write_tuple_item(JsonWriter& writer, const std::string& name, const M& item,
                      const serialization_context& context) {
    if (!skips_loop(writer, item, context)) {
        writer.WritePropertyName(name);
        enter_value(context);
        write_value(writer, item, context);
    }
}

template <typename T>
void write_tuple(JsonWriter& writer, const T& value, const serialization_context& context) {
    // Tuples are objects with the properties Item1, Item2 and so on.
    const writing_scope scope(value, context);
    writer.WriteStartObject();
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        (write_tuple_item(writer, "Item" + std::to_string(I + 1), std::get<I>(value), context), ...);
    }(std::make_index_sequence<std::tuple_size_v<T>>());
    writer.WriteEndObject();
}

/// Writes `value` as the JSON for its type category.
template <typename T>
void write_value(JsonWriter& writer, const T& value, const serialization_context& context) {
    constexpr type_category category = category_of<T>;
    if constexpr (has_type_converter<T>) {
        const JsonConverter<T>& converter = type_converter<T>();
        if (converter.CanWrite()) {
            converter.WriteJson(writer, value, serializer_of(context));
            return;
        }
    } else if (const JsonConverter<>* converter = runtime_converter<T>(context);
               converter != nullptr && converter->CanWrite()) {
        converter->write_untyped(writer, &value, typeid(T), serializer_of(context));
        return;
    }
    if constexpr (std::is_bounded_array_v<T> && category == type_category::string) {
        // Up to the first NUL, and never past the end of the array.
        const std::string_view all(value, std::extent_v<T>);
        writer.WriteValue(all.substr(0, all.find('\0')));
    } else if constexpr (category == type_category::primitive || category == type_category::string) {
        writer.WriteValue(value);
    } else if constexpr (category == type_category::bytes) {
        writer.WriteValue(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(value.data()),
                                                        value.size()));
    } else if constexpr (category == type_category::text) {
        writer.WriteValue(std::string_view(std::string(text_conversion<T>::to_text(value))));
    } else if constexpr (category == type_category::date) {
        writer.WriteValue(DateTime(value));
    } else if constexpr (category == type_category::enumeration) {
        writer.WriteValue(static_cast<std::underlying_type_t<T>>(value));
    } else if constexpr (category == type_category::nullable) {
        if (value) {
            using V = std::remove_cvref_t<decltype(*value)>;
            if (writes_reference(writer, value, context)) {
                return;
            }
            if (const registered_type* type = other_type_of<V>(*value)) {
                if constexpr (std::is_polymorphic_v<V>) {
                    if (context.types != nullptr) {
                        context.types->differs = true;
                    }
                    type->write(writer, dynamic_cast<const void*>(std::addressof(*value)), context);
                }
            } else {
                write_value(writer, *value, context);
            }
        } else {
            writer.WriteNull();
        }
    } else if constexpr (category == type_category::variant) {
        if (value.valueless_by_exception()) {
            writer.WriteNull();
        } else {
            std::visit(
                [&](const auto& alternative) {
                    if constexpr (std::same_as<std::remove_cvref_t<decltype(alternative)>, std::monostate>) {
                        writer.WriteNull();
                    } else {
                        write_value(writer, alternative, context);
                    }
                },
                value);
        }
    } else if constexpr (category == type_category::sequence) {
        const writing_scope scope(value, context);
        const bool named = writes_type_name(TypeNameHandling::Arrays, context);
        const type_state items = element_state_of(context);
        const std::string* const id = take_id(context);
        const bool wrapped = named || id != nullptr;
        if (wrapped) {
            writer.WriteStartObject();
            write_id(writer, id);
            if (named) {
                write_type_name<T>(writer, context);
            }
            writer.WritePropertyName("$values");
        }
        writer.WriteStartArray();
        const int depth = open_containers(writer);
        std::size_t index = 0;
        for (auto&& item : value) {
            try {
                const std::remove_cvref_t<decltype(item)>& element = item;
                if (!skips_loop(writer, element, context, items)) {
                    enter_value(context, items);
                    write_value(writer, element, context);
                }
            } catch (...) {
                if (!handle_write_error(writer, value, index, context)) {
                    throw;
                }
                end_failed_value(writer, depth);
            }
            ++index;
        }
        writer.WriteEndArray();
        if (wrapped) {
            writer.WriteEndObject();
        }
    } else if constexpr (category == type_category::map) {
        const writing_scope scope(value, context);
        const bool named = writes_type_name(TypeNameHandling::Objects, context);
        const type_state items = element_state_of(context);
        const std::string* const id = take_id(context);
        writer.WriteStartObject();
        write_id(writer, id);
        if (named) {
            write_type_name<T>(writer, context);
        }
        const int depth = open_containers(writer);
        for (const auto& [key, item] : value) {
            try {
                if (!skips_loop(writer, item, context, items)) {
                    writer.WritePropertyName(context.resolver != nullptr
                                                 ? context.resolver->GetResolvedDictionaryKey(key_to_string(key))
                                                 : key_to_string(key));
                    enter_value(context, items);
                    write_value(writer, item, context);
                }
            } catch (...) {
                if (!handle_write_error(writer, value, key_to_string(key), context)) {
                    throw;
                }
                end_failed_value(writer, depth);
            }
        }
        writer.WriteEndObject();
    } else if constexpr (category == type_category::tuple) {
        write_tuple(writer, value, context);
    } else if constexpr (category == type_category::token) {
        value.WriteTo(writer);
    } else if constexpr (category == type_category::object) {
        write_object(writer, value, context);
    } else {
        static_assert(always_false<T>, "reflect_json: this type can't be serialized");
    }
}

} // namespace detail

/// Serializes C++ values to JSON through a JsonWriter, and back.
///
/// Each type is written by its category (see category_of): classes become
/// objects with a property per public data member, ranges become arrays,
/// maps become objects, tuples become objects with Item1, Item2 and so on,
/// enums are written as their underlying integer, and empty nullables as
/// null.
class JsonSerializer {
public:
    /// A serializer with every setting at its default.
    [[nodiscard]] static JsonSerializer Create() { return {}; }

    /// A serializer with the given settings; JsonConvert::DefaultSettings()
    /// don't apply.
    [[nodiscard]] static JsonSerializer Create(const JsonSerializerSettings& settings) {
        JsonSerializer serializer;
        serializer.apply(settings);
        return serializer;
    }

    /// A serializer with JsonConvert::DefaultSettings(), if any.
    [[nodiscard]] static JsonSerializer CreateDefault() {
        JsonSerializer serializer;
        if (const auto& defaults = detail::default_settings()) {
            serializer.apply(defaults());
        }
        return serializer;
    }

    /// A serializer with JsonConvert::DefaultSettings(), if any, and then
    /// the fields of `settings` that are set, which win.
    [[nodiscard]] static JsonSerializer CreateDefault(const JsonSerializerSettings& settings) {
        JsonSerializer serializer = CreateDefault();
        serializer.apply(settings);
        return serializer;
    }

    /// The formatting applied to the writer while serializing, if set.
    [[nodiscard]] std::optional<reflect_json::Formatting> Formatting() const noexcept { return formatting_; }
    void Formatting(std::optional<reflect_json::Formatting> value) noexcept { formatting_ = value; }

    /// The MaxDepth given to the reader while reading, or no value when
    /// the serializer leaves the reader's own limit alone or removes it.
    [[nodiscard]] std::optional<int> MaxDepth() const noexcept { return max_depth_.value; }

    /// Sets MaxDepth; `std::nullopt` removes the reader's limit while
    /// reading. Throws `std::invalid_argument` if the value is not positive.
    void MaxDepth(std::optional<int> value) {
        if (value && *value <= 0) {
            throw std::invalid_argument("Value must be positive.");
        }
        max_depth_ = value;
    }

    /// The FloatParseHandling given to the reader while reading, if set.
    [[nodiscard]] std::optional<reflect_json::FloatParseHandling> FloatParseHandling() const noexcept {
        return float_parse_handling_;
    }
    void FloatParseHandling(std::optional<reflect_json::FloatParseHandling> value) noexcept {
        float_parse_handling_ = value;
    }

    /// The DateParseHandling given to the reader while reading, if set.
    [[nodiscard]] std::optional<reflect_json::DateParseHandling> DateParseHandling() const noexcept {
        return date_parse_handling_;
    }
    void DateParseHandling(std::optional<reflect_json::DateParseHandling> value) noexcept {
        date_parse_handling_ = value;
    }

    /// The DateFormatHandling given to the writer while serializing, if set.
    [[nodiscard]] std::optional<reflect_json::DateFormatHandling> DateFormatHandling() const noexcept {
        return date_format_handling_;
    }
    void DateFormatHandling(std::optional<reflect_json::DateFormatHandling> value) noexcept {
        date_format_handling_ = value;
    }

    /// The DateFormatString given to the reader and the writer, if set.
    [[nodiscard]] const std::optional<std::string>& DateFormatString() const noexcept { return date_format_string_; }
    void DateFormatString(std::optional<std::string> value) noexcept { date_format_string_ = std::move(value); }

    /// The DateTimeZoneHandling given to the reader and the writer, if set.
    [[nodiscard]] std::optional<reflect_json::DateTimeZoneHandling> DateTimeZoneHandling() const noexcept {
        return date_time_zone_handling_;
    }
    void DateTimeZoneHandling(std::optional<reflect_json::DateTimeZoneHandling> value) noexcept {
        date_time_zone_handling_ = value;
    }

    /// Whether null values are written, and read into members. The default
    /// is NullValueHandling::Include; a member's JsonProperty setting wins.
    [[nodiscard]] reflect_json::NullValueHandling NullValueHandling() const noexcept { return null_value_handling_; }
    void NullValueHandling(reflect_json::NullValueHandling value) noexcept { null_value_handling_ = value; }

    /// How members equal to their default value are written and read. The
    /// default is DefaultValueHandling::Include; a member's JsonProperty
    /// setting wins.
    [[nodiscard]] reflect_json::DefaultValueHandling DefaultValueHandling() const noexcept {
        return default_value_handling_;
    }
    void DefaultValueHandling(reflect_json::DefaultValueHandling value) noexcept { default_value_handling_ = value; }

    /// What happens to a JSON property that matches no member. The default
    /// is MissingMemberHandling::Ignore; a class's JsonObject setting wins.
    [[nodiscard]] reflect_json::MissingMemberHandling MissingMemberHandling() const noexcept {
        return missing_member_handling_;
    }
    void MissingMemberHandling(reflect_json::MissingMemberHandling value) noexcept { missing_member_handling_ = value; }

    /// What happens when a pointer leads back to an object that is being
    /// written. The default is ReferenceLoopHandling::Error; a member's
    /// JsonProperty setting wins. Objects a converter writes aren't tracked.
    [[nodiscard]] reflect_json::ReferenceLoopHandling ReferenceLoopHandling() const noexcept {
        return reference_loop_handling_;
    }
    void ReferenceLoopHandling(reflect_json::ReferenceLoopHandling value) noexcept { reference_loop_handling_ = value; }

    /// Whether type names are written and read. The default is
    /// TypeNameHandling::None; a member's JsonProperty setting wins.
    [[nodiscard]] reflect_json::TypeNameHandling TypeNameHandling() const noexcept { return type_name_handling_; }
    void TypeNameHandling(reflect_json::TypeNameHandling value) noexcept { type_name_handling_ = value; }

    /// What decides what classes look like in JSON, or null for their
    /// annotations alone.
    [[nodiscard]] const std::shared_ptr<const DefaultContractResolver>& ContractResolver() const noexcept {
        return resolver_;
    }
    void ContractResolver(std::shared_ptr<const DefaultContractResolver> value) noexcept {
        resolver_ = std::move(value);
    }

    /// Whether shared objects are written once and then referred to. The
    /// default is PreserveReferencesHandling::None; IsReference wins.
    [[nodiscard]] reflect_json::PreserveReferencesHandling PreserveReferencesHandling() const noexcept {
        return preserve_references_handling_;
    }
    void PreserveReferencesHandling(reflect_json::PreserveReferencesHandling value) noexcept {
        preserve_references_handling_ = value;
    }

    /// How metadata properties such as "$type" are found. The default is
    /// MetadataPropertyHandling::Default.
    [[nodiscard]] reflect_json::MetadataPropertyHandling MetadataPropertyHandling() const noexcept {
        return metadata_property_handling_;
    }
    void MetadataPropertyHandling(reflect_json::MetadataPropertyHandling value) noexcept {
        metadata_property_handling_ = value;
    }

    /// What chooses the names of types, or null for the registered names.
    [[nodiscard]] const std::shared_ptr<const reflect_json::SerializationBinder>& SerializationBinder() const noexcept {
        return binder_;
    }
    void SerializationBinder(std::shared_ptr<const reflect_json::SerializationBinder> value) noexcept {
        binder_ = std::move(value);
    }

    /// The function called with errors, or an empty one.
    [[nodiscard]] const std::function<void(ErrorEventArgs&)>& Error() const noexcept { return error_; }
    void Error(std::function<void(ErrorEventArgs&)> value) noexcept { error_ = std::move(value); }

    /// The converters for the types they convert, checked in order.
    [[nodiscard]] std::vector<std::shared_ptr<const JsonConverter<>>>& Converters() noexcept { return converters_; }
    [[nodiscard]] const std::vector<std::shared_ptr<const JsonConverter<>>>& Converters() const noexcept {
        return converters_;
    }

    /// Whether Deserialize throws if anything but comments follows the
    /// value. The default is false.
    [[nodiscard]] bool CheckAdditionalContent() const noexcept { return check_additional_content_.value_or(false); }
    void CheckAdditionalContent(bool value) noexcept { check_additional_content_ = value; }

    /// Reads a T from `reader`: from its current token if it has one, or
    /// else from the next. Throws JsonSerializationException when the JSON
    /// doesn't fit T, and if there is no JSON and T isn't nullable.
    ///
    /// With CheckAdditionalContent(), anything but comments after the value
    /// throws JsonSerializationException.
    template <typename T>
    [[nodiscard]] T Deserialize(JsonReader& reader) const {
        const reader_scope scope(reader, *this);
        detail::error_state errors{error_};
        try {
            T result = deserialize_value<T>(reader, errors);
            if (CheckAdditionalContent()) {
                detail::check_additional_content(reader);
            }
            return result;
        } catch (...) {
            if constexpr (std::is_default_constructible_v<T>) {
                if (handle_top_error(errors, [&] { return reader.Path(); })) {
                    return T{};
                }
            }
            throw;
        }
    }

    /// Reads the JSON object or array at the reader into an existing
    /// value: a class or map from an object, a sequence from an array.
    /// Members without a property keep their value, collections get the
    /// new elements added, and maps keep their other keys. Throws
    /// JsonSerializationException for any other JSON or type.
    template <typename T>
    void Populate(JsonReader& reader, T& target) const {
        const reader_scope scope(reader, *this);
        detail::error_state errors{error_};
        try {
            populate_value(reader, target, errors);
        } catch (...) {
            if (!handle_top_error(errors, [&] { return reader.Path(); })) {
                throw;
            }
        }
    }

    /// Writes `value` to `writer`.
    template <typename T>
    void Serialize(JsonWriter& writer, const T& value) const {
        detail::error_state errors{error_};
        detail::serialization_context context = this->context(this);
        context.errors = &errors;
        std::vector<ObjectReference> writing;
        context.writing = &writing;
        detail::type_state types;
        context.types = &types;
        detail::written_references written;
        context.written = &written;
        const writer_scope scope(writer, *this);
        const int depth = detail::open_containers(writer);
        try {
            detail::write_value(writer, value, context);
        } catch (...) {
            if (!handle_top_error(errors, [&] { return writer.Path(); })) {
                throw;
            }
            detail::end_failed_value(writer, depth);
        }
    }

private:
    friend class JsonConvert;

    /// Tells the callback about an error that has left every object.
    template <typename GetPath>
    static bool handle_top_error(detail::error_state& errors, GetPath get_path) {
        return detail::handle_error(&errors, nullptr, typeid(void), nullptr, std::monostate(), get_path);
    }

    /// Gives the reader the serializer's settings that are set, for one call.
    class reader_scope {
    public:
        reader_scope(JsonReader& reader, const JsonSerializer& serializer)
            : reader_(reader), max_depth_(reader.MaxDepth()), float_parse_handling_(reader.FloatParseHandling()),
              date_parse_handling_(reader.DateParseHandling()),
              date_time_zone_handling_(reader.DateTimeZoneHandling()) {
            if (serializer.max_depth_.has_value) {
                reader_.MaxDepth(serializer.max_depth_.value);
            }
            if (serializer.float_parse_handling_) {
                reader_.FloatParseHandling(*serializer.float_parse_handling_);
            }
            if (serializer.date_parse_handling_) {
                reader_.DateParseHandling(*serializer.date_parse_handling_);
            }
            if (serializer.date_format_string_) {
                date_format_string_ = reader.DateFormatString();
                reader_.DateFormatString(*serializer.date_format_string_);
            }
            if (serializer.date_time_zone_handling_) {
                reader_.DateTimeZoneHandling(*serializer.date_time_zone_handling_);
            }
        }
        reader_scope(const reader_scope&) = delete;
        reader_scope& operator=(const reader_scope&) = delete;
        ~reader_scope() {
            reader_.MaxDepth(max_depth_);
            reader_.FloatParseHandling(float_parse_handling_);
            reader_.DateParseHandling(date_parse_handling_);
            reader_.DateTimeZoneHandling(date_time_zone_handling_);
            if (date_format_string_) {
                reader_.DateFormatString(std::move(*date_format_string_));
            }
        }

    private:
        JsonReader& reader_;
        std::optional<int> max_depth_;
        reflect_json::FloatParseHandling float_parse_handling_;
        reflect_json::DateParseHandling date_parse_handling_;
        reflect_json::DateTimeZoneHandling date_time_zone_handling_;
        std::optional<std::string> date_format_string_;
    };

    /// Gives the writer the serializer's settings that are set, for one call.
    class writer_scope {
    public:
        writer_scope(JsonWriter& writer, const JsonSerializer& serializer)
            : writer_(writer), formatting_(writer.Formatting()), date_format_handling_(writer.DateFormatHandling()),
              date_time_zone_handling_(writer.DateTimeZoneHandling()) {
            if (serializer.formatting_) {
                writer_.Formatting(*serializer.formatting_);
            }
            if (serializer.date_format_handling_) {
                writer_.DateFormatHandling(*serializer.date_format_handling_);
            }
            if (serializer.date_format_string_) {
                date_format_string_ = writer.DateFormatString();
                writer_.DateFormatString(*serializer.date_format_string_);
            }
            if (serializer.date_time_zone_handling_) {
                writer_.DateTimeZoneHandling(*serializer.date_time_zone_handling_);
            }
        }
        writer_scope(const writer_scope&) = delete;
        writer_scope& operator=(const writer_scope&) = delete;
        ~writer_scope() {
            writer_.Formatting(formatting_);
            writer_.DateFormatHandling(date_format_handling_);
            writer_.DateTimeZoneHandling(date_time_zone_handling_);
            if (date_format_string_) {
                writer_.DateFormatString(std::move(*date_format_string_));
            }
        }

    private:
        JsonWriter& writer_;
        reflect_json::Formatting formatting_;
        reflect_json::DateFormatHandling date_format_handling_;
        reflect_json::DateTimeZoneHandling date_time_zone_handling_;
        std::optional<std::string> date_format_string_;
    };

    /// The serializer converters get while reading: this one, but without
    /// CheckAdditionalContent, so that a converter can read a part of the
    /// JSON with Deserialize.
    [[nodiscard]] JsonSerializer for_converters() const {
        JsonSerializer inner = *this;
        inner.check_additional_content_ = false;
        return inner;
    }

    /// Copies the fields of `settings` that are set.
    void apply(const JsonSerializerSettings& settings) {
        if (settings.Formatting) {
            formatting_ = settings.Formatting;
        }
        if (settings.MaxDepth.has_value) {
            MaxDepth(settings.MaxDepth.value);
        }
        if (settings.CheckAdditionalContent) {
            check_additional_content_ = settings.CheckAdditionalContent;
        }
        if (settings.FloatParseHandling) {
            float_parse_handling_ = settings.FloatParseHandling;
        }
        if (settings.DateParseHandling) {
            date_parse_handling_ = settings.DateParseHandling;
        }
        if (settings.DateFormatHandling) {
            date_format_handling_ = settings.DateFormatHandling;
        }
        if (settings.DateFormatString) {
            date_format_string_ = settings.DateFormatString;
        }
        if (settings.DateTimeZoneHandling) {
            date_time_zone_handling_ = settings.DateTimeZoneHandling;
        }
        if (settings.StrictMode) {
            strict_mode_ = *settings.StrictMode;
        }
        if (settings.NullValueHandling) {
            null_value_handling_ = *settings.NullValueHandling;
        }
        if (settings.DefaultValueHandling) {
            default_value_handling_ = *settings.DefaultValueHandling;
        }
        if (settings.MissingMemberHandling) {
            missing_member_handling_ = *settings.MissingMemberHandling;
        }
        if (settings.ReferenceLoopHandling) {
            reference_loop_handling_ = *settings.ReferenceLoopHandling;
        }
        if (settings.TypeNameHandling) {
            type_name_handling_ = *settings.TypeNameHandling;
        }
        if (settings.ContractResolver) {
            resolver_ = settings.ContractResolver;
        }
        if (settings.PreserveReferencesHandling) {
            preserve_references_handling_ = *settings.PreserveReferencesHandling;
        }
        if (settings.MetadataPropertyHandling) {
            metadata_property_handling_ = *settings.MetadataPropertyHandling;
        }
        if (settings.SerializationBinder) {
            binder_ = settings.SerializationBinder;
        }
        if (settings.Error) {
            error_ = settings.Error;
        }
        converters_.insert(converters_.begin(), settings.Converters.begin(), settings.Converters.end());
    }

    /// The settings as the read and write functions see them, with the
    /// serializer converters get.
    [[nodiscard]] detail::serialization_context context(const JsonSerializer* for_converters) const noexcept {
        return {.serializer = for_converters,
                .converters = converters_.empty() ? nullptr : &converters_,
                .null_value_handling = null_value_handling_,
                .default_value_handling = default_value_handling_,
                .missing_member_handling = missing_member_handling_,
                .reference_loop_handling = reference_loop_handling_,
                .type_name_handling = type_name_handling_,
                .binder = binder_.get(),
                .metadata_property_handling = metadata_property_handling_,
                .preserve_references_handling = preserve_references_handling_,
                .resolver = resolver_.get()};
    }

    template <typename T>
    [[nodiscard]] T deserialize_value(JsonReader& reader, detail::error_state& errors) const {
        static_assert(!std::is_pointer_v<T>, "reflect_json: raw pointers can't be deserialized; use a smart pointer "
                                             "or std::optional");
        const JsonSerializer inner = for_converters();
        detail::serialization_context context = this->context(&inner);
        context.errors = &errors;
        detail::type_state types;
        context.types = &types;
        detail::read_references read;
        context.read = &read;
        if (reader.TokenType() == JsonToken::None && !detail::advance_for<T>(reader, context)) {
            if constexpr (category_of<T> == type_category::nullable) {
                return T{};
            } else {
                detail::throw_serialization_error(reader, std::string("No JSON content found and type '") +
                                                              detail::type_name<T> + "' is not nullable.");
            }
        }
        std::string path = reader.Path();
        if (const std::unique_ptr<JToken> tree = detail::read_ahead(reader, context)) {
            JTokenReader tree_reader(*tree, std::move(path));
            copy_options(reader, tree_reader);
            tree_reader.Read();
            return detail::create_value<T>(tree_reader, context);
        }
        return detail::create_value<T>(reader, context);
    }

    /// Gives a reader of a part of the JSON the options of the whole's.
    static void copy_options(const JsonReader& from, JsonReader& to) {
        to.MaxDepth(from.MaxDepth());
        to.FloatParseHandling(from.FloatParseHandling());
        to.DateParseHandling(from.DateParseHandling());
        to.DateTimeZoneHandling(from.DateTimeZoneHandling());
        to.DateFormatString(from.DateFormatString());
    }

    template <typename T>
    void populate_value(JsonReader& reader, T& target, detail::error_state& errors) const {
        const JsonSerializer inner = for_converters();
        detail::serialization_context context = this->context(&inner);
        context.errors = &errors;
        detail::type_state types;
        context.types = &types;
        detail::read_references read;
        context.read = &read;
        while (reader.TokenType() == JsonToken::None || reader.TokenType() == JsonToken::Comment) {
            if (!reader.Read()) {
                detail::throw_serialization_error(reader, "No JSON content found.");
            }
        }
        std::string path = reader.Path();
        if (const std::unique_ptr<JToken> tree = detail::read_ahead(reader, context)) {
            JTokenReader tree_reader(*tree, std::move(path));
            copy_options(reader, tree_reader);
            tree_reader.Read();
            populate_current(tree_reader, target, context);
        } else {
            populate_current(reader, target, context);
        }
    }

    template <typename T>
    static void populate_current(JsonReader& reader, T& target, const detail::serialization_context& context) {
        constexpr type_category category = category_of<T>;
        const JsonToken token = reader.TokenType();
        if (token == JsonToken::StartArray) {
            if constexpr (category == type_category::sequence) {
                detail::read_sequence<T, detail::plain_items>(reader, target, context);
            } else {
                detail::throw_serialization_error(reader, std::string("Cannot populate JSON array onto type '") +
                                                              detail::type_name<T> + "'.");
            }
        } else if (token == JsonToken::StartObject) {
            if constexpr (category == type_category::map) {
                detail::read_map<T, detail::plain_items>(reader, target, context);
            } else if constexpr (category == type_category::object) {
                detail::read_object(reader, target, context);
            } else if constexpr (category == type_category::tuple) {
                detail::read_tuple(reader, target, context);
            } else {
                detail::throw_serialization_error(reader, std::string("Cannot populate JSON object onto type '") +
                                                              detail::type_name<T> + "'.");
            }
        } else {
            detail::throw_serialization_error(reader, "Unexpected initial token '" + ToString(token) +
                                                          "' when populating object. Expected JSON object or array.");
        }
    }

    std::optional<reflect_json::Formatting> formatting_;
    detail::setting<std::optional<int>> max_depth_;
    std::optional<bool> check_additional_content_;
    std::optional<reflect_json::FloatParseHandling> float_parse_handling_;
    std::optional<reflect_json::DateParseHandling> date_parse_handling_;
    std::optional<reflect_json::DateFormatHandling> date_format_handling_;
    std::optional<std::string> date_format_string_;
    std::optional<reflect_json::DateTimeZoneHandling> date_time_zone_handling_;
    std::function<void(ErrorEventArgs&)> error_;
    bool strict_mode_ = false;
    reflect_json::NullValueHandling null_value_handling_ = reflect_json::NullValueHandling::Include;
    reflect_json::DefaultValueHandling default_value_handling_ = reflect_json::DefaultValueHandling::Include;
    reflect_json::MissingMemberHandling missing_member_handling_ = reflect_json::MissingMemberHandling::Ignore;
    reflect_json::TypeNameHandling type_name_handling_ = reflect_json::TypeNameHandling::None;
    std::shared_ptr<const reflect_json::SerializationBinder> binder_;
    std::shared_ptr<const DefaultContractResolver> resolver_;
    reflect_json::PreserveReferencesHandling preserve_references_handling_ =
        reflect_json::PreserveReferencesHandling::None;
    reflect_json::MetadataPropertyHandling metadata_property_handling_ =
        reflect_json::MetadataPropertyHandling::Default;
    reflect_json::ReferenceLoopHandling reference_loop_handling_ = reflect_json::ReferenceLoopHandling::Error;
    std::vector<std::shared_ptr<const JsonConverter<>>> converters_;
};

inline const JsonSerializer& detail::default_serializer() {
    static const JsonSerializer serializer;
    return serializer;
}

template <typename T>
std::unique_ptr<JToken> JToken::FromObject(const T& value) {
    return FromObject(value, JsonSerializer::CreateDefault());
}

template <typename T>
std::unique_ptr<JToken> JToken::FromObject(const T& value, const JsonSerializer& serializer) {
    JTokenWriter writer;
    serializer.Serialize(writer, value);
    return writer.TakeToken();
}

namespace detail {

/// Serializes to a tree whose top must be an N.
template <typename N, typename T>
N node_from_object(const T& value, const JsonSerializer& serializer, JTokenType type, const char* name) {
    const auto token = JToken::FromObject(value, serializer);
    if (token->Type() != type) {
        throw std::invalid_argument("Object serialized to " + ToString(token->Type()) + ". " + name +
                                    " instance expected.");
    }
    return std::move(static_cast<N&>(*token));
}

} // namespace detail

template <typename T>
JObject JObject::FromObject(const T& value) {
    return FromObject(value, JsonSerializer::CreateDefault());
}

template <typename T>
JObject JObject::FromObject(const T& value, const JsonSerializer& serializer) {
    return detail::node_from_object<JObject>(value, serializer, JTokenType::Object, "JObject");
}

template <typename T>
JArray JArray::FromObject(const T& value) {
    return FromObject(value, JsonSerializer::CreateDefault());
}

template <typename T>
JArray JArray::FromObject(const T& value, const JsonSerializer& serializer) {
    return detail::node_from_object<JArray>(value, serializer, JTokenType::Array, "JArray");
}

template <typename T>
T JToken::ToObject() const {
    return ToObject<T>(JsonSerializer::CreateDefault());
}

template <typename T>
T JToken::ToObject(const JsonSerializer& serializer) const {
    const JToken& token = Type() == JTokenType::Property ? *Children().begin() : *this;
    JTokenReader reader(token);
    return serializer.Deserialize<T>(reader);
}

} // namespace reflect_json
