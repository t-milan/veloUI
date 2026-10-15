#include "velo/Document.h"

#include "velo/ComboBox.h"
#include "velo/Grid.h"
#include "velo/ScrollViewer.h"
#include "velo/TabControl.h"
#include "velo/TextBox.h"
#include "velo/ToggleButton.h"
#include "velo/Widgets.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <initializer_list>
#include <iterator>
#include <string_view>
#include <vector>

namespace velo {

namespace {

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// "auto" means size to content (0); missing or unparseable keeps fallback
int parseSize(const std::string& value, int fallback) {
    return toLower(value) == "auto" ? 0 : parseInt(value, fallback);
}

// left/top/start, center/centre, right/bottom/end, stretch (case-insensitive)
Align parseAlign(const std::string& value, Align fallback) {
    const std::string v = toLower(value);
    if (v == "left" || v == "top" || v == "start") return Align::Start;
    if (v == "center" || v == "centre") return Align::Center;
    if (v == "right" || v == "bottom" || v == "end") return Align::End;
    if (v == "stretch") return Align::Stretch;
    return fallback;
}

// "8" on every side, "8,4" left and right, top and bottom, or "1,2,3,4" left,
// top, right, bottom; anything else keeps fallback
Thickness parseThickness(const std::string& value, Thickness fallback) {
    int parts[4];
    int count = 0;
    size_t pos = 0;
    while (count < 4) {
        const size_t comma = value.find(',', pos);
        std::string part   = value.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
        part.erase(0, part.find_first_not_of(" \t"));
        part.erase(part.find_last_not_of(" \t") + 1);
        int number = 0;
        const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), number);
        if (part.empty() || error != std::errc() || end != part.data() + part.size()) return fallback;
        parts[count++] = number;
        if (comma == std::string::npos) break;
        pos = comma + 1;
        if (count == 4) return fallback; // A fifth value
    }
    switch (count) {
    case 1:  return {parts[0], parts[0], parts[0], parts[0]};
    case 2:  return {parts[0], parts[1], parts[0], parts[1]};
    case 4:  return {parts[0], parts[1], parts[2], parts[3]};
    default: return fallback;
    }
}

// auto, visible, hidden or disabled (case-insensitive)
ScrollViewer::ScrollBar parseScrollBar(const std::string& value, ScrollViewer::ScrollBar fallback) {
    const std::string v = toLower(value);
    if (v == "auto") return ScrollViewer::ScrollBar::Auto;
    if (v == "visible") return ScrollViewer::ScrollBar::Visible;
    if (v == "hidden") return ScrollViewer::ScrollBar::Hidden;
    if (v == "disabled") return ScrollViewer::ScrollBar::Disabled;
    return fallback;
}

// "true"/"false" (case-insensitive); anything else keeps fallback
bool parseBool(const std::string& value, bool fallback) {
    const std::string v = toLower(value);
    if (v == "true") return true;
    if (v == "false") return false;
    return fallback;
}

[[noreturn]] void fail(const MarkupNode& node, const std::string& message) {
    throw MarkupError(node.line, node.column, message);
}

std::string element(const MarkupNode& node) { return "<" + node.tag + ">"; }

// Attributes every widget element supports: see registerId() and applyCommonAttributes()
constexpr std::string_view kCommonAttributes[] = {
    "id", "width", "height", "minwidth", "minheight", "margin", "halign",
    "valign", "row", "column", "rowspan", "columnspan", "tabstop", "enabled",
};

// Throws for an attribute of node that is neither in allowed nor, for a
// widget element, a common attribute
void checkAttributes(const MarkupNode& node, std::initializer_list<std::string_view> allowed, bool widget = true) {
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

void checkNoChildren(const MarkupNode& node) {
    if (!node.children.empty()) {
        fail(node.children[0], element(node) + " can't contain elements, found " + element(node.children[0]));
    }
}

void registerId(Widget& widget, const MarkupNode& node, UIDocument& doc) {
    widget.id = node.attr("id");
    if (!widget.id.empty() && !doc.idRegistry.emplace(widget.id, &widget).second) {
        fail(node, "id '" + widget.id + "' is used more than once");
    }
}

// Attributes every element supports: size, margin, alignment, grid cell, tab stop and enabled
void applyCommonAttributes(Widget& widget, const MarkupNode& node) {
    widget.setEnabled(parseBool(node.attr("enabled"), widget.isEnabled()));
    widget.tabStop   = parseBool(node.attr("tabstop"), widget.tabStop);
    widget.width     = parseSize(node.attr("width"), widget.width);
    widget.height    = parseSize(node.attr("height"), widget.height);
    widget.minWidth  = parseInt(node.attr("minwidth"), widget.minWidth);
    widget.minHeight = parseInt(node.attr("minheight"), widget.minHeight);
    widget.margin    = parseThickness(node.attr("margin"), widget.margin);
    widget.hAlign = parseAlign(node.attr("halign"), widget.hAlign);
    widget.vAlign = parseAlign(node.attr("valign"), widget.vAlign);

    widget.cell.row        = parseInt(node.attr("row"), 0);
    widget.cell.column     = parseInt(node.attr("column"), 0);
    widget.cell.rowSpan    = parseInt(node.attr("rowspan"), 1);
    widget.cell.columnSpan = parseInt(node.attr("columnspan"), 1);
}

} // namespace

