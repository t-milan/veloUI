#include "velo/Markup.h"

#include <cctype>

namespace velo {

MarkupError::MarkupError(int line, int column, const std::string& message)
    : std::runtime_error("line " + std::to_string(line) + ", column " + std::to_string(column) + ": " + message),
      line_(line), column_(column), message_(message) {}

namespace {

inline bool isNameChar(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == '_' || u == '-';
}

inline bool isSpace(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    return u == ' ' || (u >= '\t' && u <= '\r');
}

inline bool isContinuationByte(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

std::string elementTag(std::string_view tag) {
    std::string out;
    out.reserve(tag.size() + 2);
    out.push_back('<');
    out.append(tag.data(), tag.size());
    out.push_back('>');
    return out;
}

class Parser {
public:
    explicit Parser(std::string_view src) : src_(src) {}

    MarkupNode parseDocument() {
        skipMisc();
        if (atEnd()) fail(pos_, "the markup has no root element");
        if (src_[pos_] != '<') fail(pos_, "expected '<' to start the root element, found " + found());
        MarkupNode root = parseElement();
        skipMisc();
        if (!atEnd()) {
            fail(pos_, src_[pos_] == '<' ? "only one root element is allowed"
                                         : "expected nothing after the root element, found " + found());
        }
        return root;
    }

private:
    struct Location {
        int line;
        int column;
    };

    std::string_view src_;
    size_t pos_ = 0;

    // Counting resumes from the last location asked for, so locating every
    // element in document order stays linear
    size_t countedTo_ = 0;
    int line_         = 1;
    int column_       = 1;

    Location locate(size_t at) {
        if (at < countedTo_) {
            countedTo_ = 0;
            line_      = 1;
            column_    = 1;
        }
        for (; countedTo_ < at; ++countedTo_) {
            const char c = src_[countedTo_];
            if (c == '\n') {
                ++line_;
                column_ = 1;
            } else if (!isContinuationByte(c)) {
                ++column_;
            }
        }
        return {line_, column_};
    }

    [[noreturn]] void fail(size_t at, const std::string& message) {
        const Location location = locate(at);
        throw MarkupError(location.line, location.column, message);
    }

    bool atEnd() const { return pos_ >= src_.size(); }
    bool lookingAt(std::string_view text) const {
        return pos_ + text.size() <= src_.size() && src_.compare(pos_, text.size(), text) == 0;
    }

    // The character at pos_, for error messages
    std::string found() const {
        if (atEnd()) return "the end of the markup";
        if (src_[pos_] == '\n' || src_[pos_] == '\r') return "a line break";
        size_t end = pos_ + 1;
        while (end < src_.size() && isContinuationByte(src_[end])) ++end;
        return "'" + std::string(src_.substr(pos_, end - pos_)) + "'";
    }

    void skipWhitespace() {
        while (pos_ < src_.size() && isSpace(src_[pos_])) ++pos_;
    }

    // Whitespace and comments
    void skipMisc() {
        for (;;) {
            skipWhitespace();
            if (!lookingAt("<!--")) return;
            const size_t end = src_.find("-->", pos_ + 4);
            if (end == std::string_view::npos) fail(pos_, "the comment is not closed with '-->'");
            pos_ = end + 3;
        }
    }

    std::string_view readName() {
        const size_t start = pos_;
        while (pos_ < src_.size() && isNameChar(src_[pos_])) ++pos_;
        return src_.substr(start, pos_ - start);
    }

    // At a '<' that starts an element
    MarkupNode parseElement() {
        MarkupNode node;
        const size_t start      = pos_;
        const Location location = locate(start);
        node.line               = location.line;
        node.column             = location.column;

        ++pos_; // '<'
        const std::string_view tag = readName();
        if (tag.empty()) fail(pos_, "expected an element name after '<', found " + found());
        node.tag.assign(tag.data(), tag.size());

        // Attributes, up to '>' or '/>'
        for (;;) {
            skipWhitespace();
            if (atEnd()) fail(start, elementTag(node.tag) + " is not closed: the markup ends inside its start tag");
            if (lookingAt("/>")) {
                pos_ += 2;
                return node;
            }
            if (src_[pos_] == '>') {
                ++pos_;
                break;
            }

            const size_t nameAt         = pos_;
            const std::string_view name = readName();
            if (name.empty()) {
                fail(pos_, "expected an attribute name, '>' or '/>' in " + elementTag(node.tag) + ", found " + found());
            }
            skipWhitespace();
            if (atEnd() || src_[pos_] != '=') {
                fail(pos_, "expected '=' after attribute '" + std::string(name) + "', found " + found());
            }
            ++pos_;
            skipWhitespace();
            if (atEnd() || src_[pos_] != '"') {
                fail(pos_, "the value of attribute '" + std::string(name) + "' must be in double quotes, found " + found());
            }
            const size_t quote = pos_++;
            const size_t close = src_.find('"', pos_);
            if (close == std::string_view::npos) {
                fail(quote, "the value of attribute '" + std::string(name) + "' is not closed with '\"'");
            }
            if (node.hasAttr(name)) {
                fail(nameAt, "attribute '" + std::string(name) + "' appears twice in " + elementTag(node.tag));
            }
            node.attributes.emplace_back(std::string(name), std::string(src_.substr(pos_, close - pos_)));
            pos_ = close + 1;
        }

        // Children, up to the end tag
        for (;;) {
            skipMisc();
            if (atEnd()) fail(start, elementTag(node.tag) + " is not closed: the markup ends before </" + node.tag + ">");
            if (lookingAt("</")) {
                const size_t endAt          = pos_;
                pos_ += 2;
                const std::string_view name = readName();
                if (name != node.tag) {
                    fail(endAt, "expected </" + node.tag + "> to close the " + elementTag(node.tag) + " at line " +
                                    std::to_string(node.line) + ", column " + std::to_string(node.column) +
                                    ", found </" + std::string(name) + ">");
                }
                skipWhitespace();
                if (atEnd() || src_[pos_] != '>') {
                    fail(pos_, "expected '>' to end </" + std::string(name) + ">, found " + found());
                }
                ++pos_;
                return node;
            }
            if (src_[pos_] != '<') {
                fail(pos_, "text between tags is not supported (inside " + elementTag(node.tag) +
                               "); use an attribute such as text=\"...\"");
            }
            node.children.push_back(parseElement());
        }
    }
};

} // namespace

MarkupNode MarkupParser::parse(std::string_view src) {
    return Parser(src).parseDocument();
}

} // namespace velo
