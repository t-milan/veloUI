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
// when it is created. Widget setters (setText(), setChecked(), addItem()...)
// make it lay out again or repaint on their own; see markDirty() for the rest.
//
// With custom chrome (the default) the window is borderless and draws its own
// TitleBar above the document; the document keeps its declared size. A <Menu>
// adds a MenuBar between the title bar and the content. Its dropdowns, and
// the popup of the focused widget (a combo box's list), open in a popup
// window, so they can extend past the window.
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

    // Key presses that neither the focused widget, the menu bar, focus
    // navigation (Tab) nor a scroll viewer used. Return true if the key was handled.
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
    const Theme& theme() const { return ctx_.theme; } // The application's, see Application::setTheme()
    SDL_Window* sdlWindow() const { return window_; }

    // Window pixels per logical pixel: the display's scale (1.5 at 150%) times
    // Application::scaleFactor(). When it changes, e.g. as the window moves to
    // a monitor with another scale, the window resizes to keep its logical size
    // and lays out again.
    float scale() const { return scale_; }

    // Re-runs layout and repaints before the next frame. Widget setters do this
    // themselves; call it after changing public fields of a shown widget (width,
    // margin, placeholder...), which can't.
    void markDirty() { dirty_ = layoutDirty_ = true; }

    void setTitle(const std::string& title);
    const std::string& title() const { return doc_.title; }

    // Keyboard focus: the widget that gets key presses first. Clicking a widget
    // that accepts focus focuses it; Tab and Shift+Tab move through the tab
    // stops in markup order, wrapping around. Dialogs start on their first tab
    // stop, top-level windows with nothing focused.
    Widget* focusedWidget() const { return focus_; }

    // Focuses widget, a widget of this window, and scrolls the scroll viewers
    // around it to show it; null clears the focus. Returns false, changing
    // nothing, if widget doesn't accept focus or is disabled.
    bool setFocus(Widget* widget);

    // Focuses the next (or previous) tab stop, as Tab (Shift+Tab) does, and shows
    // focus rings. Returns false if the window has no tab stops.
    bool moveFocus(bool backward = false);

    // Focus rings are shown once the keyboard moved focus, and hidden again when
    // a click focuses a widget, as on Windows
    bool focusVisible() const { return focusVisible_; }

    // Opens a modal dialog owned by this window and returns at once: this window
    // ignores input until the dialog closes. Results come back through the
    // dialog's onClosed or its widgets' callbacks. Dialogs are centered on their
    // parent. Throws MarkupError if the markup has mistakes.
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
    void useScale(float scale);         // Its fonts and contexts, no layout
    bool updateScale(bool resizeWindow); // Follows the display's scale; true if it changed
    void updateMinimumSize();
    void updateDefaultIcon();           // Drawn for the scale in the theme's accent color
    bool createPopup();                // The popup window; false if it can't be created
    void updatePopupArea();            // Where dropdowns and popups may go, in window coordinates
    const SDL_Rect* openPopup() const; // The open menu dropdown, else the focused widget's popup
    void syncPopup();                  // Shows, moves or hides the popup window to match openPopup()
    bool isPopupEvent(const SDL_Event& event) const;

    void handleEvent(const SDL_Event& event); // Window and input events for this window or its popup
    void handleWindowEvent(const SDL_Event& event);
    void dispatch(const SDL_Event& event);    // Input to menu, title bar and document; marks dirty
    void dispatchKey(const SDL_Event& event); // Menu, focused widget, Tab, then onKeyDown
    void focusAt(int x, int y);               // Focuses the widget clicked at x, y, if it accepts focus
    bool focusOn(Widget* widget);             // setFocus() without scrolling the widget into view
    void reveal(Widget& widget);              // Shows its tab pages and scrolls the scroll viewers around it to it
    void checkFocus();                        // Off a hidden widget to its tab control (showsChild()), off a disabled one to the next tab stop
    void checkMenu();                         // Closes a menu that has been disabled (MenuBar::closeDisabled())
    bool scrollByKey(const SDL_KeyboardEvent& key); // Scroll keys for the scroll viewers around the focus
    void refreshHover();                      // Content moved under the pointer: hover what is now there
    Widget* nextTabStop(bool backward) const;
    void setActive(bool active);              // The window gained or lost the system's focus
    void updateTextInput();                   // SDL text input on while a focused widget wants it
    void releasePointer();                    // Nothing stays hovered or pressed, e.g. under a menu
    void applyTheme(const Theme& theme);      // Restyles the window, its frame and default icon
    SDL_Color background() const { return doc_.bgColor.value_or(ctx_.theme.windowBg); }
    Uint64 nextTick() const;                  // When the focused widget's tick() is due; 0 for never
    void tick(Uint64 now);                    // Runs it if due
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
    float scale_           = 1.0f;
    bool open_             = true;
    bool dirty_            = true;    // Repaint needed
    bool layoutDirty_      = true;    // Layout needed before the next repaint
    SDL_Point laidOutSize_ = {0, 0}; // Window size of the last layout

    Widget* focus_     = nullptr; // Kept while the window is inactive, when the widget isn't isFocused()
    bool focusVisible_ = false;
    bool active_       = true;    // SDL activates windows when it shows them
    bool textInput_    = false;   // SDL text input is on for this window
    SDL_Rect textInputArea_ = {0, 0, 0, 0}; // Last given to SDL_SetTextInputArea
    bool defaultIcon_  = false;   // Drawn by VeloUI in the theme's accent color, for the scale
    bool dropText_     = false;   // The last key press went to the menu: its text must not be typed

    // Popup window for menu dropdowns and widget popups, created along with the
    // menu bar or when a widget's popup first opens. If that fails, they are
    // drawn inside the window.
    SDL_Window* popup_           = nullptr;
    SDL_Renderer* popupRenderer_ = nullptr;
    SDL_WindowID popupID_        = 0;
    SDL_Rect popupRect_          = {0, 0, 0, 0}; // Its placement, in window coordinates
    bool popupShown_             = false;
    bool popupFailed_            = false;
    SDL_Rect popupArea_          = {0, 0, 0, 0}; // The monitor's work area, or the window after popupFailed_
};

} // namespace velo
