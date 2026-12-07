#pragma once

#include "velo/Image.h"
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

namespace detail {

// A dropdown's place, and what is known of its items' sizes: part of MenuItem
// and ContextMenu (Menu.cpp)
struct MenuBox {
    SDL_Rect rect  = {0, 0, 0, 0}; // Where it shows, in window coordinates: less tall than its items when cut to fit
    SDL_Point size = {0, 0};       // What its items take, border and padding included
    int scroll     = 0;            // Pixels of its items scrolled out at the top
    size_t measured = 0;           // Its first items, measured so far; the rest follow while it is open
    size_t wanted   = 0;           // How many to have measured by the next layout
    size_t shownFirst = 0, shownLast = 0; // The items last drawn, which hold textures
    bool sweep        = true;             // Others may hold textures too
    int maxTextW      = 0;                // Running max widths across [0, measured) for incremental batches
    int maxShortcutW  = 0;
    size_t separators = 0;                // Cached separator count for incremental batches
    float measuredScale     = 0.0f;
    TTF_Font* measuredFont  = nullptr;
    uint64_t measurePass    = 0;
    bool incremental        = false;      // Next measure() may resume from measured

    int maxScroll() const { return size.y > rect.h ? size.y - rect.h : 0; }
};

} // namespace detail

// --- MenuItem: a top-level menu (File, Help) or a command inside one ---
// The header marks its access key with an underscore, as in "_File" or "E_xit";
// "__" is a literal underscore.
//
// An item inside a menu that has items of its own opens them as a submenu,
// beside its menu, and shows an arrow in place of a shortcut. Choosing it opens
// the submenu rather than activating it, so its onClick, shortcut and check
// mark go unused; the items of the submenu work as in any menu, and can have
// submenus too.
//
// Items of one menu with the same group are exclusive, like radio buttons:
// checking one unchecks the others of the group in that menu (items of other
// menus are left alone), and a checked one shows a dot rather than a check
// mark. Activating an unchecked one checks it before onClick runs; activating
// the checked one changes nothing and doesn't call onClick. Code may leave a
// group with none checked.
//
// The items can change at any time, also while their menu is open: see
// insertItem(), removeItem() and setItems().
//
// A menu taller than the screen scrolls, and a menu of any number of items
// opens at once: see MenuLevels.
class MenuItem : public Widget {
public:
    std::function<void()> onClick;
    bool checkable = false; // Activating toggles isChecked(); implied by a group
    std::string group;      // Empty: no group

    explicit MenuItem(std::string_view header);
    static std::unique_ptr<MenuItem> separator();

    bool isCheckable() const { return checkable || !group.empty(); }

    // Shows a check mark (a dot in a group), also if not checkable. Checking
    // an item of a group unchecks the others of the group in its menu.
    void setChecked(bool checked);
    bool isChecked() const { return checked_; }

    void setHeader(std::string_view header);
    const std::string& getText() const { return text_; } // Header without the access key marker
    char accessKey() const { return accessKey_; }        // Lowercase ASCII; 0 if none

    // The text as it is, underscores and all, with no access key: for names
    // that aren't the program's own, such as files and folders. In a menu
    // whose items have no access keys, typing finds an item (see MenuLevels).
    void setText(std::string_view text);

    // Drawn in a heavier font (TextStyle::CaptionStrong), e.g. the default
    // command, or the item that is the current one
    bool isBold() const { return bold_; }
    void setBold(bool bold);

    // An image left of the text, centered in the gutter a check mark takes,
    // kIconSize logical pixels (scaled with the window, see Image::draw());
    // null for none. It is drawn in its own colors, dimmed while the item is
    // disabled, or as a mask in the text's color with setIconMonochrome(true),
    // so a single-color icon follows the theme. A checked item with an icon
    // shows the icon in a frame rather than a check mark or dot. An icon takes
    // no room, as the gutter is there for every item, so items with and
    // without one line up and the menu keeps its size; setting one, also
    // while the menu is open, only repaints it. Only items in a menu show
    // theirs, not a menu bar's top-level menus.
    static constexpr int kIconSize = 16;
    const std::shared_ptr<const Image>& icon() const { return icon_; }
    void setIcon(std::shared_ptr<const Image> icon);
    bool isIconMonochrome() const { return iconMonochrome_; }
    void setIconMonochrome(bool monochrome) { setField(iconMonochrome_, monochrome, false); }

