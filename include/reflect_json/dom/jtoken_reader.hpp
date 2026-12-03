// A reader over the nodes of a tree.
#pragma once

#include <reflect_json/core/json_reader.hpp>
#include <reflect_json/dom/jtoken.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace reflect_json {

/// Reads the tokens of a tree. The tree must outlive the reader, and must
/// not change while it is being read.
class JTokenReader : public JsonReader {
public:
    /// Reads `token` and everything below it. Paths start with the node's
    /// own path in its document.
    explicit JTokenReader(const JToken& token);
    /// Paths start with `initialPath`.
    JTokenReader(const JToken& token, std::string initialPath);

    /// The node of the current token (a container, for its end token), or
    /// null before the first and after the last token.
    [[nodiscard]] const JToken* CurrentToken() const noexcept { return current_; }

    bool Read() override;
    [[nodiscard]] std::string Path() const override;

    /// The position of the current node in the JSON it was loaded from, if
    /// it has one.
    [[nodiscard]] bool HasLineInfo() const noexcept override { return current_ != nullptr && current_->HasLineInfo(); }
    [[nodiscard]] int LineNumber() const noexcept override { return current_ == nullptr ? 0 : current_->LineNumber(); }
    [[nodiscard]] int LinePosition() const noexcept override {
        return current_ == nullptr ? 0 : current_->LinePosition();
    }

private:
    struct frame {
        const JContainer* container;
        std::size_t next;
    };

    void enter(const JToken& token);

    const JToken* root_;
    std::string initial_path_;
    const JToken* current_ = nullptr;
    /// The open containers, with the index of the next child to read.
    std::vector<frame> frames_;
    bool started_ = false;
};

} // namespace reflect_json
