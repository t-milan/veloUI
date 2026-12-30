#include "velo/Document.h"

#include "NoInline.h"
#include "velo/Border.h"
#include "velo/BreadcrumbBar.h"
#include "velo/ComboBox.h"
#include "velo/FilterChip.h"
#include "velo/Grid.h"
#include "velo/GridSplitter.h"
#include "velo/IconButton.h"
#include "velo/Image.h"
#include "velo/ListView.h"
#include "velo/ProgressBar.h"
#include "velo/ScrollViewer.h"
#include "velo/Slider.h"
#include "velo/TabControl.h"
#include "velo/TextBox.h"
#include "velo/TimeChart.h"
#include "velo/ToggleButton.h"
#include "velo/TreeView.h"
#include "velo/Widgets.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <climits>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace velo {

namespace {

inline bool isAsciiSpace(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    return u == ' ' || (u >= '\t' && u <= '\r');
}

inline char toLowerAscii(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (toLowerAscii(a[i]) != b[i]) return false;
    }
    return true;
}

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = toLowerAscii(c);
    return out;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && isAsciiSpace(s.front())) s.remove_prefix(1);
    while (!s.empty() && isAsciiSpace(s.back())) s.remove_suffix(1);
    return s;
}

// A whole number, with optional whitespace around it
std::optional<int> toInt(std::string_view s) {
    s = trim(s);
    int value = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (s.empty() || error != std::errc() || end != s.data() + s.size()) return std::nullopt;
    return value;
}

// A number such as "-12", "0.25" or "1e3", with optional whitespace around it
std::optional<double> toDecimal(std::string_view s) {
    s = trim(s);
    if (!s.empty() && s.front() == '+') return std::nullopt;
    double value = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (s.empty() || error != std::errc() || end != s.data() + s.size() || !std::isfinite(value)) return std::nullopt;
    return value;
}

// "8" on every side, "8,4" left and right, top and bottom, or "1,2,3,4" left,
// top, right, bottom
std::optional<Thickness> toThickness(std::string_view value) {
    int parts[4];
    int count  = 0;
    size_t pos = 0;
    for (;;) {
        const size_t comma = value.find(',', pos);
        if (count == 4) return std::nullopt; // A fifth value
        const auto number = toInt(value.substr(pos, comma == std::string_view::npos ? comma : comma - pos));
        if (!number) return std::nullopt;
        parts[count++] = *number;
        if (comma == std::string_view::npos) break;
        pos = comma + 1;
    }
    switch (count) {
    case 1:  return Thickness{parts[0], parts[0], parts[0], parts[0]};
    case 2:  return Thickness{parts[0], parts[1], parts[0], parts[1]};
    case 4:  return Thickness{parts[0], parts[1], parts[2], parts[3]};
    default: return std::nullopt;
    }
}

[[noreturn]] VELO_NOINLINE void fail(const MarkupNode& node, const std::string& message) {
    throw MarkupError(node.line, node.column, message);
}

std::string element(const MarkupNode& node) { return "<" + node.tag + ">"; }

// Reads the attribute values of one element. A missing attribute gives the
// default; a value that doesn't parse, or is out of range, throws a
// MarkupError at the element. Keywords are case-insensitive, and whitespace
// around numbers and keywords is ignored.
class Attributes {
public:
    explicit Attributes(const MarkupNode& node) : node_(node) {}

    bool has(std::string_view name) const { return node_.hasAttr(name); }

    std::string_view textView(std::string_view name, std::string_view def = {}) const {
        const std::string* value = find(name);
        return value ? std::string_view(*value) : def;
    }

    std::string text(std::string_view name, std::string_view def = {}) const {
        const std::string* value = find(name);
        return value ? *value : std::string(def);
    }

    bool parseFlag(const char* name, const std::string& value) const {
        return parseKeyword<bool>(name, value, {{"true", true}, {"false", false}}, "'true' or 'false'");
    }

    bool flag(const char* name, bool def) const {
        const std::string* value = find(name);
        return value ? parseFlag(name, *value) : def;
    }

    int parseNumber(const char* name, const std::string& value, int min = INT_MIN, int max = INT_MAX) const {
        if (const auto n = toInt(value); n && *n >= min && *n <= max) return *n;
        invalid(name, value, wholeNumber(min, max));
    }

    // A whole number from min to max
    int number(const char* name, int def, int min = INT_MIN, int max = INT_MAX) const {
        const std::string* value = find(name);
        return value ? parseNumber(name, *value, min, max) : def;
    }

    int parseSize(const char* name, const std::string& value) const {
        const std::string_view trimmed = trim(value);
        if (equalsIgnoreCase(trimmed, "auto")) return 0;
        if (const auto n = toInt(trimmed); n && *n >= 0) return *n;
        invalid(name, value, "a whole number, 0 or more, or 'auto'");
    }

    // Pixels (0 or more), or "auto" for 0: sized to the content
    int size(const char* name, int def) const {
        const std::string* value = find(name);
        return value ? parseSize(name, *value) : def;
    }

    // A number from min to max, such as "0.5"
    double decimal(const char* name, double def, double min = -HUGE_VAL, double max = HUGE_VAL) const {
        const std::string* value = find(name);
        if (!value) return def;
        if (const auto n = toDecimal(*value); n && *n >= min && *n <= max) return *n;
        if (min == -HUGE_VAL) invalid(name, *value, "a number");
        invalid(name, *value, "a number, " + formatNumber(min) + " or more" +
                                  (max == HUGE_VAL ? "" : ", up to " + formatNumber(max)));
    }

    // Numbers separated by commas, such as "25,50,100"
    std::vector<double> decimals(const char* name) const {
        const std::string* value = find(name);
        if (!value) return {};
        std::vector<double> numbers;
        size_t pos = 0;
        for (;;) {
            const size_t comma = value->find(',', pos);
            const auto number =
                toDecimal(std::string_view(*value).substr(pos, comma == std::string::npos ? comma : comma - pos));
            if (!number) invalid(name, *value, "numbers separated by commas, such as '25,50,100'");
            numbers.push_back(*number);
            if (comma == std::string::npos) return numbers;
            pos = comma + 1;
        }
    }

    Thickness parseThickness(const char* name, const std::string& value) const {
        if (const auto parsed = toThickness(value)) return *parsed;
        invalid(name, value, "one, two or four whole numbers separated by commas, such as '8', '8,4' or '8,4,8,0'");
    }

    Thickness thickness(const char* name, Thickness def) const {
        const std::string* value = find(name);
        return value ? parseThickness(name, *value) : def;
    }

    std::optional<SDL_Color> color(const char* name) const {
        const std::string* value = find(name);
        if (!value) return std::nullopt;
        if (const auto parsed = toColor(*value)) return parsed;
        invalid(name, *value, "a color as #RRGGBB");
    }

    std::vector<GridLength> tracks(const char* name) const {
        const std::string* value = find(name);
        if (!value) return {};
        if (auto parsed = parseGridLengths(*value)) return std::move(*parsed);
        invalid(name, *value, "a comma-separated list of 'auto', pixels such as '120' and weights such as '*' or '2*'");
    }

    template <typename T>
    T parseKeyword(const char* name, const std::string& value,
                   std::initializer_list<std::pair<std::string_view, T>> options, const char* expected) const {
        const std::string_view trimmed = trim(value);
        for (const auto& [option, result] : options) {
            if (equalsIgnoreCase(trimmed, option)) return result;
        }
        invalid(name, value, expected);
    }

    // One of options (lowercase), the first of each pair; expected lists them
    // for the error message, leaving out aliases
    template <typename T>
    T keyword(const char* name, T def, std::initializer_list<std::pair<std::string_view, T>> options,
              const char* expected) const {
        const std::string* value = find(name);
        return value ? parseKeyword(name, *value, options, expected) : def;
    }

    [[noreturn]] VELO_NOINLINE void invalid(const char* name, const std::string& value,
                                            const std::string& expected) const {
        fail(node_, "invalid " + std::string(name) + "=\"" + value + "\" on " + element(node_) + ": expected " +
                        expected);
    }

    static std::optional<SDL_Color> toColor(std::string_view value) {
        const SDL_Color unset  = {0, 0, 0, 0};
        const SDL_Color parsed = parseHexColor(trim(value), unset);
        if (!parsed.a) return std::nullopt;
        return parsed;
    }

private:
    const std::string* find(std::string_view name) const { return node_.findAttr(name); }

