// Turns JSON tokens into C++ values, reading straight from a JsonReader.
#pragma once

#include <reflect_json/core/big_integer.hpp>
#include <reflect_json/core/date_time.hpp>
#include <reflect_json/core/decimal.hpp>
#include <reflect_json/core/detail/float_format.hpp>
#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/core/json_text_writer.hpp>
#include <reflect_json/dom/jtoken_writer.hpp>
#include <reflect_json/serialization/callbacks.hpp>
#include <reflect_json/serialization/contract.hpp>
#include <reflect_json/serialization/enum_names.hpp>
#include <reflect_json/serialization/error_handling.hpp>
#include <reflect_json/serialization/registered_types.hpp>
#include <reflect_json/serialization/runtime_contract.hpp>
#include <reflect_json/serialization/type_category.hpp>
#include <reflect_json/serialization/type_name.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <meta>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace reflect_json::detail {

template <typename T>
constexpr bool always_false_reading = false;

template <typename T>
struct enum_like : std::false_type {};
template <typename E>
    requires std::is_enum_v<E>
struct enum_like<E> : std::true_type {
    using enum_type = E;
};
template <typename E>
    requires std::is_enum_v<E>
struct enum_like<std::optional<E>> : std::true_type {
    using enum_type = E;
};

/// The untyped access to T, an enum or optional enum, registered so that
/// converters chosen at runtime recognize it.
template <typename T>
const enum_access& enum_access_of() {
    using E = typename enum_like<T>::enum_type;
    static const enum_access access = [] {
        enum_access result{
            .description = &enum_description_of<E>,
            .type_name = type_name<T>,
            .nullable = !std::is_enum_v<T>,
            .has_value = [](const void* value) {
                if constexpr (std::is_enum_v<T>) {
                    (void)value;
                    return true;
                } else {
                    return static_cast<const T*>(value)->has_value();
                }
            },
            .load = [](const void* value) {
                if constexpr (std::is_enum_v<T>) {
                    return enum_bits(*static_cast<const T*>(value));
                } else {
                    return enum_bits(**static_cast<const T*>(value));
                }
            },
            .store = [](void* value, std::uint64_t bits) { *static_cast<T*>(value) = enum_from_bits<E>(bits); },
            .reset = [](void* value) { *static_cast<T*>(value) = T{}; },
        };
        return result;
    }();
    static const bool registered = (enum_registry::add(typeid(T), access), true);
    (void)registered;
    return access;
}

/// The first of the call's converters that converts T, if any.
template <typename T>
const JsonConverter<>* runtime_converter(const serialization_context& context) {
    if (context.converters == nullptr) {
        return nullptr;
    }
    if constexpr (enum_like<T>::value) {
        (void)enum_access_of<T>();
    }
    for (const auto& converter : *context.converters) {
        if (converter != nullptr && converter->CanConvert(typeid(T))) {
            return converter.get();
        }
    }
    return nullptr;
}

[[noreturn]] inline void throw_serialization_error(const JsonReader& reader, std::string_view message) {
    std::optional<LineInfo> line;
    if (reader.HasLineInfo()) {
        line = LineInfo{reader.LineNumber(), reader.LinePosition()};
    }
    throw JsonSerializationException::Create(message, reader.Path(), line);
}

/// The current value as error messages show it: `{null}`, a quoted string,
/// `True`/`False`, or a number.
inline std::string describe_current_value(const JsonReader& reader) {
    return std::visit(
        []<typename V>(const V& v) -> std::string {
            if constexpr (std::same_as<V, std::monostate>) {
                return "{null}";
            } else if constexpr (std::same_as<V, std::string>) {
                return "\"" + v + "\"";
            } else if constexpr (std::same_as<V, bool>) {
                return v ? "True" : "False";
            } else if constexpr (std::same_as<V, double>) {
                return format_double(v, false);
            } else if constexpr (std::same_as<V, BigInteger> || std::same_as<V, Decimal> ||
                                 std::same_as<V, DateTime>) {
                return v.ToString();
            } else if constexpr (std::same_as<V, std::vector<std::uint8_t>>) {
                return "System.Byte[]";
            } else {
                return std::to_string(v);
            }
        },
        reader.Value());
}

/// "Error converting value ... to type '...'." for the current value.
[[noreturn]] inline void throw_conversion_error(const JsonReader& reader, std::string_view type) {
    throw_serialization_error(reader, "Error converting value " + describe_current_value(reader) + " to type '" +
                                          std::string(type) + "'.");
}

template <typename T>
[[noreturn]] void throw_conversion_error(const JsonReader& reader) {
    throw_conversion_error(reader, type_name<T>);
}

/// Reads the next token, skipping comments. Returns false at the end.
inline bool read_skipping_comments(JsonReader& reader) {
    while (reader.Read()) {
        if (reader.TokenType() != JsonToken::Comment) {
            return true;
        }
    }
    return false;
}

/// Throws if anything but comments follows the value just read.
inline void check_additional_content(JsonReader& reader) {
    while (reader.Read()) {
        if (reader.TokenType() != JsonToken::Comment) {
            throw_serialization_error(reader,
                                      "Additional text found in JSON string after finishing deserializing object.");
        }
    }
}

template <typename T>
struct nullable_value;
template <typename T>
struct nullable_value<std::optional<T>> {
    using type = T;
};
template <typename T, typename D>
struct nullable_value<std::unique_ptr<T, D>> {
    using type = T;
};
template <typename T>
struct nullable_value<std::shared_ptr<T>> {
    using type = T;
};

/// Whether one of a variant's alternatives is a date or a tree, which may
/// hold dates.
template <typename V>
struct has_date_alternative;
template <typename... Ts>
struct has_date_alternative<std::variant<Ts...>>
    : std::bool_constant<(... || (category_of<Ts> == type_category::date || category_of<Ts> == type_category::token))> {
};

/// Reads past comments to the next value, without looking for dates.
inline bool read_without_dates(JsonReader& reader) {
    struct scope {
        JsonReader& reader;
        DateParseHandling previous = reader.DateParseHandling();
        ~scope() { reader.DateParseHandling(previous); }
    };
    const scope restore{reader};
    reader.DateParseHandling(DateParseHandling::None);
    return read_skipping_comments(reader);
}

/// Moves to the next value, reading it the way T wants: typed reads for
/// strings, booleans, doubles, bytes and signed integers, so that their
/// conversions (such as `"12"` to 12) happen in the reader. Returns false
/// at the end of the input.
template <typename T>
bool advance_for(JsonReader& reader, const serialization_context& context) {
    constexpr type_category category = category_of<T>;
    if constexpr (!has_type_converter<T> && category == type_category::variant) {
        if constexpr (!has_date_alternative<T>::value) {
            // Text that looks like a date stays as it is.
            return read_without_dates(reader);
        } else {
            return read_skipping_comments(reader);
        }
    } else if constexpr (has_type_converter<T>) {
        // A converter reads the tokens as they are, and a variant picks its
        // alternative by the token.
        return read_skipping_comments(reader);
    } else if (const JsonConverter<>* converter = runtime_converter<T>(context);
               converter != nullptr && converter->CanRead()) {
        return read_skipping_comments(reader);
    } else if constexpr (std::is_pointer_v<T> && category == type_category::nullable) {
        return read_skipping_comments(reader);
    } else if constexpr (category == type_category::nullable) {
        return advance_for<typename nullable_value<T>::type>(reader, context);
    } else {
        if constexpr (std::same_as<T, bool>) {
            (void)reader.ReadAsBoolean();
        } else if constexpr (std::same_as<T, std::string> || std::same_as<T, char>) {
            // Before the integers: char is an integral type.
            (void)reader.ReadAsString();
        } else if constexpr (std::same_as<T, int>) {
            (void)reader.ReadAsInt32();
        } else if constexpr (std::signed_integral<T>) {
            (void)reader.ReadAsInt64();
        } else if constexpr (std::floating_point<T>) {
            (void)reader.ReadAsDouble();
        } else if constexpr (std::same_as<T, Decimal>) {
            (void)reader.ReadAsDecimal();
        } else if constexpr (category == type_category::bytes) {
            (void)reader.ReadAsBytes();
        } else if constexpr (category == type_category::text) {
            (void)reader.ReadAsString();
        } else if constexpr (category == type_category::date) {
            (void)reader.ReadAsDateTime();
        } else {
            return read_skipping_comments(reader);
        }
        return reader.TokenType() != JsonToken::None;
    }
}

