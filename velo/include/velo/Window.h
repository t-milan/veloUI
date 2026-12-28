#pragma once

#include "velo/Document.h"
#include "velo/TitleBar.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace velo {

class Application;
class ContextMenu;

namespace detail {
class DragSession;
class TabDrag;
class ToolTip;
}

// Where a top-level window opens (Application::createWindow()), and where one
// is (Window::placement()), e.g. to open the next one beside it or to restore
// the windows of a session. Positions are SDL screen coordinates: pixels on
// Windows. Sizes are logical pixels, as in markup, but of the whole window:
// with custom chrome, title bar and menu bar included; with system chrome,
// what is inside the system's frame (SDL's window size), menu bar included.
struct WindowPlacement {
    std::optional<SDL_Point> position; // The top-left corner; unset: centered on the primary display
    std::optional<SDL_Point> size;     // Unset: from the document's width and height
    bool maximized = false;            // Opens maximized, if resizable; position and size are where it restores to
};

// ============================================================================
// WINDOW (One Document, Its Chrome and Its Renderer)
// ============================================================================
// Created by Application::createWindow() or, for a modal dialog, by
// openDialog(), and owned by the Application. A window is painted and shown
// when it is created, sized and placed first (see WindowPlacement). Widget setters (setText(), setWidth(), setChecked(),
// addItem()...) make it lay out again or repaint on their own.
//
// With custom chrome (the default) the window is borderless and draws its own
// TitleBar above the document; the document keeps its declared size. The title
// bar can hold widgets (setTitleBarWidget() and the like), which
// take input, focus, tooltips, context menus and drops like the content's. A
// <Menu> adds a MenuBar between the title bar and the content; a widget after its
// menus (MenuBar::setTrailing()) takes input, focus, tooltips and context
// menus like the content's widgets while no menu has the input. Its dropdowns, and
// the popup of the focused widget (a combo box's list), open in a popup
// window, so they can extend past the window.
//
// A window stays valid until its onClosed has run and control returns to the
// event loop, which then destroys it. Closing a window closes its dialogs
// first. Application quits when its last top-level window has closed.
//
// Context menus (see ContextMenu): releasing the right button over the
// content opens the menu of the innermost widget under the pointer that has
// one, at the pointer, if the press began there too; a press on a part of a
// widget with a menu of its own (Widget::partContextMenu(), such as a list
// view's header) opens that one instead. A right press outside an
// open context menu closes it and counts, so right-clicking elsewhere opens
// the menu there; one that closes a menu bar dropdown doesn't. Shift+F10 and
// the Menu key, unless the focused widget uses them, open the focused
// widget's (or the one around it), below it; with nothing focused, the
// content's, at its top-left. While a context menu is open it gets all input;
// it closes when the window loses focus or opens a dialog, and when the widget
// it belongs to is disabled or hidden. While none is open, the item shortcuts
// of the menu Shift+F10 would open, and of the menus around it, work like menu
// bar shortcuts, after the focused widget and before the menu bar.
// showContextMenu() opens one from code, and showDropdownMenu() a widget's
// dropdown menu (an IconButton's), which then behaves as a context menu.
//
// Tooltips (Widget::setToolTip()) show for the innermost widget under the
// pointer that has one, once the pointer has been over it for the
// Application's ToolTipTimes::initialDelay (moving within it doesn't
// restart that), below the pointer. Moving on to another widget while one is
// up shows the next one after reshowDelay. A tooltip goes when the pointer
// leaves its widget, after duration, and when a mouse button, the wheel or a
// key is pressed; then it only shows again once the pointer has moved to
// another widget. Only active windows show tooltips, and none while a button
// is held or a menu, popup or dialog is open.
class Window : private detail::TreeHost {
public:
    // Asked when the user closes the window (title bar, Alt+F4, taskbar).
    // Return false to keep it open, e.g. to ask about unsaved changes first.
    std::function<bool()> onCloseRequested;

    // Called once the window has closed, by the user or by close()
    std::function<void()> onClosed;

    // Key presses before the focused widget and the shortcuts get them, for keys
    // that work the same wherever the focus is. Not while a menu is open or has
    // the keyboard. Return true if the key was handled: nothing else gets it,
    // and it types nothing.
    std::function<bool(const SDL_KeyboardEvent&)> onPreviewKeyDown;

