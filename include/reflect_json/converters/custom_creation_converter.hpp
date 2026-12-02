// CustomCreationConverter: create a value with your own code, then let the
// serializer fill it in.
#pragma once

#include <reflect_json/serialization/serializer.hpp>

#include <optional>
#include <string>

namespace reflect_json {

/// A converter that creates each T with Create() and then populates it
/// from the JSON. Use it for types the serializer can't create itself, or
/// to create a derived class behind a smart pointer to its base (the
/// base's members are populated):
///
///     class PersonConverter : public CustomCreationConverter<std::unique_ptr<IPerson>> {
///         std::unique_ptr<IPerson> Create() const override { return std::make_unique<Employee>(); }
///     };
///
/// It only reads: CanWrite is false, so values are written as usual.
template <typename T>
class CustomCreationConverter : public JsonConverter<T> {
public:
    /// Creates the value to populate.
    [[nodiscard]] virtual T Create() const = 0;

    /// Not used: CanWrite is false. Throws JsonSerializationException.
    void WriteJson(JsonWriter& writer, const T&, const JsonSerializer&) const override {
        throw JsonSerializationException::Create("CustomCreationConverter should only be used while deserializing.",
                                                 writer.ContainerPath(), std::nullopt);
    }

    /// Creates a value and populates it. A null is an empty value for
    /// nullable types, and an error otherwise.
    T ReadJson(JsonReader& reader, const T*, const JsonSerializer& serializer) const override {
        if (reader.TokenType() == JsonToken::Null) {
            if constexpr (category_of<T> == type_category::nullable) {
                return T{};
            } else {
                detail::throw_conversion_error<T>(reader);
            }
        }
        T value = Create();
        if constexpr (category_of<T> == type_category::nullable) {
            if (!value) {
                detail::throw_serialization_error(reader, std::string("CustomCreationConverter created a null '") +
                                                              detail::type_name<T> + "'.");
            }
            serializer.Populate(reader, *value);
        } else {
            serializer.Populate(reader, value);
        }
        return value;
    }

    [[nodiscard]] bool CanWrite() const override { return false; }
};

} // namespace reflect_json
