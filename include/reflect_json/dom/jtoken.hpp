// The JSON document object model: JToken and its family.
#pragma once

#include <reflect_json/core/big_integer.hpp>
#include <reflect_json/core/date_time.hpp>
#include <reflect_json/core/decimal.hpp>
#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/core/json_writer.hpp>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <generator>
#include <iterator>
#include <limits>
#include <optional>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>

namespace reflect_json {

/// The kind of a JToken.
enum class JTokenType {
    None,
    Object,
    Array,
    Constructor,
    Property,
    Comment,
    Integer,
    Float,
    String,
    Boolean,
    Null,
    Undefined,
    Date,
    Raw,
    Bytes,
    Guid,
    Uri,
    TimeSpan,
};

/// The name of a JTokenType, such as "Object".
[[nodiscard]] std::string ToString(JTokenType type);

/// Whether loading keeps comments.
enum class CommentHandling {
    /// Comments are skipped.
    Ignore,
    /// Comments become JValue comments where a value may go (an array, or
    /// the top level); in objects they are skipped.
    Load,
};

/// Whether loading records each node's line and position.
enum class LineInfoHandling { Ignore, Load };

/// What loading does with a property whose name an object already has.
enum class DuplicatePropertyNameHandling {
    /// The later property replaces the earlier one, in its place.
    Replace,
    /// The later property is skipped.
    Ignore,
    /// Loading throws JsonReaderException.
    Error,
};

/// How JSON is loaded into nodes.
struct JsonLoadSettings {
    reflect_json::CommentHandling CommentHandling = reflect_json::CommentHandling::Ignore;
    reflect_json::LineInfoHandling LineInfoHandling = reflect_json::LineInfoHandling::Load;
    reflect_json::DuplicatePropertyNameHandling DuplicatePropertyNameHandling =
        reflect_json::DuplicatePropertyNameHandling::Replace;
    /// Whether Parse accepts RFC 8259 JSON only.
    bool StrictMode = false;
};

/// How names are compared.
enum class StringComparison {
    Ordinal,           ///< Exactly.
    OrdinalIgnoreCase, ///< Ignoring the case of ASCII letters.
};

/// How arrays are merged.
enum class MergeArrayHandling {
    Concat = 0,  ///< The new items are added at the end.
    Union = 1,   ///< The new items that aren't there yet are added.
    Replace = 2, ///< The new items replace the old ones.
    Merge = 3,   ///< Items are merged by index.
};

/// Whether a null replaces a value when merging objects.
enum class MergeNullValueHandling {
    Ignore = 0, ///< Nulls don't replace values.
    Merge = 1,  ///< Nulls replace values.
};

/// How JContainer::Merge merges.
struct JsonMergeSettings {
    reflect_json::MergeArrayHandling MergeArrayHandling = MergeArrayHandling::Concat;
    reflect_json::MergeNullValueHandling MergeNullValueHandling = MergeNullValueHandling::Ignore;
    /// How the new properties are matched with the old ones.
    StringComparison PropertyNameComparison = StringComparison::Ordinal;
};

class JContainer;
class JToken;
class JValue;
class JsonSerializer;

/// How SelectToken and SelectTokens work.
struct JsonSelectSettings {
    /// Whether a part of the path that matches nothing throws JsonException.
    bool ErrorWhenNoMatch = false;
};

namespace detail {
class token_loader;

/// What Value<T>() turns a node into, through these conversions.
template <typename T>
struct token_conversion;

/// The C++ name of a conversion target, for messages.
template <typename T>
inline constexpr const char* conversion_name = "value";
template <> inline constexpr const char* conversion_name<bool> = "bool";
template <> inline constexpr const char* conversion_name<char> = "char";
template <> inline constexpr const char* conversion_name<signed char> = "signed char";
template <> inline constexpr const char* conversion_name<unsigned char> = "unsigned char";
template <> inline constexpr const char* conversion_name<short> = "short";
template <> inline constexpr const char* conversion_name<unsigned short> = "unsigned short";
template <> inline constexpr const char* conversion_name<int> = "int";
template <> inline constexpr const char* conversion_name<unsigned int> = "unsigned int";
template <> inline constexpr const char* conversion_name<long> = "long";
template <> inline constexpr const char* conversion_name<unsigned long> = "unsigned long";
template <> inline constexpr const char* conversion_name<long long> = "long long";
template <> inline constexpr const char* conversion_name<unsigned long long> = "unsigned long long";
template <> inline constexpr const char* conversion_name<float> = "float";
template <> inline constexpr const char* conversion_name<double> = "double";

// The conversions, on the node's value (a property's value for a
// property). Each throws std::invalid_argument for a node that can't be
// converted, and std::overflow_error for a number out of range.
[[nodiscard]] bool token_to_bool(const JToken& token);
[[nodiscard]] std::int64_t token_to_signed(const JToken& token, std::int64_t min, std::int64_t max,
                                           const char* type);
[[nodiscard]] std::uint64_t token_to_unsigned(const JToken& token, std::uint64_t max, const char* type);
[[nodiscard]] double token_to_double(const JToken& token, const char* type);
[[nodiscard]] char token_to_char(const JToken& token);
[[nodiscard]] std::string token_to_string(const JToken& token);
[[nodiscard]] BigInteger token_to_big_integer(const JToken& token);
[[nodiscard]] Decimal token_to_decimal(const JToken& token);
[[nodiscard]] DateTime token_to_date_time(const JToken& token);
[[nodiscard]] std::vector<std::uint8_t> token_to_bytes(const JToken& token);
/// Whether the node (or a property's value) is null or undefined.
[[nodiscard]] bool token_is_null(const JToken& token) noexcept;

template <typename T>
concept token_convertible = requires(const JToken& token) {
    { token_conversion<T>::from(token) } -> std::same_as<T>;
};

} // namespace detail

/// Types a JValue can be made from: bool, integers, floating point,
/// BigInteger, Decimal, DateTime, strings, a char, byte vectors and nullptr.
template <typename T>
concept json_value_source =
    !std::derived_from<std::remove_cvref_t<T>, JToken> && std::constructible_from<JValue, T> &&
    (!std::is_pointer_v<std::decay_t<T>> || std::convertible_to<T, std::string_view>);

/// What can be put in a tree: a node, a pointer that owns one, or a value.
template <typename T>
concept json_node_source = std::derived_from<std::remove_cvref_t<T>, JToken> ||
                           std::convertible_to<T, std::unique_ptr<JToken>> || json_value_source<T>;

/// Iterates over the children of a container as `Item&`.
template <typename Item, typename Base>
class child_iterator {
public:
    using iterator_category = std::random_access_iterator_tag;
    using iterator_concept = std::random_access_iterator_tag;
    using value_type = std::remove_cv_t<Item>;
    using difference_type = std::ptrdiff_t;
    using reference = Item&;

