// JSONPath expressions, parsed and evaluated.
#pragma once

#include <reflect_json/dom/jtoken.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace reflect_json::detail {

using token_list = std::vector<const JToken*>;

/// `name`, or every property's value without one.
struct field_step {
    std::optional<std::string> name;
};
struct fields_step {
    std::vector<std::string> names;
};
/// `..name` (any of the names), or every node without one.
struct scan_step {
    std::vector<std::string> names;
};
/// `[0]`, or every item without an index.
struct index_step {
    std::optional<int> index;
};
struct indexes_step {
    std::vector<int> indexes;
};
struct slice_step {
    std::optional<int> start;
    std::optional<int> end;
    std::optional<int> step;
};

using path_step = std::variant<field_step, fields_step, scan_step, index_step, indexes_step, slice_step>;
using path_steps = std::vector<path_step>;

/// Parses a JSONPath. Throws JsonException with the position of the error.
[[nodiscard]] path_steps parse_path(std::string_view text);

/// The nodes that `steps` lead to from `start`, in order. `root` is where
/// the whole path starts.
[[nodiscard]] token_list evaluate_path(const path_steps& steps, const JToken& root, const JToken& start,
                                       const JsonSelectSettings& settings);

} // namespace reflect_json::detail