    static std::string formatNumber(double value) {
        char text[32];
        SDL_snprintf(text, sizeof text, "%g", value);
        return text;
    }

    static std::string wholeNumber(int min, int max) {
        if (min == max) return std::to_string(min);
        if (max != INT_MAX) return "a whole number from " + std::to_string(min) + " to " + std::to_string(max);
        if (min != INT_MIN) return "a whole number, " + std::to_string(min) + " or more";
        return "a whole number";
    }

    const MarkupNode& node_;
};

Align parseHorizontalAlign(const Attributes& attrs, const std::string& value) {
    return attrs.parseKeyword<Align>("halign", value,
                                     {{"left", Align::Start}, {"center", Align::Center}, {"centre", Align::Center},
                                      {"right", Align::End}, {"stretch", Align::Stretch}},
                                     "'left', 'center', 'right' or 'stretch'");
}

Align parseVerticalAlign(const Attributes& attrs, const std::string& value) {
    return attrs.parseKeyword<Align>("valign", value,
                                     {{"top", Align::Start}, {"center", Align::Center}, {"centre", Align::Center},
                                      {"bottom", Align::End}, {"stretch", Align::Stretch}},
                                     "'top', 'center', 'bottom' or 'stretch'");
}

ScrollViewer::ScrollBar scrollBar(const Attributes& attrs, const char* name, ScrollViewer::ScrollBar def) {
    using ScrollBar = ScrollViewer::ScrollBar;
    return attrs.keyword(name, def,
                         {{"auto", ScrollBar::Auto}, {"visible", ScrollBar::Visible}, {"hidden", ScrollBar::Hidden},
                          {"disabled", ScrollBar::Disabled}},
                         "'auto', 'visible', 'hidden' or 'disabled'");
}

// A Border's background or borderbrush: "none", "card" (the theme's) or #RRGGBB
Border::Paint paint(const Attributes& attrs, const char* name) {
    const std::string_view raw = attrs.textView(name);
    if (raw.empty()) return Border::Paint::none();
    const std::string_view trimmed = trim(raw);
    if (equalsIgnoreCase(trimmed, "none")) return Border::Paint::none();
    if (equalsIgnoreCase(trimmed, "card")) return Border::Paint::card();
    if (const auto fixed = Attributes::toColor(trimmed)) return Border::Paint::fixed(*fixed);
    attrs.invalid(name, std::string(raw), "'none', 'card' or a color as #RRGGBB");
}

// The icon at path, see velo::loadIcon(); attribute names it in errors
std::shared_ptr<Image> iconAt(const MarkupNode& node, const std::string& path, const char* attribute = "icon") {
    try {
        return loadIcon(path);
    } catch (const ImageError& e) {
        fail(node, std::string("invalid ") + attribute + "=\"" + path + "\" on " + element(node) + ": " + e.what());
    }
}

// The <Window>'s icon and smallicon: image files, or "resource:<id>"
WindowIcon windowIcon(const MarkupNode& node, const Attributes& attrs) {
    const std::string path = attrs.text("icon"), small = attrs.text("smallicon");
    if (path.empty()) {
        if (!small.empty()) fail(node, "smallicon=\"" + small + "\" on <Window> needs an icon");
        return {};
    }
    constexpr std::string_view kResource = "resource:";
    if (!equalsIgnoreCase(std::string_view(path).substr(0, std::min(path.size(), kResource.size())), kResource)) {
        return WindowIcon(iconAt(node, path), small.empty() ? nullptr : iconAt(node, small, "smallicon"));
    }
    const int id = toInt(std::string_view(path).substr(kResource.size())).value_or(0);
    if (id < 1 || id > 65535) attrs.invalid("icon", path, "a file, or 'resource:' and an ID from 1 to 65535");
    if (!small.empty()) {
        fail(node, "smallicon=\"" + small + "\" on <Window> can't go with a resource icon, which has its own small sizes");
    }
    try {
        return WindowIcon::fromResource(id);
    } catch (const ImageError& e) {
        fail(node, "invalid icon=\"" + path + "\" on <Window>: " + e.what());
    }
}

// Attributes every widget element supports: see registerId() and applyCommonAttributes()
bool isCommonAttribute(std::string_view name) {
    if (name.empty()) return false;
    switch (name[0]) {
    case 'c': return name == "column" || name == "columnspan";
    case 'e': return name == "enabled";
    case 'h': return name == "height" || name == "halign";
    case 'i': return name == "id";
    case 'm': return name == "margin" || name == "minwidth" || name == "minheight";
    case 'r': return name == "row" || name == "rowspan";
    case 't': return name == "tabstop" || name == "tooltip";
    case 'v': return name == "valign" || name == "visible";
    case 'w': return name == "width";
    default:  return false;
    }
}

template <typename Names>
[[noreturn]] VELO_NOINLINE void failUnknownAttributes(const MarkupNode& node, const Names& allowed, bool widget) {
    auto known = [&](std::string_view name) {
        return (widget && isCommonAttribute(name)) ||
               std::find(allowed.begin(), allowed.end(), name) != allowed.end();
    };
    std::vector<std::string> unknown;
    for (const auto& [name, value] : node.attributes) {
        if (!known(name)) unknown.push_back(name);
    }
    std::sort(unknown.begin(), unknown.end()); // Report the same one every time
    std::string message     = "unknown attribute '" + unknown[0] + "' on " + element(node);
    const std::string lower = toLower(unknown[0]);
    if (lower != unknown[0] && known(lower)) message += " (attribute names are lowercase: '" + lower + "')";
    fail(node, message);
}

// Throws for an attribute of node that is neither in allowed nor, for a
// widget element, a common attribute
template <typename Names>
void checkAttributesIn(const MarkupNode& node, const Names& allowed, bool widget) {
    for (const auto& [name, value] : node.attributes) {
        if (widget && isCommonAttribute(name)) continue;
        if (std::find(allowed.begin(), allowed.end(), std::string_view(name)) != allowed.end()) continue;
        failUnknownAttributes(node, allowed, widget);
    }
}

void checkAttributes(const MarkupNode& node, std::initializer_list<std::string_view> allowed, bool widget = true) {
    checkAttributesIn(node, allowed, widget);
}

// Elements registered with UIFactory::registerElement()
struct CustomElement {
    std::vector<std::string> attributes;
    std::function<std::unique_ptr<Widget>(const ElementAttributes&)> create;
    ElementContent content = ElementContent::Widgets;
};

// A spin lock rather than std::mutex, which MinGW's win32 thread model lacks;
// it is held only for a lookup or an insert
struct CustomElements {
    SDL_SpinLock lock = 0;
    std::unordered_map<std::string, CustomElement> elements;
};

CustomElements& customElements() {
    static CustomElements registry;
    return registry;
}

struct RegistryLock {
    SDL_SpinLock& lock;
    explicit RegistryLock(CustomElements& registry) : lock(registry.lock) { SDL_LockSpinlock(&lock); }
    ~RegistryLock() { SDL_UnlockSpinlock(&lock); }
    RegistryLock(const RegistryLock&)            = delete;
    RegistryLock& operator=(const RegistryLock&) = delete;
};

// The custom element named tag, copied so it is safe to use while other
// threads register elements; nullopt if there is none
std::optional<CustomElement> customElement(const std::string& tag) {
    CustomElements& registry = customElements();
    const RegistryLock lock(registry);
    const auto it = registry.elements.find(tag);
    if (it == registry.elements.end()) return std::nullopt;
    return it->second;
}

// Every element UIFactory builds itself; keep in step with kWidgetBuilders and
// the elements that only go inside others
constexpr std::string_view kBuiltInElements[] = {
    "Window", "Menu", "MenuItem", "Separator", "ContextMenu", "DropdownMenu", "HeaderContextMenu", "StackPanel", "Grid", "GridSplitter",
    "Border", "ScrollViewer", "Label", "Button", "FilterChip", "IconButton", "ProgressBar", "Slider", "TextBox", "TimeChart", "CheckBox", "RadioButton",
    "ComboBox", "Item", "TabControl", "TabItem", "TabStrip", "TreeView", "TreeViewItem", "ListView",
    "ListViewColumn", "BreadcrumbBar", "Crumb", "TitleBar", "TitleBarAfter", "TitleBarEnd",
};

void checkNoChildren(const MarkupNode& node) {
    if (!node.children.empty()) {
        fail(node.children[0], element(node) + " can't contain elements, found " + element(node.children[0]));
    }
}