    child_iterator() = default;
    explicit child_iterator(Base base) : base_(base) {}

    reference operator*() const { return static_cast<Item&>(**base_); }
    Item* operator->() const { return &**this; }
    reference operator[](difference_type n) const { return static_cast<Item&>(*base_[n]); }
    child_iterator& operator++() {
        ++base_;
        return *this;
    }
    child_iterator operator++(int) { return child_iterator(base_++); }
    child_iterator& operator--() {
        --base_;
        return *this;
    }
    child_iterator operator--(int) { return child_iterator(base_--); }
    child_iterator& operator+=(difference_type n) {
        base_ += n;
        return *this;
    }
    child_iterator& operator-=(difference_type n) {
        base_ -= n;
        return *this;
    }
    friend child_iterator operator+(child_iterator i, difference_type n) { return i += n; }
    friend child_iterator operator+(difference_type n, child_iterator i) { return i += n; }
    friend child_iterator operator-(child_iterator i, difference_type n) { return i -= n; }
    friend difference_type operator-(const child_iterator& a, const child_iterator& b) { return a.base_ - b.base_; }
    friend bool operator==(const child_iterator&, const child_iterator&) = default;
    friend auto operator<=>(const child_iterator&, const child_iterator&) = default;

private:
    Base base_{};
};

/// A node of a JSON document: an object, array, property or value.
///
/// Nodes in a document are owned by their parent and have exactly one.
/// Top-level nodes are owned by their user: a JObject, JArray or JValue is
/// a value type, and copying one copies the whole tree below it.
class JToken {
public:
    virtual ~JToken() = default;

    /// What kind of node this is.
    [[nodiscard]] virtual JTokenType Type() const noexcept = 0;

    /// Whether the node has children: a non-empty container.
    [[nodiscard]] virtual bool HasValues() const noexcept = 0;

    /// The container holding this node, or null at the top.
    [[nodiscard]] JContainer* Parent() noexcept { return parent_; }
    [[nodiscard]] const JContainer* Parent() const noexcept { return parent_; }

    /// The top-most ancestor, or this node if it has no parent.
    [[nodiscard]] JToken& Root() noexcept;
    [[nodiscard]] const JToken& Root() const noexcept;

    /// The children of a container, in order.
    using children_range =
        std::ranges::subrange<child_iterator<JToken, std::vector<std::unique_ptr<JToken>>::const_iterator>>;
    using const_children_range =
        std::ranges::subrange<child_iterator<const JToken, std::vector<std::unique_ptr<JToken>>::const_iterator>>;

    /// The next node in the parent, or null.
    [[nodiscard]] JToken* Next() noexcept;
    [[nodiscard]] const JToken* Next() const noexcept;
    /// The previous node in the parent, or null.
    [[nodiscard]] JToken* Previous() noexcept;
    [[nodiscard]] const JToken* Previous() const noexcept;

    /// The path from the root to this node, such as `items[2].name`.
    [[nodiscard]] std::string Path() const;

    /// The value of an object's property. Throws std::out_of_range if
    /// there is none, std::invalid_argument for an array, and
    /// std::logic_error for other nodes.
    [[nodiscard]] JToken& operator[](std::string_view key);
    [[nodiscard]] const JToken& operator[](std::string_view key) const;
    /// An array's item or a constructor's argument. Throws
    /// std::out_of_range past the end, std::invalid_argument for an object,
    /// and std::logic_error for other nodes.
    [[nodiscard]] JToken& operator[](std::size_t index);
    [[nodiscard]] const JToken& operator[](std::size_t index) const;

    /// The node's value as a T: bool, a character, an integer, float or
    /// double, std::string, BigInteger, Decimal, DateTime, bytes (std::vector<std::uint8_t>),
    /// or std::optional of one of these, which is empty for null. For a
    /// property, its value's.
    ///
    /// Numbers, booleans and numeric strings convert to numbers (doubles
    /// round to the nearest integer, ties to even), any value converts to a
    /// string, and base64 strings convert to bytes. Throws
    /// std::invalid_argument when the node can't be converted,
    /// std::overflow_error when the number doesn't fit.
    template <detail::token_convertible T>
    [[nodiscard]] T Value() const {
        return detail::token_conversion<T>::from(*this);
    }

