#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace velo {

// ============================================================================
// XAML-LITE DECLARATIVE PARSER (Zero External Dependencies)
// ============================================================================
struct MarkupNode {
    std::string tag;
    std::unordered_map<std::string, std::string> attributes;
    std::vector<MarkupNode> children;

    std::string attr(const std::string& key, const std::string& def = "") const {
        auto it = attributes.find(key);
        return it != attributes.end() ? it->second : def;
    }
};

class MarkupParser {
public:
    static MarkupNode parse(std::string_view src);

private:
    static void skipWhitespace(std::string_view src, size_t& pos);
    static std::string readIdentifier(std::string_view src, size_t& pos);
    static MarkupNode parseElement(std::string_view src, size_t& pos);
};

} // namespace velo