// A widget element's <ContextMenu> isn't one of its children
bool isContextMenu(const MarkupNode& node) { return node.tag == "ContextMenu"; }

bool isDropdownMenu(const MarkupNode& node) { return node.tag == "DropdownMenu"; }

[[noreturn]] void failMisplacedDropdown(const MarkupNode& node) {
    fail(node, "<DropdownMenu> must be inside an <IconButton>");
}

bool isHeaderContextMenu(const MarkupNode& node) { return node.tag == "HeaderContextMenu"; }

[[noreturn]] void failMisplacedHeaderMenu(const MarkupNode& node) {
    fail(node, "<HeaderContextMenu> must be inside a <ListView>");
}

// For widget elements without children, which may still have a <ContextMenu>
void checkNoContent(const MarkupNode& node) {
    for (const auto& child : node.children) {
        if (isDropdownMenu(child)) failMisplacedDropdown(child);
        if (isHeaderContextMenu(child)) failMisplacedHeaderMenu(child);
        if (!isContextMenu(child)) {
            fail(child, element(node) + " can't contain elements other than a <ContextMenu>, found " + element(child));
        }
    }
}

// <TabStrip for="id">s waiting for the whole document, as the tab control can
// come later in the markup (a strip in the <Menu> before the content)
struct PendingStrip {
    TabStrip* strip;
    std::string target;
    const MarkupNode* node;
};

struct BuildContext {
    UIDocument& doc;
    std::vector<PendingStrip> pendingStrips;
};

// Binds each pending strip to the tab control its for= names
void bindStrips(const std::vector<PendingStrip>& pending, const UIDocument& doc) {
    for (const PendingStrip& p : pending) {
        const auto it = doc.idRegistry.find(p.target);
        if (it == doc.idRegistry.end()) {
            fail(*p.node, "invalid for=\"" + p.target + "\" on <TabStrip>: no element has that id");
        }
        auto* tabs = dynamic_cast<TabControl*>(it->second);
        if (!tabs) fail(*p.node, "invalid for=\"" + p.target + "\" on <TabStrip>: '" + p.target + "' isn't a <TabControl>");
        if (tabs->tabStrip()) fail(*p.node, "<TabControl> '" + p.target + "' already has a <TabStrip>");
        p.strip->setTabControl(tabs);
    }
}

void registerId(Widget& widget, const MarkupNode& node, UIDocument& doc) {
    const std::string* id = node.findAttr("id");
    if (!id || id->empty()) return;
    widget.id = *id;
    if (!doc.idRegistry.emplace(widget.id, &widget).second) {
        fail(node, "id '" + widget.id + "' is used more than once");
    }
}

// Attributes every element supports: size, margin, alignment, grid cell, tab
// stop, enabled, visible and tooltip. Iterates only the attributes present on
// node to avoid probing 15 absent keys per widget.
void applyCommonAttributes(Widget& widget, const MarkupNode& node) {
    if (node.attributes.empty()) return;
    const Attributes attrs(node);
    GridCell cell  = widget.cell(); // A custom element's widget may come with one
    bool cellDirty = false;
    for (const auto& [name, value] : node.attributes) {
        if (name.empty()) continue;
        switch (name[0]) {
        case 'c':
            if (name == "column") {
                cell.column = attrs.parseNumber("column", value, 0);
                cellDirty   = true;
            } else if (name == "columnspan") {
                cell.columnSpan = attrs.parseNumber("columnspan", value, 1);
                cellDirty       = true;
            }
            break;
        case 'e':
            if (name == "enabled") widget.setEnabled(attrs.parseFlag("enabled", value));
            break;
        case 'h':
            if (name == "height") {
                widget.setHeight(attrs.parseSize("height", value));
            } else if (name == "halign") {
                widget.setHAlign(parseHorizontalAlign(attrs, value));
            }
            break;
        case 'm':
            if (name == "margin") {
                widget.setMargin(attrs.parseThickness("margin", value));
            } else if (name == "minwidth") {
                widget.setMinWidth(attrs.parseNumber("minwidth", value, 0));
            } else if (name == "minheight") {
                widget.setMinHeight(attrs.parseNumber("minheight", value, 0));
            }
            break;
        case 'r':
            if (name == "row") {
                cell.row  = attrs.parseNumber("row", value, 0);
                cellDirty = true;
            } else if (name == "rowspan") {
                cell.rowSpan = attrs.parseNumber("rowspan", value, 1);
                cellDirty    = true;
            }
            break;
        case 't':
            if (name == "tabstop") {
                widget.tabStop = attrs.parseFlag("tabstop", value);
            } else if (name == "tooltip") {
                widget.setToolTip(value);
            }
            break;
        case 'v':
            if (name == "valign") {
                widget.setVAlign(parseVerticalAlign(attrs, value));
            } else if (name == "visible") {
                widget.setVisible(attrs.parseFlag("visible", value));
            }
            break;
        case 'w':
            if (name == "width") widget.setWidth(attrs.parseSize("width", value));
            break;
        default:
            break;
        }
    }
    if (cellDirty) widget.setCell(cell);
}

// Forward declarations for recursive document builders
std::unique_ptr<Widget> buildWidget(const MarkupNode& node, BuildContext& build);
std::unique_ptr<MenuBar> buildMenu(const MarkupNode& node, BuildContext& build);
std::unique_ptr<ContextMenu> buildContextMenu(const MarkupNode& node, BuildContext& build);
std::unique_ptr<MenuItem> buildMenuItem(const MarkupNode& node, BuildContext& build, bool topLevel);

void addContextMenu(Widget& widget, const MarkupNode& node, BuildContext& build) {
    if (node.children.empty()) return;
    const MarkupNode* menuNode = nullptr;
    for (const auto& child : node.children) {
        if (!isContextMenu(child)) continue;
        if (menuNode) fail(child, element(node) + " can have only one <ContextMenu>");
        menuNode = &child;
    }
    if (menuNode) widget.setContextMenu(buildContextMenu(*menuNode, build));
}

void addContent(Widget& widget, const MarkupNode& node, BuildContext& build) {
    for (const auto& childNode : node.children) {
        if (isContextMenu(childNode) || (isDropdownMenu(childNode) && node.tag == "IconButton")) continue;
        widget.addChild(buildWidget(childNode, build));
    }
}

std::unique_ptr<Widget> finishWidget(std::unique_ptr<Widget> widget, const MarkupNode& node, BuildContext& build,
                                     bool children = true) {
    applyCommonAttributes(*widget, node);
    registerId(*widget, node, build.doc);
    addContextMenu(*widget, node, build);
    if (children) addContent(*widget, node, build);
    return widget;
}

std::unique_ptr<Widget> buildTabItem(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"header", "closable", "icon", "iconsize", "monochrome"});
    if (node.hasAttr("visible")) fail(node, "<TabItem> can't be hidden: remove the tab instead");
    const Attributes attrs(node);
    auto tab = std::make_unique<TabItem>(attrs.text("header"));
    tab->setClosable(attrs.flag("closable", true));
    if (const std::string path = attrs.text("icon"); !path.empty()) tab->setIcon(iconAt(node, path));
    tab->setIconSize(attrs.number("iconsize", TabItem::kIconSize, 1));
    tab->setMonochromeIcon(attrs.flag("monochrome", false));
    return finishWidget(std::move(tab), node, build);
}

std::unique_ptr<TreeViewItem> buildTreeItem(const MarkupNode& node, BuildContext& build, TreeViewItem*& selected) {
    // Only the common attributes that make sense for a row
    checkAttributes(node, {"id", "enabled", "tooltip", "text", "icon", "expanded", "selected", "hasunrealizedchildren",
                           "bold", "italic", "color", "closable"},
                    false);
    const Attributes attrs(node);
    auto item = std::make_unique<TreeViewItem>(attrs.text("text"));
    item->setEnabled(attrs.flag("enabled", true));
    item->setToolTip(attrs.text("tooltip"));
    item->setBold(attrs.flag("bold", false));
    item->setItalic(attrs.flag("italic", false));
    item->setTextColor(attrs.color("color"));
    item->setClosable(attrs.flag("closable", true));
    const std::string icon = attrs.text("icon");
    if (!icon.empty()) item->setIcon(iconAt(node, icon));
    item->setExpanded(attrs.flag("expanded", false));
    item->setHasUnrealizedChildren(attrs.flag("hasunrealizedchildren", false));
    if (attrs.flag("selected", false)) {
        if (selected) fail(node, "only one <TreeViewItem> of a <TreeView> can be selected");
        selected = item.get();
    }
    registerId(*item, node, build.doc);
    addContextMenu(*item, node, build);
    for (const auto& child : node.children) {
        if (isContextMenu(child)) continue;
        if (child.tag != "TreeViewItem") {
            fail(child, "<TreeViewItem> can contain only <TreeViewItem>s, found " + element(child));
        }
        item->addItem(buildTreeItem(child, build, selected));
    }
    return item;
}