    /// The value of an object's property as a T, or a value-initialized T
    /// (an empty optional) if there is no such property.
    template <detail::token_convertible T>
    [[nodiscard]] T Value(std::string_view key) const;

    /// The same as Value<T>().
    template <detail::token_convertible T>
    [[nodiscard]] explicit operator T() const {
        return Value<T>();
    }

    /// The children's values as T.
    template <detail::token_convertible T>
    [[nodiscard]] std::generator<T> Values() const {
        for (const JToken& child : Children()) {
            co_yield child.Value<T>();
        }
    }

    /// The children: a container's items, properties or value; nothing for
    /// a JValue.
    [[nodiscard]] children_range Children() noexcept;
    [[nodiscard]] const_children_range Children() const noexcept;

    /// Every node below this one, depth first, in document order.
    [[nodiscard]] std::generator<JToken&> Descendants();
    [[nodiscard]] std::generator<const JToken&> Descendants() const;
    /// This node, then Descendants().
    [[nodiscard]] std::generator<JToken&> DescendantsAndSelf();
    [[nodiscard]] std::generator<const JToken&> DescendantsAndSelf() const;
    /// The parent, its parent, and so on up to the root.
    [[nodiscard]] std::generator<JToken&> Ancestors();
    [[nodiscard]] std::generator<const JToken&> Ancestors() const;
    /// This node, then Ancestors().
    [[nodiscard]] std::generator<JToken&> AncestorsAndSelf();
    [[nodiscard]] std::generator<const JToken&> AncestorsAndSelf() const;
    /// The nodes after this one in its parent.
    [[nodiscard]] std::generator<JToken&> AfterSelf();
    [[nodiscard]] std::generator<const JToken&> AfterSelf() const;
    /// The nodes before this one in its parent.
    [[nodiscard]] std::generator<JToken&> BeforeSelf();
    [[nodiscard]] std::generator<const JToken&> BeforeSelf() const;

    /// Takes the node out of its parent. Throws std::logic_error if it has
    /// none, and JsonException for a property's value.
    std::unique_ptr<JToken> Remove();
    /// Puts `content` in this node's place, and gives the node it replaced.
    /// Throws std::logic_error if it has no parent.
    template <json_node_source V>
    std::unique_ptr<JToken> Replace(V&& content);
    /// Adds `content` to the parent, after this node.
    template <json_node_source V>
    void AddAfterSelf(V&& content);
    /// Adds `content` to the parent, before this node.
    template <json_node_source V>
    void AddBeforeSelf(V&& content);

    /// A copy of this node and everything below it, without a parent.
    [[nodiscard]] std::unique_ptr<JToken> DeepClone() const { return clone(); }

    /// Whether two trees hold the same JSON: nodes of the same types with
    /// the same content, with objects' properties in any order. An integer
    /// never equals a float, even 1 and 1.0; floats within a rounding error
    /// of each other are equal, and so are two NaNs. A null pointer equals
    /// only a null pointer.
    [[nodiscard]] static bool DeepEquals(const JToken& a, const JToken& b);
    [[nodiscard]] static bool DeepEquals(const JToken* a, const JToken* b);

    /// The node a JSONPath leads to from here, or null if there is none.
    /// Throws JsonException if there are several, or the path isn't valid.
    ///
    /// A path is made of `.name`, `['name']`, `[0]`, `.*` and `[*]`, the slice
    /// `[start:end:step]`, the unions `[0,2]` and `['a','b']`, `..` before a
    /// name, a wildcard or a condition (at any depth), and conditions on the
    /// children, `[?(@.price < 10 && @.name)]`. It may start with `$`.
    ///
    /// A condition is a path from the child (`@`) or from here (`$`), which
    /// must lead somewhere, or two paths or values (numbers, 'text', true,
    /// false, null) with ==, !=, <>, <, <=, >, >= or the strict === and !==
    /// between them, or `path =~ /regex/flags`. Conditions are joined with
    /// && and ||, grouped from the right. Regexes are ECMAScript ones for
    /// bytes, without backreferences; their flags are i, m and s.
    [[nodiscard]] JToken* SelectToken(std::string_view path, const JsonSelectSettings& settings = {});
    [[nodiscard]] const JToken* SelectToken(std::string_view path, const JsonSelectSettings& settings = {}) const;
    /// Every node a JSONPath leads to from here, in order.
    [[nodiscard]] std::vector<JToken*> SelectTokens(std::string_view path, const JsonSelectSettings& settings = {});
    [[nodiscard]] std::vector<const JToken*> SelectTokens(std::string_view path,
                                                          const JsonSelectSettings& settings = {}) const;

    /// Whether the node knows where it was in the JSON it was loaded from.
    [[nodiscard]] bool HasLineInfo() const noexcept { return line_number_ > 0; }
    /// The 1-based line it started on, or 0.
    [[nodiscard]] int LineNumber() const noexcept { return line_number_; }
    /// The position on that line, or 0.
    [[nodiscard]] int LinePosition() const noexcept { return line_position_; }

    /// Loads a node from `reader`: the value at its current token, or at
    /// the next one if it hasn't started. Throws JsonReaderException.
    [[nodiscard]] static std::unique_ptr<JToken> Load(JsonReader& reader, const JsonLoadSettings& settings = {});
    /// The same as Load.
    [[nodiscard]] static std::unique_ptr<JToken> ReadFrom(JsonReader& reader,
                                                          const JsonLoadSettings& settings = {}) {
        return Load(reader, settings);
    }
    /// Parses JSON text. Anything but comments after the value throws
    /// JsonReaderException.
    [[nodiscard]] static std::unique_ptr<JToken> Parse(std::string_view json, const JsonLoadSettings& settings = {});