    // Key presses that neither the focused widget, the menu bar, focus
    // navigation (Tab) nor a scroll viewer used. Return true if the key was handled.
    std::function<bool(const SDL_KeyboardEvent&)> onKeyDown;

    // The mouse's back and forward buttons (often at its side), clicked
    // anywhere in the window: on release, as Windows' own apps take them. Not
    // while another button is held, and not for a press that a menu, a popup
    // or a dialog took, as when it closed one.
    std::function<void()> onMouseBack;
    std::function<void()> onMouseForward;

    // A file dropped on the window, e.g. from Explorer: once per file, with its
    // path (UTF-8) and where it was dropped, in window coordinates. Not while
    // a dialog is open, and not for a drop on a widget that takes drops
    // itself, such as a ListView with onDragOver (see docs/drag-and-drop.md).
    std::function<void(const std::string& path, SDL_Point at)> onFileDropped;

    // The window became the active one, taking keyboard focus from another
    // window or application. Not when it opens: a new window starts active.
    std::function<void()> onActivated;

    // The system took the window into or out of fullscreen on its own, e.g. on
    // a keyboard shortcut of the window manager; not after setFullscreen().
    // isFullscreen() gives the new state and the window has laid out for it.
    std::function<void()> onFullscreenChanged;

    // scale() changed: the window moved to a monitor at another scale, the
    // user changed the display's scale, Application::setScaleFactor() or
    // Application::setZoom().
    // Runs once the window has laid out for the new scale, so an app that
    // fetched bitmaps at a size in window pixels (24 px for a 16 px icon at
    // 150%) can fetch them again. Not when the window opens.
    std::function<void()> onScaleChanged;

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
    // Application::scaleFactor() and zoom(). When it changes, e.g. as the
    // window moves to a monitor with another scale, the window resizes to keep
    // its logical size and lays out again. For another zoom, only a window
    // that can't be resized does.
    float scale() const { return scale_; }

    // The part of scale() that is Application::zoom(), or less in a dialog
    // that wouldn't fit the display
    double zoom() const { return zoom_; }

    // Whether it follows Application::setZoom(); it does by default. For the
    // window with the slider that sets it, which would move from under the
    // pointer as it is dragged: false keeps the zoom the window has.
    bool followsZoom() const { return followsZoom_; }
    void setFollowsZoom(bool follows);

    // Re-runs layout and repaints before the next frame. Widget setters do this
    // themselves, and a custom widget's own setters can call invalidate(); this
    // is for anything else the layout or drawing depends on.
    void markDirty() { dirty_ = layoutDirty_ = true; }

    // Lays out now, if a change since the last layout needs it, rather than
    // before the next repaint, as WPF's UpdateLayout(): widgets' bounds,
    // ScrollViewer::extent() and the like are then up to date, e.g. to scroll
    // to a page right after resizing the pages. Callbacks the layout raises
    // (see Widget::notify()) have run when it returns. Does nothing while the
    // window is laying out.
    void updateLayout();

    void setTitle(const std::string& title);
    const std::string& title() const { return doc_.title; }

    // Widgets in the title bar of a window with custom chrome, or null for
    // none; also from a <TitleBar> in markup. The first goes after the icon, in
    // the title's place, e.g. a TabStrip: the title isn't drawn while it takes
    // room. The after widget comes right after that one or the title, e.g. a
    // button for a new tab, and moves with its end. The end widget touches the leftmost caption button, e.g. an
    // IconButton that pins the window. Each gets the width it measures and
    // the title bar's height; the first is cut short so that
    // TitleBar::kDragRoom before the end widget always stays empty. A press on
    // them is theirs, but on their bare parts (Widget::dragsWindowAt()) it
    // drags the window, as on the rest of the title bar. They go away with
    // the title bar in fullscreen. Setting one hands back the one it replaces.
    // With system chrome there is no such title bar: the setters throw
    // std::logic_error, and the getters return null.
    std::unique_ptr<Widget> setTitleBarWidget(std::unique_ptr<Widget> widget);
    std::unique_ptr<Widget> setTitleBarAfterWidget(std::unique_ptr<Widget> widget);
    std::unique_ptr<Widget> setTitleBarEndWidget(std::unique_ptr<Widget> widget);
    Widget* titleBarWidget() const { return titleBar_ ? titleBar_->widget() : nullptr; }
    Widget* titleBarAfterWidget() const { return titleBar_ ? titleBar_->afterWidget() : nullptr; }
    Widget* titleBarEndWidget() const { return titleBar_ ? titleBar_->endWidget() : nullptr; }

