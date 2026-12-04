// JSONPath: parsing and selecting.
#include "json_path.hpp"

#include <reflect_json/core/exceptions.hpp>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace reflect_json {

namespace detail {

namespace {

/// How deep conditions may be inside conditions.
constexpr int max_condition_depth = 64;

class path_parser {
public:
    explicit path_parser(std::string_view text) : text_(text) {}

    path_steps parse() {
        skip_spaces();
        path_steps steps;
        if (at_end() || text_ == "$") {
            return steps;
        }
        // A `$` is the start only before a step, else it is in a name.
        if (peek() == '$' && position_ + 1 < text_.size() && (text_[position_ + 1] == '.' || text_[position_ + 1] == '[')) {
            ++position_;
        }
        parse_steps(steps, false);
        const std::size_t stopped = position_;
        skip_spaces();
        if (!at_end()) {
            position_ = stopped;
            fail_at("Unexpected character while parsing path: ");
        }
        return steps;
    }

private:
    [[nodiscard]] bool at_end() const { return position_ >= text_.size(); }
    [[nodiscard]] char peek() const { return text_[position_]; }

    void skip_spaces() {
        while (!at_end() && peek() == ' ') {
            ++position_;
        }
    }

    [[noreturn]] void fail(const std::string& message) const {
        throw JsonException(message + " Position " + std::to_string(position_ + 1) + ".");
    }
    /// Fails because of the current character.
    [[noreturn]] void fail_at(const std::string& message) const {
        fail(message + text_[position_] + ".");
    }
    void require_more(const char* message) const {
        if (at_end()) {
            fail(message);
        }
    }

    static bool ends_operand(char c) {
        return c == '=' || c == '<' || c == '!' || c == '>' || c == '|' || c == '&';
    }

    /// Parses steps up to the end, a space, a closing bracket or, in a
    /// condition, an operator.
    void parse_steps(path_steps& steps, bool in_condition) {
        bool scan = false;
        bool after_dot = false;
        bool after_indexer = false;
        std::size_t start = position_;
        const auto finish_name = [&] {
            if (position_ > start) {
                add_name(steps, std::string(text_.substr(start, position_ - start)), scan);
                scan = false;
                after_dot = false;
            }
        };
        while (!at_end()) {
            const char c = peek();
            if (c == '[' || c == '(') {
                finish_name();
                parse_indexer(steps, c == '[' ? ']' : ')', scan);
                scan = false;
                after_dot = false;
                after_indexer = true;
                start = position_;
            } else if (c == ']' || c == ')' || c == ' ' || (in_condition && ends_operand(c))) {
                break;
            } else if (c == '.') {
                finish_name();
                ++position_;
                if (!at_end() && peek() == '.') {
                    scan = true;
                    ++position_;
                }
                after_dot = true;
                after_indexer = false;
                start = position_;
            } else if (after_indexer) {
                fail_at("Unexpected character following indexer: ");
            } else {
                ++position_;
            }
        }
        finish_name();
        if (after_dot && (at_end() || in_condition)) {
            fail("Unexpected end while parsing path.");
        }
    }

    static void add_name(path_steps& steps, std::string name, bool scan) {
        if (name == "*") {
            if (scan) {
                steps.emplace_back(scan_step{});
            } else {
                steps.emplace_back(field_step{});
            }
        } else {
            add_quoted(steps, {std::move(name)}, scan);
        }
    }

    static void add_quoted(path_steps& steps, std::vector<std::string> names, bool scan) {
        if (scan) {
            steps.emplace_back(scan_step{std::move(names)});
        } else if (names.size() == 1) {
            steps.emplace_back(field_step{std::move(names[0])});
        } else {
            steps.emplace_back(fields_step{std::move(names)});
        }
    }

    void parse_indexer(path_steps& steps, char close, bool scan) {
        ++position_;
        skip_spaces();
        require_more("Path ended with open indexer.");
        if (peek() == '\'') {
            parse_names(steps, close, scan);
        } else if (peek() == '?') {
            parse_query(steps, close, scan);
        } else {
            parse_indexes(steps, close);
        }
    }

    void parse_names(path_steps& steps, char close, bool scan) {
        std::vector<std::string> names;
        while (true) {
            names.push_back(parse_quoted());
            skip_spaces();
            require_more("Path ended with open indexer.");
            if (peek() == close) {
                ++position_;
                add_quoted(steps, std::move(names), scan);
                return;
            }
            if (peek() != ',') {
                fail_at("Unexpected character while parsing path indexer: ");
            }
            ++position_;
            skip_spaces();
            require_more("Path ended with open indexer.");
            if (peek() != '\'') {
                fail_at("Unexpected character while parsing path indexer: ");
            }
        }
    }

