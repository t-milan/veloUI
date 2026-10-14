#pragma once

#include "velo/Markup.h"
#include "velo/Menu.h"
#include "velo/Theme.h"
#include "velo/Widget.h"

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace velo {

// ============================================================================
// UI DOCUMENT & FACTORY (Builds Widget Tree + ID Registry from Markup)
// ============================================================================
// Hardware: GPU renderer (Direct3D on Windows) with vsync, falling back to
// software if unavailable. Software: SDL's CPU renderer; starts faster and uses
// far less memory, but repaints cost more as the window grows. Default is
// Hardware for top-level windows and Software for dialogs, which are small and
// should open instantly.
enum class RenderBackend { Default, Hardware, Software };

struct UIDocument {
    std::string title = "VeloUI Application";
    int width         = 420; // Content size; 0 (width="auto") sizes the window to its content
    int height        = 250;
    SDL_Color bgColor = {24, 24, 27, 255};
    bool customChrome = true; // chrome="custom" (default) or "system"
    bool resizable    = true; // resizable="false": fixed size, no maximize button
    std::string iconPath;     // icon="file.bmp"; empty uses the built-in icon
    RenderBackend renderer = RenderBackend::Default; // renderer="hardware" or "software"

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
    static UIDocument loadFromMarkup(std::string_view markup, const Theme& theme);

private:
    static std::unique_ptr<Widget> buildWidget(const MarkupNode& node, UIDocument& doc, const Theme& theme);
    static std::unique_ptr<MenuBar> buildMenu(const MarkupNode& node, UIDocument& doc);
    static std::unique_ptr<MenuItem> buildMenuItem(const MarkupNode& node, UIDocument& doc, bool topLevel);
};

} // namespace velo