    // Shown right-aligned in the dropdown and, if parseShortcut understands it,
    // activates the item from the keyboard
    void setShortcut(std::string text);
    const std::string& getShortcutText() const { return shortcutText_; }
    const Shortcut& getShortcut() const { return shortcut_; }

    bool isSeparator() const { return separator_; }

    // The commands of a top-level menu, or of a submenu. addItem() adds at
    // the end, insertItem() before the item at index (at the end past it).
    // removeItem() takes the item at index out, with its own items, and
    // returns it; null if index is out of range. Its window lets go of it as
    // for Widget::removeChild(), getById() no longer finds it, its shortcut
    // stops working, and a command chosen from it that hasn't run yet
    // doesn't run. An item may remove itself from its onClick.
    //
    // The menu is measured again before it next shows. While it is open, the
    // highlight stays on its item; removing the highlighted item clears it,
    // and removing an item whose submenu is open closes that submenu. A
    // submenu left without items closes and its item becomes a command
    // (hasSubmenu() turns false); a top-level menu or context menu left
    // without items closes. Removing a group's checked item leaves the group
    // with none checked.
    //
    // setItems() replaces them all at once, the old ones leaving as with
    // removeItem(): the way to fill a menu again while it is open, e.g. with
    // what a worker thread found, as the menu stays open unless items is
    // empty; its highlight is cleared and it scrolls back to its top.
    // clearItems() is setItems() with none. Both take 20,000 items in their
    // stride, where removing them one by one would not.
    MenuItem* addItem(std::unique_ptr<MenuItem> item);
    MenuItem* insertItem(size_t index, std::unique_ptr<MenuItem> item);
    std::unique_ptr<MenuItem> removeItem(size_t index);
    void setItems(std::vector<std::unique_ptr<MenuItem>> items);
    void clearItems();
    const std::vector<std::unique_ptr<MenuItem>>& items() const { return items_; }
    bool hasSubmenu() const { return !items_.empty(); } // Inside a menu: opens its items as a submenu

    // Toggles isChecked() if checkable, then calls onClick. MenuBar does this
    // for the user; calling it directly works too.
    void activate();

private:
    friend class MenuBar;
    friend class ContextMenu;
    friend class MenuLevels;
    friend struct MenuDropdown; // Measures, places and draws dropdowns of items (Menu.cpp)

    bool selectable() const { return isEnabled() && !separator_; }
    void uncheckGroup(); // The others of its group in its menu
    detail::MenuBox& submenuBox();
    const detail::MenuBox* existingBox() const { return box_.get(); }
    // owner's items changed (owner is an item or a context menu): tells the
    // menu bar or context menu owner belongs to, as MenuLevels::itemsChanged()
    // describes. With index -1 they were all replaced, and removed holds the
    // old ones.
    static void itemsChanged(Widget& owner, const std::vector<std::unique_ptr<MenuItem>>& items, int index,
                             bool inserted, const Widget* removed);

    bool checked_ = false;
    bool bold_    = false;
    bool iconMonochrome_ = false;
    std::shared_ptr<const Image> icon_;
    std::string text_;
    char accessKey_   = 0;
    int accessIndex_  = -1; // Byte offset of the access key in text_
    std::string shortcutText_;
    Shortcut shortcut_;
    bool separator_   = false;
    std::vector<std::unique_ptr<MenuItem>> items_;

    // Measured by MenuBar / MenuDropdown (cached directly by font pointer without duplicating strings)
    SDL_Point textSize_             = {0, 0};
    SDL_Point shortcutSize_         = {0, 0};
    int accessX_                    = 0; // Access key underline, relative to the text
    int accessW_                    = 0;
    TTF_Font* measuredTextFont_     = nullptr;
    TTF_Font* measuredShortcutFont_ = nullptr;
    std::unique_ptr<detail::MenuBox> box_; // Allocated lazily for top-level menus and submenus
    CachedText textCache_, shortcutCache_;
};