    // What the window tells the system is at a point, in window coordinates:
    // SDL_HITTEST_DRAGGABLE where a press drags the window, a resize edge, or
    // SDL_HITTEST_NORMAL where input is the window's own. Always NORMAL with
    // system chrome, whose title bar and edges aren't in the window. For tests.
    SDL_HitTestResult hitTestAt(SDL_Point at) const;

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

    // Whether the window has the keyboard focus, as SDL last reported. A new
    // window starts active; the one it took the focus from is told when the
    // event loop next runs. False once the window has closed.
    bool isActive() const { return open_ && active_; }

    // Its position, size and whether it is maximized, as createWindow() takes
    // them. A maximized or minimized window gives where it restores to (as
    // far as VeloUI saw it move and resize before), so a window opened with
    // the same placement, e.g. offset a little, can be restored the same way.
    // A fullscreen window gives the state it leaves fullscreen to: maximized
    // or not, and where it restores to.
    WindowPlacement placement() const;

    // Borderless fullscreen on the window's current monitor, covering the
    // taskbar, at the desktop's resolution. With custom chrome the title bar
    // isn't laid out or drawn, nothing drags or resizes the window, and its
    // corners are square. Leaving fullscreen goes back to normal or
    // maximized, whichever the window was before. Closes an open menu, popup,
    // context menu or tooltip. Top-level windows only: no effect on a dialog.
    void setFullscreen(bool fullscreen);
    bool isFullscreen() const { return fullscreen_; }

    // Keeps a top-level window above other windows (SDL_WINDOW_ALWAYS_ON_TOP),
    // e.g. for a floating tool palette or switcher. No effect on a dialog.
    void setAlwaysOnTop(bool on);
    bool isAlwaysOnTop() const { return alwaysOnTop_; }

    // Moves the window's top-left corner to screen, in SDL screen
    // coordinates, as WindowPlacement::position. Not kept on a display. No
    // effect while the window is maximized or fullscreen (as in SDL).
    void setPosition(SDL_Point screen);

    // Restores the window if it is minimized, raises it above other windows
    // and activates it, e.g. for a file handed over by a later launch (see
    // Application::onSecondInstance). While it has a dialog open, the newest
    // dialog comes forward on top and takes the focus; on a dialog, its
    // window comes too. Windows only lets an application take the foreground
    // in some cases (just launched, or allowed by the process that is):
    // otherwise the window's taskbar button flashes until the user picks it.
    void bringToFront();

    // True while one of this window's dialogs is open
    bool hasDialog() const;

    // Closes the window (and its dialogs) without asking onCloseRequested
    void close();
    bool isOpen() const { return open_; }

    // The open context menu, or dropdown menu (Widget::dropdownMenu()); null if none
    ContextMenu* openContextMenu() const;

    // Opens the context menu of target, or of the innermost widget around it
    // that has one, as a right-click on target would: onOpening(target) runs
    // first. It goes below anchor, in window coordinates as widgets' bounds
    // are, or above it when there's no room below. Without an anchor, below
    // target where the scroll viewers around it show it, as for Shift+F10.
    // E.g. from a button's onClick, for a menu that drops down from it: a
    // second click on the button only closes the menu, as any press outside
    // an open menu does. If the last key or mouse button pressed was a key
    // (Enter or Space on the button), the menu opens as from the keyboard,
    // with its first item highlighted, and its invocation() is Keyboard;
    // otherwise Pointer. Closes the menu bar's dropdown and a
    // context menu that is open first. Returns false, opening nothing, if no
    // menu applies (or it is empty after onOpening), target is disabled,
    // hidden or not in this window, or the window is inactive or has a
    // dialog open. From a drop target's onDrop, on a window that isn't the
    // active one (a drag from another program), the window comes to the
    // front first and the menu opens as soon as it is active: true then too.
    bool showContextMenu(Widget& target);
    bool showContextMenu(Widget& target, const SDL_Rect& anchor);

