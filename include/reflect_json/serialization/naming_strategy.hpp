// Naming strategies: how C++ member names become JSON property names.
//
// The conversions are constexpr, so a class's names are worked out at
// compile time. They change ASCII letters only; other characters pass
// through unchanged.
#pragma once

#include <string>
#include <string_view>

namespace reflect_json {

namespace detail {

/// Copies text one character at a time. (Constructing a std::string from a
/// static string's address compares the address with null, which sanitizer
/// builds can't evaluate at compile time.)
constexpr std::string copy_text(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        out += c;
    }
    return out;
}

constexpr bool is_ascii_upper(char c) noexcept { return c >= 'A' && c <= 'Z'; }
constexpr char to_ascii_lower(char c) noexcept { return is_ascii_upper(c) ? static_cast<char>(c - 'A' + 'a') : c; }

/// `URLValue` to `urlValue`: the leading run of capitals is lowered, except
/// a capital that starts the next word (one followed by a lowercase
/// letter). Text that doesn't start with a capital is kept as it is.
constexpr std::string to_camel_case(std::string_view text) {
    std::string out = copy_text(text);
    if (out.empty() || !is_ascii_upper(out[0])) {
        return out;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (i == 1 && !is_ascii_upper(out[i])) {
            break;
        }
        const bool has_next = i + 1 < out.size();
        if (i > 0 && has_next && !is_ascii_upper(out[i + 1])) {
            // A space ends the word, so the capital before it is lowered too:
            // `FOO bar` becomes `foo bar`.
            if (out[i + 1] == ' ') {
                out[i] = to_ascii_lower(out[i]);
            }
            break;
        }
        out[i] = to_ascii_lower(out[i]);
    }
    return out;
}

/// `URLValue` to `url_value` (or `url-value`): lowercase words joined by
/// `separator`. A word starts at a capital after a lowercase letter, at
/// the last capital of a run followed by a lowercase letter, and after
/// spaces, which are dropped.
constexpr std::string to_separated_case(std::string_view text, char separator) {
    enum class state { start, lower, upper, new_word };
    std::string out;
    state current = state::start;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == ' ') {
            if (current != state::start) {
                current = state::new_word;
            }
        } else if (is_ascii_upper(c)) {
            switch (current) {
            case state::upper:
                if (i > 0 && i + 1 < text.size()) {
                    const char next = text[i + 1];
                    if (!is_ascii_upper(next) && next != separator) {
                        out += separator;
                    }
                }
                break;
            case state::lower:
            case state::new_word:
                out += separator;
                break;
            case state::start:
                break;
            }
            out += to_ascii_lower(c);
            current = state::upper;
        } else if (c == separator) {
            out += separator;
            current = state::start;
        } else {
            if (current == state::new_word) {
                out += separator;
            }
            out += c;
            current = state::lower;
        }
    }
    return out;
}

} // namespace detail

/// A naming strategy built on a case conversion: `Case::ResolvePropertyName`
/// turns a name into the JSON name. The flags say where it applies.
///
/// It is a structural aggregate, so a class annotation can carry one with
/// its flags set:
///
///     struct [[=JsonObject{.NamingStrategy = std::meta::reflect_constant(
///                 SnakeCaseNamingStrategy{.OverrideSpecifiedNames = true})}]] Order { ... };
///
/// or with its defaults, by type: `.NamingStrategy = ^^CamelCaseNamingStrategy`.
/// A custom strategy is `basic_naming_strategy<MyCase>`, where MyCase has a
/// constexpr static `ResolvePropertyName(std::string_view) -> std::string`.
template <typename Case>
struct basic_naming_strategy {
    /// Whether dictionary keys are renamed too. The default is false.
    bool ProcessDictionaryKeys = false;
    /// Whether names given with JsonProperty{.PropertyName} are renamed
    /// too. The default is false.
    bool OverrideSpecifiedNames = false;
    /// Whether extension data names are renamed too. The default is false.
    bool ProcessExtensionDataNames = false;

    /// The JSON name for a property: `name` renamed, unless it was given
    /// explicitly (`hasSpecifiedName`) and OverrideSpecifiedNames is off.
    [[nodiscard]] constexpr std::string GetPropertyName(std::string_view name, bool hasSpecifiedName) const {
        if (hasSpecifiedName && !OverrideSpecifiedNames) {
            return detail::copy_text(name);
        }
        return Case::ResolvePropertyName(name);
    }

    /// A dictionary key, renamed if ProcessDictionaryKeys is on.
    [[nodiscard]] constexpr std::string GetDictionaryKey(std::string_view key) const {
        return ProcessDictionaryKeys ? Case::ResolvePropertyName(key) : detail::copy_text(key);
    }

    /// An extension data name, renamed if ProcessExtensionDataNames is on.
    [[nodiscard]] constexpr std::string GetExtensionDataName(std::string_view name) const {
        return ProcessExtensionDataNames ? Case::ResolvePropertyName(name) : detail::copy_text(name);
    }

    /// Two strategies are equal when they rename the same way with the
    /// same flags.
    friend constexpr bool operator==(const basic_naming_strategy&, const basic_naming_strategy&) = default;
};

/// Keeps names as they are.
struct DefaultCase {
    static constexpr std::string ResolvePropertyName(std::string_view name) { return detail::copy_text(name); }
};

/// `PropertyName` to `propertyName`.
struct CamelCase {
    static constexpr std::string ResolvePropertyName(std::string_view name) { return detail::to_camel_case(name); }
};

/// `PropertyName` to `property_name`.
struct SnakeCase {
    static constexpr std::string ResolvePropertyName(std::string_view name) {
        return detail::to_separated_case(name, '_');
    }
};

/// `PropertyName` to `property-name`.
struct KebabCase {
    static constexpr std::string ResolvePropertyName(std::string_view name) {
        return detail::to_separated_case(name, '-');
    }
};

using DefaultNamingStrategy = basic_naming_strategy<DefaultCase>;
using CamelCaseNamingStrategy = basic_naming_strategy<CamelCase>;
using SnakeCaseNamingStrategy = basic_naming_strategy<SnakeCase>;
using KebabCaseNamingStrategy = basic_naming_strategy<KebabCase>;

} // namespace reflect_json
