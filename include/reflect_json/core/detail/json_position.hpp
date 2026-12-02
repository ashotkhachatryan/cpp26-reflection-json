// Internal: the container stack that readers and writers use to build paths.
#pragma once

#include <span>
#include <string>
#include <string_view>

namespace reflect_json::detail {

/// The kind of container a position is in.
enum class container_type { none, object, array, constructor };

/// The name used in messages, matching Newtonsoft's JsonContainerType.
[[nodiscard]] std::string_view to_string(container_type type) noexcept;

/// One level of the path: a property of an object or an index in an array
/// or constructor.
struct json_position {
    container_type type = container_type::none;
    /// The index of the current item; -1 before the first item.
    int position = -1;
    /// The current property name, for objects.
    std::string property_name;

    json_position() = default;
    explicit json_position(container_type t) : type(t) {}

    /// True for arrays and constructors, whose items are numbered.
    [[nodiscard]] bool has_index() const noexcept {
        return type == container_type::array || type == container_type::constructor;
    }

    /// Appends this level to `path`: `.name`, `['odd name']` or `[index]`.
    void write_to(std::string& path) const;
};

/// Builds a path such as `items[2].name` from the enclosing levels and,
/// optionally, the current one.
[[nodiscard]] std::string build_path(std::span<const json_position> positions,
                                     const json_position* current);

} // namespace reflect_json::detail