// --- Built-in widget element builders (dispatched by kWidgetBuilders) ---

std::unique_ptr<Widget> buildStackPanel(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"orientation", "padding", "spacing"});
    const Attributes attrs(node);
    using Orientation = StackPanel::Orientation;
    auto panel        = std::make_unique<StackPanel>();
    panel->setOrientation(attrs.keyword("orientation", Orientation::Vertical,
                                        {{"vertical", Orientation::Vertical}, {"horizontal", Orientation::Horizontal}},
                                        "'vertical' or 'horizontal'"));
    panel->setPadding(attrs.number("padding", 24, 0));
    panel->setSpacing(attrs.number("spacing", 14, 0));
    return finishWidget(std::move(panel), node, build);
}

std::unique_ptr<Widget> buildGrid(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"rows", "columns", "padding", "spacing", "rowspacing", "columnspacing"});
    const Attributes attrs(node);
    auto grid = std::make_unique<Grid>();
    grid->setRows(attrs.tracks("rows"));
    grid->setColumns(attrs.tracks("columns"));
    grid->setPadding(attrs.number("padding", 0, 0));
    const int spacing = attrs.number("spacing", 0, 0);
    grid->setRowSpacing(attrs.number("rowspacing", spacing, 0));
    grid->setColumnSpacing(attrs.number("columnspacing", spacing, 0));
    return finishWidget(std::move(grid), node, build);
}

std::unique_ptr<Widget> buildBorder(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"background", "borderbrush", "borderthickness", "cornerradius", "padding"});
    const Attributes attrs(node);
    auto border = std::make_unique<Border>();
    border->setBackground(paint(attrs, "background"));
    border->setBorderBrush(paint(attrs, "borderbrush"));
    border->setBorderThickness(attrs.number("borderthickness", 1, 0));
    border->setCornerRadius(attrs.number("cornerradius", 0, 0));
    const Thickness padding = attrs.thickness("padding", {});
    if (padding.left < 0 || padding.top < 0 || padding.right < 0 || padding.bottom < 0) {
        attrs.invalid("padding", attrs.text("padding"), "whole numbers, 0 or more");
    }
    border->setPadding(padding);
    return finishWidget(std::move(border), node, build);
}

std::unique_ptr<Widget> buildGridSplitter(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"resizedirection", "minsize", "maxsize", "collapsible"});
    checkNoContent(node);
    const Attributes attrs(node);
    using Direction = GridSplitter::ResizeDirection;
    auto splitter   = std::make_unique<GridSplitter>();
    splitter->setResizeDirection(attrs.keyword("resizedirection", Direction::Columns,
                                               {{"columns", Direction::Columns}, {"rows", Direction::Rows}},
                                               "'columns' or 'rows'"));
    const int minSize = attrs.number("minsize", 0, 0);
    splitter->setMinSize(minSize);
    splitter->setMaxSize(attrs.number("maxsize", 0, 0));
    if (splitter->maxSize() > 0 && splitter->maxSize() < minSize) {
        attrs.invalid("maxsize", attrs.text("maxsize"),
                      "0 (no limit) or at least minsize (" + std::to_string(minSize) + ")");
    }
    splitter->setCollapsible(attrs.flag("collapsible", false));
    return finishWidget(std::move(splitter), node, build, false);
}

std::unique_ptr<Widget> buildScrollViewer(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"vscroll", "hscroll", "scrollstep", "smoothscroll", "smoothscrolltime"});
    const Attributes attrs(node);
    auto viewer = std::make_unique<ScrollViewer>();
    viewer->setVerticalScrollBar(scrollBar(attrs, "vscroll", viewer->verticalScrollBar()));
    viewer->setHorizontalScrollBar(scrollBar(attrs, "hscroll", viewer->horizontalScrollBar()));
    viewer->setScrollStep(
        attrs.number("scrollstep", ScrollViewer::kDefaultStep, ScrollViewer::kMinStep, ScrollViewer::kMaxStep));
    viewer->setSmoothScrolling(attrs.flag("smoothscroll", false));
    viewer->setSmoothScrollTime(attrs.number("smoothscrolltime", ScrollViewer::kDefaultSmoothScrollTime,
                                             ScrollViewer::kMinSmoothScrollTime, ScrollViewer::kMaxSmoothScrollTime));
    return finishWidget(std::move(viewer), node, build);
}

std::unique_ptr<Widget> buildLabel(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"text", "color", "style", "wrap", "trim"});
    checkNoContent(node);
    const Attributes attrs(node);
    // "primary" (default) or "secondary" follow the theme; #RRGGBB is fixed
    std::string text = attrs.text("text");
    std::unique_ptr<Label> label;
    if (const std::string* colorAttr = node.findAttr("color")) {
        const std::string_view color = trim(*colorAttr);
        if (equalsIgnoreCase(color, "primary")) {
            label = std::make_unique<Label>(std::move(text), Label::Tone::Primary);
        } else if (equalsIgnoreCase(color, "secondary")) {
            label = std::make_unique<Label>(std::move(text), Label::Tone::Secondary);
        } else if (const auto fixed = Attributes::toColor(color)) {
            label = std::make_unique<Label>(std::move(text), *fixed);
        } else {
            attrs.invalid("color", *colorAttr, "'primary', 'secondary' or a color as #RRGGBB");
        }
    } else {
        label = std::make_unique<Label>(std::move(text), Label::Tone::Primary);
    }
    if (node.hasAttr("style")) {
        label->setTextStyle(attrs.keyword("style", TextStyle::Body,
                                          {{"caption", TextStyle::Caption},
                                           {"captionstrong", TextStyle::CaptionStrong},
                                           {"body", TextStyle::Body},
                                           {"bodystrong", TextStyle::BodyStrong},
                                           {"subtitle", TextStyle::Subtitle},
                                           {"title", TextStyle::Title}},
                                          "'caption', 'captionstrong', 'body', 'bodystrong', 'subtitle' or 'title'"));
    }
    if (node.hasAttr("wrap")) label->setWrap(attrs.flag("wrap", false));
    label->setTrim(attrs.keyword("trim", Label::Trim::None,
                                 {{"none", Label::Trim::None}, {"end", Label::Trim::End}, {"middle", Label::Trim::Middle}},
                                 "'none', 'end' or 'middle'"));
    return finishWidget(std::move(label), node, build, false);
}

std::unique_ptr<Widget> buildButton(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"text", "default", "cancel", "icon", "iconsize", "monochrome", "checkable", "checked"});
    checkNoContent(node);
    const Attributes attrs(node);
    auto button = std::make_unique<Button>(attrs.text("text"), 150, 38); // Default size; attributes override
    if (node.hasAttr("default")) button->setDefault(attrs.flag("default", false));
    if (node.hasAttr("cancel")) button->setCancel(attrs.flag("cancel", false));
    if (const std::string path = attrs.text("icon"); !path.empty()) button->setIcon(iconAt(node, path));
    if (node.hasAttr("iconsize")) button->setIconSize(attrs.number("iconsize", 16, 1));
    if (node.hasAttr("monochrome")) button->setMonochromeIcon(attrs.flag("monochrome", false));
    if (node.hasAttr("checkable")) button->setCheckable(attrs.flag("checkable", false));
    if (node.hasAttr("checked")) button->setChecked(attrs.flag("checked", false));
    return finishWidget(std::move(button), node, build, false);
}

std::unique_ptr<Widget> buildProgressBar(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"value", "color"});
    checkNoContent(node);
    const Attributes attrs(node);
    auto bar = std::make_unique<ProgressBar>();
    bar->setValue(attrs.decimal("value", 0.0, 0.0, 1.0));
    if (const auto col = attrs.color("color")) bar->setFillColor(*col);
    return finishWidget(std::move(bar), node, build, false);
}