    std::string parse_quoted() {
        std::string result;
        ++position_;
        while (!at_end()) {
            const char c = text_[position_++];
            if (c == '\'') {
                return result;
            }
            if (c != '\\' || at_end()) {
                result += c;
                continue;
            }
            const char escaped = peek();
            switch (escaped) {
            case 'b': result += '\b'; break;
            case 't': result += '\t'; break;
            case 'n': result += '\n'; break;
            case 'f': result += '\f'; break;
            case 'r': result += '\r'; break;
            case '\\':
            case '"':
            case '\'':
            case '/': result += escaped; break;
            default: fail_at("Unknown escape character: \\");
            }
            ++position_;
        }
        fail("Path ended with an open string.");
    }

    /// An index, or nothing where there is none.
    std::optional<int> parse_index() {
        skip_spaces();
        const std::size_t start = position_;
        while (!at_end() && ((peek() >= '0' && peek() <= '9') || peek() == '-')) {
            ++position_;
        }
        const std::string_view digits = text_.substr(start, position_ - start);
        skip_spaces();
        if (digits.empty()) {
            return std::nullopt;
        }
        int value = 0;
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
        if (error != std::errc{} || end != digits.data() + digits.size()) {
            position_ = start;
            fail("'" + std::string(digits) + "' isn't an array index.");
        }
        return value;
    }

    void parse_indexes(path_steps& steps, char close) {
        std::vector<std::optional<int>> values;
        char separator = '\0';
        while (true) {
            const std::optional<int> value = parse_index();
            require_more("Path ended with open indexer.");
            const char c = peek();
            if (c == '*' && !value && values.empty()) {
                ++position_;
                skip_spaces();
                require_more("Path ended with open indexer.");
                if (peek() != close) {
                    fail_at("Unexpected character while parsing path indexer: ");
                }
                ++position_;
                steps.emplace_back(index_step{});
                return;
            }
            if (c != close && c != ',' && c != ':') {
                fail_at("Unexpected character while parsing path indexer: ");
            }
            if (!value && (c == ',' || separator == ',' || (c == close && separator == '\0'))) {
                fail("Array index expected.");
            }
            values.push_back(value);
            ++position_;
            if (c == close) {
                break;
            }
            if ((separator != '\0' && separator != c) || (c == ':' && values.size() == 3)) {
                --position_;
                fail_at("Unexpected character while parsing path indexer: ");
            }
            separator = c;
        }
        if (separator == ':') {
            values.resize(3);
            steps.emplace_back(slice_step{values[0], values[1], values[2]});
        } else if (separator == ',') {
            indexes_step step;
            for (const std::optional<int>& value : values) {
                step.indexes.push_back(*value);
            }
            steps.emplace_back(std::move(step));
        } else {
            steps.emplace_back(index_step{values[0]});
        }
    }

    void parse_query(path_steps& steps, char close, bool scan) {
        ++position_;
        require_more("Path ended with open indexer.");
        if (peek() != '(') {
            fail_at("Unexpected character while parsing path indexer: ");
        }
        ++position_;
        if (++condition_depth_ > max_condition_depth) {
            fail("Path has too many conditions inside conditions.");
        }
        query_step step{std::make_shared<const path_condition>(parse_comparisons()), scan};
        --condition_depth_;
        skip_spaces();
        require_more("Path ended with open indexer.");
        if (peek() != close) {
            fail_at("Unexpected character while parsing path indexer: ");
        }
        ++position_;
        steps.emplace_back(std::move(step));
    }

    /// Parses comparisons and the ')' that ends them.
    std::vector<path_comparison> parse_comparisons() {
        std::vector<path_comparison> comparisons;
        while (true) {
            path_comparison comparison;
            comparison.left = parse_operand();
            if (peek() != ')' && peek() != '&' && peek() != '|') {
                comparison.op = parse_operator();
                comparison.right = parse_operand();
            }
            const char c = peek();
            if (c == ')') {
                ++position_;
                comparisons.push_back(std::move(comparison));
                return comparisons;
            }
            if (!match("&&") && !match("||")) {
                fail_at("Unexpected character while parsing path query: ");
            }
            comparison.and_next = c == '&';
            comparisons.push_back(std::move(comparison));
        }
    }

    path_operand parse_operand() {
        skip_spaces();
        require_more("Path ended with open query.");
        path_operand operand;
        const char c = peek();
        if (c == '$' || c == '@') {
            path_steps steps;
            if (c == '$') {
                steps.emplace_back(root_step{});
            }
            ++position_;
            parse_steps(steps, true);
            operand = std::move(steps);
        } else {
            operand = parse_value();
        }
        skip_spaces();
        require_more("Path ended with open query.");
        return operand;
    }