// --- MenuLevels: the open dropdown of a menu bar or context menu, and its submenus ---
// What MenuBar and ContextMenu share while a dropdown is open: the highlighted
// items, and the mouse and keys that act on them. Level 0 is the menu's
// dropdown; each open submenu adds a level, beside the item that opened it,
// which stays highlighted. Keys act on the top level. Items and the level 0
// box belong to the owner and must outlive the open dropdown; boxes are read
// where they are when used, so the owner can place them again while open (and
// then calls placeSubmenus()). Coordinates are window coordinates. This is
// part of MenuBar and ContextMenu, not meant for use on its own.
//
// Hovering an item with a submenu opens it after kHoverDelay; hovering another
// item of a lower level highlights it at once but waits as long before closing
// the submenu, so the pointer can cross other items on its way into it.
// Coming back to the open submenu, or to its item, in time keeps it.
//
// Scrolling: a level whose items need more height than its box has (the
// owner cuts the box to the screen) scrolls. An arrow shows at each end that
// has more, kScrollArrowHeight tall: the pointer held over one scrolls that
// way, faster the longer it stays, and a press on it scrolls a page. The
// wheel scrolls the level under the pointer (the top one, away from them)
// kWheelItems items a notch, and moving the highlight with the keys brings it
// into view. Scrolling a level closes the submenus beyond it. Only the items
// in view are drawn and hold textures.
//
// Measuring: a level's first kMeasureFirst items are measured when it opens
// and the rest while it is open, kMeasureBatch with each tick, so a menu of
// any number of items opens at once; it widens if a later item needs it.
//
// Typing: in a level none of whose items has an access key, such as a menu of
// file names, typing highlights the next item whose text starts with what was
// typed in the last kTypeAheadTime (ASCII letters in either case), from the
// item after the highlighted one; a letter typed again goes on to the next
// item starting with it. Space is part of the text while one is being typed.
class MenuLevels {
public:
    using Items = std::vector<std::unique_ptr<MenuItem>>;

    static constexpr Uint64 kHoverDelay = 400; // Milliseconds, Windows' default menu show delay
    static constexpr int kScrollArrowHeight = 16;   // Logical pixels
    static constexpr int kWheelItems        = 3;
    static constexpr Uint64 kScrollInterval = 50;   // Milliseconds between steps under a held arrow
    static constexpr Uint64 kScrollSpeedUp  = 800;  // The step doubles each time the arrow was held this long
    static constexpr size_t kMeasureFirst   = 512;
    static constexpr size_t kMeasureBatch   = 1024;
    static constexpr Uint64 kTypeAheadTime  = 1000; // Milliseconds

    bool isOpen() const { return !levels_.empty(); }
    // Opens items at box as the only level, scrolled to its top;
    // highlightFirst highlights the first selectable item, as when opened
    // from the keyboard
    void open(const Items& items, detail::MenuBox& box, bool highlightFirst);
    void close() {
        levels_.clear();
        due_ = scrollDue_ = 0;
    }

    // Where submenus go: inside area, sized for scale; constrainY keeps them
    // within its height too (else only its width). Then placeSubmenus() places
    // the open ones again, beside their items wherever level 0 now is.
    void setArea(const SDL_Rect& area, bool constrainY, float scale);
    void placeSubmenus();

    int count() const { return static_cast<int>(levels_.size()); } // Open levels: 0 while closed
    const SDL_Rect& box(int level) const { return levels_[level].box->rect; }
    int highlighted(int level = 0) const; // The level's highlighted item; -1 if none or not open
    bool contains(int x, int y) const;    // Over an open level
    int scrollOffset(int level = 0) const;    // Pixels of the level's items scrolled out at its top; 0 if not open
    int maxScrollOffset(int level = 0) const; // As far as it scrolls: 0 unless its box was cut

    // Highlights the selectable item under the pointer, in the deepest level
    // there, none away from the levels, and starts the delay to open or close
    // a submenu; true if a highlight changed
    bool hover(int x, int y);
    // A press on an item with a submenu opens it at once, and one on a scroll
    // arrow scrolls a page; true if it did
    bool press(int x, int y);
    // The wheel turned notches away from the user (towards: negative) with
    // the pointer at x, y; true if a level scrolled
    bool wheel(int x, int y, int notches);
    // The command a release there chooses: a selectable item without a
    // submenu; null if none (an item with a submenu stays open)
    MenuItem* commandAt(int x, int y) const;

    // A hover's delay, an arrow held or items left to measure: when tick()
    // should run (SDL_GetTicks() milliseconds), 0 for never; tick() opens or
    // closes the submenu, or scrolls, if now is past it, true if it did
    Uint64 nextTick() const;
    bool tick(Uint64 now);

    // Items of an open level are still to be measured: asks for the next
    // batch, which the owner's next layout measures; true if so (the owner
    // then invalidates its layout). measureSubmenus() is for that layout:
    // it measures the open submenus, whose items the owner's own pass may
    // not have reached.
    bool measureMore();
    void measureSubmenus(const LayoutContext& ctx, float scale, uint64_t pass = 0);

