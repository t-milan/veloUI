#pragma once

#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace velo {

// ============================================================================
// XAML-LITE DECLARATIVE PARSER (Zero External Dependencies)
// ============================================================================
struct MarkupNode {
    std::string tag;
    std::vector<std::pair<std::string, std::string>> attributes;
    std::vector<MarkupNode> children;
    int line   = 0; // Where the element starts (its '<'), 1-based; 0 if not parsed
    int column = 0;

    const std::string* findAttr(std::string_view key) const {
        for (const auto& [name, value] : attributes) {
            if (name == key) return &value;
        }
        return nullptr;
    }

    bool hasAttr(std::string_view key) const { return findAttr(key) != nullptr; }

    std::string attr(std::string_view key, std::string_view def = {}) const {
        const std::string* found = findAttr(key);
        return found ? *found : std::string(def);
    }
};

// Malformed markup, or markup that UIFactory can't build. Lines and columns
// are 1-based and count from the start of the markup string; columns count
// characters (UTF-8 code points), a tab as one. what() is
// "line 3, column 9: <message>".
class MarkupError : public std::runtime_error {
public:
    MarkupError(int line, int column, const std::string& message);

    int line() const { return line_; }
    int column() const { return column_; }
    const std::string& message() const { return message_; } // Without the location

private:
    int line_;
    int column_;
    std::string message_;
};

// One root element, with optional whitespace and <!-- comments --> around and
// between elements. Attribute values must be in double quotes and are taken
// as written (no character entities). Text between tags is an error.
class MarkupParser {
public:
    // Throws MarkupError for malformed markup
    static MarkupNode parse(std::string_view src);
};

} // namespace velo
