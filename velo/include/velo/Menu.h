#pragma once

#include "velo/Widget.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace velo {

// ============================================================================
// MENU BAR & DROPDOWN MENUS
// ============================================================================

// --- Shortcut: a keyboard accelerator such as Ctrl+O ---
// Matches presses of the unshifted key with exactly these Ctrl/Shift/Alt
// modifiers, so Ctrl+Shift+S matches although SDL reports the key as 'S'.
struct Shortcut {
    SDL_Keycode key = SDLK_UNKNOWN;
    bool ctrl       = false;
    bool shift      = false;
    bool alt        = false;

    bool valid() const { return key != SDLK_UNKNOWN; }
    bool matches(const SDL_KeyboardEvent& e) const;
};

// "Ctrl+Shift+S", "Alt+Enter", "F5", "Del" (case-insensitive). Keys are a single
// character or one of F1-F24, Enter, Esc, Space, Tab, Backspace, Del, Ins,
// Home, End, PgUp, PgDn, Up, Down, Left, Right. Returns an invalid Shortcut if
// any part is unknown.
Shortcut parseShortcut(std::string_view text);

// --- MenuItem: a top-level menu (File, Help) or a command inside one ---
// The header marks its access key with an underscore, as in "_File" or "E_xit";
// "__" is a literal underscore.
class MenuItem : public Widget {
public:
    std::function<void()> onClick;
    bool checkable = false; // Activating toggles isChecked()

    explicit MenuItem(std::string_view header);
    static std::unique_ptr<MenuItem> separator();

    void setChecked(bool checked); // Shows a check mark, also if not checkable
    bool isChecked() const { return checked_; }

    void setHeader(std::string_view header);
    const std::string& getText() const { return text_; } // Header without the access key marker
    char accessKey() const { return accessKey_; }        // Lowercase ASCII; 0 if none

    // Shown right-aligned in the dropdown and, if parseShortcut understands it,
    // activates the item from the keyboard
    void setShortcut(std::string text);
    const std::string& getShortcutText() const { return shortcutText_; }
    const Shortcut& getShortcut() const { return shortcut_; }

    bool isSeparator() const { return separator_; }

    // Commands inside a top-level menu (nested submenus are not supported)
    MenuItem* addItem(std::unique_ptr<MenuItem> item);
    const std::vector<std::unique_ptr<MenuItem>>& items() const { return items_; }

    // Toggles isChecked() if checkable, then calls onClick. MenuBar does this
    // for the user; calling it directly works too.
    void activate();

private:
    friend class MenuBar;

    bool selectable() const { return isEnabled() && !separator_; }

    bool checked_ = false;
    std::string text_;
    char accessKey_   = 0;
    int accessIndex_  = -1; // Byte offset of the access key in text_
    std::string shortcutText_;
    Shortcut shortcut_;
    bool separator_   = false;
    std::vector<std::unique_ptr<MenuItem>> items_;

    // Measured by MenuBar
    SDL_Point textSize_     = {0, 0};
    SDL_Point shortcutSize_ = {0, 0};
    int accessX_            = 0; // Access key underline, relative to the text
    int accessW_            = 0;
    SDL_Rect dropdown_      = {0, 0, 0, 0}; // Top-level menus: rect of the open dropdown
    TextMeasureCache measuredText_, measuredShortcut_, measuredPrefix_, measuredKey_;
    CachedText textCache_, shortcutCache_;
};

// --- MenuBar: a row of top-level menus with dropdowns drawn over the content ---
// Behaves like a native Windows menu bar:
//  - Mouse: press a header to open its menu and press it again to close; while
//    a menu is open, hovering another header switches to it. An item activates
//    when the button is released over it, so press-drag-release works. A click
//    anywhere outside closes the menu and is not passed on.
//  - Keyboard: tap the left Alt key (or F10) to focus the bar, Alt+letter to
//    open a menu by its access key. Left/Right move between menus,
//    Up/Down/Home/End between items (skipping separators and disabled items),
//    Enter/Space activate, a letter activates the item with that access key,
//    Esc steps back out. Access keys are underlined while Alt is held or the
//    menu is keyboard driven. Right Alt is left alone, as it is AltGr on many
//    keyboard layouts.
//  - Shortcuts of enabled items work whenever no menu is open.
//  - Disabling the open menu, or the bar, closes the menu; disabling the
//    highlighted item only clears the highlight. A disabled bar takes no input.
// Activated items are queued and run by runPendingCommands(), which Window calls
// after repainting, so a command that blocks (e.g. a modal dialog) never shows
// above a stale dropdown.
//
// All geometry, including the open dropdown, is in window coordinates. By
// default render() draws the dropdown inside the window, below the bar and
// within its width. Window instead shows it in a popup window: it clears
// dropdownInWindow, sets the monitor's work area as the dropdown area, and
// draws the dropdown itself with renderDropdown().
class MenuBar : public Widget {
public:
    static constexpr int kHeight = 28;