    // Keys act on the top level: Up/Down/Home/End move the highlight
    // (skipping separators and disabled items) and PgUp/PgDn move it by what
    // the box shows, Enter/Space choose the
    // highlighted item (not on a repeat, so Enter held on whatever opened the
    // menu doesn't choose for it), a letter chooses the item with that access
    // key or, if several have it, moves the highlight to the next of them; in
    // a level without access keys, typing finds an item (see above).
    // Choosing an item with a submenu opens it with its first item
    // highlighted, as Right does; Left and Esc close a submenu. Returns false
    // for any other key, a letter with Ctrl or on a repeat, Right on an item
    // without a submenu, and Left and Esc in level 0. Sets chosen to a command
    // chosen; the owner queues it and closes.
    bool handleKey(const SDL_KeyboardEvent& key, SDL_Keycode sym, MenuItem*& chosen);

    // Closes a submenu whose item has been disabled since, and clears the
    // highlight of an item disabled since; true if anything changed
    bool clearDisabledHighlight();

    // An item was inserted into items at index, or (inserted false) the one
    // at index was removed: an open level of items keeps its highlight on
    // its item, a removed item's open submenu closes, and so does a submenu
    // left without items. The owner closes level 0 if that is left empty.
    void itemsChanged(const Items& items, int index, bool inserted);
    // All of items were replaced: an open level of them loses its highlight
    // and scrolls to its top, and its submenu closes
    void itemsReplaced(const Items& items);

    // Draws one level, or with level -1 every level, with origin, in window
    // coordinates, at the target's top-left; cues underlines access keys,
    // shadow adds a drawn shadow
    void render(RenderContext& ctx, SDL_Point origin, bool cues, bool shadow, int level = -1) const;

private:
    struct Level {
        const Items* items;
        detail::MenuBox* box;
        int highlighted;
        int parent; // Its item in the level below; -1 for level 0
    };

    int levelAt(int x, int y) const; // The deepest open level there; -1 if none
    int selectableAt(int level, int x, int y) const;
    int arrowAt(int level, int x, int y) const;   // -1 on its up arrow, 1 on its down arrow, else 0
    bool scrollTo(int level, int offset);         // Clamped; closes the submenus beyond it; true if it moved
    void reveal(int level, int item);             // Scrolls the item into view, clear of the arrows
    void scrollIntoView(int level, int item);     // reveal() for a level that scrolls
    void holdArrow(int level, int arrow);         // The pointer is over that arrow (0: over none)
    int pageItem(int level, int direction) const; // The item PgUp (-1) or PgDn (1) highlights
    bool typeAhead(int level, char c, Uint64 now);
    bool typing(Uint64 now) const { return !typed_.empty() && now - typedAt_ <= kTypeAheadTime * 1000000; }
    bool opensSubmenu(int level, int item) const;
    // Level becomes the top one with item highlighted, opening its submenu if
    // it has one; an item's submenu that is open already stays
    void switchTo(int level, int item, bool highlightFirst);
    void openSubmenu(int level, int item, bool highlightFirst);
    void placeSubmenu(int level); // Level >= 1, beside its item
    bool restorePath(int below);  // Levels under below highlight the items of the open submenus again
    void schedule(int level, int item);
    bool hoverLevels(int x, int y);  // hover() with submenus open, or none
    bool closeDisabledSubmenus();    // For clearDisabledHighlight()
    void chooseItem(int level, int item, MenuItem*& chosen); // Sets chosen to a command; an item's submenu opens

    std::vector<Level> levels_;
    SDL_Rect area_    = {0, 0, 0, 0};
    bool constrainY_  = false;
    float scale_      = 1.0f;
    Uint64 due_       = 0; // A hover's pending switchTo(dueLevel_, dueItem_), at this time
    int dueLevel_     = 0;
    int dueItem_      = -1;
    SDL_Point pointer_  = {0, 0}; // Where hover() last saw it over or beside a level that scrolls, or submenus
    bool hasPointer_    = false;  // Since the menu opened

    int scrollLevel_    = -1;     // The level whose arrow the pointer is held over
    int scrollArrow_    = 0;      // Which: -1 up, 1 down
    Uint64 scrollSince_ = 0;
    Uint64 scrollDue_   = 0;      // Its next step; 0 while over no arrow
    std::string typed_;           // Type-ahead: what was typed, in lowercase
    Uint64 typedAt_ = 0;          // Nanoseconds
};

