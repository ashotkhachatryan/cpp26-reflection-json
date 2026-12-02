// Converters: user code that reads and writes a type's JSON in place of
// the serializer.
#pragma once

#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/core/json_writer.hpp>

namespace reflect_json {

class JsonSerializer;

/// Reads and writes the JSON for a T, in place of the serializer's own
/// rules. Derive from it, override WriteJson and ReadJson, and attach it
/// to a type or member with `[[=JsonConverterAttribute<MyConverter>{}]]`.
///
/// Both functions get the serializer, so they can hand parts of the value
/// back to it: `serializer.Serialize(writer, part)` and
/// `serializer.Deserialize<Part>(reader)`.
template <typename T = void>
class JsonConverter {
public:
    JsonConverter() = default;
    JsonConverter(const JsonConverter&) = default;
    JsonConverter& operator=(const JsonConverter&) = default;
    virtual ~JsonConverter() = default;

    /// Writes `value` to `writer`. For a property, the name is written
    /// already; write exactly one value.
    virtual void WriteJson(JsonWriter& writer, const T& value, const JsonSerializer& serializer) const = 0;

    /// Reads a T. The reader is on the value's first token, and must be
    /// left on its last one (the end of an object or array). For a member
    /// or a value being populated, `existingValue` points at the value it
    /// holds now; otherwise it is null.
    virtual T ReadJson(JsonReader& reader, const T* existingValue, const JsonSerializer& serializer) const = 0;

    /// Whether ReadJson is used; if false, the serializer reads the value
    /// itself. The default is true.
    [[nodiscard]] virtual bool CanRead() const { return true; }

    /// Whether WriteJson is used; if false, the serializer writes the value
    /// itself. The default is true.
    [[nodiscard]] virtual bool CanWrite() const { return true; }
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
