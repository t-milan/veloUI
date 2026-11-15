#include "velo/Document.h"

#include "velo/Border.h"
#include "velo/BreadcrumbBar.h"
#include "velo/ComboBox.h"
#include "velo/Grid.h"
#include "velo/GridSplitter.h"
#include "velo/IconButton.h"
#include "velo/Image.h"
#include "velo/ListView.h"
#include "velo/ScrollViewer.h"
#include "velo/Slider.h"
#include "velo/TabControl.h"
#include "velo/TextBox.h"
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

std::string toLower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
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

[[noreturn]] void fail(const MarkupNode& node, const std::string& message) {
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

    bool has(const char* name) const { return node_.attributes.count(name) != 0; }

    std::string text(const char* name, const std::string& def = "") const { return node_.attr(name, def); }

    bool flag(const char* name, bool def) const {
        return keyword(name, def, {{"true", true}, {"false", false}}, "'true' or 'false'");
    }

    // A whole number from min to max
    int number(const char* name, int def, int min = INT_MIN, int max = INT_MAX) const {
        const std::string* value = find(name);
        if (!value) return def;
        if (const auto n = toInt(*value); n && *n >= min && *n <= max) return *n;
        invalid(name, *value, wholeNumber(min, max));
    }

    // Pixels (0 or more), or "auto" for 0: sized to the content
    int size(const char* name, int def) const {
        const std::string* value = find(name);
        if (!value) return def;
        if (toLower(trim(*value)) == "auto") return 0;
        if (const auto n = toInt(*value); n && *n >= 0) return *n;
        invalid(name, *value, "a whole number, 0 or more, or 'auto'");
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
            const auto number  = toDecimal(std::string_view(*value).substr(pos, comma == std::string::npos ? comma : comma - pos));
            if (!number) invalid(name, *value, "numbers separated by commas, such as '25,50,100'");
            numbers.push_back(*number);
            if (comma == std::string::npos) return numbers;
            pos = comma + 1;
        }
    }

    Thickness thickness(const char* name, Thickness def) const {
        const std::string* value = find(name);
        if (!value) return def;
        if (const auto parsed = toThickness(*value)) return *parsed;
        invalid(name, *value, "one, two or four whole numbers separated by commas, such as '8', '8,4' or '8,4,8,0'");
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

    // One of options (lowercase), the first of each pair; expected lists them
    // for the error message, leaving out aliases
    template <typename T>
    T keyword(const char* name, T def, std::initializer_list<std::pair<std::string_view, T>> options,
              const char* expected) const {
        const std::string* value = find(name);
        if (!value) return def;
        const std::string lower = toLower(trim(*value));
        for (const auto& [option, result] : options) {
            if (option == lower) return result;
        }
        invalid(name, *value, expected);
    }

    [[noreturn]] void invalid(const char* name, const std::string& value, const std::string& expected) const {
        fail(node_, "invalid " + std::string(name) + "=\"" + value + "\" on " + element(node_) + ": expected " + expected);
    }

    static std::optional<SDL_Color> toColor(std::string_view value) {
        const SDL_Color unset  = {0, 0, 0, 0};
        const SDL_Color parsed = parseHexColor(trim(value), unset);
        if (!parsed.a) return std::nullopt;
        return parsed;
    }

private:
    const std::string* find(const char* name) const {
        auto it = node_.attributes.find(name);
        return it != node_.attributes.end() ? &it->second : nullptr;
    }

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

Align horizontalAlign(const Attributes& attrs, Align def) {
    return attrs.keyword("halign", def,
                         {{"left", Align::Start}, {"center", Align::Center}, {"centre", Align::Center},
                          {"right", Align::End}, {"stretch", Align::Stretch}},
                         "'left', 'center', 'right' or 'stretch'");
}

Align verticalAlign(const Attributes& attrs, Align def) {
    return attrs.keyword("valign", def,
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
    const std::string value = toLower(trim(attrs.text(name, "none")));
    if (value == "none") return Border::Paint::none();
    if (value == "card") return Border::Paint::card();
    if (const auto fixed = Attributes::toColor(value)) return Border::Paint::fixed(*fixed);
    attrs.invalid(name, attrs.text(name), "'none', 'card' or a color as #RRGGBB");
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
    if (toLower(path.substr(0, kResource.size())) != kResource) {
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
constexpr std::string_view kCommonAttributes[] = {
    "id", "width", "height", "minwidth", "minheight", "margin", "halign",
    "valign", "row", "column", "rowspan", "columnspan", "tabstop", "enabled", "visible", "tooltip",
};

// Throws for an attribute of node that is neither in allowed nor, for a
// widget element, a common attribute
template <typename Names>
void checkAttributesIn(const MarkupNode& node, const Names& allowed, bool widget) {
    auto known = [&](std::string_view name) {
        return std::find(allowed.begin(), allowed.end(), name) != allowed.end() ||
               (widget && std::find(std::begin(kCommonAttributes), std::end(kCommonAttributes), name) !=
                              std::end(kCommonAttributes));
    };
    std::vector<std::string> unknown;
    for (const auto& [name, value] : node.attributes) {
        if (!known(name)) unknown.push_back(name);
    }
    if (unknown.empty()) return;

    std::sort(unknown.begin(), unknown.end()); // Report the same one every time
    std::string message = "unknown attribute '" + unknown[0] + "' on " + element(node);
    const std::string lower = toLower(unknown[0]);
    if (lower != unknown[0] && known(lower)) message += " (attribute names are lowercase: '" + lower + "')";
    fail(node, message);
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

// Every element UIFactory builds itself; keep in step with buildWidget() and
// the elements that only go inside others
constexpr std::string_view kBuiltInElements[] = {
    "Window", "Menu", "MenuItem", "Separator", "ContextMenu", "DropdownMenu", "StackPanel", "Grid", "GridSplitter",
    "Border", "ScrollViewer", "Label", "Button", "IconButton", "Slider", "TextBox", "CheckBox", "RadioButton",
    "ComboBox", "Item", "TabControl", "TabItem", "TabStrip", "TreeView", "TreeViewItem", "ListView",
    "ListViewColumn", "BreadcrumbBar", "Crumb",
};

void checkNoChildren(const MarkupNode& node) {
    if (!node.children.empty()) {
        fail(node.children[0], element(node) + " can't contain elements, found " + element(node.children[0]));
    }
}

// A widget element's <ContextMenu> isn't one of its children
bool isContextMenu(const MarkupNode& node) { return node.tag == "ContextMenu"; }

bool isDropdownMenu(const MarkupNode& node) { return node.tag == "DropdownMenu"; }

void failMisplacedDropdown(const MarkupNode& node) {
    fail(node, "<DropdownMenu> must be inside an <IconButton>");
}

// For widget elements without children, which may still have a <ContextMenu>
void checkNoContent(const MarkupNode& node) {
    for (const auto& child : node.children) {
        if (isDropdownMenu(child)) failMisplacedDropdown(child);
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
thread_local std::vector<PendingStrip>* pendingStrips = nullptr;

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
    widget.id = node.attr("id");
    if (!widget.id.empty() && !doc.idRegistry.emplace(widget.id, &widget).second) {
        fail(node, "id '" + widget.id + "' is used more than once");
    }
}

// Attributes every element supports: size, margin, alignment, grid cell, tab
// stop, enabled, visible and tooltip
void applyCommonAttributes(Widget& widget, const MarkupNode& node) {
    const Attributes attrs(node);
    widget.setEnabled(attrs.flag("enabled", widget.isEnabled()));
    widget.setVisible(attrs.flag("visible", widget.isVisible()));
    widget.tabStop = attrs.flag("tabstop", widget.tabStop);
    widget.setToolTip(attrs.text("tooltip", widget.toolTip()));
    widget.setWidth(attrs.size("width", widget.width()));
    widget.setHeight(attrs.size("height", widget.height()));
    widget.setMinWidth(attrs.number("minwidth", widget.minWidth(), 0));
    widget.setMinHeight(attrs.number("minheight", widget.minHeight(), 0));
    widget.setMargin(attrs.thickness("margin", widget.margin()));
    widget.setHAlign(horizontalAlign(attrs, widget.hAlign()));
    widget.setVAlign(verticalAlign(attrs, widget.vAlign()));

    GridCell cell   = widget.cell(); // A custom element's widget may come with one
    cell.row        = attrs.number("row", cell.row, 0);
    cell.column     = attrs.number("column", cell.column, 0);
    cell.rowSpan    = attrs.number("rowspan", cell.rowSpan, 1);
    cell.columnSpan = attrs.number("columnspan", cell.columnSpan, 1);
    widget.setCell(cell);
}

} // namespace

bool ElementAttributes::has(const std::string& name) const { return Attributes(node_).has(name.c_str()); }

std::string ElementAttributes::text(const std::string& name, const std::string& def) const {
    return Attributes(node_).text(name.c_str(), def);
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
    const auto it = node_.attributes.find(name);
    if (it == node_.attributes.end()) return def;
    const std::string lower = toLower(trim(it->second));
    for (std::string_view option : options) {
        if (option == lower) return std::string(option);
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
    checkAttributes(rootNode, {"title", "width", "height", "bg", "chrome", "resizable", "icon", "smallicon", "renderer"},
                    false);

    const Attributes attrs(rootNode);
    doc.title        = attrs.text("title", doc.title);
    doc.width        = attrs.size("width", doc.width);
    doc.height       = attrs.size("height", doc.height);
    doc.bgColor      = attrs.color("bg");
    doc.customChrome = attrs.keyword("chrome", true, {{"custom", true}, {"system", false}}, "'custom' or 'system'");
    doc.resizable    = attrs.flag("resizable", true);
    doc.icon         = windowIcon(rootNode, attrs);
    doc.renderer     = attrs.keyword("renderer", RenderBackend::Default,
                                     {{"software", RenderBackend::Software}, {"hardware", RenderBackend::Hardware}},
                                     "'software' or 'hardware'");

    // An optional <Menu> plus one content element, in either order
    std::vector<PendingStrip> strips;
    struct Collect { // Strips are collected while building, also if building throws
        std::vector<PendingStrip>* previous;
        explicit Collect(std::vector<PendingStrip>& into) : previous(std::exchange(pendingStrips, &into)) {}
        ~Collect() { pendingStrips = previous; }
    } collect(strips);
    for (const auto& child : rootNode.children) {
        if (child.tag == "Menu") {
            if (doc.menu) fail(child, "a <Window> can have only one <Menu>");
            doc.menu = buildMenu(child, doc);
        } else {
            if (doc.root) {
                fail(child, "a <Window> can have only one content element; put them in a panel such as <StackPanel>");
            }
            doc.root = buildWidget(child, doc);
        }
    }
    bindStrips(strips, doc);
    return doc;
}

std::unique_ptr<Widget> UIFactory::buildWidget(const MarkupNode& node, UIDocument& doc) {
    std::unique_ptr<Widget> widget;
    const Attributes attrs(node);

    if (node.tag == "StackPanel") {
        checkAttributes(node, {"orientation", "padding", "spacing"});
        using Orientation = StackPanel::Orientation;
        auto panel        = std::make_unique<StackPanel>();
        panel->setOrientation(attrs.keyword("orientation", Orientation::Vertical,
                                            {{"vertical", Orientation::Vertical}, {"horizontal", Orientation::Horizontal}},
                                            "'vertical' or 'horizontal'"));
        panel->setPadding(attrs.number("padding", 24, 0));
        panel->setSpacing(attrs.number("spacing", 14, 0));
        widget = std::move(panel);
    } else if (node.tag == "Grid") {
        checkAttributes(node, {"rows", "columns", "padding", "spacing", "rowspacing", "columnspacing"});
        auto grid = std::make_unique<Grid>();
        grid->setRows(attrs.tracks("rows"));
        grid->setColumns(attrs.tracks("columns"));
        grid->setPadding(attrs.number("padding", 0, 0));
        const int spacing = attrs.number("spacing", 0, 0);
        grid->setRowSpacing(attrs.number("rowspacing", spacing, 0));
        grid->setColumnSpacing(attrs.number("columnspacing", spacing, 0));
        widget = std::move(grid);
    } else if (node.tag == "Border") {
        checkAttributes(node, {"background", "borderbrush", "borderthickness", "cornerradius", "padding"});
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
        widget = std::move(border);
    } else if (node.tag == "GridSplitter") {
        checkAttributes(node, {"resizedirection", "minsize", "maxsize"});
        checkNoContent(node);
        using Direction = GridSplitter::ResizeDirection;
        auto splitter   = std::make_unique<GridSplitter>();
        splitter->setResizeDirection(attrs.keyword("resizedirection", Direction::Columns,
                                                   {{"columns", Direction::Columns}, {"rows", Direction::Rows}},
                                                   "'columns' or 'rows'"));
        const int minSize = attrs.number("minsize", 0, 0);
        splitter->setMinSize(minSize);
        splitter->setMaxSize(attrs.number("maxsize", 0, 0));
        if (splitter->maxSize() > 0 && splitter->maxSize() < minSize) {
            attrs.invalid("maxsize", attrs.text("maxsize"), "0 (no limit) or at least minsize (" + std::to_string(minSize) + ")");
        }
        widget = std::move(splitter);
    } else if (node.tag == "ScrollViewer") {
        checkAttributes(node, {"vscroll", "hscroll", "scrollstep", "smoothscroll", "smoothscrolltime"});
        auto viewer = std::make_unique<ScrollViewer>();
        viewer->setVerticalScrollBar(scrollBar(attrs, "vscroll", viewer->verticalScrollBar()));
        viewer->setHorizontalScrollBar(scrollBar(attrs, "hscroll", viewer->horizontalScrollBar()));
        viewer->setScrollStep(attrs.number("scrollstep", ScrollViewer::kDefaultStep, ScrollViewer::kMinStep, ScrollViewer::kMaxStep));
        viewer->setSmoothScrolling(attrs.flag("smoothscroll", false));
        viewer->setSmoothScrollTime(attrs.number("smoothscrolltime", ScrollViewer::kDefaultSmoothScrollTime,
                                                 ScrollViewer::kMinSmoothScrollTime, ScrollViewer::kMaxSmoothScrollTime));
        widget = std::move(viewer);
    } else if (node.tag == "Label") {
        checkAttributes(node, {"text", "color", "style", "wrap"});
        checkNoContent(node);
        // "primary" (default) or "secondary" follow the theme; #RRGGBB is fixed
        const std::string text  = attrs.text("text");
        const std::string color = toLower(trim(attrs.text("color", "primary")));
        std::unique_ptr<Label> label;
        if (color == "primary" || color == "secondary") {
            label = std::make_unique<Label>(text, color == "secondary" ? Label::Tone::Secondary : Label::Tone::Primary);
        } else if (const auto fixed = Attributes::toColor(color)) {
            label = std::make_unique<Label>(text, *fixed);
        } else {
            attrs.invalid("color", attrs.text("color"), "'primary', 'secondary' or a color as #RRGGBB");
        }
        label->setTextStyle(attrs.keyword("style", TextStyle::Body,
                                          {{"caption", TextStyle::Caption},
                                           {"captionstrong", TextStyle::CaptionStrong},
                                           {"body", TextStyle::Body},
                                           {"bodystrong", TextStyle::BodyStrong},
                                           {"subtitle", TextStyle::Subtitle},
                                           {"title", TextStyle::Title}},
                                          "'caption', 'captionstrong', 'body', 'bodystrong', 'subtitle' or 'title'"));
        label->setWrap(attrs.flag("wrap", false));
        widget = std::move(label);
    } else if (node.tag == "Button") {
        checkAttributes(node, {"text", "default", "cancel"});
        checkNoContent(node);
        auto button = std::make_unique<Button>(attrs.text("text"), 150, 38); // Default size; attributes override
        button->setDefault(attrs.flag("default", false));
        button->setCancel(attrs.flag("cancel", false));
        widget = std::move(button);
    } else if (node.tag == "IconButton") {
        checkAttributes(node, {"icon", "iconsize", "monochrome", "checkable", "checked", "group"});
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
        auto button = std::make_unique<IconButton>(path.empty() ? nullptr : iconAt(node, path));
        button->setIconSize(attrs.number("iconsize", IconButton::kIconSize, 1));
        button->setMonochrome(attrs.flag("monochrome", false));
        button->checkable = attrs.flag("checkable", false);
        button->group     = attrs.text("group");
        button->setChecked(attrs.flag("checked", false)); // Not in the tree yet: leaves the others alone
        if (dropdown) button->setDropdownMenu(buildContextMenu(*dropdown, doc));
        widget = std::move(button);
    } else if (node.tag == "Slider") {
        checkAttributes(node, {"orientation", "minimum", "maximum", "value", "step", "pagestep", "tickfrequency",
                               "ticks"});
        checkNoContent(node);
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
        slider->setTickFrequency(attrs.decimal("tickfrequency", 0, 0));
        slider->setTicks(attrs.decimals("ticks"));
        widget = std::move(slider);
    } else if (node.tag == "TextBox") {
        checkAttributes(node, {"text", "placeholder"});
        checkNoContent(node);
        auto box = std::make_unique<TextBox>(attrs.text("text"));
        box->setPlaceholder(attrs.text("placeholder"));
        widget = std::move(box);
    } else if (node.tag == "CheckBox") {
        checkAttributes(node, {"text", "checked"});
        checkNoContent(node);
        auto box = std::make_unique<CheckBox>(attrs.text("text"));
        box->setChecked(attrs.flag("checked", false));
        widget = std::move(box);
    } else if (node.tag == "RadioButton") {
        checkAttributes(node, {"text", "checked", "group"});
        checkNoContent(node);
        auto radio = std::make_unique<RadioButton>(attrs.text("text"), attrs.text("group"));
        radio->setChecked(attrs.flag("checked", false)); // Not in the tree yet: leaves the others alone
        widget = std::move(radio);
    } else if (node.tag == "ComboBox") {
        // Its children are the items, not widgets
        checkAttributes(node, {"placeholder", "selectedindex"});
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
        applyCommonAttributes(*combo, node);
        registerId(*combo, node, doc);
        addContextMenu(*combo, node, doc);
        return combo;
    } else if (node.tag == "TabControl") {
        // Its children are its tabs
        checkAttributes(node, {"placement", "tabstyle", "compact", "selectedindex", "allowreorder", "allowrename",
                               "allowtearoff", "draggroup", "closebuttons", "strip", "maxtabwidth"});
        using Placement = TabControl::Placement;
        auto tabs       = std::make_unique<TabControl>();
        tabs->setPlacement(attrs.keyword("placement", Placement::Top,
                                         {{"top", Placement::Top}, {"bottom", Placement::Bottom},
                                          {"left", Placement::Left}, {"right", Placement::Right}},
                                         "'top', 'bottom', 'left' or 'right'"));
        using TabStyle = TabControl::TabStyle;
        tabs->setTabStyle(attrs.keyword("tabstyle", TabStyle::Folder,
                                        {{"folder", TabStyle::Folder}, {"selector", TabStyle::Selector}},
                                        "'folder' or 'selector'"));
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
        for (const auto& child : node.children) {
            if (isContextMenu(child)) continue;
            if (child.tag != "TabItem") fail(child, "<TabControl> can contain only <TabItem>s, found " + element(child));
            tabs->addChild(buildTabItem(child, doc));
        }
        tabs->setSelectedIndex(attrs.number("selectedindex", 0, 0, std::max(tabs->tabCount() - 1, 0)));
        applyCommonAttributes(*tabs, node);
        registerId(*tabs, node, doc);
        addContextMenu(*tabs, node, doc);
        return tabs;
    } else if (node.tag == "TabStrip") {
        // Bound once the whole document is built
        checkAttributes(node, {"for", "openontoline"});
        checkNoContent(node);
        const std::string target = attrs.text("for");
        if (target.empty()) fail(node, "<TabStrip> needs for=\"...\", the id of its <TabControl>");
        auto strip = std::make_unique<TabStrip>();
        strip->setOpenOntoLine(attrs.flag("openontoline", true));
        if (pendingStrips) pendingStrips->push_back({strip.get(), target, &node});
        widget = std::move(strip);
    } else if (node.tag == "TreeView") {
        // Its children are its top-level items
        checkAttributes(node, {"monochromeicons", "compact"});
        auto tree = std::make_unique<TreeView>();
        tree->setMonochromeIcons(attrs.flag("monochromeicons", false));
        tree->setCompact(attrs.flag("compact", false));
        TreeViewItem* selected = nullptr;
        for (const auto& child : node.children) {
            if (isContextMenu(child)) continue;
            if (child.tag != "TreeViewItem") {
                fail(child, "<TreeView> can contain only <TreeViewItem>s, found " + element(child));
            }
            tree->addItem(buildTreeItem(child, doc, selected));
        }
        tree->setSelectedItem(selected);
        applyCommonAttributes(*tree, node);
        registerId(*tree, node, doc);
        addContextMenu(*tree, node, doc);
        return tree;
    } else if (node.tag == "ListView") {
        // Its children are its columns, not widgets
        checkAttributes(node, {"compact", "singleselect", "vscroll", "hscroll", "scrollstep", "smoothscroll",
                               "smoothscrolltime", "view", "iconsize", "tilecolumns", "rectfromunselected",
                               "detailsinset"});
        auto list = std::make_unique<ListView>();
        list->setCompact(attrs.flag("compact", false));
        list->setDetailsInset(attrs.number("detailsinset", 0, 0, ListView::kMaxDetailsInset));
        list->setViewMode(attrs.keyword("view", ListViewMode::Details,
                                        {{"details", ListViewMode::Details}, {"icons", ListViewMode::Icons},
                                         {"list", ListViewMode::List}, {"tiles", ListViewMode::Tiles}},
                                        "'details', 'icons', 'list' or 'tiles'"));
        list->setIconSize(attrs.number("iconsize", ListView::kDefaultIconSize, ListView::kMinIconSize, ListView::kMaxIconSize));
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
        list->setScrollStep(attrs.number("scrollstep", ScrollViewer::kDefaultStep, ScrollViewer::kMinStep, ScrollViewer::kMaxStep));
        list->setSmoothScrolling(attrs.flag("smoothscroll", false));
        list->setSmoothScrollTime(attrs.number("smoothscrolltime", ScrollViewer::kDefaultSmoothScrollTime,
                                               ScrollViewer::kMinSmoothScrollTime, ScrollViewer::kMaxSmoothScrollTime));
        for (const auto& child : node.children) {
            if (isContextMenu(child)) continue;
            if (child.tag != "ListViewColumn") {
                fail(child, "<ListView> can contain only <ListViewColumn>s and a <ContextMenu>, found " + element(child));
            }
            checkAttributes(child, {"header", "width", "minwidth", "align", "resizable", "visible"}, false);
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
            column.setVisible(columnAttrs.flag("visible", true));
        }
        list->setTileColumns(std::move(tiles)); // Of the columns now there
        applyCommonAttributes(*list, node);
        registerId(*list, node, doc);
        addContextMenu(*list, node, doc);
        return list;
    } else if (node.tag == "BreadcrumbBar") {
        // Its children are its crumbs, not widgets; code usually sets them
        checkAttributes(node, {"edittext", "monochromeicons"});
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
        applyCommonAttributes(*bar, node);
        registerId(*bar, node, doc);
        addContextMenu(*bar, node, doc);
        return bar;
    } else if (node.tag == "Crumb") {
        fail(node, "<Crumb> must be inside a <BreadcrumbBar>");
    } else if (node.tag == "ListViewColumn") {
        fail(node, "<ListViewColumn> must be inside a <ListView>");
    } else if (node.tag == "TabItem") {
        fail(node, "<TabItem> must be inside a <TabControl>");
    } else if (node.tag == "TreeViewItem") {
        fail(node, "<TreeViewItem> must be inside a <TreeView>");
    } else if (node.tag == "Item") {
        fail(node, "<Item> must be inside a <ComboBox>");
    } else if (node.tag == "MenuItem" || node.tag == "Separator") {
        fail(node, element(node) + " must be inside a <Menu>");
    } else if (node.tag == "Menu") {
        fail(node, "<Menu> must be a child of <Window>");
    } else if (isContextMenu(node)) {
        fail(node, "<ContextMenu> must be inside a widget element, such as <Button> or <StackPanel>");
    } else if (isDropdownMenu(node)) {
        failMisplacedDropdown(node);
    } else if (const std::optional<CustomElement> custom = customElement(node.tag)) {
        checkAttributesIn(node, custom->attributes, true);
        if (custom->content == ElementContent::None) checkNoContent(node);
        widget = custom->create(ElementAttributes(node));
        if (!widget) fail(node, "the function registered for " + element(node) + " returned no widget");
    } else {
        fail(node, "unknown element " + element(node));
    }

    applyCommonAttributes(*widget, node);
    registerId(*widget, node, doc);
    addContextMenu(*widget, node, doc);

    addContent(*widget, node, doc);
    return widget;
}

void UIFactory::addContent(Widget& widget, const MarkupNode& node, UIDocument& doc) {
    for (const auto& childNode : node.children) {
        if (isContextMenu(childNode) || (isDropdownMenu(childNode) && node.tag == "IconButton")) continue;
        widget.addChild(buildWidget(childNode, doc));
    }
}

std::unique_ptr<Widget> UIFactory::buildTabItem(const MarkupNode& node, UIDocument& doc) {
    checkAttributes(node, {"header", "closable"});
    if (node.attributes.count("visible")) fail(node, "<TabItem> can't be hidden: remove the tab instead");
    const Attributes attrs(node);
    auto tab = std::make_unique<TabItem>(attrs.text("header"));
    tab->setClosable(attrs.flag("closable", true));
    applyCommonAttributes(*tab, node);
    registerId(*tab, node, doc);
    addContextMenu(*tab, node, doc);
    addContent(*tab, node, doc);
    return tab;
}

std::unique_ptr<TreeViewItem> UIFactory::buildTreeItem(const MarkupNode& node, UIDocument& doc,
                                                       TreeViewItem*& selected) {
    // Only the common attributes that make sense for a row
    checkAttributes(node, {"id", "enabled", "tooltip", "text", "icon", "expanded", "selected", "hasunrealizedchildren",
                           "bold", "italic", "color"},
                    false);
    const Attributes attrs(node);
    auto item = std::make_unique<TreeViewItem>(attrs.text("text"));
    item->setEnabled(attrs.flag("enabled", true));
    item->setToolTip(attrs.text("tooltip"));
    item->setBold(attrs.flag("bold", false));
    item->setItalic(attrs.flag("italic", false));
    item->setTextColor(attrs.color("color"));
    const std::string icon = attrs.text("icon");
    if (!icon.empty()) item->setIcon(iconAt(node, icon));
    item->setExpanded(attrs.flag("expanded", false));
    item->setHasUnrealizedChildren(attrs.flag("hasunrealizedchildren", false));
    if (attrs.flag("selected", false)) {
        if (selected) fail(node, "only one <TreeViewItem> of a <TreeView> can be selected");
        selected = item.get();
    }
    registerId(*item, node, doc);
    addContextMenu(*item, node, doc);
    for (const auto& child : node.children) {
        if (isContextMenu(child)) continue;
        if (child.tag != "TreeViewItem") {
            fail(child, "<TreeViewItem> can contain only <TreeViewItem>s, found " + element(child));
        }
        item->addItem(buildTreeItem(child, doc, selected));
    }
    return item;
}

std::unique_ptr<MenuBar> UIFactory::buildMenu(const MarkupNode& node, UIDocument& doc) {
    checkAttributes(node, {"id", "bottomline", "menusvisible", "visible"}, false);
    auto bar = std::make_unique<MenuBar>();
    registerId(*bar, node, doc);
    bar->setBottomLine(Attributes(node).flag("bottomline", false));
    bar->setVisible(Attributes(node).flag("visible", true));
    bar->setMenusVisible(Attributes(node).flag("menusvisible", true));
    // Its menus, and one widget element for the rest of the row
    for (const auto& child : node.children) {
        if (child.tag == "MenuItem") {
            bar->addMenu(buildMenuItem(child, doc, true));
        } else if (child.tag == "Separator" || isContextMenu(child)) {
            fail(child, "<Menu> can contain only <MenuItem>s and one widget element, found " + element(child));
        } else {
            if (bar->trailing()) fail(child, "a <Menu> can have only one element other than <MenuItem>s");
            bar->setTrailing(buildWidget(child, doc));
        }
    }
    return bar;
}

void UIFactory::addContextMenu(Widget& widget, const MarkupNode& node, UIDocument& doc) {
    const MarkupNode* menuNode = nullptr;
    for (const auto& child : node.children) {
        if (!isContextMenu(child)) continue;
        if (menuNode) fail(child, element(node) + " can have only one <ContextMenu>");
        menuNode = &child;
    }
    if (menuNode) widget.setContextMenu(buildContextMenu(*menuNode, doc));
}

// A menu's items come one per child element (<MenuItem> or <Separator>), in order
static void checkOneCheckedPerGroup(const MarkupNode& node, const std::vector<std::unique_ptr<MenuItem>>& items) {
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

std::unique_ptr<ContextMenu> UIFactory::buildContextMenu(const MarkupNode& node, UIDocument& doc) {
    checkAttributes(node, {"id"}, false);
    auto menu = std::make_unique<ContextMenu>();
    registerId(*menu, node, doc);
    for (const auto& child : node.children) {
        if (child.tag == "MenuItem") {
            menu->addItem(buildMenuItem(child, doc, false));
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

std::unique_ptr<MenuItem> UIFactory::buildMenuItem(const MarkupNode& node, UIDocument& doc, bool topLevel) {
    checkAttributes(node, {"id", "header", "shortcut", "enabled", "checkable", "checked", "group", "bold", "icon",
                           "monochrome"},
                    false);
    const Attributes attrs(node);
    auto item       = std::make_unique<MenuItem>(attrs.text("header"));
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
    registerId(*item, node, doc);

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
            item->addItem(buildMenuItem(child, doc, false));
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

} // namespace velo