// --- MenuCommands: the commands chosen from a menu bar or context menu, run later ---
// Part of MenuBar and ContextMenu, not meant for use on its own.
class MenuCommands {
public:
    void queue(MenuItem& item) { pending_.push_back(&item); }
    // Activates the queued items that are still enabled; true if any ran
    bool run() { return !pending_.empty() && runQueued(); }
    // removed is leaving its menu: it and the items inside it don't run, also
    // when a run is in progress
    void forget(const Widget& removed);

private:
    bool runQueued();

    std::vector<MenuItem*> pending_;
    std::vector<std::vector<MenuItem*>*> running_; // Runs in progress; a command may start another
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
//  - Submenus open beside their item, as MenuLevels describes: on hover after
//    a delay, at once on a press, Right, Enter or the access key. Left and Esc
//    close one; Right on an item without a submenu moves to the next menu.
//  - Shortcuts of enabled items work whenever no menu is open.
//  - Disabling the open menu, or the bar, closes the menu; disabling the
//    highlighted item only clears the highlight. A disabled bar takes no input.
//  - Hiding the bar (setVisible(false)) closes its menu too, and Window gives
//    it no row (its trailing widget is hidden with it). Item shortcuts still
//    work; Alt, F10, access keys and clicks don't bring it back.
//  - Hiding just the menus (setMenusVisible(false)) keeps the row, its
//    trailing widget and its bottom line; the menus then work as in a hidden
//    bar.
// Activated items are queued and run by runPendingCommands(), which Window calls
// after repainting, so a command that blocks (e.g. a modal dialog) never shows
// above a stale dropdown.
//
// All geometry, including the open dropdown, is in window coordinates. By
// default render() draws the dropdown inside the window, below the bar and
// within its width. Window instead shows it in a popup window: it clears
// dropdownInWindow, sets the monitor's work area as the dropdown area, and
// draws the dropdown itself with renderDropdown().
//
// The row can also hold a widget after the menus (setTrailing()), such as a
// TabStrip: it fills the rest of the row, right of the last header, and is
// drawn under an in-window dropdown. Window gives it the mouse input, focus,
// tooltips and context menus as it does the content, while no menu is open
// or has keyboard focus (capturesInput()); its tab stops come before the
// content's. Disabling the bar disables it too.
//
// setBottomLine() draws a 1 px line along the bottom of the whole row, under
// the menus and that widget, in Theme::menuBarLine. The line is part of the
// row (the bar stays kHeight tall): the widget's slot ends above it. A
// folder-style TabStrip there draws its selected tab over the line, leaving a
// gap under it, so the tab opens onto the page below; the other tabs sit on it.
class MenuBar : public Widget {
public:
    static constexpr int kHeight = 28;

    bool dropdownInWindow = true; // render() draws the open dropdown

    MenuBar();

    MenuItem* addMenu(std::unique_ptr<MenuItem> menu);
    const std::vector<std::unique_ptr<MenuItem>>& menus() const { return menus_; }

    // The widget after the menus, filling the rest of the row (the bar's
    // child); null for none. Replaces the one it had, which the window lets go
    // of first (see Widget::removeChild()), and returns it.
    std::unique_ptr<Widget> setTrailing(std::unique_ptr<Widget> widget);
    Widget* trailing() const { return children.empty() ? nullptr : children.front().get(); }
    SDL_Rect trailingSlot() const; // Its slot in the row, in window coordinates, from the last layout

    // Whether the top-level menus show in the row; true by default. Hidden,
    // their headers take no room and aren't drawn, so the trailing widget
    // starts where it would with no menus. The bottom line stays. Any open
    // menu closes and the bar leaves keyboard mode; only item shortcuts work,
    // as in a hidden bar.
    bool menusVisible() const { return menusVisible_; }
    void setMenusVisible(bool visible);

    // A line along the bottom of the row; off by default
    bool hasBottomLine() const { return bottomLine_; }
    void setBottomLine(bool show) { setField(bottomLine_, show); }
    SDL_Rect bottomLineRect() const; // In window coordinates, from the last layout; empty without the line