template <typename T>
void read_current(JsonReader& reader, T& out, const serialization_context& context);

/// Reads the JSON value at the reader into a new node of type N, or of any
/// type for JToken.
template <typename N>
std::unique_ptr<N> read_node(JsonReader& reader) {
    static_assert(!std::same_as<N, JProperty> && !std::same_as<N, JContainer>,
                  "reflect_json: only JToken, JValue, JRaw, JObject, JArray and JConstructor can be read");
    if constexpr (std::same_as<N, JRaw>) {
        std::string json;
        JsonTextWriter writer(json);
        writer.WriteToken(reader);
        writer.Close();
        return std::make_unique<JRaw>(std::move(json));
    } else {
        if constexpr (std::same_as<N, JObject> || std::same_as<N, JArray>) {
            if (reader.TokenType() == JsonToken::Null || reader.TokenType() == JsonToken::Undefined) {
                throw_conversion_error<N>(reader);
            }
        }
        JTokenWriter writer;
        writer.WriteToken(reader);
        std::unique_ptr<JToken> token = writer.TakeToken();
        if constexpr (std::same_as<N, JToken>) {
            return token;
        } else {
            constexpr std::string_view expected = std::same_as<N, JObject>        ? "JObject"
                                                  : std::same_as<N, JArray>       ? "JArray"
                                                  : std::same_as<N, JConstructor> ? "JConstructor"
                                                                                  : "JValue";
            if (class_name_of(*token) != expected) {
                throw_serialization_error(reader, "Deserialized JSON type '" + std::string(class_name_of(*token)) +
                                                      "' is not compatible with expected type '" +
                                                      std::string(expected) + "'.");
            }
            return std::unique_ptr<N>(static_cast<N*>(token.release()));
        }
    }
}

/// Creates a T from the reader's current token: default-constructed and
/// then read into, or through the constructor reading picks for it (see
/// construction.hpp).
template <typename T>
T create_value(JsonReader& reader, const serialization_context& context);

/// How containers read their elements: as the serializer reads any value.
struct plain_items {
    template <typename E>
    static bool advance(JsonReader& reader, const serialization_context& context) {
        return advance_for<E>(reader, context);
    }
    template <typename E>
    static E create(JsonReader& reader, const serialization_context& context) {
        return create_value<E>(reader, context);
    }
    template <typename E>
    static void read_into(JsonReader& reader, E& out, const serialization_context& context) {
        read_current(reader, out, context);
    }
};

/// How containers read their elements through an item converter.
template <typename Attribute>
struct converter_items {
    template <typename E>
    static bool advance(JsonReader& reader, const serialization_context& context) {
        return converter_from<E, Attribute>().CanRead() ? read_skipping_comments(reader)
                                                        : advance_for<E>(reader, context);
    }
    template <typename E>
    static E create(JsonReader& reader, const serialization_context& context) {
        const JsonConverter<E>& converter = converter_from<E, Attribute>();
        if (converter.CanRead()) {
            return converter.ReadJson(reader, nullptr, serializer_of(context));
        }
        return create_value<E>(reader, context);
    }
    template <typename E>
    static void read_into(JsonReader& reader, E& out, const serialization_context& context) {
        const JsonConverter<E>& converter = converter_from<E, Attribute>();
        if (converter.CanRead()) {
            out = converter.ReadJson(reader, &out, serializer_of(context));
        } else {
            read_current(reader, out, context);
        }
    }
};

/// Reads the next value into `out`.
template <typename T>
void read_value(JsonReader& reader, T& out, const serialization_context& context) {
    if (!advance_for<T>(reader, context)) {
        throw_serialization_error(reader, "Unexpected end when deserializing value.");
    }
    read_current(reader, out, context);
}

template <typename T>
bool in_range(const TokenValue& value, T& out) {
    if (const auto* i = std::get_if<std::int64_t>(&value)) {
        if (std::in_range<T>(*i)) {
            out = static_cast<T>(*i);
            return true;
        }
    } else if (const auto* u = std::get_if<std::uint64_t>(&value)) {
        if (std::in_range<T>(*u)) {
            out = static_cast<T>(*u);
            return true;
        }
    }
    return false;
}

template <typename Duration>
void from_date_time(const DateTime& date, std::chrono::sys_time<Duration>& out) {
    out = date.ToSysTime<Duration>();
}

template <typename Duration>
void from_date_time(const DateTime& date, std::chrono::local_time<Duration>& out) {
    out = date.ToLocalTime<Duration>();
}

inline void from_date_time(const DateTime& date, DateTime& out) { out = date; }

/// Reads a Date token, or the text of one.
template <typename T>
void read_date(JsonReader& reader, T& out) {
    std::optional<DateTime> date;
    if (const auto* held = std::get_if<DateTime>(&reader.Value())) {
        date = held->WithZone(reader.DateTimeZoneHandling());
    } else if (const auto* text = std::get_if<std::string>(&reader.Value())) {
        date = reader.ParseDate(*text);
    }
    if (!date) {
        throw_conversion_error<T>(reader);
    }
    try {
        from_date_time(*date, out);
    } catch (const std::out_of_range&) {
        throw_conversion_error<T>(reader);
    }
}

template <typename T>
void read_integer(JsonReader& reader, T& out) {
    if (reader.TokenType() == JsonToken::Integer && in_range(reader.Value(), out)) {
        return;
    }
    if (reader.TokenType() == JsonToken::String) {
        // Strings hold integers too, written in decimal.
        const auto& text = std::get<std::string>(reader.Value());
        T parsed{};
        const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
        if (result.ec == std::errc() && result.ptr == text.data() + text.size() && !text.empty()) {
            out = parsed;
            return;
        }
    }
    throw_conversion_error<T>(reader);
}

template <typename E>
void read_enum(JsonReader& reader, E& out) {
    using U = std::underlying_type_t<E>;
    U number{};
    if (reader.TokenType() == JsonToken::Integer && in_range(reader.Value(), number)) {
        out = static_cast<E>(number);
        return;
    }
    if (reader.TokenType() == JsonToken::String) {
        if (const auto parsed = parse_enum<E>(std::get<std::string>(reader.Value()))) {
            out = *parsed;
            return;
        }
    }
    throw_conversion_error<E>(reader);
}

