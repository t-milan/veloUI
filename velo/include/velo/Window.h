#pragma once

#include "velo/Document.h"
#include "velo/TitleBar.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace velo {

class Application;

// ============================================================================
// WINDOW (One Document, Its Chrome and Its Renderer)
// ============================================================================
// Created by Application::createWindow() or, for a modal dialog, by
// openDialog(), and owned by the Application. A window is painted and shown
// when it is created; after changing widget state from code, call markDirty()
// so it re-runs layout (e.g. for a longer label text) and repaints.
//
// With custom chrome (the default) the window is borderless and draws its own
// TitleBar above the document; the document keeps its declared size. A <Menu>
// adds a MenuBar between the title bar and the content; its dropdowns open in
// a popup window, so they can extend past the window.
//
// A window stays valid until its onClosed has run and control returns to the
// event loop, which then destroys it. Closing a window closes its dialogs
// first. Application quits when its last top-level window has closed.
class Window {
public:
    // Asked when the user closes the window (title bar, Alt+F4, taskbar).
    // Return false to keep it open, e.g. to ask about unsaved changes first.
    std::function<bool()> onCloseRequested;

    // Called once the window has closed, by the user or by close()
    std::function<void()> onClosed;

    // Key presses the menu bar doesn't use (VeloUI has no keyboard focus yet).
    // Return true if the key was handled.
    std::function<bool(const SDL_KeyboardEvent&)> onKeyDown;

    Window(const Window&)            = delete;
    Window& operator=(const Window&) = delete;
    ~Window();

    template <typename T>
    T* getById(const std::string& id) const {
        return doc_.getById<T>(id);
    }

    UIDocument& document() { return doc_; }
    Application& application() { return app_; }
    SDL_Window* sdlWindow() const { return window_; }

    // Re-runs layout and repaints before the next frame
    void markDirty() { dirty_ = layoutDirty_ = true; }

    void setTitle(const std::string& title);
    const std::string& title() const { return doc_.title; }

    // Opens a modal dialog owned by this window and returns at once: this window
    // ignores input until the dialog closes. Results come back through the
    // dialog's onClosed or its widgets' callbacks. Dialogs are centered on their
    // parent and use the software renderer unless the markup says otherwise.
    Window& openDialog(std::string_view markup);
    Window& openDialog(UIDocument document);

    // The window this dialog belongs to; null for top-level windows
    Window* parent() const { return parent_; }

    // True while one of this window's dialogs is open
    bool hasDialog() const;

    // Closes the window (and its dialogs) without asking onCloseRequested
    void close();
    bool isOpen() const { return open_; }

private:
    friend class Application;

    Window(Application& app, UIDocument document, Window* parent);

    void createTitleBar(SDL_Surface* icon);
    void createDropdownPopup();
    void updateDropdownArea();  // Monitor work area, in window coordinates, for dropdown placement
    void syncDropdownPopup();   // Shows, moves or hides the popup to match the open menu
    bool isPopupEvent(const SDL_Event& event) const;

    void handleEvent(const SDL_Event& event); // Window and input events for this window or its popup
    void handleWindowEvent(const SDL_Event& event);
    void dispatch(const SDL_Event& event);    // Input to menu, title bar and document; marks dirty
    void pointerLeft();                       // The pointer left the window or the dropdown popup
    void requestClose();

    void layoutWindow(int w, int h);
    void relayout();     // Lays out for the current window size, unless already done
    void paint();        // Lays out if needed and renders, if anything changed
    void renderFrame();
    bool runPendingCommands(); // Menu commands chosen since the last call

    static SDL_HitTestResult SDLCALL hitTest(SDL_Window* window, const SDL_Point* point, void* data);

    Application& app_;
    Window* parent_ = nullptr;
    UIDocument doc_;
    std::unique_ptr<TitleBar> titleBar_; // Only with custom chrome
    SDL_Window* window_     = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    RenderContext ctx_;
    LayoutContext layoutCtx_;
    bool open_             = true;
    bool dirty_            = true;    // Repaint needed
    bool layoutDirty_      = true;    // Layout needed before the next repaint
    SDL_Point laidOutSize_ = {0, 0}; // Window size of the last layout

    // Dropdown popup (only with a menu, and unless the platform can't create one)
    SDL_Window* popup_           = nullptr;
    SDL_Renderer* popupRenderer_ = nullptr;
    SDL_WindowID popupID_        = 0;
    SDL_Rect popupRect_          = {0, 0, 0, 0}; // Its placement, in window coordinates
    bool popupShown_             = false;
};

} // namespace velo