    bool isOpen() const { return openIndex_ >= 0; }
    int openIndex() const { return openIndex_; }         // -1 if no dropdown is open
    int hotIndex() const { return hotIndex_; }           // Highlighted header; -1 if none
    // Highlighted item of the open dropdown (level 0) or of an open submenu
    // (level 1 up); -1 if none
    int highlightedItem(int level = 0) const { return levels_.highlighted(level); }
    bool accessKeysVisible() const { return altHeld_ || keyboardCues_; }

    // Open levels: 0 while closed, 1 for the dropdown, one more per open submenu
    int openLevels() const { return levels_.count(); }
    // A level's rect, in window coordinates; null if it isn't open
    const SDL_Rect* levelRect(int level) const { return level < levels_.count() ? &levels_.box(level) : nullptr; }
    // How far a level is scrolled, in pixels, and how far it can be: 0 unless
    // its items need more height than the dropdown area has (see MenuLevels)
    int scrollOffset(int level = 0) const { return levels_.scrollOffset(level); }
    int maxScrollOffset(int level = 0) const { return levels_.maxScrollOffset(level); }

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

    // The enabled item whose shortcut matches the key press, if any, also in
    // submenus of enabled items
    MenuItem* findShortcut(const SDL_KeyboardEvent& key) const;

    // Something else used a key press: a held Alt no longer counts as a tap on
    // its own, so releasing it doesn't focus the bar
    void cancelAltTap() { altTap_ = false; }

    // Where dropdowns may appear, in window coordinates (may extend beyond the
    // window). Dropdowns stay inside it, shifted left at its right edge, and open
    // upwards when there is no room below, like native menus. One whose
    // items need more height than the area has is cut to it and scrolls: below
    // the bar, or above it, whichever has more room.
    void setDropdownArea(const SDL_Rect& area);

    // The open dropdown, in window coordinates; null if no menu is open
    const SDL_Rect* openDropdown() const {
        if (!isOpen()) return nullptr;
        const detail::MenuBox* box = menus_[openIndex_]->existingBox();
        return box ? &box->rect : nullptr;
    }

    // Draws the open dropdown with origin, in window coordinates, at the
    // target's top-left: {0, 0} for the window itself, the dropdown's own
    // position for a popup window that holds just the dropdown. In the window
    // (dropdownInWindow) it draws the open submenus too; otherwise Window
    // shows each in a popup of its own, drawn with renderLevel().
    void renderDropdown(RenderContext& ctx, SDL_Point origin);
    void renderLevel(RenderContext& ctx, int level, SDL_Point origin);

    // A hover's delay before a submenu opens or closes, a scroll arrow held,
    // and items left to measure. The LayoutContext overload measures progressive
    // batches in-place without invalidating the main window layout.
    Uint64 nextTick() const override { return levels_.nextTick(); }
    bool tick(Uint64 now) override;
    bool tick(Uint64 now, const LayoutContext& ctx);

    bool handleEvent(const SDL_Event& e) override;
    void layout(const SDL_Rect& rect) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    friend class MenuItem; // Tells it when items change (itemsChanged())

    void itemsChanged(const std::vector<std::unique_ptr<MenuItem>>& items, int index, bool inserted,
                      const Widget* removed);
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
    int adjacentMenu(int from, int step) const; // Next menu that can open, wrapping
    int menuAt(int x, int y) const;
    int menuWithAccessKey(char key) const;
    void placeDropdown(MenuItem& menu); // Positions one dropdown and its items for the bar and area
    void placeDropdowns();              // Positions the open dropdown and submenus for the bar and area

