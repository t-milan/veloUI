#include "velo/Markup.h"

#include <cctype>

namespace velo {

MarkupError::MarkupError(int line, int column, const std::string& message)
    : std::runtime_error("line " + std::to_string(line) + ", column " + std::to_string(column) + ": " + message),
      line_(line), column_(column), message_(message) {}

namespace {

bool isNameChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
}

bool isContinuationByte(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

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
    bool lookingAt(std::string_view text) const { return src_.substr(pos_, text.size()) == text; }

    // The character at pos_, for error messages
    std::string found() const {
        if (atEnd()) return "the end of the markup";
        if (src_[pos_] == '\n' || src_[pos_] == '\r') return "a line break";
        size_t end = pos_ + 1;
        while (end < src_.size() && isContinuationByte(src_[end])) ++end;
        return "'" + std::string(src_.substr(pos_, end - pos_)) + "'";
    }

    void skipWhitespace() {
        while (!atEnd() && std::isspace(static_cast<unsigned char>(src_[pos_]))) ++pos_;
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

    std::string readName() {
        const size_t start = pos_;
        while (!atEnd() && isNameChar(src_[pos_])) ++pos_;
        return std::string(src_.substr(start, pos_ - start));
    }

    // At a '<' that starts an element
    MarkupNode parseElement() {
        MarkupNode node;
        const size_t start      = pos_;
        const Location location = locate(start);
        node.line               = location.line;
        node.column             = location.column;

        ++pos_; // '<'
        node.tag = readName();
        if (node.tag.empty()) fail(pos_, "expected an element name after '<', found " + found());
        const std::string element = "<" + node.tag + ">";

        // Attributes, up to '>' or '/>'
        for (;;) {
            skipWhitespace();
            if (atEnd()) fail(start, element + " is not closed: the markup ends inside its start tag");
            if (lookingAt("/>")) {
                pos_ += 2;
                return node;
            }
            if (src_[pos_] == '>') {
                ++pos_;
                break;
            }

            const size_t nameAt    = pos_;
            const std::string name = readName();
            if (name.empty()) fail(pos_, "expected an attribute name, '>' or '/>' in " + element + ", found " + found());
            skipWhitespace();
            if (atEnd() || src_[pos_] != '=') fail(pos_, "expected '=' after attribute '" + name + "', found " + found());
            ++pos_;
            skipWhitespace();
            if (atEnd() || src_[pos_] != '"') {
                fail(pos_, "the value of attribute '" + name + "' must be in double quotes, found " + found());
            }
            const size_t quote = pos_++;
            const size_t close = src_.find('"', pos_);
            if (close == std::string_view::npos) fail(quote, "the value of attribute '" + name + "' is not closed with '\"'");
            if (!node.attributes.emplace(name, std::string(src_.substr(pos_, close - pos_))).second) {
                fail(nameAt, "attribute '" + name + "' appears twice in " + element);
            }
            pos_ = close + 1;
        }

        // Children, up to the end tag
        for (;;) {
            skipMisc();
            if (atEnd()) fail(start, element + " is not closed: the markup ends before </" + node.tag + ">");
            if (lookingAt("</")) {
                const size_t endAt     = pos_;
                pos_ += 2;
                const std::string name = readName();
                if (name != node.tag) {
                    fail(endAt, "expected </" + node.tag + "> to close the " + element + " at line " +
                                    std::to_string(node.line) + ", column " + std::to_string(node.column) +
                                    ", found </" + name + ">");
                }
                skipWhitespace();
                if (atEnd() || src_[pos_] != '>') fail(pos_, "expected '>' to end </" + name + ">, found " + found());
                ++pos_;
                return node;
            }
            if (src_[pos_] != '<') {
                fail(pos_, "text between tags is not supported (inside " + element +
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