    path_operand parse_value() {
        const char c = peek();
        if (c == '\'') {
            return JValue(parse_quoted());
        }
        if ((c >= '0' && c <= '9') || c == '-') {
            return parse_number();
        }
        if (match("true")) {
            return JValue(true);
        }
        if (match("false")) {
            return JValue(false);
        }
        if (match("null")) {
            return JValue(nullptr);
        }
        if (c == '/') {
            return parse_regex();
        }
        fail_at("Unexpected character while parsing path query: ");
    }

    JValue parse_number() {
        const std::size_t start = position_;
        while (!at_end() && peek() != ' ' && peek() != ')' && peek() != '&' && peek() != '|') {
            ++position_;
        }
        const std::string_view text = text_.substr(start, position_ - start);
        const char* const end = text.data() + text.size();
        if (text.find_first_of(".eE") == std::string_view::npos) {
            std::int64_t value = 0;
            if (const auto result = std::from_chars(text.data(), end, value);
                result.ec == std::errc{} && result.ptr == end) {
                return JValue(value);
            }
        } else {
            double value = 0;
            if (const auto result = std::from_chars(text.data(), end, value);
                result.ec == std::errc{} && result.ptr == end) {
                return JValue(value);
            }
        }
        position_ = start;
        fail("'" + std::string(text) + "' isn't a number.");
    }

    std::regex parse_regex() {
        const std::size_t start = position_++;
        while (!at_end() && peek() != '/') {
            position_ += peek() == '\\' ? 2 : 1;
        }
        if (at_end()) {
            position_ = text_.size();
            fail("Path ended with an open regex.");
        }
        ++position_;
        while (!at_end() && ((peek() >= 'a' && peek() <= 'z') || (peek() >= 'A' && peek() <= 'Z'))) {
            ++position_;
        }
        return compile_path_regex(text_.substr(start, position_ - start));
    }

    bool match(std::string_view expected) {
        if (text_.substr(position_).starts_with(expected)) {
            position_ += expected.size();
            return true;
        }
        return false;
    }

    path_operator parse_operator() {
        // Longer operators come before the ones they start with.
        static constexpr std::pair<std::string_view, path_operator> operators[] = {
            {"===", path_operator::strict_equals},  {"==", path_operator::equals},
            {"=~", path_operator::regex_match},     {"!==", path_operator::strict_not_equals},
            {"!=", path_operator::not_equals},      {"<>", path_operator::not_equals},
            {"<=", path_operator::less_or_equal},   {"<", path_operator::less},
            {">=", path_operator::greater_or_equal}, {">", path_operator::greater},
        };
        for (const auto& [text, op] : operators) {
            if (match(text)) {
                return op;
            }
        }
        fail("Could not read query operator.");
    }

    int condition_depth_ = 0;
    std::string_view text_;
    std::size_t position_ = 0;
};

/// Applies steps to nodes.
struct path_evaluator {
    const JToken& root;
    const JsonSelectSettings& settings;
    const token_list& from;
    token_list& to;

    /// Throws if no match is an error.
    void none(const std::string& message) const {
        if (settings.ErrorWhenNoMatch) {
            throw JsonException(message);
        }
    }
    static std::string class_of(const JToken& token) { return std::string(class_name_of(token)); }

    void add_field(const JObject& object, const std::string& name) const {
        if (const JToken* const value = object.GetValue(name)) {
            to.push_back(value);
        } else {
            none("Property '" + name + "' does not exist on JObject.");
        }
    }

    void operator()(const field_step& step) const {
        for (const JToken* const token : from) {
            if (token->Type() != JTokenType::Object) {
                none("Property '" + step.name.value_or("*") + "' not valid on " + class_of(*token) + ".");
                continue;
            }
            const auto& object = static_cast<const JObject&>(*token);
            if (step.name) {
                add_field(object, *step.name);
            } else {
                for (const JProperty& property : object.Properties()) {
                    to.push_back(&property.Value());
                }
            }
        }
    }

    void operator()(const fields_step& step) const {
        for (const JToken* const token : from) {
            if (token->Type() != JTokenType::Object) {
                std::string names;
                for (const std::string& name : step.names) {
                    names += (names.empty() ? "'" : ", '") + name + "'";
                }
                none("Properties " + names + " not valid on " + class_of(*token) + ".");
                continue;
            }
            for (const std::string& name : step.names) {
                add_field(static_cast<const JObject&>(*token), name);
            }
        }
    }

    void operator()(const scan_step& step) const {
        for (const JToken* const token : from) {
            for (const JToken& node : token->DescendantsAndSelf()) {
                if (node.Type() != JTokenType::Property) {
                    if (step.names.empty()) {
                        to.push_back(&node);
                    }
                } else if (&node != token) {
                    const auto& property = static_cast<const JProperty&>(node);
                    if (std::ranges::find(step.names, property.Name()) != step.names.end()) {
                        to.push_back(&property.Value());
                    }
                }
            }
        }
    }