    std::vector<std::unique_ptr<MenuItem>> menus_;
    MenuCommands commands_;
    int openIndex_      = -1;
    int hotIndex_       = -1;
    MenuLevels levels_; // The open dropdown
    bool focused_       = false; // Keyboard mode: Left/Right move along the bar
    bool keyboardCues_  = false; // Underline access keys until the menu closes
    bool altHeld_       = false;
    bool altTap_        = false; // Alt is down and nothing else happened yet
    SDL_Rect dropdownArea_ = {0, 0, 0, 0};
    bool hasDropdownArea_  = false; // Otherwise dropdowns stay within the bar's width
    bool bottomLine_       = false;
    bool menusVisible_     = true;
};

// --- MenuInvocation: how a context menu was invoked (see ContextMenu::invocation()) ---
enum class MenuInvocation {
    Pointer,  // Opened by a right-click, or from code after a mouse press
    Keyboard, // Opened by Shift+F10 or the Menu key, or from code after a key press
    Shortcut, // An item's shortcut was pressed while the menu was closed; it didn't open
};

// --- ContextMenu: a menu that opens over a widget, from a right-click or the keyboard ---
// A widget gets one with Widget::setContextMenu() or a <ContextMenu> in its
// markup. Window opens it (see Window for which menu opens where), shows it in
// a popup window like a menu bar's dropdown, and passes it all input while it
// is open. Its items behave as in a dropdown:
//  - Mouse: hovering highlights an item; releasing the left or right button
//    over it activates it. A press anywhere outside only closes the menu.
//  - Keys: Up/Down/Home/End move the highlight (skipping separators and
//    disabled items), Enter/Space activate, a letter activates the item with
//    that access key (or cycles through several), Esc and Alt close the menu.
//    Opened from the keyboard, it highlights the first item and underlines
//    access keys.
//  - Submenus open beside their item as in a menu bar (see MenuLevels); Left
//    and Esc close one, and Window shows each in a popup of its own.
//  - A menu whose items need more height than the area has is cut to it and
//    scrolls, with the wheel, the arrows at its ends and the keys, and typing
//    finds an item in a menu without access keys (see MenuLevels).
// While the menu is closed, Window activates an item whose shortcut is pressed
// if the menu is the one Shift+F10 would open, or belongs to a widget around
// that (see Window); onOpening runs first, so the items fit the target.
// Commands are queued like the menu bar's and run once the closed menu has
// been repainted. A menu without items doesn't open. Disabling the widget it
// belongs to closes it.
class ContextMenu : public Widget {
public:
    // Runs just before the menu opens, e.g. to enable or check items for the
    // target (see target()), and before a shortcut activates an item. Items
    // added here count: a menu that is still empty afterwards doesn't open.
    std::function<void(Widget& target)> onOpening;

    // For a widget that drops menus down from several places, as a
    // BreadcrumbBar's chevrons do, and moves between them as a menu bar moves
    // between its menus. While the menu is open:
    //  - onPointerOutside runs when the pointer moves, away from the menu and
    //    its submenus, with where it is in window coordinates;
    //  - onUnusedKey runs for a key press the menu has no use for: Left in
    //    the menu itself, Right on an item without a submenu, and keys such
    //    as Tab and the function keys (not Esc and Alt, which close it).
    // Either may open the menu again elsewhere (Window::showDropdownMenu())
    // or close it, and returns true if it did something.
    std::function<bool(int x, int y)> onPointerOutside;
    std::function<bool(const SDL_KeyboardEvent& key)> onUnusedKey;

    // A command, MenuItem::separator() or an item with a submenu. The items
    // can change while the menu is open, as MenuItem::insertItem(),
    // removeItem() and setItems() describe; a menu left without items closes,
    // so setItems() is the way to fill an open menu again: it then grows or
    // shrinks where it is, and moves if it must to fit.
    MenuItem* addItem(std::unique_ptr<MenuItem> item);
    MenuItem* insertItem(size_t index, std::unique_ptr<MenuItem> item);
    std::unique_ptr<MenuItem> removeItem(size_t index);
    void setItems(std::vector<std::unique_ptr<MenuItem>> items);
    void clearItems();
    const std::vector<std::unique_ptr<MenuItem>>& items() const { return items_; }

    // The widget the menu opened for: the innermost widget under the pointer
    // (for a tab, its TabItem), or from the keyboard, the focused widget (a
    // tab control's selected tab). It is the widget the menu belongs to or one
    // inside it; for a shortcut, the target Shift+F10 would have. Kept once
    // the menu has closed, so its commands can use it; null until it first
    // opens. If it is removed from the tree, the target becomes the menu's
    // widget.
    Widget* target() const { return target_; }

    // How the menu was last invoked: opened by the pointer or the keyboard,
    // or not opened, for an item's shortcut. Set with target(), before
    // onOpening runs, and kept as target() is, so onOpening and the items'
    // onClick can tell a command chosen from the menu, which acts on what was
    // right-clicked, from its shortcut. Opened from code
    // (Window::showContextMenu() and showDropdownMenu()), it is Keyboard if
    // the last key or mouse button pressed was a key. Pointer until the menu
    // is first invoked.
    MenuInvocation invocation() const { return invocation_; }

    bool isOpen() const { return levels_.isOpen(); }
    int highlightedItem(int level = 0) const { return levels_.highlighted(level); } // In the menu or a submenu; -1 if none
    bool accessKeysVisible() const { return keyboardCues_; }
    const SDL_Rect* openRect() const { return isOpen() ? &box_.rect : nullptr; } // In window coordinates; null while closed