/// A property name and the index of its member in the contract.
/// Reads the value after a property name into `target`. A null is skipped
/// when the property's NullValueHandling is Ignore, and a primitive value
/// equal to `default_value` is skipped when its DefaultValueHandling is
/// Ignore without Populate; either leaves `target` as it is.
template <typename M>
void read_property_value(JsonReader& reader, M& target, const runtime_property& property,
                         const serialization_context& context, const M& default_value) {
    if (!advance_for<M>(reader, context)) {
        throw_serialization_error(reader, "Unexpected end when deserializing value.");
    }
    const JsonToken token = reader.TokenType();
    if ((token == JsonToken::Null || token == JsonToken::Undefined) &&
        property.resolved_null_value_handling(context) == NullValueHandling::Ignore) {
        return;
    }
    enter_value(context, property.value_state());
    if constexpr (deeply_equality_comparable<M>() && std::is_move_assignable_v<M> && !std::is_array_v<M> &&
                  std::is_default_constructible_v<M>) {
        const DefaultValueHandling handling = property.resolved_default_value_handling(context);
        if (has_flag(handling, DefaultValueHandling::Ignore) && !has_flag(handling, DefaultValueHandling::Populate) &&
            token != JsonToken::StartObject && token != JsonToken::StartArray) {
            M value{};
            read_current(reader, value, context);
            if (!(value == default_value)) {
                target = std::move(value);
            }
            return;
        }
    }
    read_current(reader, target, context);
}

/// Reads the value after a property name into the M at `address`.
template <typename M>
void read_at(JsonReader& reader, void* address, const runtime_property& property,
             const serialization_context& context) {
    read_property_value(reader, *static_cast<M*>(address), property, context, value_initialized<M>());
}

/// Reads the value after a property name into member I of the T at
/// `object`: for members that can't share read_at (bit-fields, references,
/// members with DefaultValue, members of virtual bases).
template <typename T, std::size_t I>
void read_member(JsonReader& reader, void* object, const runtime_property& property,
                 const serialization_context& context) {
    constexpr std::meta::info member = object_contract<T>::members[I];
    if constexpr (!is_writable_member(member)) {
        // Const and reference members are written but never read.
        reader.Skip();
    } else if constexpr (converter_annotation(member) != std::meta::info{}) {
        using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
        const JsonConverter<M>& converter =
            converter_from<M, std::remove_cv_t<typename[:std::meta::type_of(converter_annotation(member)):]>>();
        T& target = *static_cast<T*>(object);
        if (!converter.CanRead()) {
            read_property_value(reader, target.[:member:], property, context, member_default<T, I>());
            return;
        }
        if (!read_skipping_comments(reader)) {
            throw_serialization_error(reader, "Unexpected end when deserializing value.");
        }
        const JsonToken token = reader.TokenType();
        if ((token == JsonToken::Null || token == JsonToken::Undefined) &&
            property.resolved_null_value_handling(context) == NullValueHandling::Ignore) {
            return;
        }
        target.[:member:] = converter.ReadJson(reader, &target.[:member:], serializer_of(context));
    } else if constexpr (item_converter_annotation(member) != std::meta::info{}) {
        using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
        using Items =
            converter_items<std::remove_cv_t<typename[:std::meta::type_of(item_converter_annotation(member)):]>>;
        constexpr type_category category = category_of<M>;
        static_assert(category == type_category::sequence || category == type_category::map,
                      "reflect_json: JsonItemConverter goes on a member that is a sequence or a map");
        T& target = *static_cast<T*>(object);
        if (!advance_for<M>(reader, context)) {
            throw_serialization_error(reader, "Unexpected end when deserializing value.");
        }
        const JsonToken token = reader.TokenType();
        if ((token == JsonToken::Null || token == JsonToken::Undefined) &&
            property.resolved_null_value_handling(context) == NullValueHandling::Ignore) {
            return;
        }
        if constexpr (category == type_category::sequence) {
            if (token == JsonToken::StartArray) {
                read_sequence<M, Items>(reader, target.[:member:], context);
                return;
            }
        } else {
            if (token == JsonToken::StartObject) {
                read_map<M, Items>(reader, target.[:member:], context);
                return;
            }
        }
        read_current(reader, target.[:member:], context);
    } else {
        using M = std::remove_cvref_t<typename[:std::meta::type_of(member):]>;
        T& target = *static_cast<T*>(object);
        if constexpr (std::meta::is_bit_field(member)) {
            // A bit-field can't bind to a reference: read into a temporary.
            M value = target.[:member:];
            read_property_value(reader, value, property, context, member_default<T, I>());
            target.[:member:] = value;
        } else {
            read_property_value(reader, target.[:member:], property, context, member_default<T, I>());
        }
    }
}

/// Where a reader is. A named type, so handle_error() isn't compiled again
/// for every type that is read.
struct reader_path {
    const JsonReader& reader;
    std::string operator()() const { return reader.Path(); }
};

/// handle_error() for an error while reading into `object`.
template <typename T, typename Member>
bool handle_read_error(const JsonReader& reader, T* object, Member&& member, const serialization_context& context) {
    on_error_function on_error = nullptr;
    if constexpr (category_of<T> == type_category::object) {
        on_error = on_error_of<T>;
    }
    return handle_error(context.errors, object, typeid(T), on_error, std::forward<Member>(member),
                        reader_path{reader});
}

/// Moves past a value that failed, to the end of what is nested deeper
/// than `depth`.
inline void skip_failed_value(JsonReader& reader, int depth) {
    reader.Skip();
    while (reader.Depth() > depth && reader.Read()) {
    }
}

/// Throws because the JSON ended inside `object`, unless the error is
/// handled; what was read is then kept.
template <typename T>
void end_unexpectedly(const JsonReader& reader, T& object, const char* message,
                      const serialization_context& context) {
    try {
        throw_serialization_error(reader, message);
    } catch (...) {
        if (!handle_read_error(reader, &object, std::monostate(), context)) {
            throw;
        }
    }
}

/// The type a "$type" names, which must be registered. Null if it is E,
/// the type that is expected.
template <typename E>
const registered_type* resolve_type_name(const JsonReader& reader, const std::string& name,
                                         const serialization_context& context) {
    const registered_type* type = nullptr;
    if (context.binder != nullptr) {
        const std::type_info* const bound = context.binder->BindToType(name);
        if (bound != nullptr && *bound == typeid(E)) {
            return nullptr;
        }
        type = bound != nullptr ? type_registry::instance().find(*bound) : nullptr;
    } else {
        type = type_registry::instance().find(name);
        if (type == nullptr && name == json_type_name<E>) {
            return nullptr;
        }
    }
    if (type == nullptr) {
        throw_serialization_error(reader, "Type specified in JSON '" + name + "' was not resolved.");
    }
    if (type->type == typeid(E)) {
        return nullptr;
    }
    if (!type->is(typeid(E))) {
        throw_serialization_error(reader, "Type specified in JSON '" + name + "' is not compatible with '" +
                                              type_name<E> + "'.");
    }
    return type;
}

/// Goes to the next token inside an object's metadata.
inline void read_metadata_value(JsonReader& reader) {
    if (!read_skipping_comments(reader)) {
        throw_serialization_error(reader, "Unexpected end when reading JSON.");
    }
}

/// What the metadata at an object's start says.
struct object_metadata {
    /// The type that "$type" names if it isn't the one expected.
    const registered_type* type = nullptr;
    std::optional<std::string> id;
    /// The id that "$ref" refers to. The reader is at the object's end.
    std::optional<std::string> reference;
};

