// JSONPath expressions, parsed and evaluated.
#pragma once

#include <reflect_json/dom/jtoken.hpp>

#include <memory>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace reflect_json::detail {

using token_list = std::vector<const JToken*>;

class path_condition;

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
/// `[?(...)]`, on the children or (`scan`) on every node below.
struct query_step {
    std::shared_ptr<const path_condition> condition;
    bool scan = false;
};
/// Back to where the whole path starts.
struct root_step {};

using path_step = std::variant<field_step, fields_step, scan_step, index_step, indexes_step, slice_step,
                               query_step, root_step>;
using path_steps = std::vector<path_step>;

/// Parses a JSONPath. Throws JsonException with the position of the error.
[[nodiscard]] path_steps parse_path(std::string_view text);

/// The nodes that `steps` lead to from `start`, in order. `root` is where
/// the whole path starts.
[[nodiscard]] token_list evaluate_path(const path_steps& steps, const JToken& root, const JToken& start,
                                       const JsonSelectSettings& settings);

enum class path_operator {
    exists,
    equals,
    not_equals,
    strict_equals,
    strict_not_equals,
    less,
    less_or_equal,
    greater,
    greater_or_equal,
    regex_match,
};

/// A path, a value, or a regex.
using path_operand = std::variant<path_steps, JValue, std::regex>;

struct path_comparison {
    path_operator op = path_operator::exists;
    path_operand left;
    path_operand right;
    /// Whether the next comparison must hold too (&&), or may hold instead
    /// (||). Means nothing for the last one.
    bool and_next = false;
};

/// Comparisons joined with && and ||, grouped from the right.
class path_condition {
public:
    explicit path_condition(std::vector<path_comparison> comparisons) : comparisons_(std::move(comparisons)) {}

    [[nodiscard]] bool holds(const JToken& root, const JToken& token) const;

private:
    std::vector<path_comparison> comparisons_;
};

/// Compiles `/pattern/flags`. Throws JsonException if it can't.
[[nodiscard]] std::regex compile_path_regex(std::string_view text);

} // namespace reflect_json::detail