std::unique_ptr<Widget> buildTimeChart(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"timespan", "minaxismax", "axiswidth", "timeaxis", "color", "darkcolor"});
    checkNoContent(node);
    const Attributes attrs(node);
    auto chart = std::make_unique<TimeChart>();
    chart->setTimeSpan(attrs.decimal("timespan", chart->timeSpan(), 0));
    chart->setMinAxisMaximum(attrs.decimal("minaxismax", 0, 0));
    chart->setAxisWidth(attrs.number("axiswidth", 0, 0));
    chart->setShowsTimeAxis(attrs.flag("timeaxis", true));
    const auto light = attrs.color("color"), dark = attrs.color("darkcolor");
    if (light || dark) chart->setLineColors(light ? *light : *dark, dark ? *dark : *light);
    return finishWidget(std::move(chart), node, build, false);
}

std::unique_ptr<Widget> buildFilterChip(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"text", "checked", "badge", "count", "color", "darkcolor", "icon", "iconsize", "monochrome"});
    checkNoContent(node);
    const Attributes attrs(node);
    auto chip = std::make_unique<FilterChip>(attrs.text("text"));
    if (node.hasAttr("checked")) chip->setChecked(attrs.flag("checked", false));
    if (node.hasAttr("count")) {
        chip->setCount(attrs.number("count", 0, 0));
    } else if (node.hasAttr("badge")) {
        chip->setBadge(attrs.text("badge"));
    }
    const auto lightCol = attrs.color("color");
    const auto darkCol  = attrs.color("darkcolor");
    if (lightCol && darkCol) chip->setAccentColors(*lightCol, *darkCol);
    else if (lightCol) chip->setAccentColor(*lightCol);
    else if (darkCol) chip->setAccentColor(*darkCol);
    if (const std::string path = attrs.text("icon"); !path.empty()) chip->setIcon(iconAt(node, path));
    if (node.hasAttr("iconsize")) chip->setIconSize(attrs.number("iconsize", FilterChip::kDefaultIconSize, 1));
    if (node.hasAttr("monochrome")) chip->setMonochromeIcon(attrs.flag("monochrome", true));
    return finishWidget(std::move(chip), node, build, false);
}

std::unique_ptr<Widget> buildIconButton(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"icon", "iconsize", "monochrome", "checkable", "checked", "group"});
    const Attributes attrs(node);
    const MarkupNode* dropdown = nullptr;
    for (const auto& child : node.children) {
        if (isContextMenu(child)) continue;
        if (!isDropdownMenu(child)) {
            fail(child, "<IconButton> can contain only a <ContextMenu> and a <DropdownMenu>, found " + element(child));
        }
        if (dropdown) fail(child, "<IconButton> can have only one <DropdownMenu>");
        dropdown = &child;
    }
    const std::string path = attrs.text("icon");
    auto button            = std::make_unique<IconButton>(path.empty() ? nullptr : iconAt(node, path));
    button->setIconSize(attrs.number("iconsize", IconButton::kIconSize, 1));
    button->setMonochrome(attrs.flag("monochrome", false));
    button->checkable = attrs.flag("checkable", false);
    button->group     = attrs.text("group");
    button->setChecked(attrs.flag("checked", false)); // Not in the tree yet: leaves the others alone
    if (dropdown) button->setDropdownMenu(buildContextMenu(*dropdown, build));
    return finishWidget(std::move(button), node, build, false);
}

std::unique_ptr<Widget> buildSlider(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"orientation", "minimum", "maximum", "value", "step", "pagestep", "wheelstep", "tickfrequency",
                           "ticks"});
    checkNoContent(node);
    const Attributes attrs(node);
    using Orientation = Slider::Orientation;
    auto slider       = std::make_unique<Slider>();
    slider->setOrientation(attrs.keyword("orientation", Orientation::Horizontal,
                                         {{"horizontal", Orientation::Horizontal}, {"vertical", Orientation::Vertical}},
                                         "'horizontal' or 'vertical'"));
    const double minimum = attrs.decimal("minimum", slider->minimum());
    const double maximum = attrs.decimal("maximum", std::max(slider->maximum(), minimum), minimum);
    slider->setRange(minimum, maximum);
    slider->setValue(attrs.decimal("value", minimum, minimum, maximum));
    slider->setStep(attrs.decimal("step", slider->step(), 0));
    slider->setPageStep(attrs.decimal("pagestep", slider->pageStep(), 0));
    slider->setWheelStep(attrs.decimal("wheelstep", 0, 0));
    slider->setTickFrequency(attrs.decimal("tickfrequency", 0, 0));
    slider->setTicks(attrs.decimals("ticks"));
    return finishWidget(std::move(slider), node, build, false);
}

std::unique_ptr<Widget> buildTextBox(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"text", "placeholder", "clearbutton", "masked"});
    checkNoContent(node);
    const Attributes attrs(node);
    auto box = std::make_unique<TextBox>(attrs.text("text"));
    box->setPlaceholder(attrs.text("placeholder"));
    box->setClearButton(attrs.flag("clearbutton", false));
    box->setMasked(attrs.flag("masked", false));
    return finishWidget(std::move(box), node, build, false);
}

std::unique_ptr<Widget> buildCheckBox(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"text", "checked", "switch"});
    checkNoContent(node);
    const Attributes attrs(node);
    auto box = std::make_unique<CheckBox>(attrs.text("text"));
    box->setSwitch(attrs.flag("switch", false));
    box->setChecked(attrs.flag("checked", false));
    return finishWidget(std::move(box), node, build, false);
}

std::unique_ptr<Widget> buildRadioButton(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"text", "checked", "group"});
    checkNoContent(node);
    const Attributes attrs(node);
    auto radio = std::make_unique<RadioButton>(attrs.text("text"), attrs.text("group"));
    radio->setChecked(attrs.flag("checked", false)); // Not in the tree yet: leaves the others alone
    return finishWidget(std::move(radio), node, build, false);
}

std::unique_ptr<Widget> buildComboBox(const MarkupNode& node, BuildContext& build) {
    // Its children are the items, not widgets
    checkAttributes(node, {"placeholder", "selectedindex"});
    const Attributes attrs(node);
    auto combo = std::make_unique<ComboBox>();
    combo->setPlaceholder(attrs.text("placeholder"));
    for (const auto& child : node.children) {
        if (isContextMenu(child)) continue;
        if (child.tag != "Item") fail(child, "<ComboBox> can contain only <Item>s, found " + element(child));
        checkAttributes(child, {"text"}, false);
        checkNoChildren(child);
        combo->addItem(child.attr("text"));
    }
    const int last = static_cast<int>(combo->items().size()) - 1;
    combo->setSelectedIndex(attrs.number("selectedindex", -1, -1, last)); // -1 selects nothing
    return finishWidget(std::move(combo), node, build, false);
}

std::unique_ptr<Widget> buildTabControl(const MarkupNode& node, BuildContext& build) {
    // Its children are its tabs
    checkAttributes(node, {"placement", "tabstyle", "compact", "selectedindex", "allowreorder", "allowrename",
                           "allowtearoff", "draggroup", "closebuttons", "strip", "maxtabwidth", "mintabwidth"});
    const Attributes attrs(node);
    using Placement = TabControl::Placement;
    auto tabs       = std::make_unique<TabControl>();
    tabs->setPlacement(attrs.keyword("placement", Placement::Top,
                                     {{"top", Placement::Top}, {"bottom", Placement::Bottom},
                                      {"left", Placement::Left}, {"right", Placement::Right}},
                                     "'top', 'bottom', 'left' or 'right'"));
    using TabStyle = TabControl::TabStyle;
    tabs->setTabStyle(attrs.keyword("tabstyle", TabStyle::Folder,
                                    {{"folder", TabStyle::Folder}, {"selector", TabStyle::Selector},
                                     {"joined", TabStyle::Joined}},
                                    "'folder', 'selector' or 'joined'"));
    tabs->setCompact(attrs.flag("compact", false));
    using StripVisibility = TabControl::StripVisibility;
    tabs->setStripVisibility(attrs.keyword("strip", StripVisibility::Always,
                                           {{"always", StripVisibility::Always},
                                            {"multiple", StripVisibility::Multiple},
                                            {"never", StripVisibility::Never}},
                                           "'always', 'multiple' or 'never'"));
    tabs->allowReorder = attrs.flag("allowreorder", false);
    tabs->allowRename  = attrs.flag("allowrename", false);
    tabs->allowTearOff = attrs.flag("allowtearoff", false);
    tabs->dragGroup    = attrs.text("draggroup");
    tabs->setCloseButtons(attrs.flag("closebuttons", false));
    tabs->setMaxTabWidth(attrs.number("maxtabwidth", 0, 0));
    tabs->setMinTabWidth(attrs.number("mintabwidth", 0, 0));
    for (const auto& child : node.children) {
        if (isContextMenu(child)) continue;
        if (child.tag != "TabItem") fail(child, "<TabControl> can contain only <TabItem>s, found " + element(child));
        tabs->addChild(buildTabItem(child, build));
    }
    tabs->setSelectedIndex(attrs.number("selectedindex", 0, 0, std::max(tabs->tabCount() - 1, 0)));
    return finishWidget(std::move(tabs), node, build, false);
}