/// Reads past the metadata properties at an object's start: "$type", "$id",
/// and "$ref" if `references` says so. The reader goes from the start of the object, or the previous
/// property's value, to the first other property or the object's end.
template <typename E>
object_metadata read_metadata(JsonReader& reader, const serialization_context& context, bool references = false) {
    const TypeNameHandling handling = type_name_handling_of(context);
    object_metadata metadata;
    if (context.metadata_property_handling == MetadataPropertyHandling::Ignore) {
        read_skipping_comments(reader);
        return metadata;
    }
    while (read_skipping_comments(reader) && reader.TokenType() == JsonToken::PropertyName) {
        const auto& name = std::get<std::string>(reader.Value());
        if (name == "$type") {
            if (!read_skipping_comments(reader)) {
                throw_serialization_error(reader, "Unexpected end when reading JSON.");
            }
            if (reader.TokenType() != JsonToken::String) {
                throw_serialization_error(reader, std::string("Error reading '$type' metadata property. Property must "
                                                              "have a string value, got ") +
                                                      std::string(ToString(reader.TokenType())) + ".");
            }
            if (handling != TypeNameHandling::None) {
                metadata.type = resolve_type_name<E>(reader, std::get<std::string>(reader.Value()), context);
            }
        } else if (name == "$id") {
            read_metadata_value(reader);
            if (reader.TokenType() == JsonToken::String) {
                metadata.id = std::get<std::string>(reader.Value());
            } else if (reader.TokenType() == JsonToken::Integer) {
                metadata.id = describe_current_value(reader);
            } else {
                reader.Skip();
            }
        } else if (references && name == "$ref") {
            read_metadata_value(reader);
            if (reader.TokenType() == JsonToken::String) {
                metadata.reference = std::get<std::string>(reader.Value());
                read_metadata_value(reader);
                if (reader.TokenType() == JsonToken::PropertyName) {
                    throw_serialization_error(reader, "Additional content found in JSON reference object. A JSON "
                                                      "reference object should only have a $ref property.");
                }
                break;
            }
            if (reader.TokenType() != JsonToken::Null) {
                throw_serialization_error(reader, "JSON reference $ref property must have a string or null value.");
            }
        } else {
            break;
        }
    }
    return metadata;
}

/// Moves metadata properties to the front, in every object of a tree.
inline void move_metadata_first(JToken& token) {
    if (token.Type() == JTokenType::Object) {
        auto& object = static_cast<JObject&>(token);
        for (const char* name : {"$values", "$type", "$id"}) {
            if (JProperty* const property = object.Property(name)) {
                object.AddFirst(property->Remove());
            }
        }
    }
    for (JToken& child : token.Children()) {
        move_metadata_first(child);
    }
}

/// Reads the value at the reader into a tree with metadata properties first
/// if they may be anywhere. Returns null otherwise.
inline std::unique_ptr<JToken> read_ahead(JsonReader& reader, const serialization_context& context) {
    if (context.metadata_property_handling != MetadataPropertyHandling::ReadAhead ||
        (reader.TokenType() != JsonToken::StartObject && reader.TokenType() != JsonToken::StartArray)) {
        return nullptr;
    }
    std::unique_ptr<JToken> tree = JToken::Load(reader);
    move_metadata_first(*tree);
    return tree;
}

/// Goes to the first property of an object, past any metadata, or to its
/// end. Returns false if the JSON ends.
template <typename T>
bool begin_object(JsonReader& reader, const serialization_context& context) {
    if (context.types != nullptr && context.types->object_started) {
        context.types->object_started = false;
    } else if (const registered_type* type = read_metadata<T>(reader, context).type) {
        throw_serialization_error(reader, "Type specified in JSON '" + type->name + "' is not compatible with '" +
                                              type_name<T> + "'.");
    }
    return reader.TokenType() == JsonToken::PropertyName || reader.TokenType() == JsonToken::EndObject;
}

/// Whether the reader is at the start of an object, or begin_object() will
/// find that it is past it.
inline bool is_at_object(const JsonReader& reader, const serialization_context& context) {
    return reader.TokenType() == JsonToken::StartObject ||
           (context.types != nullptr && context.types->object_started);
}

/// The depth of the properties of the object begin_object() went into.
inline int property_depth(const JsonReader& reader) {
    return reader.TokenType() == JsonToken::EndObject ? reader.Depth() + 1 : reader.Depth();
}

/// Lets the next object read be one that has been begun, and takes that
/// back at the end if nothing was read.
class started_object {
public:
    explicit started_object(type_state& types) : types_(types) { types_.object_started = true; }
    started_object(const started_object&) = delete;
    started_object& operator=(const started_object&) = delete;
    ~started_object() { types_.object_started = false; }

private:
    type_state& types_;
};

/// The registered type of an object whose class derives from V, or null if
/// it is a V itself or isn't registered.
template <typename V>
const registered_type* other_type_of(const V& value) {
    if constexpr (std::is_polymorphic_v<V> && category_of<V> == type_category::object) {
        if (typeid(value) != typeid(V)) {
            return type_registry::instance().find(typeid(value));
        }
    }
    return nullptr;
}

/// Whether the object at the reader may say which type it is, as a class
/// that derives from V.
template <typename V>
bool reads_named_type(const JsonReader& reader, const serialization_context& context) {
    if constexpr (category_of<V> == type_category::object && !has_type_converter<V>) {
        return reader.TokenType() == JsonToken::StartObject && context.types != nullptr &&
               !context.types->object_started && type_name_handling_of(context) != TypeNameHandling::None &&
               context.metadata_property_handling != MetadataPropertyHandling::Ignore &&
               runtime_converter<V>(context) == nullptr;
    } else {
        return false;
    }
}

/// Whether the object at the reader may have an id, or refer to one.
template <typename T, typename V>
bool reads_shared_object(const JsonReader& reader, const serialization_context& context) {
    constexpr type_category category = category_of<V>;
    if constexpr (std::same_as<T, std::shared_ptr<V>> && !std::is_const_v<V> && !std::is_array_v<V> &&
                  !has_type_converter<V> &&
                  (category == type_category::object || category == type_category::map ||
                   category == type_category::sequence)) {
        return reader.TokenType() == JsonToken::StartObject && context.types != nullptr && context.read != nullptr &&
               !context.types->object_started &&
               context.metadata_property_handling != MetadataPropertyHandling::Ignore &&
               runtime_converter<V>(context) == nullptr;
    } else {
        return false;
    }
}

template <typename T, typename V>
void read_shared_object(JsonReader& reader, T& out, const serialization_context& context);

/// Reads a value into a smart pointer or std::optional: into the one it
/// holds, or else a new one.
template <typename T, typename V>
void read_unnamed_object(JsonReader& reader, T& out, const serialization_context& context) {
    if (out) {
        // An existing value is reused and filled in.
        if (const registered_type* type = other_type_of(*out)) {
            if constexpr (std::is_polymorphic_v<V> && !std::is_const_v<V>) {
                type->populate(reader, dynamic_cast<void*>(std::addressof(*out)), context);
            }
        } else {
            read_current(reader, *out, context);
        }
    } else if constexpr (std::is_abstract_v<V>) {
        throw_serialization_error(reader, std::string("Could not create an instance of type ") + type_name<V> +
                                              ". Type is an abstract class and cannot be instantiated.");
    } else if constexpr (std::same_as<T, std::optional<V>>) {
        out.emplace(create_value<V>(reader, context));
    } else if constexpr (std::same_as<T, std::shared_ptr<V>>) {
        out = std::make_shared<V>(create_value<V>(reader, context));
    } else {
        out = std::make_unique<V>(create_value<V>(reader, context));
    }
}