    /// Serializes `value` to a tree, with the default settings or with
    /// `serializer`. Include json_convert.hpp to use it.
    template <typename T>
    [[nodiscard]] static std::unique_ptr<JToken> FromObject(const T& value);
    template <typename T>
    [[nodiscard]] static std::unique_ptr<JToken> FromObject(const T& value, const JsonSerializer& serializer);

    /// Deserializes the tree (a property's value, for a property) into a T,
    /// with the default settings or with `serializer`. Include
    /// json_convert.hpp to use it.
    template <typename T>
    [[nodiscard]] T ToObject() const;
    template <typename T>
    [[nodiscard]] T ToObject(const JsonSerializer& serializer) const;

    /// Writes the node, and everything below it, to `writer`.
    virtual void WriteTo(JsonWriter& writer) const = 0;

    /// The node as JSON text, indented by default.
    [[nodiscard]] std::string ToString(reflect_json::Formatting formatting) const;
    [[nodiscard]] virtual std::string ToString() const { return ToString(Formatting::Indented); }

protected:
    JToken() = default;
    /// A copy has no parent.
    JToken(const JToken& other) noexcept
        : line_number_(other.line_number_), line_position_(other.line_position_) {}
    JToken(JToken&& other) noexcept : line_number_(other.line_number_), line_position_(other.line_position_) {}
    /// Assignment keeps the node's place in its document.
    JToken& operator=(const JToken&) noexcept { return *this; }
    JToken& operator=(JToken&&) noexcept { return *this; }

private:
    friend class JContainer;
    friend class detail::token_loader;

    /// A deep copy, of the same dynamic type.
    [[nodiscard]] virtual std::unique_ptr<JToken> clone() const = 0;
    /// A new node of the same dynamic type that takes this one's content.
    [[nodiscard]] virtual std::unique_ptr<JToken> move_out() = 0;

    /// The parent; throws std::logic_error if there is none.
    [[nodiscard]] JContainer& required_parent() const;

    JContainer* parent_ = nullptr;
    int line_number_ = 0;
    int line_position_ = 0;
};

/// The value a JValue holds. Null, undefined, comments and strings are
/// told apart by the JValue's Type().
using JValueData =
    std::variant<std::monostate, bool, std::int64_t, std::uint64_t, BigInteger, double, std::string,
                 std::vector<std::uint8_t>, Decimal, DateTime>;

class JValue;

/// A primitive value: null, undefined, a boolean, a number, a string, a
/// comment or bytes.
class JValue : public JToken {
public:
    /// Null.
    JValue() noexcept : type_(JTokenType::Null) {}
    JValue(std::nullptr_t) noexcept : type_(JTokenType::Null) {}
    JValue(bool value) noexcept : type_(JTokenType::Boolean), value_(value) {}
    /// A one-character string.
    JValue(char value) : type_(JTokenType::String), value_(std::string(1, value)) {}
    /// An integer; unsigned values above INT64_MAX keep their type.
    template <std::integral T>
        requires(!std::same_as<T, bool> && !std::same_as<T, char>)
    JValue(T value) noexcept : type_(JTokenType::Integer) {
        if constexpr (std::is_signed_v<T>) {
            value_ = static_cast<std::int64_t>(value);
        } else if (value <= static_cast<std::uint64_t>(INT64_MAX)) {
            value_ = static_cast<std::int64_t>(value);
        } else {
            value_ = static_cast<std::uint64_t>(value);
        }
    }
    JValue(double value) noexcept : type_(JTokenType::Float), value_(value) {}
    JValue(float value) noexcept : type_(JTokenType::Float), value_(static_cast<double>(value)) {}
    JValue(const DateTime& value) : type_(JTokenType::Date), value_(value) {}
    JValue(Decimal value) : type_(JTokenType::Float), value_(std::move(value)) {}
    JValue(BigInteger value) : type_(JTokenType::Integer), value_(std::move(value)) {}
    JValue(std::string value) noexcept : type_(JTokenType::String), value_(std::move(value)) {}
    JValue(std::string_view value) : type_(JTokenType::String), value_(std::string(value)) {}
    JValue(const char* value) : type_(JTokenType::String), value_(std::string(value)) {}
    JValue(std::vector<std::uint8_t> value) noexcept : type_(JTokenType::Bytes), value_(std::move(value)) {}

    JValue(const JValue& other) = default;
    JValue(JValue&& other) noexcept = default;
    JValue& operator=(const JValue& other) = default;
    JValue& operator=(JValue&& other) noexcept = default;
    ~JValue() override = default;

    /// A null value.
    [[nodiscard]] static JValue CreateNull() noexcept { return {}; }
    /// An undefined value.
    [[nodiscard]] static JValue CreateUndefined() noexcept { return JValue(JTokenType::Undefined, {}); }
    /// A comment.
    [[nodiscard]] static JValue CreateComment(std::string text) {
        return JValue(JTokenType::Comment, std::move(text));
    }
    /// A string.
    [[nodiscard]] static JValue CreateString(std::string text) { return JValue(std::move(text)); }

    [[nodiscard]] JTokenType Type() const noexcept override { return type_; }
    [[nodiscard]] bool HasValues() const noexcept override { return false; }

    void WriteTo(JsonWriter& writer) const override;

    /// The value as plain text, not JSON: strings without quotes, numbers
    /// in their shortest form ("1" for 1.0), True or False, bytes in base64,
    /// and an empty string for null and undefined.
    [[nodiscard]] std::string ToString() const override;
    using JToken::ToString;