    // Opens owner's dropdownMenu() below anchor, as showContextMenu() opens a
    // context menu, with onOpening(owner): what an IconButton with a dropdown
    // menu does when pressed, for custom widgets that drop down a menu of
    // their own. While it is open, openContextMenu() returns it and it
    // behaves as a context menu, closing the same ways. Returns false,
    // opening nothing, if owner has no dropdown menu or for the same reasons
    // as showContextMenu().
    bool showDropdownMenu(Widget& owner, const SDL_Rect& anchor);

    // The widget whose tooltip is up, and where the tooltip is, in window
    // coordinates; null while none is up
    Widget* toolTipWidget() const;
    const SDL_Rect* toolTipRect() const;

private:
    friend class Application;
    friend class detail::TabDrag;
    friend class detail::DragSession;

    // detail::TreeHost: what its widgets tell the window
    void invalidated(bool layout) override;
    void notify(Widget& widget, std::function<void()> callback) override;
    void notifyLater(Widget& widget, std::function<void()> callback) override;
    void removing(Widget& subtree) override;
    Window* hostWindow() override { return this; }
    void startTicking(Widget& widget) override;
    void stopTicking(Widget& widget) override;
    void runNotifications(); // Those raised during layout
    void runLater();         // Those kept until the input at hand was dealt with

    // A null placement opens a dialog centered on its parent, a top-level
    // window centered on the primary display
    Window(Application& app, UIDocument document, Window* parent, const WindowPlacement* placement);

    bool createRenderer();                       // renderer_ and ctx_.renderer; false if none can be made
    void replaceRenderer(const SDL_Event& event); // For a GPU device that was reset or lost, e.g. by Remote Desktop
    void createTitleBar();
    void useScale(float scale);         // Its fonts and contexts, no layout
    double wantedZoom() const { return followsZoom_ ? zoomWithin(zoomMost_) : zoom_; }
    double zoomWithin(double most) const; // The application's, no more than most
    bool updateScale(bool resizeWindow); // Follows the display's scale; true if it changed
    void updateMinimumSize();
    SDL_Surface* renderIcon(int size) const; // The document's icon, or else the built-in one; caller owns it
    void updateTitleBarIcon();          // Drawn for the scale
    void updateSystemIcon();            // Taskbar, Alt+Tab: drawn for the display's scale
    void updateIcon();                  // Both, for a new scale or theme
    bool createPopup();                // The popup window; false if it can't be created
    // One popup window, hidden, placed relative to the window; false if it fails
    bool createPopupWindow(SDL_Window*& window, SDL_Renderer*& renderer, const SDL_Rect& rect = {0, 0, 1, 1});
    // Moves and sizes one, which may replace it by another, hidden one; false if that fails, leaving none
    bool placePopupWindow(SDL_Window*& window, SDL_Renderer*& renderer, const SDL_Rect& rect);
    bool ensurePopup();                // Creates it if need be; false if popups are drawn inside the window
    void updatePopupArea();            // Where dropdowns and popups may go, in window coordinates
    void refreshPopupArea();           // On Wayland, which doesn't tell when the window moves: before a popup opens
    const SDL_Rect* openPopup() const; // The open menu dropdown, context menu, focused widget's popup or tooltip
    void syncPopup();                  // Shows, moves or hides the popup window to match openPopup()
    void syncSubmenuPopups();          // A popup for each open submenu of the menu in the popup, none for the rest
    void hideSubmenuPopups();
    int openMenuLevels() const;        // The open menu's levels (see MenuLevels): 0 if none is open
    const SDL_Rect* openMenuLevel(int level) const;
    void renderMenuLevel(RenderContext& ctx, int level, SDL_Point origin);
    bool isPopupEvent(const SDL_Event& event) const;
    const SDL_Rect* popupRectOf(SDL_WindowID id) const; // Placement of the popup window with that ID; null if none