/// Reads an object, as the type its "$type" names if it has one, into a
/// smart pointer or std::optional.
template <typename T, typename V>
void read_named_object(JsonReader& reader, T& out, const serialization_context& context) {
    if constexpr (category_of<V> == type_category::object && !has_type_converter<V>) {
        const registered_type* const type = read_metadata<V>(reader, context).type;
        const started_object scope(*context.types);
        if (type == nullptr) {
            // As an object that doesn't name its type.
            read_unnamed_object<T, V>(reader, out, context);
            return;
        }
        if constexpr (std::same_as<T, std::optional<V>> || std::is_const_v<V>) {
            throw_serialization_error(reader, "Type specified in JSON '" + type->name + "' is not compatible with '" +
                                                  type_name<V> + "'.");
        } else {
            if constexpr (std::is_polymorphic_v<V>) {
                if (out && type->type == typeid(*out)) {
                    type->populate(reader, dynamic_cast<void*>(std::addressof(*out)), context);
                    return;
                }
            }
            void* const object = type->create(reader, context);
            out = T(static_cast<V*>(type->as(typeid(V), object)));
        }
    }
}

/// What the JSON had for a property of an object being read.
enum class presence : unsigned char { none, null, value };

/// Whether some property is required or is set to its default if missing.
inline bool tracks_presence(const std::vector<runtime_property>& properties, const serialization_context& context) {
    return std::ranges::any_of(properties, [&](const runtime_property& property) {
        return (property.required.has_value && property.required.value != Required::Default) ||
               has_flag(property.resolved_default_value_handling(context), DefaultValueHandling::Populate);
    });
}

/// Checks a property once its object has been read: a required property
/// must be there, and with a value if it requires one. A missing property
/// whose DefaultValueHandling includes Populate gets its default.
template <typename T>
void end_property(const JsonReader& reader, T& out, const runtime_property& property, presence found,
                  const serialization_context& context, bool may_populate = true) {
    const Required required = property.required.value_or(Required::Default);
    if (found == presence::none) {
        if (required == Required::AllowNull || required == Required::Always) {
            throw_serialization_error(reader, "Required property '" + property.property_name + "' not found in JSON.");
        }
        if (may_populate &&
            has_flag(property.resolved_default_value_handling(context), DefaultValueHandling::Populate)) {
            property.set_default(property.address_in(&out));
        }
    } else if (found == presence::null) {
        if (required == Required::Always) {
            throw_serialization_error(reader, "Required property '" + property.property_name +
                                                  "' expects a value but got null.");
        }
        if (required == Required::DisallowNull) {
            throw_serialization_error(reader, "Property '" + property.property_name + "' expects a non-null value.");
        }
    }
}

template <typename T, std::size_t I>
void read_accessor(JsonReader& reader, void* object, const runtime_property& property,
                   const serialization_context& context) {
    if constexpr (accessors_of<T>.accessors[I].setter != std::meta::info{}) {
        using M = setter_value_t<T, I>;
        constexpr std::meta::info annotation = converter_annotation(accessor_method<T, I>);
        constexpr bool converted = annotation != std::meta::info{};
        if (!(converted ? read_skipping_comments(reader) : advance_for<M>(reader, context))) {
            throw_serialization_error(reader, "Unexpected end when deserializing value.");
        }
        const JsonToken token = reader.TokenType();
        if ((token == JsonToken::Null || token == JsonToken::Undefined) &&
            property.resolved_null_value_handling(context) == NullValueHandling::Ignore) {
            return;
        }
        if constexpr (converted) {
            const JsonConverter<M>& converter =
                converter_from<M, std::remove_cv_t<typename[:std::meta::type_of(annotation):]>>();
            if (converter.CanRead()) {
                call_setter<T, I>(object, converter.ReadJson(reader, nullptr, serializer_of(context)));
                return;
            }
        }
        enter_value(context, property.value_state());
        M value = create_value<M>(reader, context);
        if constexpr (deeply_equality_comparable<M>() && std::is_default_constructible_v<M>) {
            const DefaultValueHandling handling = property.resolved_default_value_handling(context);
            if (has_flag(handling, DefaultValueHandling::Ignore) &&
                !has_flag(handling, DefaultValueHandling::Populate) && token != JsonToken::StartObject &&
                token != JsonToken::StartArray && value == accessor_default<T, I, M>()) {
                return;
            }
        }
        call_setter<T, I>(object, std::move(value));
    } else if constexpr (accessors_of<T>.accessors[I].filler != std::meta::info{}) {
        constexpr auto method = &[:accessors_of<T>.accessors[I].filler:];
        auto& target = (static_cast<T*>(object)->*method)();
        using M = std::remove_cvref_t<decltype(target)>;
        read_property_value(reader, target, property, context, accessor_default<T, I, M>());
    } else {
        // A getter alone is written but never read.
        reader.Skip();
    }
}

template <typename T>
void read_extension_data(JsonReader& reader, void* object, const std::string& name,
                         const serialization_context& context) {
    constexpr std::meta::info member = extension_data_of<T>;
    auto& map = static_cast<T*>(object)->[:member:];
    using V = typename std::remove_cvref_t<decltype(map)>::mapped_type;
    if (!advance_for<V>(reader, context)) {
        throw_serialization_error(reader, "Unexpected end when deserializing object.");
    }
    enter_value(context);
    map.insert_or_assign(name, create_value<V>(reader, context));
}

/// Reads the value after a property name into the property's member, as its
/// contract resolver says.
inline void read_property(JsonReader& reader, void* object, const runtime_property& property,
                          const serialization_context& context) {
    if (property.should_deserialize && !property.should_deserialize(object)) {
        reader.Skip();
    } else if (property.converter != nullptr && property.writable && property.converter->CanRead()) {
        if (!read_skipping_comments(reader)) {
            throw_serialization_error(reader, "Unexpected end when deserializing value.");
        }
        const JsonToken token = reader.TokenType();
        if ((token == JsonToken::Null || token == JsonToken::Undefined) &&
            property.resolved_null_value_handling(context) == NullValueHandling::Ignore) {
            return;
        }
        // The member isn't const: it is writable.
        property.converter->read_untyped(reader, const_cast<void*>(property.value_address(property.address_in(object))),
                                         true, *property.value_type, serializer_of(context));
    } else {
        property.read(reader, property.address_in(object), property, context);
    }
}

template <typename T>
void read_object(JsonReader& reader, T& out, const serialization_context& context) {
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
    bool more = begin_object<T>(reader, context);
    const int depth = property_depth(reader);
    call_callbacks<OnDeserializing>(out);
    const runtime_object_contract& contract = runtime_contract_of<T>(context);
    const auto& properties = contract.properties();
    // What the JSON has for each property, kept only when some property is
    // required or sets missing members to their default.
    const bool track_presence = tracks_presence(properties, context);
    std::vector<presence> presences(track_presence ? properties.size() : 0, presence::none);
    for (; more; more = read_skipping_comments(reader)) {
        if (reader.TokenType() == JsonToken::EndObject) {
            for (std::size_t i = 0; i < presences.size(); ++i) {
                try {
                    end_property(reader, out, properties[i], presences[i], context);
                } catch (...) {
                    if (!handle_read_error(reader, &out, properties[i].property_name, context)) {
                        throw;
                    }
                }
            }
            call_callbacks<OnDeserialized>(out);
            return;
        }
        const auto& name = std::get<std::string>(reader.Value());
        const runtime_property* const property = contract.find(name);
        std::string other_name; // of a property without a member
        try {
            if (property != nullptr) {
                read_property(reader, &out, *property, context);
                if (property->set_is_specified != nullptr) {
                    property->set_is_specified(&out);
                }
                if (track_presence) {
                    const JsonToken token = reader.TokenType();
                    presences[static_cast<std::size_t>(property - properties.data())] =
                        token == JsonToken::Null || token == JsonToken::Undefined ? presence::null : presence::value;
                }
            } else if (contract.resolved_missing_member_handling(context) == MissingMemberHandling::Error) {
                other_name = name;
                throw_serialization_error(reader, "Could not find member '" + name + "' on object of type '" +
                                                      type_name<T> + "'");
            } else if (contract.read_extension_data != nullptr) {
                other_name = name;
                contract.read_extension_data(reader, &out, other_name, context);
            } else {
                // Properties without a member are skipped.
                reader.Skip();
            }
        } catch (...) {
            if (!handle_read_error(reader, &out, property != nullptr ? property->property_name : other_name,
                                   context)) {
                throw;
            }
            skip_failed_value(reader, depth);
        }
    }
    end_unexpectedly(reader, out, "Unexpected end when deserializing object.", context);
}

