#pragma once

#include "velo/Document.h"
#include "velo/Theme.h"
#include "velo/TitleBar.h"

#include <memory>
#include <string>
#include <string_view>

namespace velo {

// ============================================================================
// APPLICATION HOST (SDL Lifetime + Demand-Driven Event Loop)
// ============================================================================
// Owns the UI document built from markup and runs the window. Views look up
// widgets with getById() before run(), and call markDirty() after changing
// widget state outside of input handling so the next loop iteration re-runs
// layout (e.g. a longer label text) and repaints.
//
// With custom chrome (the default) the window is borderless and App draws its
// own TitleBar above the document; the document keeps its declared size. A
// <Menu> in the markup adds a MenuBar between the title bar and the content;
// its dropdowns open in a popup window, so they can extend past the window.
class App {
public:
    explicit App(std::string_view markup, const Theme& theme = Theme{});
    App(const App&)            = delete;
    App& operator=(const App&) = delete;

    template <typename T>
    T* getById(const std::string& id) const {
        return doc_.getById<T>(id);
    }

    UIDocument& document() { return doc_; }
    const Theme& theme() const { return theme_; }

    void markDirty() { dirty_ = layoutDirty_ = true; }

    // Asks the event loop to exit, like closing the window (e.g. for File > Exit)
    static void quit();

    // The window, e.g. as the parent of a message box; valid during run()
    SDL_Window* window() const { return window_; }

    // Opens the window and blocks until it is closed. A null fontPath uses
    // defaultFontPath(). Returns the process exit code.
    int run(const char* fontPath = nullptr);

    // A system TTF font that exists on a stock install of the current platform
    static const char* defaultFontPath();

    // The GPU renderer for renderer="hardware", without vsync; null if none can
    // be created. SDL_RENDER_DRIVER, if set, picks the driver. Otherwise Windows
    // uses Direct3D 9, which creates as fast as SDL's default Direct3D 11 but
    // needs ~20 MB less memory, falling back to SDL's choice elsewhere and if
    // Direct3D 9 is unavailable.
    static SDL_Renderer* createGpuRenderer(SDL_Window* window);

private:
    void createTitleBar();
    void dispatch(const SDL_Event& event); // Input to menu, title bar and document; marks dirty
    void pointerLeft();                    // The pointer left the window or the dropdown popup
    void layoutWindow(int w, int h);
    void relayout(); // Lays out for the current window size, unless already done
    void renderFrame(RenderContext& ctx);

    void createDropdownPopup();
    void updateDropdownArea();  // Monitor work area, in window coordinates, for dropdown placement
    void syncDropdownPopup();   // Shows, moves or hides the popup to match the open menu
    bool isPopupEvent(const SDL_Event& event) const;

    static SDL_HitTestResult SDLCALL hitTest(SDL_Window* window, const SDL_Point* point, void* data);
    static bool SDLCALL liveResizeWatch(void* data, SDL_Event* event);

    Theme theme_;
    UIDocument doc_;
    std::unique_ptr<TitleBar> titleBar_;  // Only with custom chrome
    SDL_Window* window_     = nullptr;    // Valid during run()
    RenderContext* ctx_     = nullptr;    // Valid during run()
    LayoutContext layoutCtx_;             // Text metrics from the run() font
    bool dirty_             = true;       // Repaint needed
    bool layoutDirty_       = true;       // Layout needed before the next repaint
    SDL_Point laidOutSize_  = {0, 0};     // Window size of the last layout

    // Dropdown popup (only with a menu, and unless the platform can't create one)
    SDL_Window* popup_             = nullptr;
    SDL_Renderer* popupRenderer_   = nullptr;
    SDL_WindowID popupID_          = 0;
    SDL_Rect popupRect_            = {0, 0, 0, 0}; // Its placement, in window coordinates
    bool popupShown_               = false;
};

} // namespace velo
