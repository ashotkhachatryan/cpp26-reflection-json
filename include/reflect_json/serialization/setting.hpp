// A value that may be left unset, so that a wider setting applies.
#pragma once

#include <concepts>
#include <type_traits>
#include <utility>

namespace reflect_json::detail {

/// A setting that may be left unset, so that a wider setting applies. It
/// converts implicitly from anything T can be made from, so designated
/// initializers read naturally: `.Required = Required::Always`, and for a
/// `setting<std::optional<int>>`, `.MaxDepth = std::nullopt` sets the value
/// to "none" (which differs from leaving it unset).
///
/// It stays a structural type, so annotations can hold it.
template <typename T>
struct setting {
    T value{};
    bool has_value = false;

    constexpr setting() = default;

    template <typename U>
        requires(std::constructible_from<T, U &&> && !std::same_as<std::remove_cvref_t<U>, setting>)
    constexpr setting(U&& v) // NOLINT: implicit, for designated initializers
        : value(std::forward<U>(v)), has_value(true) {}

    /// The value if set, else `fallback`.
    [[nodiscard]] constexpr T value_or(T fallback) const { return has_value ? value : fallback; }
};

} // namespace reflect_json::detail
