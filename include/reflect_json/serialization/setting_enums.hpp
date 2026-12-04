// The enums that settings and annotations share.
#pragma once

namespace reflect_json {

/// Whether a property must be present and whether it may be null.
enum class Required {
    Default = 0,      ///< Neither required nor forbidden to be null.
    AllowNull = 1,    ///< Must be present; may be null.
    Always = 2,       ///< Must be present and not null.
    DisallowNull = 3, ///< May be missing; must not be null when present.
};

/// What happens to null values.
enum class NullValueHandling {
    Include = 0, ///< Write null values, and read them into members.
    Ignore = 1,  ///< Leave out properties whose value is null when writing,
                 ///< and leave the member as it is when reading null.
};

/// How members equal to their default value are handled.
enum class DefaultValueHandling {
    Include = 0,           ///< Write and read them as usual.
    Ignore = 1,            ///< Leave out members equal to their default when writing.
    Populate = 2,          ///< Set missing members to their default when reading.
    IgnoreAndPopulate = 3, ///< Both Ignore and Populate.
};

/// Whether reading reuses the value a member already holds.
enum class ObjectCreationHandling {
    Auto = 0,    ///< Reuse existing values, create new ones when needed.
    Reuse = 1,   ///< Always reuse existing values.
    Replace = 2, ///< Always create new values.
};

/// What happens to a JSON property that matches no member.
enum class MissingMemberHandling {
    Ignore = 0, ///< Skip it.
    Error = 1,  ///< Throw JsonSerializationException.
};

/// Which members a class serializes.
enum class MemberSerialization {
    OptOut = 0, ///< Public members, except those marked JsonIgnore.
    OptIn = 1,  ///< Only members marked JsonProperty or JsonRequired.
    Fields = 2, ///< Every data member, public or not.
};

/// What happens when a pointer leads back to an object that is being
/// written.
enum class ReferenceLoopHandling {
    Error = 0,     ///< Throw a JsonSerializationException.
    Ignore = 1,    ///< Leave out the property, element or entry.
    Serialize = 2, ///< Write it again, which must end in some other way.
};

/// Whether type names are written as "$type", and read. As flags.
///
/// Only types registered with RegisterType can be named in JSON that is
/// read, so JSON can't create other types. Use a SerializationBinder to
/// narrow the choice further.
enum class TypeNameHandling {
    None = 0,    ///< Not written, and ignored when read.
    Objects = 1, ///< Written for objects.
    Arrays = 2,  ///< Written for arrays, as {"$type":...,"$values":[...]}.
    All = 3,     ///< Written for objects and arrays.
    Auto = 4,    ///< Written when a pointer's type isn't the type it points to.
};

[[nodiscard]] constexpr TypeNameHandling operator|(TypeNameHandling a, TypeNameHandling b) noexcept {
    return static_cast<TypeNameHandling>(static_cast<int>(a) | static_cast<int>(b));
}

/// How the metadata properties "$type", "$id" and "$values" are found.
enum class MetadataPropertyHandling {
    Default = 0,   ///< They must come first in their object.
    ReadAhead = 1, ///< They can be anywhere: the JSON is read into a tree first.
    Ignore = 2,    ///< They are ordinary properties.
};

/// Whether objects that several std::shared_ptrs share are written once, with
/// an "$id", and as {"$ref":...} after that. As flags. References are always
/// read, into std::shared_ptr.
enum class PreserveReferencesHandling {
    None = 0,    ///< Every pointer writes the object again.
    Objects = 1, ///< For what is written as a JSON object.
    Arrays = 2,  ///< For what is written as a JSON array.
    All = 3,     ///< For both.
};

[[nodiscard]] constexpr PreserveReferencesHandling operator|(PreserveReferencesHandling a,
                                                             PreserveReferencesHandling b) noexcept {
    return static_cast<PreserveReferencesHandling>(static_cast<int>(a) | static_cast<int>(b));
}

} // namespace reflect_json