UIDocument UIFactory::loadFromMarkup(std::string_view markup) {
    UIDocument doc;
    MarkupNode rootNode = MarkupParser::parse(markup);
    if (rootNode.tag != "Window") fail(rootNode, "the root element must be <Window>, found " + element(rootNode));
    checkAttributes(rootNode, {"title", "width", "height", "bg", "chrome", "resizable", "icon", "renderer"}, false);

    doc.title   = rootNode.attr("title", doc.title);
    doc.width   = parseSize(rootNode.attr("width"), doc.width);
    doc.height  = parseSize(rootNode.attr("height"), doc.height);
    const SDL_Color unset = {0, 0, 0, 0};
    const SDL_Color bg    = parseHexColor(rootNode.attr("bg"), unset);
    if (bg.a) doc.bgColor = bg;
    doc.customChrome = rootNode.attr("chrome", "custom") != "system";
    doc.resizable    = parseBool(rootNode.attr("resizable"), true);
    doc.iconPath     = rootNode.attr("icon");
    const std::string renderer = toLower(rootNode.attr("renderer"));
    doc.renderer = renderer == "hardware"   ? RenderBackend::Hardware
                   : renderer == "software" ? RenderBackend::Software
                                            : RenderBackend::Default;

    // An optional <Menu> plus one content element, in either order
    for (const auto& child : rootNode.children) {
        if (child.tag == "Menu") {
            if (doc.menu) fail(child, "a <Window> can have only one <Menu>");
            doc.menu = buildMenu(child, doc);
        } else {
            if (doc.root) {
                fail(child, "a <Window> can have only one content element; put them in a panel such as <StackPanel>");
            }
            if (child.tag == "TabItem") fail(child, "<TabItem> must be inside a <TabControl>");
            doc.root = buildWidget(child, doc);
        }
    }
    return doc;
}