[[noreturn]] inline void throw_needs_array(const JsonReader& reader, const char* type) {
    throw_serialization_error(reader, std::string("Cannot deserialize the current JSON object (e.g. {\"name\":\"value\"}) "
                                                  "into type '") +
                                          type + "' because the type requires a JSON array (e.g. [1,2,3]) to "
                                                 "deserialize correctly.");
}

/// Arrays whose length is part of the type: std::array and C arrays.
template <typename T>
concept fixed_size_sequence =
    std::is_bounded_array_v<T> || (requires { std::tuple_size<T>::value; } && !requires(T t) { t.push_back(t[0]); });

template <typename T>
using element_type_t = std::remove_cv_t<std::ranges::range_value_t<T>>;

/// Adds an element at the end of a growable sequence, or into a set.
template <typename C, typename E>
void append_element(C& container, E&& element) {
    if constexpr (requires { container.push_back(std::forward<E>(element)); }) {
        container.push_back(std::forward<E>(element));
    } else if constexpr (requires { container.insert(std::forward<E>(element)); }) {
        container.insert(std::forward<E>(element));
    } else {
        static_assert(always_false_reading<C>, "reflect_json: this sequence has no push_back or insert to read into");
    }
}

/// Goes to the array of an object {"$type":...,"$values":[...]}. Returns
/// false if its value is null. Throws for any other object.
template <typename T>
bool read_wrapped_array(JsonReader& reader, const serialization_context& context) {
    std::exception_ptr error;
    try {
        throw_needs_array(reader, type_name<T>);
    } catch (...) {
        error = std::current_exception();
    }
    if (context.metadata_property_handling == MetadataPropertyHandling::Ignore ||
        read_metadata<T>(reader, context).type != nullptr || reader.TokenType() != JsonToken::PropertyName ||
        std::get<std::string>(reader.Value()) != "$values" || !read_skipping_comments(reader)) {
        std::rethrow_exception(error);
    }
    if (reader.TokenType() != JsonToken::StartArray) {
        std::rethrow_exception(error);
    }
    return true;
}

/// Reads a JSON array into a sequence. Growable sequences and sets keep
/// what they hold and get the new elements added; a fixed-size array must
/// get exactly as many elements as it has.
template <typename T, typename Items>
void read_sequence(JsonReader& reader, T& out, const serialization_context& context) {
    if (reader.TokenType() == JsonToken::StartObject) {
        if (read_wrapped_array<T>(reader, context)) {
            read_sequence<T, Items>(reader, out, context);
            read_skipping_comments(reader); // the end of the object around it
        }
        return;
    }
    if (reader.TokenType() != JsonToken::StartArray) {
        throw_conversion_error<T>(reader);
    }
    const type_state items = element_state_of(context);
    using E = element_type_t<T>;
    const int depth = reader.Depth() + 1;
    std::size_t count = 0;
    bool ended = false;
    std::optional<std::string> last_error_path;
    while (true) {
        try {
            enter_value(context, items);
            if (!Items::template advance<E>(reader, context)) {
                ended = true;
            } else if (reader.TokenType() == JsonToken::EndArray) {
                break;
            } else if constexpr (fixed_size_sequence<T>) {
                if (count >= std::size(out)) {
                    throw_serialization_error(reader, "Too many values in a JSON array for type '" +
                                                          std::string(type_name<T>) + "', which holds " +
                                                          std::to_string(std::size(out)) + ".");
                }
                Items::read_into(reader, out[count], context);
            } else {
                append_element(out, Items::template create<E>(reader, context));
            }
        } catch (...) {
            if (!handle_read_error(reader, &out, count, context)) {
                throw;
            }
            skip_failed_value(reader, depth);
            std::string path = reader.Path();
            if (last_error_path == path) {
                throw_serialization_error(reader, "Infinite loop detected from error handling.");
            }
            last_error_path = std::move(path);
        }
        if (ended) {
            end_unexpectedly(reader, out, "Unexpected end when deserializing array.", context);
            return;
        }
        ++count;
    }
    if constexpr (fixed_size_sequence<T>) {
        if (count != std::size(out)) {
            throw_serialization_error(reader, "Too few values in a JSON array for type '" + std::string(type_name<T>) +
                                                  "', which holds " + std::to_string(std::size(out)) + ": " +
                                                  std::to_string(count) + ".");
        }
    }
}

/// Converts a property name to a map key: the reverse of how keys are
/// written.
template <typename K>
std::optional<K> key_from_string(std::string_view text) {
    if constexpr (std::same_as<K, std::string>) {
        return std::string(text);
    } else if constexpr (std::same_as<K, bool>) {
        if (equals_ignoring_ascii_case(text, "true")) {
            return true;
        }
        if (equals_ignoring_ascii_case(text, "false")) {
            return false;
        }
        return std::nullopt;
    } else if constexpr (std::same_as<K, char>) {
        return text.size() == 1 ? std::optional<K>(text.front()) : std::nullopt;
    } else if constexpr (std::is_arithmetic_v<K>) {
        K value{};
        const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
        if (text.empty() || result.ec != std::errc() || result.ptr != text.data() + text.size()) {
            return std::nullopt;
        }
        return value;
    } else if constexpr (json_text<K>) {
        return text_conversion<K>::from_text(text);
    } else if constexpr (std::is_enum_v<K>) {
        return parse_enum<K>(text);
    } else {
        static_assert(always_false_reading<K>, "reflect_json: this map key type can't be read from a JSON property "
                                               "name");
    }
}

/// Reads a JSON object into a map. A key already in the map gets the new
/// value; the map's other entries stay.
template <typename T, typename Items>
void read_map(JsonReader& reader, T& out, const serialization_context& context) {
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
    using K = std::remove_cv_t<typename T::key_type>;
    using V = typename T::mapped_type;
    const type_state items = element_state_of(context);
    bool more = begin_object<T>(reader, context);
    const int depth = property_depth(reader);
    for (; more; more = read_skipping_comments(reader)) {
        if (reader.TokenType() == JsonToken::EndObject) {
            return;
        }
        const std::string name = std::get<std::string>(reader.Value());
        try {
            const auto key = key_from_string<K>(name);
            if (!key) {
                throw_serialization_error(reader, "Could not convert string '" + name + "' to dictionary key type '" +
                                                      type_name<K> + "'.");
            }
            if (!Items::template advance<V>(reader, context)) {
                throw_serialization_error(reader, "Unexpected end when deserializing value.");
            }
            enter_value(context, items);
            V value = Items::template create<V>(reader, context);
            if constexpr (requires { out.insert_or_assign(*key, std::move(value)); }) {
                out.insert_or_assign(*key, std::move(value));
            } else {
                out.emplace(*key, std::move(value));
            }
        } catch (...) {
            if (!handle_read_error(reader, &out, name, context)) {
                throw;
            }
            skip_failed_value(reader, depth);
        }
    }
    end_unexpectedly(reader, out, "Unexpected end when deserializing object.", context);
}

