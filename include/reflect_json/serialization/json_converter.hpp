// Converters: user code that reads and writes a type's JSON in place of
// the serializer.
#pragma once

#include <reflect_json/core/exceptions.hpp>
#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/core/json_writer.hpp>

#include <new>
#include <optional>
#include <string>
#include <typeinfo>

namespace reflect_json {

class JsonSerializer;

template <typename T = void>
class JsonConverter;

/// The base of every converter, as the serializer's Converters list holds
/// them: it says which types it converts, and reads and writes them
/// through untyped pointers. Derive from JsonConverter<T> rather than from
/// this.
template <>
class JsonConverter<void> {
public:
    JsonConverter() = default;
    JsonConverter(const JsonConverter&) = default;
    JsonConverter& operator=(const JsonConverter&) = default;
    virtual ~JsonConverter() = default;

    /// Whether this converter reads and writes values of `objectType`.
    [[nodiscard]] virtual bool CanConvert(const std::type_info& objectType) const = 0;

    /// Whether reading uses this converter. The default is true.
    [[nodiscard]] virtual bool CanRead() const { return true; }

    /// Whether writing uses this converter. The default is true.
    [[nodiscard]] virtual bool CanWrite() const { return true; }

    /// Writes `*value`, an `objectType` for which CanConvert is true. Used by
    /// the serializer.
    virtual void write_untyped(JsonWriter& writer, const void* value, const std::type_info& objectType,
                               const JsonSerializer& serializer) const = 0;

    /// Reads into `*value`, an `objectType` for which CanConvert is true.
    /// `existing` says whether `*value` is a value being populated or one
    /// just created for the result. Used by the serializer.
    virtual void read_untyped(JsonReader& reader, void* value, bool existing, const std::type_info& objectType,
                              const JsonSerializer& serializer) const = 0;

    /// Reads a new `objectType` into `storage`, uninitialized memory of
    /// its size and alignment, for types without a default constructor.
    /// Used by the serializer; the default throws.
    virtual void create_untyped(JsonReader& reader, void* storage, const std::type_info& objectType,
                                const JsonSerializer& serializer) const {
        (void)reader;
        (void)storage;
        (void)serializer;
        throw JsonSerializationException::Create(
            std::string("This converter can't create a value of type ") + objectType.name() + ".", "",
            std::nullopt);
    }
};

/// Reads and writes the JSON for a T, in place of the serializer's own
/// rules. Derive from it, override WriteJson and ReadJson, and attach it
/// to a type or member with `[[=JsonConverterAttribute<MyConverter>{}]]`.
///
/// Both functions get the serializer, so they can hand parts of the value
/// back to it: `serializer.Serialize(writer, part)` and
/// `serializer.Deserialize<Part>(reader)`.
///
/// A converter in JsonSerializerSettings::Converters converts every T in
/// the value, unless a member or the type has a converter of its own.
template <typename T>
class JsonConverter : public JsonConverter<void> {
public:

    /// Writes `value` to `writer`. For a property, the name is written
    /// already; write exactly one value.
    virtual void WriteJson(JsonWriter& writer, const T& value, const JsonSerializer& serializer) const = 0;

    /// Reads a T. The reader is on the value's first token, and must be
    /// left on its last one (the end of an object or array). For a member
    /// or a value being populated, `existingValue` points at the value it
    /// holds now; otherwise it is null.
    virtual T ReadJson(JsonReader& reader, const T* existingValue, const JsonSerializer& serializer) const = 0;

    /// True for T. Override it to convert fewer types.
    [[nodiscard]] bool CanConvert(const std::type_info& objectType) const override { return objectType == typeid(T); }

    void write_untyped(JsonWriter& writer, const void* value, const std::type_info& objectType,
                       const JsonSerializer& serializer) const final {
        check_type(objectType);
        WriteJson(writer, *static_cast<const T*>(value), serializer);
    }

// GCC's speculative devirtualization can pair this function with a call
// site for another type and then warn that the access is out of bounds,
// on a path check_type rules out.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
#pragma GCC diagnostic ignored "-Wstringop-overflow"
#endif
    void read_untyped(JsonReader& reader, void* value, bool existing, const std::type_info& objectType,
                      const JsonSerializer& serializer) const final {
        check_type(objectType);
        T& target = *static_cast<T*>(value);
        target = ReadJson(reader, existing ? &target : nullptr, serializer);
    }

    void create_untyped(JsonReader& reader, void* storage, const std::type_info& objectType,
                        const JsonSerializer& serializer) const final {
        check_type(objectType);
        ::new (storage) T(ReadJson(reader, nullptr, serializer));
    }
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

private:
    /// A JsonConverter<T> only reads and writes T, whatever CanConvert says.
    static void check_type(const std::type_info& objectType) {
        if (objectType != typeid(T)) {
            throw JsonSerializationException::Create(
                std::string("A JsonConverter<T> was asked to convert another type: ") + objectType.name(), "",
                std::nullopt);
        }
    }
};

/// Attaches a converter to a type or member: `[[=JsonConverterAttribute<X>{}]]`.
/// `Parameters` are passed to X's constructor; one X is made per
/// annotation and shared.
template <typename Converter, auto... Parameters>
struct JsonConverterAttribute {};

/// Attaches a converter for the elements of a container member (the
/// values, for a map): `[[=JsonItemConverter<X>{}]]`. `Parameters` are
/// passed to X's constructor.
template <typename Converter, auto... Parameters>
struct JsonItemConverter {};

namespace detail {

/// The serializer converters get when a call has none at hand.
const JsonSerializer& default_serializer();

template <typename Attribute>
struct converter_of;

template <typename Converter, auto... Parameters>
struct converter_of<JsonConverterAttribute<Converter, Parameters...>> {
    using type = Converter;
    static const Converter& instance() {
        static const Converter converter(Parameters...);
        return converter;
    }
};

template <typename Converter, auto... Parameters>
struct converter_of<JsonItemConverter<Converter, Parameters...>>
    : converter_of<JsonConverterAttribute<Converter, Parameters...>> {};

} // namespace detail

} // namespace reflect_json