std::unique_ptr<Widget> UIFactory::buildWidget(const MarkupNode& node, UIDocument& doc) {
    std::unique_ptr<Widget> widget;

    if (node.tag == "StackPanel") {
        checkAttributes(node, {"orientation", "padding", "spacing"});
        auto panel         = std::make_unique<StackPanel>();
        panel->orientation = toLower(node.attr("orientation")) == "horizontal"
                                 ? StackPanel::Orientation::Horizontal
                                 : StackPanel::Orientation::Vertical;
        panel->padding     = parseInt(node.attr("padding"), 24);
        panel->spacing     = parseInt(node.attr("spacing"), 14);
        widget             = std::move(panel);
    } else if (node.tag == "Grid") {
        checkAttributes(node, {"rows", "columns", "padding", "spacing", "rowspacing", "columnspacing"});
        auto grid           = std::make_unique<Grid>();
        grid->rows          = parseGridLengths(node.attr("rows"));
        grid->columns       = parseGridLengths(node.attr("columns"));
        grid->padding       = parseInt(node.attr("padding"), 0);
        int spacing         = parseInt(node.attr("spacing"), 0);
        grid->rowSpacing    = parseInt(node.attr("rowspacing"), spacing);
        grid->columnSpacing = parseInt(node.attr("columnspacing"), spacing);
        widget              = std::move(grid);
    } else if (node.tag == "ScrollViewer") {
        checkAttributes(node, {"vscroll", "hscroll"});
        auto viewer        = std::make_unique<ScrollViewer>();
        viewer->vertical   = parseScrollBar(node.attr("vscroll"), viewer->vertical);
        viewer->horizontal = parseScrollBar(node.attr("hscroll"), viewer->horizontal);
        widget             = std::move(viewer);
    } else if (node.tag == "Label") {
        checkAttributes(node, {"text", "color"});
        checkNoChildren(node);
        // "primary" (default) or "secondary" follow the theme; #RRGGBB is fixed
        const std::string color = node.attr("color");
        const SDL_Color fixed   = parseHexColor(color, {0, 0, 0, 0});
        if (fixed.a) {
            widget = std::make_unique<Label>(node.attr("text"), fixed);
        } else {
            const bool secondary = toLower(color) == "secondary";
            widget = std::make_unique<Label>(node.attr("text"),
                                             secondary ? Label::Tone::Secondary : Label::Tone::Primary);
        }
    } else if (node.tag == "Button") {
        checkAttributes(node, {"text", "default", "cancel"});
        checkNoChildren(node);
        auto button       = std::make_unique<Button>(node.attr("text"), 150, 38); // Default size; attributes override
        button->isDefault = parseBool(node.attr("default"), false);
        button->isCancel  = parseBool(node.attr("cancel"), false);
        widget            = std::move(button);
    } else if (node.tag == "TextBox") {
        checkAttributes(node, {"text", "placeholder"});
        checkNoChildren(node);
        auto box         = std::make_unique<TextBox>(node.attr("text"));
        box->placeholder = node.attr("placeholder");
        widget           = std::move(box);
    } else if (node.tag == "CheckBox") {
        checkAttributes(node, {"text", "checked"});
        checkNoChildren(node);
        auto box = std::make_unique<CheckBox>(node.attr("text"));
        box->setChecked(parseBool(node.attr("checked"), false));
        widget = std::move(box);
    } else if (node.tag == "RadioButton") {
        checkAttributes(node, {"text", "checked", "group"});
        checkNoChildren(node);
        auto radio = std::make_unique<RadioButton>(node.attr("text"), node.attr("group"));
        radio->setChecked(parseBool(node.attr("checked"), false)); // Not in the tree yet: leaves the others alone
        widget = std::move(radio);
    } else if (node.tag == "ComboBox") {
        // Its children are the items, not widgets
        checkAttributes(node, {"placeholder", "selectedindex"});
        auto combo         = std::make_unique<ComboBox>();
        combo->placeholder = node.attr("placeholder");
        for (const auto& child : node.children) {
            if (child.tag != "Item") fail(child, "<ComboBox> can contain only <Item>s, found " + element(child));
            checkAttributes(child, {"text"}, false);
            checkNoChildren(child);
            combo->addItem(child.attr("text"));
        }
        combo->setSelectedIndex(parseInt(node.attr("selectedindex"), -1));
        applyCommonAttributes(*combo, node);
        registerId(*combo, node, doc);
        return combo;
    } else if (node.tag == "TabControl") {
        // Its children are its tabs
        checkAttributes(node, {"placement", "selectedindex", "allowreorder", "allowrename"});
        auto tabs              = std::make_unique<TabControl>();
        const std::string side = toLower(node.attr("placement"));
        tabs->placement        = side == "bottom" ? TabControl::Placement::Bottom
                                 : side == "left" ? TabControl::Placement::Left
                                 : side == "right" ? TabControl::Placement::Right
                                                   : TabControl::Placement::Top;
        tabs->allowReorder     = parseBool(node.attr("allowreorder"), false);
        tabs->allowRename      = parseBool(node.attr("allowrename"), false);
        for (const auto& child : node.children) {
            if (child.tag != "TabItem") fail(child, "<TabControl> can contain only <TabItem>s, found " + element(child));
            tabs->addChild(buildWidget(child, doc));
        }
        tabs->setSelectedIndex(parseInt(node.attr("selectedindex"), 0));
        applyCommonAttributes(*tabs, node);
        registerId(*tabs, node, doc);
        return tabs;
    } else if (node.tag == "TabItem") {
        checkAttributes(node, {"header"});
        widget = std::make_unique<TabItem>(node.attr("header"));
    } else if (node.tag == "Item") {
        fail(node, "<Item> must be inside a <ComboBox>");
    } else if (node.tag == "MenuItem" || node.tag == "Separator") {
        fail(node, element(node) + " must be inside a <Menu>");
    } else if (node.tag == "Menu") {
        fail(node, "<Menu> must be a child of <Window>");
    } else {
        fail(node, "unknown element " + element(node));
    }

    applyCommonAttributes(*widget, node);
    registerId(*widget, node, doc);

    for (const auto& childNode : node.children) {
        if (childNode.tag == "TabItem") fail(childNode, "<TabItem> must be inside a <TabControl>");
        widget->addChild(buildWidget(childNode, doc));
    }
    return widget;
}

std::unique_ptr<MenuBar> UIFactory::buildMenu(const MarkupNode& node, UIDocument& doc) {
    checkAttributes(node, {"id"}, false);
    auto bar = std::make_unique<MenuBar>();
    registerId(*bar, node, doc);
    for (const auto& child : node.children) {
        if (child.tag != "MenuItem") fail(child, "<Menu> can contain only <MenuItem>s, found " + element(child));
        bar->addMenu(buildMenuItem(child, doc, true));
    }
    return bar;
}

std::unique_ptr<MenuItem> UIFactory::buildMenuItem(const MarkupNode& node, UIDocument& doc, bool topLevel) {
    checkAttributes(node, {"id", "header", "shortcut", "enabled", "checkable", "checked"}, false);
    auto item       = std::make_unique<MenuItem>(node.attr("header"));
    item->setEnabled(parseBool(node.attr("enabled"), true));
    item->setChecked(parseBool(node.attr("checked"), false));
    item->checkable = parseBool(node.attr("checkable"), item->isChecked());
    item->setShortcut(node.attr("shortcut"));
    registerId(*item, node, doc);

    // Top-level menus hold commands and separators; deeper nesting is not supported
    if (!topLevel && !node.children.empty()) {
        fail(node.children[0], "menus can't nest: a <MenuItem> inside a menu can't contain elements");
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
    return item;
}

} // namespace velo