template <typename T, std::size_t I>
void read_tuple_item(JsonReader& reader, T& tuple, const serialization_context& context) {
    read_value(reader, std::get<I>(tuple), context);
}

/// Reads a JSON object with the properties Item1, Item2... into a tuple.
template <typename T>
void read_tuple(JsonReader& reader, T& out, const serialization_context& context) {
    if (reader.TokenType() != JsonToken::StartObject) {
        throw_conversion_error<T>(reader);
    }
    constexpr std::size_t size = std::tuple_size_v<T>;
    static constexpr auto readers = []<std::size_t... I>(std::index_sequence<I...>) {
        return std::array<void (*)(JsonReader&, T&, const serialization_context&), size>{
            &read_tuple_item<T, I>...};
    }(std::make_index_sequence<size>());
    while (read_skipping_comments(reader)) {
        if (reader.TokenType() == JsonToken::EndObject) {
            return;
        }
        const auto& name = std::get<std::string>(reader.Value());
        std::size_t index = 0;
        const bool is_item = name.size() > 4 && equals_ignoring_ascii_case(name.substr(0, 4), "item") &&
                             key_from_string<std::size_t>(std::string_view(name).substr(4)).transform([&](std::size_t n) {
                                 index = n;
                                 return true;
                             }).value_or(false);
        if (is_item && index >= 1 && index <= size) {
            readers[index - 1](reader, out, context);
        } else {
            reader.Skip();
        }
    }
    throw_serialization_error(reader, "Unexpected end when deserializing object.");
}

/// Converts the reader's current token, and for containers everything up
/// to their end, into `out`.
/// The shape of a JSON value, for choosing a variant's alternative.
enum class json_shape : unsigned char { none, null, boolean, integer, number, string, array, object };

/// The shape of the values an alternative is written as.
template <typename A>
consteval json_shape shape_of() {
    constexpr type_category category = category_of<A>;
    if constexpr (std::same_as<A, std::monostate>) {
        return json_shape::null;
    } else if constexpr (std::same_as<A, JObject>) {
        return json_shape::object;
    } else if constexpr (std::same_as<A, JArray>) {
        return json_shape::array;
    } else if constexpr (std::same_as<A, bool>) {
        return json_shape::boolean;
    } else if constexpr (category == type_category::enumeration ||
                         (category == type_category::primitive && !std::floating_point<A> &&
                          !std::same_as<A, Decimal>)) {
        return json_shape::integer;
    } else if constexpr (category == type_category::primitive) {
        return json_shape::number;
    } else if constexpr (category == type_category::string || category == type_category::text ||
                         category == type_category::date) {
        return json_shape::string;
    } else if constexpr (category == type_category::sequence) {
        return json_shape::array;
    } else if constexpr (category == type_category::map || category == type_category::object ||
                         category == type_category::tuple) {
        return json_shape::object;
    } else {
        return json_shape::none;
    }
}

/// Why variant V's alternatives can't be told apart by shape, or an empty
/// string.
template <typename V>
inline constexpr const char* variant_error = [] consteval {
    return [&]<std::size_t... I>(std::index_sequence<I...>) {
        const json_shape shapes[] = {shape_of<std::variant_alternative_t<I, V>>()...};
        const std::string names[] = {readable_type_name(
            std::meta::display_string_of(std::meta::dealias(^^std::variant_alternative_t<I, V>)))...};
        const char* const shape_names[] = {"none", "null", "a boolean", "an integer", "a number",
                                           "a string", "an array", "an object"};
        for (std::size_t i = 0; i < sizeof...(I); ++i) {
            if (shapes[i] == json_shape::none) {
                return std::define_static_string("reflect_json: the variant alternative '" + names[i] +
                                                 "' can't be chosen by the shape of its JSON value");
            }
            for (std::size_t k = i + 1; k < sizeof...(I); ++k) {
                if (shapes[i] == shapes[k]) {
                    return std::define_static_string(
                        "reflect_json: the variant alternatives '" + names[i] + "' and '" + names[k] +
                        "' are both written as " + shape_names[static_cast<std::size_t>(shapes[i])] +
                        ", so reading can't tell them apart");
                }
            }
        }
        return std::define_static_string(std::string_view());
    }(std::make_index_sequence<std::variant_size_v<V>>());
}();

/// The index of V's alternative with the given shape, or the variant's
/// size if none has it.
template <typename V>
constexpr std::size_t alternative_with(json_shape shape) {
    return [&]<std::size_t... I>(std::index_sequence<I...>) {
        std::size_t found = sizeof...(I);
        ((shape_of<std::variant_alternative_t<I, V>>() == shape && found == sizeof...(I) ? (found = I) : 0), ...);
        return found;
    }(std::make_index_sequence<std::variant_size_v<V>>());
}

/// Reads a variant: the alternative whose shape matches the token, with
/// integers going to a floating-point alternative and numbers to an
/// integral one when the variant has no better match.
template <typename V>
V read_variant(JsonReader& reader, const serialization_context& context) {
    static_assert(variant_error<V>[0] == '\0', std::string_view(variant_error<V>));
    constexpr std::size_t size = std::variant_size_v<V>;
    const JsonToken token = reader.TokenType();
    std::size_t index = size;
    switch (token) {
    case JsonToken::Null:
    case JsonToken::Undefined:
        index = alternative_with<V>(json_shape::null);
        break;
    case JsonToken::Boolean:
        index = alternative_with<V>(json_shape::boolean);
        break;
    case JsonToken::Integer:
        index = alternative_with<V>(json_shape::integer);
        if (index == size) {
            index = alternative_with<V>(json_shape::number);
        }
        break;
    case JsonToken::Float:
        index = alternative_with<V>(json_shape::number);
        if (index == size) {
            index = alternative_with<V>(json_shape::integer);
        }
        break;
    case JsonToken::String:
    case JsonToken::Date:
        index = alternative_with<V>(json_shape::string);
        break;
    case JsonToken::StartArray:
        index = alternative_with<V>(json_shape::array);
        break;
    case JsonToken::StartObject:
        index = alternative_with<V>(json_shape::object);
        break;
    default:
        break;
    }
    if (index == size) {
        if (token == JsonToken::StartArray || token == JsonToken::StartObject) {
            const bool array = token == JsonToken::StartArray;
            throw_serialization_error(reader, std::string("Cannot deserialize the current JSON ") +
                                                  (array ? "array" : "object") + " into type '" + type_name<V> +
                                                  "' because none of its alternatives is read from a JSON " +
                                                  (array ? "array." : "object."));
        }
        throw_conversion_error<V>(reader);
    }
    using reader_function = V (*)(JsonReader&, const serialization_context&);
    static constexpr auto readers = []<std::size_t... I>(std::index_sequence<I...>) {
        return std::array<reader_function, size>{+[](JsonReader& r, const serialization_context& c) -> V {
            using A = std::variant_alternative_t<I, V>;
            if constexpr (std::same_as<A, std::monostate>) {
                (void)r;
                (void)c;
                return V(std::in_place_index<I>);
            } else {
                return V(std::in_place_index<I>, create_value<A>(r, c));
            }
        }...};
    }(std::make_index_sequence<size>());
    return readers[index](reader, context);
}