    void handleEvent(const SDL_Event& event); // Window and input events for this window or its popup
    void handleWindowEvent(const SDL_Event& event);
    void dispatch(const SDL_Event& event);    // Input to menu, title bar and document; marks dirty
    void dispatchKey(const SDL_Event& event); // Menu, focused widget, Tab, then onKeyDown
    void focusAt(int x, int y, bool rightClick); // Focuses the widget clicked at x, y, if it accepts focus (and right-clicks)
    bool focusOn(Widget* widget);             // setFocus() without scrolling the widget into view
    void reveal(Widget& widget);              // Shows its tab pages and scrolls the scroll viewers around it to it
    void checkFocus();                        // Off a hidden widget to its tab control (showsChild()), off a disabled or hidden (setVisible()) one to the next tab stop
    void checkToolTip();                      // Hides the tooltip of a widget that was hidden
    void checkMenu();                         // Closes a menu that has been disabled (MenuBar::closeDisabled())
    void checkContextMenu();                  // Closes a context menu whose widget is disabled or hidden
    bool scrollByKey(const SDL_KeyboardEvent& key); // Scroll keys for the scroll viewers around the focus
    void refreshHover();                      // Content moved under the pointer: hover what is now there
    void hoverAgain();                        // The modifier keys or the activation changed: refreshHover() unless a menu, popup or dialog has the mouse
    Widget* nextTabStop(bool backward) const;
    void setActive(bool active);              // The window gained or lost the system's focus
    void trackRestored();                     // Keeps restored_ while the window is neither maximized nor minimized
    void applyFullscreen(bool fullscreen);    // Popups and layout for the new state; fullscreen_ is set
    void styleChrome();                       // Corners and caption glyph for the state SDL has put the window in
    void checkFullscreen();                   // Follows a change the system made; runs onFullscreenChanged
    bool showsTitleBar() const { return titleBar_ && !fullscreen_; }
    bool showsMenu() const { return doc_.menu && doc_.menu->isVisible(); }
    void updateTextInput();                   // SDL text input on while a focused widget wants it
    void releasePointer();                    // Nothing stays hovered or pressed, e.g. under a menu
    Widget* menuTrailing() const;             // The menu bar's trailing widget; null if none
    std::array<Widget*, 4> chromeWidgets() const; // The title bar's and the menu row's, in tab order; null where none
    Widget* chromeWidgetAt(int x, int y) const; // The one of those at x, y; null if none
    Widget* contentAt(int x, int y) const;    // The innermost widget at x, y in those or the content

    // Context menus. contextSource() finds, from target outwards, the first
    // widget for which has() is true, skipping those whose tooltip and context
    // menu don't cover their children; null if none, or if target is disabled.
    template <typename Has> static Widget* contextSource(Widget* target, Has has); // Used in Window.cpp only
    static ContextMenu* contextMenuOf(Widget& widget); // Its own menu, else its standard one; null if none
    bool openContextMenuAt(int x, int y);             // For a right-click; true if a menu opened
    bool openContextMenuByKey();                      // For Shift+F10 and the Menu key
    Widget* keyboardContextTarget() const;            // The target for those keys; null if no content
    bool contextShortcut(const SDL_KeyboardEvent& key); // Queues the item of a context menu shortcut
    void addCommandOwner(Widget& owner);              // Its menu may have commands pending
    bool showMenu(Widget& target, const SDL_Rect& anchor, bool dropdown); // For showContextMenu() and showDropdownMenu()
    enum class OwnerMenu : unsigned char { Context, Dropdown, Part }; // Which of contextOwner_'s menus
    bool openContextMenuFor(Widget& target, const SDL_Rect& anchor, bool byKeyboard,
                            OwnerMenu kind = OwnerMenu::Context);
    ContextMenu* menuOfOwner() const;                 // contextOwner_'s context, dropdown or part menu, open or not
    SDL_Rect visibleAnchor(Widget& widget) const;     // Its contextAnchor(), within the scroll viewers around it
    void closeContextMenu();

    // Drag and drop
    void dragStarted();                 // A press became a drag: nothing stays pressed, no menu opens on release
    Widget* dropTargetAt(int x, int y); // The innermost widget there that takes drops; null for none, or with a dialog open
    bool takesFileDrops() const;        // onFileDropped is set and may run
    void openPendingMenu();             // The menu a drop asked for, now that the window is active

