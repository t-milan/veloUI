#pragma once

#include "velo/Markup.h"
#include "velo/Menu.h"
#include "velo/Theme.h"
#include "velo/Widget.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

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
    std::string iconPath;     // icon="file.bmp"; empty uses the built-in icon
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

private:
    static std::unique_ptr<Widget> buildWidget(const MarkupNode& node, UIDocument& doc);
    static std::unique_ptr<Widget> buildTabItem(const MarkupNode& node, UIDocument& doc);
    static std::unique_ptr<TreeViewItem> buildTreeItem(const MarkupNode& node, UIDocument& doc, TreeViewItem*& selected);
    static void addContent(Widget& widget, const MarkupNode& node, UIDocument& doc); // Its child elements, as children
    static std::unique_ptr<MenuBar> buildMenu(const MarkupNode& node, UIDocument& doc);
    static std::unique_ptr<MenuItem> buildMenuItem(const MarkupNode& node, UIDocument& doc, bool topLevel);
    static void addContextMenu(Widget& widget, const MarkupNode& node, UIDocument& doc); // From its <ContextMenu>, if any
};

} // namespace velo