template <typename T>
void read_current(JsonReader& reader, T& out, const serialization_context& context) {
    constexpr type_category category = category_of<T>;
    if constexpr (has_type_converter<T>) {
        const JsonConverter<T>& converter = type_converter<T>();
        if (converter.CanRead()) {
            out = converter.ReadJson(reader, &out, serializer_of(context));
            return;
        }
    } else if (const JsonConverter<>* converter = runtime_converter<T>(context);
               converter != nullptr && converter->CanRead()) {
        converter->read_untyped(reader, &out, true, typeid(T), serializer_of(context));
        return;
    }
    const JsonToken token = reader.TokenType();
    if constexpr (category == type_category::variant) {
        out = read_variant<T>(reader, context);
        return;
    } else if constexpr (std::is_pointer_v<T> && category == type_category::nullable) {
        // Nothing would own the value.
        if (token != JsonToken::Null && token != JsonToken::Undefined) {
            throw_serialization_error(reader, std::string("Raw pointers can't be read: '") + type_name<T> + "'.");
        }
        out = nullptr;
        return;
    } else if constexpr (category == type_category::nullable) {
        using V = typename nullable_value<T>::type;
        if constexpr (category_of<V> == type_category::token) {
            // Null is a node for JToken, JValue and JRaw, and no node for
            // the others. An existing node is replaced.
            constexpr bool null_is_node =
                std::same_as<V, JToken> || std::same_as<V, JValue> || std::same_as<V, JRaw>;
            if (!null_is_node && (token == JsonToken::Null || token == JsonToken::Undefined)) {
                out = T();
            } else if constexpr (std::same_as<T, std::optional<V>>) {
                out.emplace(std::move(*read_node<V>(reader)));
            } else {
                out = read_node<V>(reader);
            }
            return;
        } else if (token == JsonToken::Null || token == JsonToken::Undefined) {
            out = T();
        } else if (reads_shared_object<T, V>(reader, context)) {
            read_shared_object<T, V>(reader, out, context);
        } else if (reads_named_type<V>(reader, context)) {
            read_named_object<T, V>(reader, out, context);
        } else {
            read_unnamed_object<T, V>(reader, out, context);
        }
        return;
    } else if constexpr (category == type_category::token) {
        out = std::move(*read_node<T>(reader));
    } else {
        if (token == JsonToken::Null || token == JsonToken::Undefined) {
            throw_conversion_error<T>(reader);
        }
        if constexpr (std::same_as<T, bool>) {
            if (token != JsonToken::Boolean) {
                throw_conversion_error<T>(reader);
            }
            out = std::get<bool>(reader.Value());
        } else if constexpr (std::floating_point<T>) {
            // A number, or an integer when the token was read as it is.
            const TokenValue& value = reader.Value();
            if (const auto* d = std::get_if<double>(&value)) {
                out = static_cast<T>(*d);
            } else if (const auto* i = std::get_if<std::int64_t>(&value)) {
                out = static_cast<T>(*i);
            } else if (const auto* u = std::get_if<std::uint64_t>(&value)) {
                out = static_cast<T>(*u);
            } else if (const auto* decimal = std::get_if<Decimal>(&value)) {
                out = static_cast<T>(decimal->ToDouble());
            } else {
                throw_conversion_error<T>(reader);
            }
        } else if constexpr (std::same_as<T, Decimal>) {
            // A Decimal, or another number or text when the token was read
            // as it is.
            if (const auto* decimal = std::get_if<Decimal>(&reader.Value())) {
                out = *decimal;
            } else if (token == JsonToken::Integer || token == JsonToken::Float || token == JsonToken::String) {
                const auto* text = std::get_if<std::string>(&reader.Value());
                try {
                    out = Decimal::Parse(text != nullptr ? *text : describe_current_value(reader));
                } catch (const std::logic_error&) {
                    throw_conversion_error<T>(reader);
                }
            } else {
                throw_conversion_error<T>(reader);
            }
        } else if constexpr (std::same_as<T, BigInteger>) {
            const TokenValue& value = reader.Value();
            if (const auto* big = std::get_if<BigInteger>(&value)) {
                out = *big;
            } else if (const auto* i = std::get_if<std::int64_t>(&value)) {
                out = BigInteger::Parse(std::to_string(*i));
            } else if (const auto* u = std::get_if<std::uint64_t>(&value)) {
                out = BigInteger::Parse(std::to_string(*u));
            } else if (const auto* s = std::get_if<std::string>(&value)) {
                try {
                    out = BigInteger::Parse(*s);
                } catch (const std::invalid_argument&) {
                    throw_conversion_error<T>(reader);
                }
            } else {
                throw_conversion_error<T>(reader);
            }
        } else if constexpr (category == type_category::primitive) {
            read_integer(reader, out);
        } else if constexpr (std::same_as<T, std::string>) {
            // Text, or another value when the token was read as it is.
            if (const auto* text = std::get_if<std::string>(&reader.Value())) {
                out = *text;
            } else if (is_primitive_token(token) && token != JsonToken::Bytes) {
                out = token == JsonToken::Boolean ? (std::get<bool>(reader.Value()) ? "true" : "false")
                                                  : describe_current_value(reader);
            } else {
                throw_conversion_error<T>(reader);
            }
        } else if constexpr (std::same_as<T, char>) {
            const auto* held = std::get_if<std::string>(&reader.Value());
            const std::string_view text = held != nullptr ? std::string_view(*held) : std::string_view();
            if (text.size() != 1) {
                throw_conversion_error<T>(reader);
            }
            out = text.front();
        } else if constexpr (category == type_category::string) {
            static_assert(always_false_reading<T>, "reflect_json: views and C strings can't be deserialized into; "
                                                   "use std::string");
        } else if constexpr (category == type_category::bytes) {
            if (!std::holds_alternative<std::vector<std::uint8_t>>(reader.Value())) {
                throw_conversion_error<T>(reader);
            }
            const auto& bytes = std::get<std::vector<std::uint8_t>>(reader.Value());
            out.assign(reinterpret_cast<const typename T::value_type*>(bytes.data()),
                       reinterpret_cast<const typename T::value_type*>(bytes.data() + bytes.size()));
        } else if constexpr (category == type_category::text) {
            const TokenValue& value = reader.Value();
            const auto* text = std::get_if<std::string>(&value);
            const auto* date = std::get_if<DateTime>(&value);
            auto result = text != nullptr   ? text_conversion<T>::from_text(*text)
                          : date != nullptr ? text_conversion<T>::from_text(date->ToString())
                                            : std::nullopt;
            if (!result) {
                throw_conversion_error<T>(reader);
            }
            out = std::move(*result);
        } else if constexpr (category == type_category::date) {
            read_date(reader, out);
        } else if constexpr (category == type_category::enumeration) {
            read_enum(reader, out);
        } else if constexpr (category == type_category::sequence) {
            read_sequence<T, plain_items>(reader, out, context);
        } else if constexpr (category == type_category::map) {
            read_map<T, plain_items>(reader, out, context);
        } else if constexpr (category == type_category::tuple) {
            read_tuple(reader, out, context);
        } else if constexpr (category == type_category::object) {
            read_object(reader, out, context);
        } else {
            static_assert(always_false_reading<T>, "reflect_json: this type can't be deserialized");
        }
    }
}

} // namespace reflect_json::detail

#include <reflect_json/serialization/construction.hpp>