    bool dropdownInWindow = true; // render() draws the open dropdown

    MenuBar();

    MenuItem* addMenu(std::unique_ptr<MenuItem> menu);
    const std::vector<std::unique_ptr<MenuItem>>& menus() const { return menus_; }

    bool isOpen() const { return openIndex_ >= 0; }
    int openIndex() const { return openIndex_; }         // -1 if no dropdown is open
    int hotIndex() const { return hotIndex_; }           // Highlighted header; -1 if none
    int highlightedItem() const { return itemIndex_; }   // In the open dropdown; -1 if none
    bool accessKeysVisible() const { return altHeld_ || keyboardCues_; }

    // True while a menu is open or the bar has keyboard focus: all input then
    // belongs to the menu, and nothing else should react to it
    bool capturesInput() const { return isOpen() || focused_; }

    // Closes any open menu and leaves keyboard mode (e.g. when the window loses focus)
    void close();

    // Closes the open menu if it, or the bar, has been disabled since, leaves
    // keyboard mode the same way, and clears the highlight of a disabled item.
    // Returns true if anything changed. handleEvent() does this first; Window
    // also does it before it decides whether the menu captures an event.
    bool closeDisabled();

    // Activates the items chosen since the last call that are still enabled;
    // returns true if any ran
    bool runPendingCommands();

    // The enabled item whose shortcut matches the key press, if any
    MenuItem* findShortcut(const SDL_KeyboardEvent& key) const;

    // Something else used a key press: a held Alt no longer counts as a tap on
    // its own, so releasing it doesn't focus the bar
    void cancelAltTap() { altTap_ = false; }

    // Where dropdowns may appear, in window coordinates (may extend beyond the
    // window). Dropdowns stay inside it, shifted left at its right edge, and open
    // upwards when there is no room below, like native menus.
    void setDropdownArea(const SDL_Rect& area);

    // The open dropdown, in window coordinates; null if no menu is open
    const SDL_Rect* openDropdown() const { return isOpen() ? &menus_[openIndex_]->dropdown_ : nullptr; }

    // Draws the open dropdown with origin, in window coordinates, at the
    // target's top-left: {0, 0} for the window itself, the dropdown's own
    // position for a popup window that holds just the dropdown
    void renderDropdown(RenderContext& ctx, SDL_Point origin);

    bool handleEvent(const SDL_Event& e) override;
    void layout(const SDL_Rect& rect) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    bool handleKeyDown(const SDL_KeyboardEvent& key);
    bool handleKeyUp(const SDL_KeyboardEvent& key);
    bool handleMouseMotion(int x, int y);
    bool handleMouseDown(int x, int y, Uint8 button);
    bool handleMouseUp(int x, int y, Uint8 button);

    void closeMenus(); // Like close(), but keeps track of a held Alt key
    bool canOpen(int index) const; // Enabled and has items
    void open(int index, bool highlightFirst);
    void focusBar(int index); // Keyboard mode on the bar itself, no dropdown
    void choose(MenuItem& item);
    void moveHighlight(int step); // In the open dropdown, wrapping, skipping unselectable items
    int adjacentMenu(int from, int step) const; // Next menu that can open, wrapping
    int menuAt(int x, int y) const;
    int itemAt(int x, int y) const;
    int menuWithAccessKey(char key) const;
    MenuItem* openMenu() const { return isOpen() ? menus_[openIndex_].get() : nullptr; }
    void placeDropdowns(); // Positions every dropdown and its items for the bar and area

    void renderText(RenderContext& ctx, MenuItem& item, int x, int y, SDL_Color color, TTF_Font* font);

    std::vector<std::unique_ptr<MenuItem>> menus_;
    std::vector<MenuItem*> pending_;
    int openIndex_      = -1;
    int hotIndex_       = -1;
    int itemIndex_      = -1;
    bool focused_       = false; // Keyboard mode: Left/Right move along the bar
    bool keyboardCues_  = false; // Underline access keys until the menu closes
    bool altHeld_       = false;
    bool altTap_        = false; // Alt is down and nothing else happened yet
    SDL_Rect dropdownArea_ = {0, 0, 0, 0};
    bool hasDropdownArea_  = false; // Otherwise dropdowns stay within the bar's width
};

} // namespace velo