std::unique_ptr<Widget> buildTabStrip(const MarkupNode& node, BuildContext& build) {
    // Bound once the whole document is built
    checkAttributes(node, {"for", "openontoline"});
    checkNoContent(node);
    const Attributes attrs(node);
    const std::string target = attrs.text("for");
    if (target.empty()) fail(node, "<TabStrip> needs for=\"...\", the id of its <TabControl>");
    auto strip = std::make_unique<TabStrip>();
    strip->setOpenOntoLine(attrs.flag("openontoline", true));
    build.pendingStrips.push_back({strip.get(), target, &node});
    return finishWidget(std::move(strip), node, build, false);
}

std::unique_ptr<Widget> buildTreeView(const MarkupNode& node, BuildContext& build) {
    // Its children are its top-level items
    checkAttributes(node, {"monochromeicons", "compact", "closebuttons"});
    const Attributes attrs(node);
    auto tree = std::make_unique<TreeView>();
    tree->setMonochromeIcons(attrs.flag("monochromeicons", false));
    tree->setCompact(attrs.flag("compact", false));
    tree->setCloseButtons(attrs.flag("closebuttons", false));
    TreeViewItem* selected = nullptr;
    for (const auto& child : node.children) {
        if (isContextMenu(child)) continue;
        if (child.tag != "TreeViewItem") {
            fail(child, "<TreeView> can contain only <TreeViewItem>s, found " + element(child));
        }
        tree->addItem(buildTreeItem(child, build, selected));
    }
    tree->setSelectedItem(selected);
    return finishWidget(std::move(tree), node, build, false);
}

std::unique_ptr<Widget> buildListView(const MarkupNode& node, BuildContext& build) {
    // Its children are its columns, not widgets
    checkAttributes(node, {"compact", "gridlines", "singleselect", "vscroll", "hscroll", "scrollstep", "smoothscroll",
                           "smoothscrolltime", "view", "iconsize", "tilecolumns", "rectfromunselected", "detailsinset",
                           "reorderablecolumns", "zoom", "ignorewindowzoom"});
    const Attributes attrs(node);
    auto list = std::make_unique<ListView>();
    list->setCompact(attrs.flag("compact", false));
    list->setGridLines(attrs.flag("gridlines", false));
    list->setZoom(attrs.decimal("zoom", 1.0, ListView::kMinZoom, ListView::kMaxZoom));
    list->setIgnoresWindowZoom(attrs.flag("ignorewindowzoom", false));
    list->setReorderableColumns(attrs.flag("reorderablecolumns", false));
    list->setDetailsInset(attrs.number("detailsinset", 0, 0, ListView::kMaxDetailsInset));
    list->setViewMode(attrs.keyword("view", ListViewMode::Details,
                                    {{"details", ListViewMode::Details}, {"icons", ListViewMode::Icons},
                                     {"list", ListViewMode::List}, {"tiles", ListViewMode::Tiles}},
                                    "'details', 'icons', 'list' or 'tiles'"));
    list->setIconSize(
        attrs.number("iconsize", ListView::kDefaultIconSize, ListView::kMinIconSize, ListView::kMaxIconSize));
    std::vector<int> tiles;
    for (const double column : attrs.decimals("tilecolumns")) {
        if (column < 0 || column != std::floor(column) || column > 10000) {
            attrs.invalid("tilecolumns", attrs.text("tilecolumns"), "column indexes separated by commas, such as '2,3'");
        }
        tiles.push_back(static_cast<int>(column));
    }
    list->setSingleSelect(attrs.flag("singleselect", false));
    list->setRectFromUnselected(attrs.flag("rectfromunselected", false));
    list->setVerticalScrollBar(scrollBar(attrs, "vscroll", list->verticalScrollBar()));
    list->setHorizontalScrollBar(scrollBar(attrs, "hscroll", list->horizontalScrollBar()));
    list->setScrollStep(
        attrs.number("scrollstep", ScrollViewer::kDefaultStep, ScrollViewer::kMinStep, ScrollViewer::kMaxStep));
    list->setSmoothScrolling(attrs.flag("smoothscroll", false));
    list->setSmoothScrollTime(attrs.number("smoothscrolltime", ScrollViewer::kDefaultSmoothScrollTime,
                                           ScrollViewer::kMinSmoothScrollTime, ScrollViewer::kMaxSmoothScrollTime));
    const MarkupNode* headerMenu = nullptr;
    for (const auto& child : node.children) {
        if (isContextMenu(child)) continue;
        if (isHeaderContextMenu(child)) {
            if (headerMenu) fail(child, "<ListView> can have only one <HeaderContextMenu>");
            headerMenu = &child;
            continue;
        }
        if (child.tag != "ListViewColumn") {
            fail(child, "<ListView> can contain only <ListViewColumn>s, a <ContextMenu> and a <HeaderContextMenu>, found " +
                            element(child));
        }
        checkAttributes(child, {"header", "width", "minwidth", "align", "resizable", "secondary", "visible"}, false);
        checkNoChildren(child);
        const Attributes columnAttrs(child);
        using Alignment        = ListViewColumn::Alignment;
        ListViewColumn& column = list->addColumn(columnAttrs.text("header"));
        column.setMinWidth(columnAttrs.number("minwidth", ListViewColumn::kDefaultMinWidth, 1));
        column.setWidth(columnAttrs.number("width", std::max(ListViewColumn::kDefaultWidth, column.minWidth()), 1));
        column.setAlignment(columnAttrs.keyword("align", Alignment::Left,
                                                {{"left", Alignment::Left}, {"center", Alignment::Center},
                                                 {"centre", Alignment::Center}, {"right", Alignment::Right}},
                                                "'left', 'center' or 'right'"));
        column.setResizable(columnAttrs.flag("resizable", true));
        column.setSecondary(columnAttrs.flag("secondary", false));
        column.setVisible(columnAttrs.flag("visible", true));
    }
    list->setTileColumns(std::move(tiles)); // Of the columns now there
    if (headerMenu) list->setHeaderContextMenu(buildContextMenu(*headerMenu, build));
    return finishWidget(std::move(list), node, build, false);
}

std::unique_ptr<Widget> buildBreadcrumbBar(const MarkupNode& node, BuildContext& build) {
    // Its children are its crumbs, not widgets; code usually sets them
    checkAttributes(node, {"edittext", "monochromeicons"});
    const Attributes attrs(node);
    auto bar = std::make_unique<BreadcrumbBar>();
    std::vector<Crumb> crumbs;
    for (const auto& child : node.children) {
        if (isContextMenu(child)) continue;
        if (child.tag != "Crumb") {
            fail(child, "<BreadcrumbBar> can contain only <Crumb>s and a <ContextMenu>, found " + element(child));
        }
        checkAttributes(child, {"text", "icon", "hasmenu"}, false);
        checkNoChildren(child);
        const Attributes crumbAttrs(child);
        Crumb crumb;
        crumb.text             = crumbAttrs.text("text");
        const std::string icon = crumbAttrs.text("icon");
        if (!icon.empty()) crumb.icon = iconAt(child, icon);
        crumb.hasMenu = crumbAttrs.flag("hasmenu", true);
        crumbs.push_back(std::move(crumb));
    }
    bar->setCrumbs(std::move(crumbs));
    bar->setEditText(attrs.text("edittext"));
    bar->setMonochromeIcons(attrs.flag("monochromeicons", false));
    return finishWidget(std::move(bar), node, build, false);
}