    // Tooltips
    Widget* toolTipAt(int x, int y, Uint64& part) const; // Whose tooltip shows at x, y, and for which part of it (Widget::toolTipAt()); null if none
    const std::string& toolTipText() const; // tipWidget_'s, for the part under the pointer
    bool toolTipsAllowed() const;
    void pointerInput(const SDL_Event& event); // Follows the pointer and buttons for tooltips
    void updateToolTip(Uint64 now);            // From tick(): shows, moves on or hides
    void hideToolTip(bool block);              // block: not again until the pointer reaches another widget
    Uint64 toolTipTick() const;                // When updateToolTip() is next due; 0 for never
    void applyTheme(const Theme& theme);      // Restyles the window, its frame and default icon
    SDL_Color background() const { return doc_.bgColor.value_or(ctx_.theme.windowBg); }
    Uint64 nextTick() const;                  // When the next tick() is due (focus, menus, tooltip, ticking_); 0 for never
    void tick(Uint64 now);                    // Runs those that are due
    void pointerLeft();                       // The pointer left the window or the dropdown popup
    void requestClose();

    void layoutWindow(int w, int h); // layoutPasses(), then the minimum size, which may follow the title bar's end widget
    void layoutPasses(int w, int h); // Then runs the callbacks layout raised, laying out again for their changes
    void layoutTrees(int w, int h);  // One layout pass over the title bar, menu bar and content
    void relayout();     // Lays out for the current window size, unless already done
    void paint();        // Lays out if needed and renders, if anything changed
    void markPopupDirty();
    void renderFrame(bool main = true, bool popups = true);
    bool runPendingCommands(); // Menu commands chosen since the last call

    static SDL_HitTestResult SDLCALL hitTest(SDL_Window* window, const SDL_Point* point, void* data);

    Application& app_;
    Window* parent_ = nullptr;
    UIDocument doc_;
    std::unique_ptr<TitleBar> titleBar_; // Only with custom chrome
    int leastWidth_ = 0;                 // titleBar_'s, as the window's minimum size was last set for
    SDL_Window* window_     = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    detail::RendererTextEngine textEngine_;
    Uint64 rendererCreated_ = 0; // SDL_GetTicksNS() as renderer_ was made: older render events were for another
    RenderContext ctx_;
    LayoutContext layoutCtx_;
    float scale_           = 1.0f;
    double zoom_           = 1.0;
    double zoomMost_       = 1e9;     // What fits the display, for one that can't be resized
    bool followsZoom_      = true;
    bool open_             = true;
    bool dirty_            = true;    // Main window repaint needed
    bool popupDirty_       = false;   // Popup/submenu repaint needed (without repainting main window)
    bool layoutDirty_      = true;    // Layout needed before the next repaint
    SDL_Point laidOutSize_  = {0, 0}; // Window size of the last layout
    SDL_Point renderedSize_ = {0, 0}; // Window size of the last main-window render
    SDL_Rect restored_     = {0, 0, 0, 0}; // Where the window restores to: screen position, size in window pixels
    float restoredScale_   = 1.0f;         // The scale restored_'s size was taken at
    bool fullscreen_       = false;
    bool maximized_        = false;        // Kept while not fullscreen: what leaving fullscreen goes back to
    bool alwaysOnTop_      = false;        // Stays above other windows (top-level only)

    Widget* focus_     = nullptr; // Kept while the window is inactive, when the widget isn't isFocused()
    bool focusVisible_ = false;
    bool active_       = true;    // SDL activates windows when it shows them
    bool textInput_    = false;   // SDL text input is on for this window
    bool textKeyboard_ = false;   // It was started letting SDL show an on-screen keyboard
    SDL_Rect textInputArea_ = {0, 0, 0, 0}; // Last given to SDL_SetTextInputArea
    bool dropText_     = false;   // The last key press went to the menu: its text must not be typed
    bool inLayout_     = false;   // In layoutTrees(): notify() waits until it is done

    // Callbacks raised during layout, by widget, and the batches running now
    // (a callback can lay out again); removing() drops those of widgets that
    // leave the tree
    using Notifications = std::vector<std::pair<Widget*, std::function<void()>>>;
    Notifications notifications_;
    Notifications later_; // Widget::notifyLater(): run after the event at hand, or before the next repaint
    std::vector<Notifications*> runningNotifications_;