    // Open levels: 0 while closed, 1 for the menu, one more per open submenu
    int openLevels() const { return levels_.count(); }
    // A level's rect, in window coordinates; null if it isn't open
    const SDL_Rect* levelRect(int level) const { return level < levels_.count() ? &levels_.box(level) : nullptr; }
    // How far a level is scrolled, in pixels, and how far it can be: 0 unless
    // its items need more height than the area has (see MenuLevels)
    int scrollOffset(int level = 0) const { return levels_.scrollOffset(level); }
    int maxScrollOffset(int level = 0) const { return levels_.maxScrollOffset(level); }

    // Window opens it: runs onOpening, then measures the menu and places it
    // within area, below anchor's bottom-left corner, or above its top when
    // there's no room below, and ending at anchor's right edge when there's no
    // room to the right (a right-click's anchor is the pointer, with no size).
    // Where it fits neither below nor above, it goes as low as it fits,
    // covering the anchor; a menu taller than the area is cut to the area and
    // scrolls. A dropdown never covers its anchor: it is cut to the room below
    // or above, whichever is more, and scrolls there.
    // byKeyboard highlights the first item. Returns false, leaving the menu
    // closed, if it has no items or is disabled.
    bool open(Widget& target, const SDL_Rect& anchor, const SDL_Rect& area, const LayoutContext& ctx,
              bool byKeyboard, bool dropdown = false);
    void close();

    // Measures and places the open menu again, after its items changed
    void relayout(const LayoutContext& ctx);

    // While closed: if an item's shortcut matches the key press, runs
    // onOpening for target and queues the first enabled match, as if it were
    // chosen (runPendingCommands() activates it); true if it did. Nothing
    // happens, and target() and invocation() stay, if no item matches; if
    // only disabled ones do, onOpening has run (seeing target and Shortcut)
    // but they stay too.
    bool activateShortcut(Widget& target, const SDL_KeyboardEvent& key);

    // Closes the menu if it has been disabled since it opened (with the widget
    // it belongs to), and clears the highlight of an item disabled since.
    // Returns true if anything changed.
    bool closeDisabled();

    // Activates the items chosen since the last call that are still enabled;
    // returns true if any ran
    bool runPendingCommands();

    // While open: mouse input in window coordinates, and every key, which the
    // menu takes (handleKey() returns true)
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void render(RenderContext&) override {} // Its window draws the open menu with renderMenu()

    // A hover's delay before a submenu opens or closes, a scroll arrow held,
    // and items left to measure. The LayoutContext overload measures progressive
    // batches in-place without invalidating the main window layout.
    Uint64 nextTick() const override { return levels_.nextTick(); }
    bool tick(Uint64 now) override;
    bool tick(Uint64 now, const LayoutContext& ctx);

    // Draws the open menu with origin, in window coordinates, at the target's
    // top-left. inWindow draws its open submenus too, and a shadow, which a
    // popup window gets from the system; otherwise Window shows each submenu
    // in a popup of its own, drawn with renderLevel().
    void renderMenu(RenderContext& ctx, SDL_Point origin, bool inWindow);
    void renderLevel(RenderContext& ctx, int level, SDL_Point origin);

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override; // The open menu's size

private:
    friend class Window;   // Retargets the menu when its target leaves the tree
    friend class MenuItem; // Tells it when items change (itemsChanged())

    void itemsChanged(const std::vector<std::unique_ptr<MenuItem>>& items, int index, bool inserted,
                      const Widget* removed);
    void place(); // box_ for anchor_ and area_, and the items in it
    void choose(MenuItem& item);
    bool pointerOutside(int x, int y);            // Runs onPointerOutside
    void unusedKey(const SDL_KeyboardEvent& key); // Runs onUnusedKey


    std::vector<std::unique_ptr<MenuItem>> items_;
    MenuCommands commands_;
    Widget* target_    = nullptr;
    MenuInvocation invocation_ = MenuInvocation::Pointer;
    bool keyboardCues_ = false;
    MenuLevels levels_; // The open menu
    SDL_Rect anchor_   = {0, 0, 0, 0};
    SDL_Rect area_     = {0, 0, 0, 0};
    bool dropdown_     = false; // Drops down from anchor_, which it never covers
    detail::MenuBox box_;
};

} // namespace velo
