#include "velo/Markup.h"

#include <cctype>

namespace velo {

MarkupNode MarkupParser::parse(std::string_view src) {
    size_t pos = 0;
    return parseElement(src, pos);
}

void MarkupParser::skipWhitespace(std::string_view src, size_t& pos) {
    while (pos < src.size() && std::isspace(static_cast<unsigned char>(src[pos]))) {
        ++pos;
    }
}

std::string MarkupParser::readIdentifier(std::string_view src, size_t& pos) {
    size_t start = pos;
    while (pos < src.size() && (std::isalnum(static_cast<unsigned char>(src[pos])) || src[pos] == '_' || src[pos] == '-')) {
        ++pos;
    }
    return std::string(src.substr(start, pos - start));
}

MarkupNode MarkupParser::parseElement(std::string_view src, size_t& pos) {
    MarkupNode node;
    skipWhitespace(src, pos);
    if (pos >= src.size() || src[pos] != '<') return node;
    ++pos; // Skip '<'

    node.tag = readIdentifier(src, pos);

    // Parse attributes
    while (pos < src.size()) {
        skipWhitespace(src, pos);
        if (pos >= src.size() || src[pos] == '>' || (src[pos] == '/' && pos + 1 < src.size() && src[pos + 1] == '>')) {
            break;
        }
        std::string key = readIdentifier(src, pos);
        skipWhitespace(src, pos);
        if (pos < src.size() && src[pos] == '=') ++pos;
        skipWhitespace(src, pos);

        if (pos < src.size() && src[pos] == '"') {
            ++pos; // Skip opening quote
            size_t start = pos;
            while (pos < src.size() && src[pos] != '"') ++pos;
            node.attributes[key] = std::string(src.substr(start, pos - start));
            if (pos < src.size()) ++pos; // Skip closing quote
        }
    }

    // Handle self-closing tag "/>"
    if (pos + 1 < src.size() && src[pos] == '/' && src[pos + 1] == '>') {
        pos += 2;
        return node;
    }

    // Handle standard tag ">" and children
    if (pos < src.size() && src[pos] == '>') {
        ++pos;
        while (pos < src.size()) {
            skipWhitespace(src, pos);
            if (pos + 1 < src.size() && src[pos] == '<' && src[pos + 1] == '/') {
                pos += 2; // Skip "</"
                readIdentifier(src, pos); // Consume closing tag name
                skipWhitespace(src, pos);
                if (pos < src.size() && src[pos] == '>') ++pos;
                break;
            } else if (pos < src.size() && src[pos] == '<') {
                node.children.push_back(parseElement(src, pos));
            } else {
                ++pos;
            }
        }
    }
    return node;
}

} // namespace velo