    // Widgets that asked to be ticked (Widget::startTicking()), such as a
    // scroll viewer gliding; each leaves once its nextTick() is 0, or the tree
    std::vector<Widget*> ticking_;

    // The widget whose context, dropdown or part menu opened last, which may still
    // be open, and those whose menus may have commands pending. removing()
    // lets go of them when their widget leaves the tree. The menus are found
    // through them each time, as a widget can be given another menu.
    Widget* contextOwner_ = nullptr;
    OwnerMenu ownerMenu_  = OwnerMenu::Context; // Which of contextOwner_'s menus that is
    std::vector<std::vector<Widget*>*> runningOwners_; // Those runPendingCommands() is going through now
    std::vector<Widget*> commandOwners_;
    bool rightPress_      = false; // The right button went down over the content, not to close a menu
    Uint8 sidePress_      = 0;     // The back or forward button that went down likewise (SDL_BUTTON_X1, _X2)
    SDL_Point rightPressAt_ = {0, 0}; // Where it went down, for Widget::partMenuAt()
    void* dropTarget_     = nullptr; // The system's drop target for the window (OLE's); null without one

    // A menu asked for from a drop while the window wasn't active: opens once it is, until menuUntil_
    Widget* menuTarget_  = nullptr;
    SDL_Rect menuAnchor_ = {0, 0, 0, 0};
    bool menuDropdown_   = false;
    Uint64 menuUntil_    = 0;
    bool keyPressed_      = false; // The last key or mouse button pressed was a key
    SDL_Keymod keyMods_   = SDL_KMOD_NONE; // Ctrl, Shift, Alt and GUI as the last key event had them

    // Tooltips: the widget under the pointer whose tooltip is up, or due at tipDue_
    std::unique_ptr<detail::ToolTip> toolTip_;
    Widget* tipWidget_    = nullptr;
    Uint64 tipPart_       = 0;        // The part of tipWidget_ it is for (Widget::toolTipAt())
    SDL_Point tipPointer_ = {-1, -1}; // Last pointer position, in window coordinates
    bool tipMoved_        = false;    // The pointer moved since the last updateToolTip()
    bool tipBlocked_      = false;    // No more for tipWidget_ (after a click, a key or the duration)
    bool tipBlock_        = false;    // Blocks the widget under the pointer at the next updateToolTip()
    Uint64 tipDue_        = 0;
    Uint64 tipShownAt_    = 0;
    SDL_Point tipShownPoint_ = {0, 0}; // The pointer when it showed
    Uint64 reshowUntil_   = 0;        // The next tooltip shows after reshowDelay until then
    Uint32 buttonsHeld_   = 0;        // Mouse buttons held down, as SDL_BUTTON_MASK bits

    // Popup window for menu dropdowns and widget popups, created along with the
    // menu bar or when a widget's popup first opens. If that fails, they are
    // drawn inside the window.
    SDL_Window* popup_                 = nullptr;
    SDL_Renderer* popupRenderer_       = nullptr;
    SDL_PropertiesID popupRendererProps_ = 0;
    SDL_WindowID popupID_              = 0;
    SDL_Rect popupRect_                = {0, 0, 0, 0}; // Its placement, in window coordinates
    bool popupShown_                   = false;
    bool popupHoldsToolTip_            = false; // Not a menu: the pointer is taken where SDL reports it
    bool popupFailed_                  = false;
    SDL_Rect popupArea_                = {0, 0, 0, 0}; // The monitor's work area, or the window after popupFailed_

    // One more popup per open submenu, created when one first opens: a submenu
    // overlaps its menu, so they can't share a window. [i] holds level i + 1.
    struct SubmenuPopup {
        SDL_Window* window             = nullptr;
        SDL_Renderer* renderer         = nullptr;
        SDL_PropertiesID rendererProps = 0;
        SDL_WindowID id                = 0;
        SDL_Rect rect                  = {0, 0, 0, 0}; // Its placement, in window coordinates
        bool shown                     = false;
    };
    std::vector<SubmenuPopup> submenuPopups_;
};

} // namespace velo
