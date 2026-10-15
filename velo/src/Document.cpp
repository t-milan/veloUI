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

void registerId(Widget& widget, const MarkupNode& node, UIDocument& doc) {
    widget.id = node.attr("id");
    if (!widget.id.empty()) {
        doc.idRegistry[widget.id] = &widget;
    }
}

// Attributes every element supports: size, margin, alignment, grid cell and tab stop
void applyCommonAttributes(Widget& widget, const MarkupNode& node) {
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

    if (rootNode.tag == "Window") {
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
                if (!doc.menu) doc.menu = buildMenu(child, doc);
            } else if (!doc.root) {
                doc.root = buildWidget(child, doc);
            }
        }
    }
    return doc;
}

std::unique_ptr<Widget> UIFactory::buildWidget(const MarkupNode& node, UIDocument& doc) {
    std::unique_ptr<Widget> widget;

    if (node.tag == "StackPanel") {
        auto panel         = std::make_unique<StackPanel>();
        panel->orientation = toLower(node.attr("orientation")) == "horizontal"
                                 ? StackPanel::Orientation::Horizontal
                                 : StackPanel::Orientation::Vertical;
        panel->padding     = parseInt(node.attr("padding"), 24);
        panel->spacing     = parseInt(node.attr("spacing"), 14);
        widget             = std::move(panel);
    } else if (node.tag == "Grid") {
        auto grid           = std::make_unique<Grid>();
        grid->rows          = parseGridLengths(node.attr("rows"));
        grid->columns       = parseGridLengths(node.attr("columns"));
        grid->padding       = parseInt(node.attr("padding"), 0);
        int spacing         = parseInt(node.attr("spacing"), 0);
        grid->rowSpacing    = parseInt(node.attr("rowspacing"), spacing);
        grid->columnSpacing = parseInt(node.attr("columnspacing"), spacing);
        widget              = std::move(grid);
    } else if (node.tag == "ScrollViewer") {
        auto viewer        = std::make_unique<ScrollViewer>();
        viewer->vertical   = parseScrollBar(node.attr("vscroll"), viewer->vertical);
        viewer->horizontal = parseScrollBar(node.attr("hscroll"), viewer->horizontal);
        widget             = std::move(viewer);
    } else if (node.tag == "Label") {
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
        auto button       = std::make_unique<Button>(node.attr("text"), 150, 38); // Default size; attributes override
        button->isDefault = parseBool(node.attr("default"), false);
        button->isCancel  = parseBool(node.attr("cancel"), false);
        widget            = std::move(button);
    } else if (node.tag == "TextBox") {
        auto box         = std::make_unique<TextBox>(node.attr("text"));
        box->placeholder = node.attr("placeholder");
        widget           = std::move(box);
    } else if (node.tag == "CheckBox") {
        auto box = std::make_unique<CheckBox>(node.attr("text"));
        box->setChecked(parseBool(node.attr("checked"), false));
        widget = std::move(box);
    } else if (node.tag == "RadioButton") {
        auto radio = std::make_unique<RadioButton>(node.attr("text"), node.attr("group"));
        radio->setChecked(parseBool(node.attr("checked"), false)); // Not in the tree yet: leaves the others alone
        widget = std::move(radio);
    } else if (node.tag == "ComboBox") {
        // Its children are the items, not widgets
        auto combo         = std::make_unique<ComboBox>();
        combo->placeholder = node.attr("placeholder");
        for (const auto& child : node.children) {
            if (child.tag == "Item") combo->addItem(child.attr("text"));
        }
        combo->setSelectedIndex(parseInt(node.attr("selectedindex"), -1));
        applyCommonAttributes(*combo, node);
        registerId(*combo, node, doc);
        return combo;
    } else if (node.tag == "TabControl") {
        // Its children are its tabs: other elements are left out
        auto tabs              = std::make_unique<TabControl>();
        const std::string side = toLower(node.attr("placement"));
        tabs->placement        = side == "bottom" ? TabControl::Placement::Bottom
                                 : side == "left" ? TabControl::Placement::Left
                                 : side == "right" ? TabControl::Placement::Right
                                                   : TabControl::Placement::Top;
        tabs->allowReorder     = parseBool(node.attr("allowreorder"), false);
        tabs->allowRename      = parseBool(node.attr("allowrename"), false);
        for (const auto& child : node.children) {
            if (child.tag == "TabItem") tabs->addChild(buildWidget(child, doc));
        }
        tabs->setSelectedIndex(parseInt(node.attr("selectedindex"), 0));
        applyCommonAttributes(*tabs, node);
        registerId(*tabs, node, doc);
        return tabs;
    } else if (node.tag == "TabItem") {
        widget = std::make_unique<TabItem>(node.attr("header"));
    } else {
        widget = std::make_unique<Widget>();
    }

    applyCommonAttributes(*widget, node);
    registerId(*widget, node, doc);

    for (const auto& childNode : node.children) {
        widget->addChild(buildWidget(childNode, doc));
    }
    return widget;
}

std::unique_ptr<MenuBar> UIFactory::buildMenu(const MarkupNode& node, UIDocument& doc) {
    auto bar = std::make_unique<MenuBar>();
    registerId(*bar, node, doc);
    for (const auto& child : node.children) {
        if (child.tag == "MenuItem") bar->addMenu(buildMenuItem(child, doc, true));
    }
    return bar;
}

std::unique_ptr<MenuItem> UIFactory::buildMenuItem(const MarkupNode& node, UIDocument& doc, bool topLevel) {
    auto item       = std::make_unique<MenuItem>(node.attr("header"));
    item->enabled   = parseBool(node.attr("enabled"), true);
    item->checked   = parseBool(node.attr("checked"), false);
    item->checkable = parseBool(node.attr("checkable"), item->checked);
    item->setShortcut(node.attr("shortcut"));
    registerId(*item, node, doc);

    // Top-level menus hold commands and separators; deeper nesting is not supported
    if (topLevel) {
        for (const auto& child : node.children) {
            if (child.tag == "MenuItem") {
                item->addItem(buildMenuItem(child, doc, false));
            } else if (child.tag == "Separator") {
                item->addItem(MenuItem::separator());
            }
        }
    }
    return item;
}

} // namespace velo