    /// The value held.
    [[nodiscard]] const JValueData& Value() const noexcept { return value_; }

    using JToken::Value;

    /// Replaces the value, and the type with it.
    void Value(JValue value) {
        type_ = value.type_;
        value_ = std::move(value.value_);
    }

protected:
    friend class detail::token_loader;
    JValue(JTokenType type, JValueData value) noexcept : type_(type), value_(std::move(value)) {}

private:
    [[nodiscard]] std::unique_ptr<JToken> clone() const override { return std::make_unique<JValue>(*this); }
    [[nodiscard]] std::unique_ptr<JToken> move_out() override { return std::make_unique<JValue>(std::move(*this)); }

    JTokenType type_;
    JValueData value_;
};

/// Raw JSON, written as it is.
class JRaw : public JValue {
public:
    /// `null`.
    JRaw() : JRaw("null") {}
    explicit JRaw(std::string rawJson) : JValue(JTokenType::Raw, std::move(rawJson)) {}
};

/// A node with children: JObject, JArray, JConstructor and JProperty.
class JContainer : public JToken {
    using storage = std::vector<std::unique_ptr<JToken>>;

public:
    using iterator = child_iterator<JToken, storage::const_iterator>;
    using const_iterator = child_iterator<const JToken, storage::const_iterator>;

    ~JContainer() override = default;

    /// The number of children.
    [[nodiscard]] std::size_t Count() const noexcept { return children_.size(); }
    [[nodiscard]] bool HasValues() const noexcept override { return !children_.empty(); }

    /// The first and last child, or null when there are none.
    [[nodiscard]] JToken* First() noexcept { return children_.empty() ? nullptr : children_.front().get(); }
    [[nodiscard]] const JToken* First() const noexcept {
        return children_.empty() ? nullptr : children_.front().get();
    }
    [[nodiscard]] JToken* Last() noexcept { return children_.empty() ? nullptr : children_.back().get(); }
    [[nodiscard]] const JToken* Last() const noexcept { return children_.empty() ? nullptr : children_.back().get(); }

    /// The children, in order.
    [[nodiscard]] iterator begin() noexcept { return iterator(children_.cbegin()); }
    [[nodiscard]] iterator end() noexcept { return iterator(children_.cend()); }
    [[nodiscard]] const_iterator begin() const noexcept { return const_iterator(children_.cbegin()); }
    [[nodiscard]] const_iterator end() const noexcept { return const_iterator(children_.cend()); }

    /// Adds a child at the end: `content` itself when it is moved in and
    /// has no parent, otherwise a copy. Throws std::invalid_argument for a
    /// child that can't be here, and JsonException for a property, which
    /// always has one child.
    template <json_node_source V>
    void Add(V&& content) {
        insert_child(children_.size(), make_child(std::forward<V>(content)));
    }
    /// Adds a child at the start.
    template <json_node_source V>
    void AddFirst(V&& content) {
        insert_child(0, make_child(std::forward<V>(content)));
    }
    /// Removes every child.
    void RemoveAll() { clear_children(); }
    /// Adds the content of another container of the same type. In an
    /// object, new properties are added, and values that are containers of
    /// the same type in both are merged; other values are replaced, unless
    /// the new one is null. In an array, items are added or merged as the
    /// settings say. A property takes the other's value unless it is null.
    /// Content of another type is ignored.
    void Merge(const JToken& content, const JsonMergeSettings& settings = {});

    /// Replaces every child with one.
    template <json_node_source V>
    void ReplaceAll(V&& content) {
        auto child = make_child(std::forward<V>(content));
        validate(*child, child.get());
        clear_children();
        insert_child(0, std::move(child));
    }

protected:
    JContainer() = default;
    /// Copies every child.
    JContainer(const JContainer& other);
    /// Takes the children, which then name this container as their parent.
    JContainer(JContainer&& other) noexcept;
    /// Assigning copies, or takes, the other's children. The two may be in
    /// the same tree: one that holds the other is copied.
    JContainer& operator=(const JContainer& other);
    JContainer& operator=(JContainer&& other);

    /// The child to insert for `item`: `item` itself if it has no parent,
    /// otherwise a copy.
    [[nodiscard]] std::unique_ptr<JToken> take(std::unique_ptr<JToken> item) const;
    [[nodiscard]] std::unique_ptr<JToken> take(const JToken& item) const { return item.clone(); }
    [[nodiscard]] std::unique_ptr<JToken> take(JToken&& item) const {
        return item.parent_ == nullptr && !is_inside(item) ? item.move_out() : item.clone();
    }

    /// Whether this is `ancestor`, or somewhere below it.
    [[nodiscard]] bool is_inside(const JToken& ancestor) const noexcept;

    /// The child to insert for `content`.
    template <json_node_source V>
    [[nodiscard]] std::unique_ptr<JToken> make_child(V&& content) const {
        if constexpr (json_value_source<V>) {
            return std::make_unique<JValue>(std::forward<V>(content));
        } else {
            return take(std::forward<V>(content));
        }
    }