    static bool is_list(const JToken& token) {
        return token.Type() == JTokenType::Array || token.Type() == JTokenType::Constructor;
    }

    void add_item(const JToken& token, int index) const {
        if (!is_list(token)) {
            none("Index " + std::to_string(index) + " not valid on " + class_of(token) + ".");
        } else if (const auto children = token.Children(); index < 0 || index >= std::ssize(children)) {
            none("Index " + std::to_string(index) + " outside the bounds of " + class_of(token) + ".");
        } else {
            to.push_back(&children.begin()[index]);
        }
    }

    void operator()(const index_step& step) const {
        for (const JToken* const token : from) {
            if (step.index) {
                add_item(*token, *step.index);
            } else if (is_list(*token)) {
                for (const JToken& child : token->Children()) {
                    to.push_back(&child);
                }
            } else {
                none("Index * not valid on " + class_of(*token) + ".");
            }
        }
    }

    void operator()(const indexes_step& step) const {
        for (const JToken* const token : from) {
            for (const int index : step.indexes) {
                add_item(*token, index);
            }
        }
    }

    void operator()(const slice_step& slice) const {
        const std::int64_t step = slice.step.value_or(1);
        if (step == 0) {
            throw JsonException("Step cannot be zero.");
        }
        for (const JToken* const token : from) {
            if (token->Type() != JTokenType::Array) {
                none("Array slice is not valid on " + class_of(*token) + ".");
                continue;
            }
            const auto children = token->Children();
            const std::int64_t count = std::ssize(children);
            // Negative bounds count from the end.
            const auto bound = [&](const std::optional<int>& value, std::int64_t otherwise) {
                return !value ? otherwise : *value < 0 ? count + *value : std::int64_t{*value};
            };
            const std::int64_t lowest = step > 0 ? 0 : -1;
            const std::int64_t highest = step > 0 ? count : count - 1;
            const std::int64_t start =
                std::clamp(bound(slice.start, step > 0 ? 0 : count - 1), lowest, std::max(lowest, highest));
            const std::int64_t stop =
                std::clamp(bound(slice.end, step > 0 ? count : -1), std::int64_t{-1}, count);
            bool any = false;
            for (std::int64_t i = start; step > 0 ? i < stop : i > stop; i += step) {
                to.push_back(&children.begin()[i]);
                any = true;
            }
            if (!any) {
                const auto text = [](const std::optional<int>& value) { return value ? std::to_string(*value) : "*"; };
                none("Array slice of " + text(slice.start) + " to " + text(slice.end) + " returned no results.");
            }
        }
    }

    void operator()(const query_step& step) const {
        for (const JToken* const token : from) {
            if (step.scan) {
                for (const JToken& node : token->DescendantsAndSelf()) {
                    if (step.condition->holds(root, node)) {
                        to.push_back(&node);
                    }
                }
            } else {
                for (const JToken& child : token->Children()) {
                    if (step.condition->holds(root, child)) {
                        to.push_back(&child);
                    }
                }
            }
        }
    }

    void operator()(const root_step&) const { to.push_back(&root); }
};

const JToken* only(const token_list& tokens) {
    if (tokens.size() > 1) {
        throw JsonException("Path returned multiple tokens.");
    }
    return tokens.empty() ? nullptr : tokens[0];
}

} // namespace

path_steps parse_path(std::string_view text) {
    return path_parser(text).parse();
}

token_list evaluate_path(const path_steps& steps, const JToken& root, const JToken& start,
                         const JsonSelectSettings& settings) {
    token_list current{&start};
    for (const path_step& step : steps) {
        token_list next;
        std::visit(path_evaluator{root, settings, current, next}, step);
        current = std::move(next);
    }
    return current;
}

} // namespace detail

std::vector<const JToken*> JToken::SelectTokens(std::string_view path, const JsonSelectSettings& settings) const {
    return detail::evaluate_path(detail::parse_path(path), *this, *this, settings);
}

std::vector<JToken*> JToken::SelectTokens(std::string_view path, const JsonSelectSettings& settings) {
    std::vector<JToken*> result;
    for (const JToken* const token : std::as_const(*this).SelectTokens(path, settings)) {
        result.push_back(const_cast<JToken*>(token)); // it is this node, or below it
    }
    return result;
}

const JToken* JToken::SelectToken(std::string_view path, const JsonSelectSettings& settings) const {
    return detail::only(SelectTokens(path, settings));
}

JToken* JToken::SelectToken(std::string_view path, const JsonSelectSettings& settings) {
    return const_cast<JToken*>(std::as_const(*this).SelectToken(path, settings));
}

} // namespace reflect_json
