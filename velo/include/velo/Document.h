#pragma once

#include "velo/Icon.h"
#include "velo/Markup.h"
#include "velo/Menu.h"
#include "velo/Theme.h"
#include "velo/Widget.h"

#include <functional>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace velo {

class TreeViewItem;

// ============================================================================
// UI DOCUMENT & FACTORY (Builds Widget Tree + ID Registry from Markup)
// ============================================================================
// Software (the default): SDL's CPU renderer; starts in a fraction of a
// millisecond and uses far less memory, but repaints cost more as the window
// grows. Hardware: GPU renderer (Direct3D on Windows) with vsync, falling back
// to software if unavailable; worth its ~155 ms start and ~35 MB for windows
// that are large or maximized.
enum class RenderBackend { Default, Hardware, Software };

struct UIDocument {
    std::string title = "VeloUI Application";
    int width         = 420; // Content size; 0 (width="auto") sizes the window to its content
    int height        = 250;
    std::optional<SDL_Color> bgColor; // bg="#RRGGBB"; unset uses the theme's windowBg
    bool customChrome = true; // chrome="custom" (default) or "system"
    bool resizable    = true; // resizable="false": fixed size, no maximize button
    // icon="app.svg" (an SVG, PNG or BMP file) with an optional
    // smallicon="app-small.svg" for 24 px and below, or icon="resource:1"
    // (the program's icon resource 1, on Windows); empty uses the built-in icon
    WindowIcon icon;
    RenderBackend renderer = RenderBackend::Default; // renderer="software" (default) or "hardware"

    std::unique_ptr<Widget> root;
    std::unique_ptr<MenuBar> menu; // From a <Menu> element; null if the window has none
    std::unordered_map<std::string, Widget*> idRegistry;

    template <typename T>
    T* getById(const std::string& id) const {
        auto it = idRegistry.find(id);
        return it != idRegistry.end() ? dynamic_cast<T*>(it->second) : nullptr;
    }
};

// The attribute values of a custom element, for the function that creates
// its widget (see UIFactory::registerElement()). They read like those of the
// built-in elements: a missing attribute gives the default, and a value that
// doesn't parse, or is out of range, throws a MarkupError at the element.
// Keywords are case-insensitive, and whitespace around numbers and keywords
// is ignored.
class ElementAttributes {
public:
    explicit ElementAttributes(const MarkupNode& node) : node_(node) {}

    bool has(const std::string& name) const;

    // As written
    std::string text(const std::string& name, const std::string& def = "") const;

    // "true" or "false"
    bool flag(const std::string& name, bool def) const;

    // A whole number from min to max
    int number(const std::string& name, int def, int min = std::numeric_limits<int>::min(),
               int max = std::numeric_limits<int>::max()) const;

    // A number from min to max, such as "0.5" or "1e3"
    double decimal(const std::string& name, double def, double min = -std::numeric_limits<double>::infinity(),
                   double max = std::numeric_limits<double>::infinity()) const;

    // Pixels, 0 or more, or "auto" for 0 (sized to the content), like width
    int size(const std::string& name, int def) const;

    // "8", "8,4" or "8,4,8,0", like margin
    Thickness thickness(const std::string& name, Thickness def) const;

    // #RRGGBB; nullopt if the element doesn't have it
    std::optional<SDL_Color> color(const std::string& name) const;

    // One of options, given in lowercase; returns the one written, as given
    // in options, or def if the element doesn't have the attribute
    std::string keyword(const std::string& name, const std::string& def,
                        std::initializer_list<std::string_view> options) const;

    // Throws the MarkupError for a value the element can't take, for checks
    // of its own: "invalid name="value" on <Element>: expected <expected>"
    [[noreturn]] void invalid(const std::string& name, const std::string& expected) const;

private:
    const MarkupNode& node_;
};

// What a custom element can contain
enum class ElementContent {
    Widgets, // Widget elements, added in order with addChild(), and a <ContextMenu>
    None,    // Only a <ContextMenu>, like <Button>
};

class UIFactory {
public:
    // Colors the markup leaves out (the window background, label colors) come
    // from the theme of the window that shows the document, when drawing.
    // Throws MarkupError for malformed markup, an unknown element or
    // attribute, an element where it can't go (a <TabItem> outside a
    // <TabControl>, a <TreeViewItem> outside a <TreeView>, children of a <Label> other than a <ContextMenu>), an id
    // used twice, or an attribute
    // value that doesn't parse or is out of range (width="wide", rowspan="0").
    static UIDocument loadFromMarkup(std::string_view markup);

    // Lets markup use name as an element for an app's own widget, such as
    // <CenteredPanel>: create makes the widget, then the factory treats it
    // like a built-in element's. It applies the common attributes (id,
    // margin, column...), registers its id, and adds its content as
    // children, so ids inside it are found with getById(). The element
    // can also have only the attributes listed, which create reads. Markup
    // loaded from then on can use it, in any window. Throws
    // std::invalid_argument for a name that is empty, not an element name
    // (letters, digits, '_' and '-'), a built-in element's or already
    // registered, or for an empty create. A null widget from create is a
    // MarkupError at the element.
    static void registerElement(std::string name, std::function<std::unique_ptr<Widget>()> create,
                                ElementContent content = ElementContent::Widgets);
    static void registerElement(std::string name, std::vector<std::string> attributes,
                                std::function<std::unique_ptr<Widget>(const ElementAttributes&)> create,
                                ElementContent content = ElementContent::Widgets);

    // Markup can no longer use the element; false if name isn't registered
    static bool unregisterElement(const std::string& name);

private:
    static std::unique_ptr<Widget> buildWidget(const MarkupNode& node, UIDocument& doc);
    static std::unique_ptr<Widget> buildTabItem(const MarkupNode& node, UIDocument& doc);
    static std::unique_ptr<TreeViewItem> buildTreeItem(const MarkupNode& node, UIDocument& doc, TreeViewItem*& selected);
    static void addContent(Widget& widget, const MarkupNode& node, UIDocument& doc); // Its child elements, as children
    static std::unique_ptr<MenuBar> buildMenu(const MarkupNode& node, UIDocument& doc);
    static std::unique_ptr<MenuItem> buildMenuItem(const MarkupNode& node, UIDocument& doc, bool topLevel);
    static void addContextMenu(Widget& widget, const MarkupNode& node, UIDocument& doc); // From its <ContextMenu>, if any
    static std::unique_ptr<ContextMenu> buildContextMenu(const MarkupNode& node, UIDocument& doc); // <ContextMenu> or <DropdownMenu>
};

} // namespace velo