    /// Inserts a child at `index`, after checking it may go there.
    virtual void insert_child(std::size_t index, std::unique_ptr<JToken> item);
    /// Replaces the child at `index`, and gives the old one.
    virtual std::unique_ptr<JToken> replace_child(std::size_t index, std::unique_ptr<JToken> item);
    /// Takes out the child at `index`.
    virtual std::unique_ptr<JToken> remove_child(std::size_t index);
    /// Removes every child.
    virtual void clear_children();
    /// Merges the children of an array or constructor into this one.
    void merge_items(const JToken& content, const JsonMergeSettings& settings);
    /// Merges content that isn't in this tree.
    virtual void merge(const JToken& content, const JsonMergeSettings& settings) = 0;
    /// Throws std::invalid_argument if `item` can't be a child here, in
    /// the place of `existing` (null when adding; `item` itself when it
    /// replaces every child).
    virtual void validate(const JToken& item, const JToken* existing) const;

    /// The index of a child.
    [[nodiscard]] std::size_t index_of(const JToken& child) const noexcept;

    [[nodiscard]] const storage& children() const noexcept { return children_; }

    /// The name used in error messages, such as "JObject".
    [[nodiscard]] virtual std::string_view class_name() const noexcept = 0;

private:
    friend class JToken;
    friend class JTokenWriter;
    friend class detail::token_loader;

    void adopt_all() noexcept;

    storage children_;
};

/// The name of a node's class, for error messages: "JObject", "JArray",
/// "JConstructor", "JProperty" or "JValue".
[[nodiscard]] std::string_view class_name_of(const JToken& token) noexcept;

/// A name and its value, inside a JObject.
class JProperty : public JContainer {
public:
    /// A property whose value is null.
    explicit JProperty(std::string name);
    /// A property with a copy of `value` (or `value` itself, moved).
    JProperty(std::string name, const JToken& value);
    JProperty(std::string name, JToken&& value);
    JProperty(std::string name, std::unique_ptr<JToken> value);
    template <json_value_source V>
    JProperty(std::string name, V&& value) : JProperty(std::move(name), JValue(std::forward<V>(value))) {}

    JProperty(const JProperty& other) = default;
    /// Takes the value; `other` keeps its name, with a null value.
    JProperty(JProperty&& other);
    /// Assigning takes the other's name too. Throws std::invalid_argument
    /// if the object this is in has another property with that name.
    JProperty& operator=(const JProperty& other);
    JProperty& operator=(JProperty&& other);
    ~JProperty() override = default;

    [[nodiscard]] JTokenType Type() const noexcept override { return JTokenType::Property; }
    void WriteTo(JsonWriter& writer) const override;

    /// The property's name.
    [[nodiscard]] const std::string& Name() const noexcept { return name_; }

    using JToken::Value;

    /// The property's value.
    [[nodiscard]] JToken& Value() noexcept { return *children().front(); }
    [[nodiscard]] const JToken& Value() const noexcept { return *children().front(); }

    /// Replaces the value.
    void Value(const JToken& value) { replace_child(0, take(value)); }
    void Value(JToken&& value) { replace_child(0, take(std::move(value))); }
    void Value(std::unique_ptr<JToken> value) { replace_child(0, take(std::move(value))); }
    template <json_value_source V>
    void Value(V&& value) {
        Value(JValue(std::forward<V>(value)));
    }

private:
    friend class JObject;

    [[nodiscard]] std::unique_ptr<JToken> clone() const override { return std::make_unique<JProperty>(*this); }
    [[nodiscard]] std::unique_ptr<JToken> move_out() override {
        return std::make_unique<JProperty>(std::move(*this));
    }
    void insert_child(std::size_t index, std::unique_ptr<JToken> item) override;
    std::unique_ptr<JToken> remove_child(std::size_t index) override;
    void clear_children() override;
    void merge(const JToken& content, const JsonMergeSettings& settings) override;
    [[nodiscard]] std::string_view class_name() const noexcept override { return "JProperty"; }

    std::string name_;
};

/// A JSON array.
class JArray : public JContainer {
public:
    JArray() = default;
    JArray(const JArray& other) = default;
    JArray(JArray&& other) noexcept = default;
    JArray& operator=(const JArray& other) = default;
    JArray& operator=(JArray&& other) = default;
    ~JArray() override = default;

    [[nodiscard]] JTokenType Type() const noexcept override { return JTokenType::Array; }
    void WriteTo(JsonWriter& writer) const override;

    /// Loads an array from `reader`, which must be on (or before) its
    /// start. Throws JsonReaderException.
    [[nodiscard]] static JArray Load(JsonReader& reader, const JsonLoadSettings& settings = {});
    /// Parses JSON text holding an array.
    [[nodiscard]] static JArray Parse(std::string_view json, const JsonLoadSettings& settings = {});
    /// Serializes `value` to an array. Throws std::invalid_argument if it
    /// is written as something else.
    template <typename T>
    [[nodiscard]] static JArray FromObject(const T& value);
    template <typename T>
    [[nodiscard]] static JArray FromObject(const T& value, const JsonSerializer& serializer);

    using JToken::operator[];