std::unique_ptr<Widget> failMisplacedContextMenu(const MarkupNode& node, BuildContext&) {
    fail(node, "<ContextMenu> must be inside a widget element, such as <Button> or <StackPanel>");
}
std::unique_ptr<Widget> failMisplacedCrumb(const MarkupNode& node, BuildContext&) {
    fail(node, "<Crumb> must be inside a <BreadcrumbBar>");
}
std::unique_ptr<Widget> failMisplacedDropdownEntry(const MarkupNode& node, BuildContext&) {
    failMisplacedDropdown(node);
}
std::unique_ptr<Widget> failMisplacedHeaderMenuEntry(const MarkupNode& node, BuildContext&) {
    failMisplacedHeaderMenu(node);
}
std::unique_ptr<Widget> failMisplacedItem(const MarkupNode& node, BuildContext&) {
    fail(node, "<Item> must be inside a <ComboBox>");
}
std::unique_ptr<Widget> failMisplacedListViewColumn(const MarkupNode& node, BuildContext&) {
    fail(node, "<ListViewColumn> must be inside a <ListView>");
}
std::unique_ptr<Widget> failMisplacedMenu(const MarkupNode& node, BuildContext&) {
    fail(node, "<Menu> must be a child of <Window>");
}
std::unique_ptr<Widget> failMisplacedTitleBar(const MarkupNode& node, BuildContext&) {
    fail(node, "<TitleBar> must be a child of <Window>");
}
std::unique_ptr<Widget> failMisplacedTitleBarPart(const MarkupNode& node, BuildContext&) {
    fail(node, element(node) + " must be inside a <TitleBar>");
}
std::unique_ptr<Widget> failMisplacedMenuChild(const MarkupNode& node, BuildContext&) {
    fail(node, element(node) + " must be inside a <Menu>");
}
std::unique_ptr<Widget> failMisplacedTabItem(const MarkupNode& node, BuildContext&) {
    fail(node, "<TabItem> must be inside a <TabControl>");
}
std::unique_ptr<Widget> failMisplacedTreeViewItem(const MarkupNode& node, BuildContext&) {
    fail(node, "<TreeViewItem> must be inside a <TreeView>");
}

using WidgetBuilder = std::unique_ptr<Widget> (*)(const MarkupNode&, BuildContext&);

struct WidgetBuilderEntry {
    std::string_view tag;
    WidgetBuilder build;
};

// Sorted by tag for binary search in buildWidget()
constexpr WidgetBuilderEntry kWidgetBuilders[] = {
    {"Border",         &buildBorder},
    {"BreadcrumbBar",  &buildBreadcrumbBar},
    {"Button",         &buildButton},
    {"CheckBox",       &buildCheckBox},
    {"ComboBox",       &buildComboBox},
    {"ContextMenu",    &failMisplacedContextMenu},
    {"Crumb",          &failMisplacedCrumb},
    {"DropdownMenu",   &failMisplacedDropdownEntry},
    {"FilterChip",     &buildFilterChip},
    {"Grid",           &buildGrid},
    {"GridSplitter",   &buildGridSplitter},
    {"HeaderContextMenu", &failMisplacedHeaderMenuEntry},
    {"IconButton",     &buildIconButton},
    {"Item",           &failMisplacedItem},
    {"Label",          &buildLabel},
    {"ListView",       &buildListView},
    {"ListViewColumn", &failMisplacedListViewColumn},
    {"Menu",           &failMisplacedMenu},
    {"MenuItem",       &failMisplacedMenuChild},
    {"ProgressBar",    &buildProgressBar},
    {"RadioButton",    &buildRadioButton},
    {"ScrollViewer",   &buildScrollViewer},
    {"Separator",      &failMisplacedMenuChild},
    {"Slider",         &buildSlider},
    {"StackPanel",     &buildStackPanel},
    {"TabControl",     &buildTabControl},
    {"TabItem",        &failMisplacedTabItem},
    {"TabStrip",       &buildTabStrip},
    {"TextBox",        &buildTextBox},
    {"TimeChart",      &buildTimeChart},
    {"TitleBar",       &failMisplacedTitleBar},
    {"TitleBarAfter",  &failMisplacedTitleBarPart},
    {"TitleBarEnd",    &failMisplacedTitleBarPart},
    {"TreeView",       &buildTreeView},
    {"TreeViewItem",   &failMisplacedTreeViewItem},
};

constexpr bool isSortedBuilders() {
    for (size_t i = 1; i < std::size(kWidgetBuilders); ++i) {
        if (!(kWidgetBuilders[i - 1].tag < kWidgetBuilders[i].tag)) return false;
    }
    return true;
}
static_assert(isSortedBuilders(), "kWidgetBuilders must be sorted by tag");

std::unique_ptr<Widget> buildWidget(const MarkupNode& node, BuildContext& build) {
    const auto it = std::lower_bound(std::begin(kWidgetBuilders), std::end(kWidgetBuilders), std::string_view(node.tag),
                                     [](const WidgetBuilderEntry& entry, std::string_view tag) { return entry.tag < tag; });
    if (it != std::end(kWidgetBuilders) && it->tag == node.tag) {
        return it->build(node, build);
    }
    if (const std::optional<CustomElement> custom = customElement(node.tag)) {
        checkAttributesIn(node, custom->attributes, true);
        if (custom->content == ElementContent::None) checkNoContent(node);
        std::unique_ptr<Widget> widget = custom->create(ElementAttributes(node));
        if (!widget) fail(node, "the function registered for " + element(node) + " returned no widget");
        return finishWidget(std::move(widget), node, build);
    }
    fail(node, "unknown element " + element(node));
}

// A menu's items come one per child element (<MenuItem> or <Separator>), in order
void checkOneCheckedPerGroup(const MarkupNode& node, const std::vector<std::unique_ptr<MenuItem>>& items) {
    for (size_t i = 0; i < items.size(); ++i) {
        const MenuItem& item = *items[i];
        if (item.group.empty() || !item.isChecked()) continue;
        for (size_t j = 0; j < i; ++j) {
            if (items[j]->isChecked() && items[j]->group == item.group) {
                fail(node.children[i], "only one <MenuItem> of group '" + item.group + "' in a menu can be checked");
            }
        }
    }
}

std::unique_ptr<MenuBar> buildMenu(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"id", "bottomline", "menusvisible", "visible"}, false);
    auto bar = std::make_unique<MenuBar>();
    registerId(*bar, node, build.doc);
    bar->setBottomLine(Attributes(node).flag("bottomline", false));
    bar->setVisible(Attributes(node).flag("visible", true));
    bar->setMenusVisible(Attributes(node).flag("menusvisible", true));
    // Its menus, and one widget element for the rest of the row
    for (const auto& child : node.children) {
        if (child.tag == "MenuItem") {
            bar->addMenu(buildMenuItem(child, build, true));
        } else if (child.tag == "Separator" || isContextMenu(child)) {
            fail(child, "<Menu> can contain only <MenuItem>s and one widget element, found " + element(child));
        } else {
            if (bar->trailing()) fail(child, "a <Menu> can have only one element other than <MenuItem>s");
            bar->setTrailing(buildWidget(child, build));
        }
    }
    return bar;
}

// The title bar's widgets: one element for the title's place, one in a
// <TitleBarAfter> for the place after it, and one in a <TitleBarEnd> for the
// place before the caption buttons
void buildTitleBar(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {}, false);
    if (!build.doc.customChrome) fail(node, "a <Window> with chrome=\"system\" can't have a <TitleBar>");
    for (const auto& child : node.children) {
        if (isContextMenu(child)) fail(child, "<TitleBar> can't have a <ContextMenu>: a right-click opens the system menu");
        if (child.tag == "TitleBarAfter" || child.tag == "TitleBarEnd") {
            auto& place = child.tag == "TitleBarEnd" ? build.doc.titleBarEndWidget : build.doc.titleBarAfterWidget;
            if (place) fail(child, "a <TitleBar> can have only one " + element(child));
            checkAttributes(child, {}, false);
            if (child.children.size() != 1) fail(child, element(child) + " must contain one element");
            place = buildWidget(child.children[0], build);
        } else {
            if (build.doc.titleBarWidget) {
                fail(child, "a <TitleBar> can have only one element other than <TitleBarAfter> and <TitleBarEnd>");
            }
            build.doc.titleBarWidget = buildWidget(child, build);
        }
    }
}

std::unique_ptr<ContextMenu> buildContextMenu(const MarkupNode& node, BuildContext& build) {
    checkAttributes(node, {"id"}, false);
    auto menu = std::make_unique<ContextMenu>();
    registerId(*menu, node, build.doc);
    for (const auto& child : node.children) {
        if (child.tag == "MenuItem") {
            menu->addItem(buildMenuItem(child, build, false));
        } else if (child.tag == "Separator") {
            checkAttributes(child, {}, false);
            checkNoChildren(child);
            menu->addItem(MenuItem::separator());
        } else {
            fail(child, "a " + element(node) + " can contain only <MenuItem>s and <Separator>s, found " + element(child));
        }
    }
    checkOneCheckedPerGroup(node, menu->items());
    return menu;
}

