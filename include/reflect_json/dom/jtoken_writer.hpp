// A writer that builds a tree.
#pragma once

#include <reflect_json/core/json_writer.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace reflect_json {

/// Builds a tree from the tokens it is given. A property written twice in
/// an object keeps its place and takes the last value.
class JTokenWriter : public JsonWriter {
public:
    /// Builds a new tree.
    JTokenWriter() = default;
    /// Adds to `container`, which must outlive the writer.
    explicit JTokenWriter(JContainer& container) noexcept : token_(&container), parent_(&container) {}

    /// The tree built so far, or the container given; null before the
    /// first token.
    [[nodiscard]] JToken* Token() noexcept { return token_; }
    [[nodiscard]] const JToken* Token() const noexcept { return token_; }

    /// Gives up the new tree; null if there is none.
    [[nodiscard]] std::unique_ptr<JToken> TakeToken() noexcept;

    /// The node last written: a value, or the container started or ended.
    [[nodiscard]] JToken* CurrentToken() noexcept { return current_; }
    [[nodiscard]] const JToken* CurrentToken() const noexcept { return current_; }

    using JsonWriter::WriteEnd;
    using JsonWriter::WriteValue;

    void Flush() override {}
    void WriteStartObject() override;
    void WriteStartArray() override;
    /// Throws std::invalid_argument if the name is empty.
    void WriteStartConstructor(std::string_view name) override;
    void WritePropertyName(std::string_view name) override;
    void WriteNull() override;
    void WriteUndefined() override;
    /// Adds a comment to an array or constructor; comments anywhere else are dropped,
    /// except one that is the whole tree.
    void WriteComment(std::optional<std::string_view> text) override;
    void WriteRaw(std::string_view json) override;
    void WriteRawValue(std::string_view json) override;
    void WriteValue(bool value) override;
    void WriteValue(char value) override;
    void WriteValue(std::int64_t value) override;
    void WriteValue(std::uint64_t value) override;
    void WriteValue(float value) override;
    void WriteValue(double value) override;
    void WriteValue(std::string_view value) override;
    void WriteValue(const BigInteger& value) override;
    void WriteValue(const DateTime& value) override;
    void WriteValue(const Decimal& value) override;
    void WriteValue(std::span<const std::uint8_t> value) override;

protected:
    void WriteEnd(JsonToken token) override;

private:
    JToken& add(std::unique_ptr<JToken> item);
    void add_container(std::unique_ptr<JContainer> container);
    void add_value(JValue value);

    /// The new tree, when there is no container to add to.
    std::unique_ptr<JToken> owned_;
    JToken* token_ = nullptr;
    /// Where the next node goes.
    JContainer* parent_ = nullptr;
    JToken* current_ = nullptr;
};

} // namespace reflect_json