    /// Puts `content` in the place of the item at `index`. Throws
    /// std::out_of_range past the end.
    template <json_node_source V>
    void Item(std::size_t index, V&& content) {
        check_index(index, Count());
        replace_child(index, make_child(std::forward<V>(content)));
    }
    /// Adds an item before the one at `index`, or at the end.
    template <json_node_source V>
    void Insert(std::size_t index, V&& content) {
        check_index(index, Count() + 1);
        insert_child(index, make_child(std::forward<V>(content)));
    }
    using JToken::Remove;
    /// Takes out the item at `index`. Throws std::out_of_range past the end.
    std::unique_ptr<JToken> RemoveAt(std::size_t index) {
        check_index(index, Count());
        return remove_child(index);
    }
    /// Removes an item of this array; false if it isn't one.
    bool Remove(const JToken& item);
    /// Removes every item.
    void Clear() { RemoveAll(); }
    /// The index of an item of this array (the node itself, not an equal
    /// one), or -1.
    [[nodiscard]] std::ptrdiff_t IndexOf(const JToken& item) const noexcept;
    /// Whether a node is an item of this array.
    [[nodiscard]] bool Contains(const JToken& item) const noexcept { return item.Parent() == this; }

private:
    [[nodiscard]] std::unique_ptr<JToken> clone() const override { return std::make_unique<JArray>(*this); }
    [[nodiscard]] std::unique_ptr<JToken> move_out() override { return std::make_unique<JArray>(std::move(*this)); }
    void merge(const JToken& content, const JsonMergeSettings& settings) override;
    [[nodiscard]] std::string_view class_name() const noexcept override { return "JArray"; }
    /// Throws std::out_of_range unless `index` is below `limit`.
    void check_index(std::size_t index, std::size_t limit) const;
};

/// A call of a JavaScript constructor, `new Name(1, 2)`, whose children are
/// its arguments. Not valid JSON; the lenient reader accepts it.
class JConstructor : public JContainer {
public:
    /// Throws std::invalid_argument if the name is empty.
    explicit JConstructor(std::string name);
    JConstructor(const JConstructor& other) = default;
    JConstructor(JConstructor&& other) noexcept = default;
    JConstructor& operator=(const JConstructor& other);
    JConstructor& operator=(JConstructor&& other);
    ~JConstructor() override = default;

    [[nodiscard]] JTokenType Type() const noexcept override { return JTokenType::Constructor; }
    void WriteTo(JsonWriter& writer) const override;

    /// The constructor's name.
    [[nodiscard]] const std::string& Name() const noexcept { return name_; }
    void Name(std::string name) noexcept { name_ = std::move(name); }

    /// Loads a constructor from `reader`, which must be on (or before) its
    /// start. Throws JsonReaderException.
    [[nodiscard]] static JConstructor Load(JsonReader& reader, const JsonLoadSettings& settings = {});

private:
    [[nodiscard]] std::unique_ptr<JToken> clone() const override { return std::make_unique<JConstructor>(*this); }
    [[nodiscard]] std::unique_ptr<JToken> move_out() override {
        return std::make_unique<JConstructor>(std::move(*this));
    }
    void merge(const JToken& content, const JsonMergeSettings& settings) override;
    [[nodiscard]] std::string_view class_name() const noexcept override { return "JConstructor"; }

    std::string name_;
};

/// A JSON object: properties in the order they were added, found by name.
class JObject : public JContainer {
public:
    using property_iterator = child_iterator<JProperty, std::vector<std::unique_ptr<JToken>>::const_iterator>;
    using const_property_iterator =
        child_iterator<const JProperty, std::vector<std::unique_ptr<JToken>>::const_iterator>;

    JObject() = default;
    JObject(const JObject& other);
    JObject(JObject&& other) noexcept;
    JObject& operator=(const JObject& other);
    JObject& operator=(JObject&& other);
    ~JObject() override = default;

    [[nodiscard]] JTokenType Type() const noexcept override { return JTokenType::Object; }
    void WriteTo(JsonWriter& writer) const override;

    /// Loads an object from `reader`, which must be on (or before) its
    /// start. Throws JsonReaderException.
    [[nodiscard]] static JObject Load(JsonReader& reader, const JsonLoadSettings& settings = {});
    /// Parses JSON text holding an object.
    [[nodiscard]] static JObject Parse(std::string_view json, const JsonLoadSettings& settings = {});
    /// Serializes `value` to an object. Throws std::invalid_argument if it
    /// is written as something else.
    template <typename T>
    [[nodiscard]] static JObject FromObject(const T& value);
    template <typename T>
    [[nodiscard]] static JObject FromObject(const T& value, const JsonSerializer& serializer);

    using JContainer::Add;
    /// Adds a property. Throws std::invalid_argument if one with the same
    /// name exists.
    template <json_node_source V>
    void Add(std::string name, V&& value) {
        insert_child(Count(), std::make_unique<JProperty>(std::move(name), make_child(std::forward<V>(value))));
    }

    /// Sets the value of a property, adding it at the end if there is none
    /// with this name.
    template <json_node_source V>
    void Item(std::string name, V&& value) {
        if (JProperty* property = Property(name)) {
            property->Value(make_child(std::forward<V>(value)));
        } else {
            Add(std::move(name), std::forward<V>(value));
        }
    }

    using JToken::Remove;
    /// Removes the property with this name; false if there is none.
    bool Remove(std::string_view name);

    /// The property with this name (matched exactly), or null.
    [[nodiscard]] JProperty* Property(std::string_view name) noexcept;
    [[nodiscard]] const JProperty* Property(std::string_view name) const noexcept;
    /// The property with exactly this name, or else, ignoring case, the
    /// first one that matches; or null.
    [[nodiscard]] JProperty* Property(std::string_view name, StringComparison comparison) noexcept;
    [[nodiscard]] const JProperty* Property(std::string_view name, StringComparison comparison) const noexcept;

    /// The value of the property with this name, or null.
    [[nodiscard]] JToken* GetValue(std::string_view name) noexcept;
    [[nodiscard]] const JToken* GetValue(std::string_view name) const noexcept;
    [[nodiscard]] JToken* GetValue(std::string_view name, StringComparison comparison) noexcept;
    [[nodiscard]] const JToken* GetValue(std::string_view name, StringComparison comparison) const noexcept;