std::unique_ptr<MenuItem> buildMenuItem(const MarkupNode& node, BuildContext& build, bool topLevel) {
    checkAttributes(node, {"id", "header", "shortcut", "enabled", "checkable", "checked", "group", "bold", "icon",
                           "monochrome"},
                    false);
    const Attributes attrs(node);
    auto item = std::make_unique<MenuItem>(attrs.text("header"));
    item->setEnabled(attrs.flag("enabled", true));
    item->setBold(attrs.flag("bold", false));

    item->group = attrs.text("group");
    if (topLevel && !item->group.empty()) {
        fail(node, "a top-level <MenuItem> can't be in a group, only the items inside a menu");
    }
    for (const char* name : {"icon", "monochrome"}) {
        if (topLevel && attrs.has(name)) {
            fail(node, std::string("a top-level <MenuItem> can't have '") + name + "', only the items inside a menu");
        }
    }
    if (const std::string icon = attrs.text("icon"); !icon.empty()) item->setIcon(iconAt(node, icon));
    item->setIconMonochrome(attrs.flag("monochrome", false));
    item->setChecked(attrs.flag("checked", false)); // Not in its menu yet: leaves the others alone
    item->checkable = attrs.flag("checkable", item->isChecked());

    // From code, a shortcut that doesn't parse is still shown; in markup it is a mistake
    const std::string shortcut = attrs.text("shortcut");
    if (!shortcut.empty() && !parseShortcut(shortcut).valid()) {
        attrs.invalid("shortcut", shortcut, "modifiers 'Ctrl', 'Shift' and 'Alt' and a key, such as 'Ctrl+S' or 'F5'");
    }
    item->setShortcut(shortcut);
    registerId(*item, node, build.doc);

    // Items inside a menu with items of their own open them as a submenu,
    // which takes the place of a command: nothing to check, no shortcut
    if (!topLevel && !node.children.empty()) {
        for (const char* name : {"shortcut", "checkable", "checked", "group"}) {
            if (attrs.has(name)) {
                fail(node, std::string("a <MenuItem> with a submenu can't have '") + name + "': choosing it opens the submenu");
            }
        }
    }
    for (const auto& child : node.children) {
        if (child.tag == "MenuItem") {
            item->addItem(buildMenuItem(child, build, false));
        } else if (child.tag == "Separator") {
            checkAttributes(child, {}, false);
            checkNoChildren(child);
            item->addItem(MenuItem::separator());
        } else {
            fail(child, "a menu can contain only <MenuItem>s and <Separator>s, found " + element(child));
        }
    }
    checkOneCheckedPerGroup(node, item->items());
    return item;
}

} // namespace

bool ElementAttributes::has(const std::string& name) const { return Attributes(node_).has(name); }

std::string ElementAttributes::text(const std::string& name, const std::string& def) const {
    return Attributes(node_).text(name, def);
}

bool ElementAttributes::flag(const std::string& name, bool def) const { return Attributes(node_).flag(name.c_str(), def); }

int ElementAttributes::number(const std::string& name, int def, int min, int max) const {
    return Attributes(node_).number(name.c_str(), def, min, max);
}

double ElementAttributes::decimal(const std::string& name, double def, double min, double max) const {
    return Attributes(node_).decimal(name.c_str(), def, min, max);
}

int ElementAttributes::size(const std::string& name, int def) const { return Attributes(node_).size(name.c_str(), def); }

Thickness ElementAttributes::thickness(const std::string& name, Thickness def) const {
    return Attributes(node_).thickness(name.c_str(), def);
}

std::optional<SDL_Color> ElementAttributes::color(const std::string& name) const {
    return Attributes(node_).color(name.c_str());
}

std::string ElementAttributes::keyword(const std::string& name, const std::string& def,
                                       std::initializer_list<std::string_view> options) const {
    const std::string* found = node_.findAttr(name);
    if (!found) return def;
    const std::string_view trimmed = trim(*found);
    for (std::string_view option : options) {
        if (equalsIgnoreCase(trimmed, option)) return std::string(option);
    }
    // "'a', 'b' or 'c'"
    std::string expected;
    for (auto option = options.begin(); option != options.end(); ++option) {
        if (option != options.begin()) expected += option + 1 == options.end() ? " or " : ", ";
        expected += "'" + std::string(*option) + "'";
    }
    invalid(name, expected.empty() ? "no value" : expected);
}

void ElementAttributes::invalid(const std::string& name, const std::string& expected) const {
    Attributes(node_).invalid(name.c_str(), node_.attr(name), expected);
}

void UIFactory::registerElement(std::string name, std::function<std::unique_ptr<Widget>()> create,
                                ElementContent content) {
    if (!create) throw std::invalid_argument("registerElement: no function to create a <" + name + ">");
    registerElement(std::move(name), {}, [create = std::move(create)](const ElementAttributes&) { return create(); },
                    content);
}

void UIFactory::registerElement(std::string name, std::vector<std::string> attributes,
                                std::function<std::unique_ptr<Widget>(const ElementAttributes&)> create,
                                ElementContent content) {
    const auto nameChar = [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; };
    if (name.empty() || !std::all_of(name.begin(), name.end(), nameChar)) {
        throw std::invalid_argument("registerElement: '" + name +
                                    "' isn't an element name: use letters, digits, '_' and '-'");
    }
    if (std::find(std::begin(kBuiltInElements), std::end(kBuiltInElements), name) != std::end(kBuiltInElements)) {
        throw std::invalid_argument("registerElement: <" + name + "> is a built-in element");
    }
    if (!create) throw std::invalid_argument("registerElement: no function to create a <" + name + ">");

    CustomElements& registry = customElements();
    const RegistryLock lock(registry);
    if (registry.elements.count(name)) throw std::invalid_argument("registerElement: <" + name + "> is already registered");
    registry.elements.emplace(std::move(name), CustomElement{std::move(attributes), std::move(create), content});
}

bool UIFactory::unregisterElement(const std::string& name) {
    CustomElements& registry = customElements();
    const RegistryLock lock(registry);
    return registry.elements.erase(name) != 0;
}

UIDocument UIFactory::loadFromMarkup(std::string_view markup) {
    UIDocument doc;
    MarkupNode rootNode = MarkupParser::parse(markup);
    if (rootNode.tag != "Window") fail(rootNode, "the root element must be <Window>, found " + element(rootNode));
    checkAttributes(rootNode,
                    {"title", "width", "height", "bg", "chrome", "resizable", "alwaysontop", "icon", "smallicon",
                     "renderer"},
                    false);

    const Attributes attrs(rootNode);
    doc.title        = attrs.text("title", doc.title);
    doc.width        = attrs.size("width", doc.width);
    doc.height       = attrs.size("height", doc.height);
    doc.bgColor      = attrs.color("bg");
    doc.customChrome = attrs.keyword("chrome", true, {{"custom", true}, {"system", false}}, "'custom' or 'system'");
    doc.resizable    = attrs.flag("resizable", true);
    doc.alwaysOnTop  = attrs.flag("alwaysontop", false);
    doc.icon         = windowIcon(rootNode, attrs);
    doc.renderer     = attrs.keyword("renderer", RenderBackend::Default,
                                     {{"software", RenderBackend::Software}, {"hardware", RenderBackend::Hardware}},
                                     "'software' or 'hardware'");

    // An optional <TitleBar> and <Menu> plus one content element, in any order
    BuildContext build{doc, {}};
    bool titleBar = false;
    for (const auto& child : rootNode.children) {
        if (child.tag == "Menu") {
            if (doc.menu) fail(child, "a <Window> can have only one <Menu>");
            doc.menu = buildMenu(child, build);
        } else if (child.tag == "TitleBar") {
            if (std::exchange(titleBar, true)) fail(child, "a <Window> can have only one <TitleBar>");
            buildTitleBar(child, build);
        } else {
            if (doc.root) {
                fail(child, "a <Window> can have only one content element; put them in a panel such as <StackPanel>");
            }
            doc.root = buildWidget(child, build);
        }
    }
    bindStrips(build.pendingStrips, doc);
    return doc;
}

} // namespace velo
