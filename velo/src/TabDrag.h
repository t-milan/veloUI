#pragma once

#include "PlatformChrome.h"

#include <SDL3/SDL.h>

#include <string>

namespace velo {

class Application;
class TabControl;
class TabItem;
class Window;

namespace detail {

// A tab dragged between windows (see TabControl), kept by the Application.
// The window the drag began in keeps the mouse, so the Application hands its
// mouse events and Esc here, whichever window they are for, and the pointer is
// followed in screen coordinates.
//
// The tab is always in a tab control: attached to a strip (a reorder drag in
// that control, driven from here), or floating in the window that follows the
// pointer, which is either made for it (onTabTearOff) or, for a window's only
// tab, its own window.
//
// A window dragged by its title bar is moved by the system, which keeps the
// mouse until the end (and offers its snapping). If its only tab is in that
// title bar, a drag of it starts as the pointer comes over another strip:
// the system goes on moving the window, invisible while the tab is in a strip.
class TabDrag {
public:
    // From a tab control whose reorder drag went far enough across its strip;
    // pointer in window coordinates. Returns false, changing nothing, if the
    // tab can't tear off (refused, or a drag is going on already).
    static bool begin(TabControl& control, SDL_Point pointer);

    // The system moves window, or has moved it: see watchWindowMoves()
    static void windowMoved(Window& window, WindowMove what, SDL_Point screen);

    // An event for any window while the drag lasts; true if it was used up.
    // done() is true once the drag has ended (and its callbacks have run).
    bool handleEvent(const SDL_Event& event);
    bool done() const { return done_; }

    // The application quits, or a window goes: ends the drag where it is
    void abandon();

    TabDrag(const TabDrag&)            = delete;
    TabDrag& operator=(const TabDrag&) = delete;
    ~TabDrag();

private:
    TabDrag(Application& app, TabControl& origin);

    void takeHints();
    bool windowsOpen() const; // Those it needs
    SDL_Point screenPointer(const SDL_Event& event) const;
    void move(SDL_Point screen);
    void attach(TabControl& target, SDL_Point screen); // Into target's strip, from the floating window
    void detach(SDL_Point screen);                     // Out of the strip, into the floating window
    void dragIn(TabControl& control, SDL_Point screen); // The reorder drag in the strip it is attached to
    void finish(SDL_Point screen);
    void cancel();
    void showFloating(bool show);
    void placeFloating(SDL_Point screen);
    void restoreHints();
    void end(); // Lets go of the hints; done() from now on
    bool stillOver(const TabControl& control, SDL_Point screen) const;
    static SDL_Rect dropArea(const TabControl& control); // Where its strip takes a tab, in its window; empty for nowhere
    TabControl* targetAt(SDL_Point screen) const; // A strip of the group under the pointer; null if none
    bool isOpen(const Window* window) const;      // One of the application's, still open

    Application& app_;
    std::string group_;
    TabItem* item_         = nullptr;
    TabControl* origin_    = nullptr; // Where the tab came from
    Window* originWindow_  = nullptr;
    int originIndex_       = 0;
    Window* input_         = nullptr; // Gets the mouse: the window the drag began in
    TabControl* holder_    = nullptr; // The tab control the tab is in now
    Window* holderWindow_  = nullptr; // Its window
    bool attached_         = false;   // In holder_'s strip; else floating in floating_
    Window* floating_      = nullptr; // Follows the pointer while the tab is in no strip
    TabControl* floatingTabs_ = nullptr;
    bool madeWindow_       = false;   // floating_ came from onTabTearOff; else it is input_
    SDL_Point grab_        = {0, 0};  // The pointer from the floating window's top-left
    SDL_Point startPosition_ = {0, 0}; // Where the floating window was, if it is input_
    bool wasMaximized_     = false;   // It was maximized, and restored for the drag
    SDL_Rect entered_      = {0, 0, 0, 0}; // holder_'s dropArea() as the tab went in, in its window
    int grabAlong_         = 0;       // The pointer along the tab, from its start
    bool systemMoves_      = false;   // The system moves floating_, the window dragged by its title bar
    bool released_         = false;   // By the system: finish() is to come
    bool done_             = false;

    // Windows shown and raised during the drag don't take the keyboard focus
    // (and with it the mouse) from input_; restored at the end
    bool hintsSet_ = false;
    std::string showHint_, raiseHint_;
    bool hadShowHint_ = false, hadRaiseHint_ = false;
};

} // namespace detail
} // namespace velo