    /// Whether there is a property with this name.
    [[nodiscard]] bool ContainsKey(std::string_view name) const noexcept { return Property(name) != nullptr; }

    /// The properties, in order.
    [[nodiscard]] std::ranges::subrange<property_iterator> Properties() noexcept {
        return {property_iterator(children().cbegin()), property_iterator(children().cend())};
    }
    [[nodiscard]] std::ranges::subrange<const_property_iterator> Properties() const noexcept {
        return {const_property_iterator(children().cbegin()), const_property_iterator(children().cend())};
    }

private:
    struct name_hash {
        using is_transparent = void;
        std::size_t operator()(std::string_view name) const noexcept { return std::hash<std::string_view>{}(name); }
    };

    void insert_child(std::size_t index, std::unique_ptr<JToken> item) override;
    std::unique_ptr<JToken> replace_child(std::size_t index, std::unique_ptr<JToken> item) override;
    std::unique_ptr<JToken> remove_child(std::size_t index) override;
    void clear_children() override;
    void rebuild_index();
    [[nodiscard]] std::unique_ptr<JToken> clone() const override { return std::make_unique<JObject>(*this); }
    [[nodiscard]] std::unique_ptr<JToken> move_out() override { return std::make_unique<JObject>(std::move(*this)); }
    void validate(const JToken& item, const JToken* existing) const override;
    void merge(const JToken& content, const JsonMergeSettings& settings) override;
    [[nodiscard]] std::string_view class_name() const noexcept override { return "JObject"; }

    friend class detail::token_loader;

    friend class JProperty;

    /// Checks that `property` may be given a name.
    void check_rename(const JProperty& property, const std::string& name) const;
    /// Gives `property` a name that check_rename accepts.
    void rename(JProperty& property, std::string name);

    std::unordered_map<std::string, JProperty*, name_hash, std::equal_to<>> index_;
};

template <json_node_source V>
std::unique_ptr<JToken> JToken::Replace(V&& content) {
    JContainer& parent = required_parent();
    return parent.replace_child(parent.index_of(*this), parent.make_child(std::forward<V>(content)));
}

template <json_node_source V>
void JToken::AddAfterSelf(V&& content) {
    JContainer& parent = required_parent();
    parent.insert_child(parent.index_of(*this) + 1, parent.make_child(std::forward<V>(content)));
}

template <json_node_source V>
void JToken::AddBeforeSelf(V&& content) {
    JContainer& parent = required_parent();
    parent.insert_child(parent.index_of(*this), parent.make_child(std::forward<V>(content)));
}

template <detail::token_convertible T>
T JToken::Value(std::string_view key) const {
    const JToken* value = nullptr;
    if (Type() == JTokenType::Object) {
        value = static_cast<const JObject&>(*this).GetValue(key);
    } else {
        value = &(*this)[key];
    }
    return value == nullptr ? T{} : value->Value<T>();
}

/// Compares and hashes nodes by content, for unordered containers. Equal
/// floats that aren't identical may have different hashes.
struct JTokenEqualityComparer {
    using is_transparent = void;

    [[nodiscard]] bool Equals(const JToken& a, const JToken& b) const { return JToken::DeepEquals(a, b); }
    [[nodiscard]] std::size_t GetHashCode(const JToken& token) const;

    /// The same as Equals and GetHashCode.
    [[nodiscard]] bool operator()(const JToken& a, const JToken& b) const { return Equals(a, b); }
    [[nodiscard]] std::size_t operator()(const JToken& token) const { return GetHashCode(token); }
};

namespace detail {

template <>
struct token_conversion<bool> {
    static bool from(const JToken& token) { return token_to_bool(token); }
};

template <>
struct token_conversion<char> {
    static char from(const JToken& token) { return token_to_char(token); }
};

template <std::integral T>
    requires(!std::same_as<T, bool> && !std::same_as<T, char> && !std::same_as<T, wchar_t> &&
             !std::same_as<T, char8_t> && !std::same_as<T, char16_t> && !std::same_as<T, char32_t>)
struct token_conversion<T> {
    static T from(const JToken& token) {
        if constexpr (std::is_signed_v<T>) {
            return static_cast<T>(
                token_to_signed(token, std::numeric_limits<T>::min(), std::numeric_limits<T>::max(), conversion_name<T>));
        } else {
            return static_cast<T>(token_to_unsigned(token, std::numeric_limits<T>::max(), conversion_name<T>));
        }
    }
};

template <std::floating_point T>
    requires(!std::same_as<T, long double>)
struct token_conversion<T> {
    static T from(const JToken& token) { return static_cast<T>(token_to_double(token, conversion_name<T>)); }
};

template <>
struct token_conversion<std::string> {
    static std::string from(const JToken& token) { return token_to_string(token); }
};

template <>
struct token_conversion<DateTime> {
    static DateTime from(const JToken& token) { return token_to_date_time(token); }
};

template <>
struct token_conversion<Decimal> {
    static Decimal from(const JToken& token) { return token_to_decimal(token); }
};

template <>
struct token_conversion<BigInteger> {
    static BigInteger from(const JToken& token) { return token_to_big_integer(token); }
};

template <>
struct token_conversion<std::vector<std::uint8_t>> {
    static std::vector<std::uint8_t> from(const JToken& token) { return token_to_bytes(token); }
};

template <typename T>
    requires token_convertible<T>
struct token_conversion<std::optional<T>> {
    static std::optional<T> from(const JToken& token) {
        if (token_is_null(token)) {
            return std::nullopt;
        }
        return token_conversion<T>::from(token);
    }
};

} // namespace detail

} // namespace reflect_json
