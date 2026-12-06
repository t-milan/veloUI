#pragma once

#include "velo/Image.h"
#include "velo/Menu.h"
#include "velo/TextBox.h"
#include "velo/Widget.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace velo {

// ============================================================================
// BREADCRUMB BAR (A Path as Buttons, Edited as Text)
// ============================================================================

// One step of the path: a folder, or whatever the app's places are
struct Crumb {
    std::string text;
    std::shared_ptr<Image> icon; // Drawn before the text; null for none
    bool hasMenu = true;         // Its chevron is a button that opens a menu
};

// --- BreadcrumbBar: an address bar as in Windows Explorer ---
// Shows the app's crumbs left to right, each a flat button with its text
// (after its icon) and a chevron after it, a button of its own that drops down
// a menu, which the app fills: a folder's subfolders, say. A click beside the
// crumbs turns the bar into a text box to type a path in. The bar knows
// nothing of paths or files: the app sets the crumbs, fills the menus and
// says what the text box starts with. It looks like a text box (its border and
// background) and is as tall as one.
//
//  - A click on a crumb runs onCrumbClicked. The crumbs stay as they are
//    until the app sets others.
//  - A press on a chevron opens its menu below it, and the chevron points
//    down while it is open; a press on it again closes the menu. The menu is
//    a ContextMenu (see dropdownMenu()), emptied and then filled by
//    onCrumbMenuOpening just before it opens; one left empty doesn't open.
//    The app may fill it again while it is open, with ContextMenu::setItems().
//    While a menu is open, hovering another chevron, or the overflow button,
//    opens that one's menu instead, and Left and Right move to the previous
//    and next one's, as in a menu bar.
//  - A crumb with hasMenu false has no such button: between two crumbs its
//    chevron only separates them, and after the last crumb there is none.
//  - Too narrow for all the crumbs, the bar leaves out the first ones: an
//    overflow button at its start drops down a menu of them, nearest first,
//    and choosing one clicks its crumb. The last crumb always shows, its
//    text cut with an ellipsis if even that doesn't fit; a crumb with a cut
//    text shows the whole text as its tooltip. kEmptyRoom at the right end
//    stays free of crumbs, to click on.
//  - Editing: a click on the empty room, or beginEdit(), puts a text box in
//    place of the crumbs, holding the text the app set (setEditText()), all
//    of it selected, and focuses it. Enter runs onEditSubmitted and leaves
//    the box up: the app calls endEdit() when the text leads somewhere. Esc
//    ends the edit and runs onEditCancelled; so does the box losing the focus
//    to another widget (a click on one, Tab, the app moving it) and a press
//    anywhere outside the bar. A window that is only deactivated keeps the
//    edit. The box is a TextBox the app may reach (editBox()). Its
//    suggestion list (TextBox::setSuggestions()) is as wide as the bar;
//    Enter and Esc go to the open list first, and a chosen row runs
//    onEditSubmitted with its text, after onSuggestionChosen.
//  - Keys: the bar is one tab stop. While it has the focus, Left and Right
//    move a focus ring through the overflow button, the crumbs and their
//    chevrons, Home and End to the first and last of them; Enter or Space
//    clicks a crumb or opens a chevron's menu; Down and Alt+Down open the
//    menu of a chevron, or of a crumb's chevron. While editing, the text box
//    is the tab stop.
//  - A right-click opens the bar's context menu (setContextMenu()), with
//    contextCrumb() telling which crumb it was on.
//
// Crumbs are drawn in the body font, as the text box's text, and shaded like
// icon buttons (Theme::toolHover and toolPressed).
class BreadcrumbBar : public Widget {
public:
    static constexpr int kMinHeight     = 32;  // As TextBox::kMinHeight
    static constexpr int kDefaultWidth  = 160; // Without an explicit width; it stretches by default
    static constexpr int kEmptyRoom     = 40;  // Kept free of crumbs at the right end
    static constexpr int kCrumbPadding  = 6;   // Each side of a crumb's icon and text
    static constexpr int kChevronWidth  = 16;  // A chevron's button
    static constexpr int kOverflowWidth = 22;  // The overflow button
    static constexpr int kIconSize      = 16;
    static constexpr int kIconGap       = 6;   // Between a crumb's icon and its text
    static constexpr int kMinCrumbWidth = 32;  // The last crumb keeps this much however narrow the bar

    // A crumb was clicked, or chosen from the overflow menu
    std::function<void(size_t index)> onCrumbClicked;

    // The menu of crumb index's chevron is about to open: add its items
    // here. It was emptied first. Adding none leaves it closed.
    std::function<void(size_t index, ContextMenu& menu)> onCrumbMenuOpening;

    // Enter was pressed in the text box; the edit goes on until endEdit()
    std::function<void(const std::string& text)> onEditSubmitted;

    // The edit ended without endEdit(): Esc, the focus moving off the text
    // box, or a press outside the bar. Runs once the window has dealt with
    // the input that ended it.
    std::function<void()> onEditCancelled;

    BreadcrumbBar();
    ~BreadcrumbBar() override;

    // Replaces the crumbs. Closes an open crumb or overflow menu; an edit
    // goes on.
    void setCrumbs(std::vector<Crumb> crumbs);
    const std::vector<Crumb>& crumbs() const { return crumbs_; }

    // Draws the crumbs' icons as masks in the theme's text color, as
    // IconButton::setMonochrome() does
    bool monochromeIcons() const { return monochrome_; }
    void setMonochromeIcons(bool monochrome) { setField(monochrome_, monochrome, false); }

    // The menu the chevrons and the overflow button drop down: one menu,
    // filled for each opening. openMenuCrumb() is the crumb whose chevron
    // has it open; nullopt while it is closed or open for the overflow
    // button (isOverflowMenuOpen()).
    ContextMenu* dropdownMenu() const override { return menu_.get(); }
    std::optional<size_t> openMenuCrumb() const;
    bool isOverflowMenuOpen() const;

    // Opens the menu of a crumb's chevron, or of the overflow button, as a
    // press on it does; false if it isn't showing, the menu got no items, or
    // the window can't open a menu now (see Window::showDropdownMenu())
    bool openCrumbMenu(size_t index);
    bool openOverflowMenu();
    void closeMenu();

    // The crumb a right-click was on (its button or its chevron), or the one
    // with the focus ring when the keyboard opened the context menu; nullopt
    // beside the crumbs. Kept for the menu's commands.
    std::optional<size_t> contextCrumb() const { return contextCrumb_; }

    // The crumb whose button is at x, y (window coordinates); nullopt if none
    std::optional<size_t> crumbAt(int x, int y) const;

    // Editing. setEditText() says what beginEdit() puts in the text box,
    // such as the path the crumbs stand for; it doesn't change a box that is
    // up. beginEdit() shows the box with that text, selects it all and
    // focuses it; while editing, it selects the text there is. endEdit()
    // brings the crumbs back, the bar taking the focus if the box had it,
    // and runs no callback.
    const std::string& editText() const { return editText_; }
    void setEditText(std::string text) { editText_ = std::move(text); }
    void beginEdit();
    void endEdit();
    bool isEditing() const { return editing_; }
    TextBox* editBox() const;

    // Where the parts are, in window coordinates, from the last layout:
    // nullopt for a crumb that is in the overflow menu, for the chevron of
    // such a crumb or of one without a menu, and for the overflow button
    // while every crumb shows
    std::optional<SDL_Rect> crumbRect(size_t index) const;
    std::optional<SDL_Rect> chevronRect(size_t index) const;
    std::optional<SDL_Rect> overflowRect() const;

    // How many crumbs, from the first, are in the overflow menu
    size_t overflowCount() const { return firstShown_; }

    // Whether crumb index's text is cut with an ellipsis
    bool isCrumbCut(size_t index) const;

    bool acceptsFocus() const override { return true; }
    bool inTabOrder() const override { return !editing_; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    const std::string& toolTipAt(int x, int y, Uint64& part) override;
    SDL_Rect contextAnchor() const override;
    void layout(const SDL_Rect& rect) override;
    void offsetBounds(int dx, int dy) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    void focusChanged(bool focused) override;

private:
    class EditBox; // The text box: Enter and Esc, and the focus leaving it, come back to the bar

    enum class PartKind { None, Overflow, Crumb, Chevron, Separator };
    struct Part {
        PartKind kind = PartKind::None;
        size_t index  = 0;

        bool operator==(const Part& o) const { return kind == o.kind && (index == o.index || kind == PartKind::None); }
        bool operator!=(const Part& o) const { return !(*this == o); }
    };

    // What a crumb shows, from the last layout
    struct View {
        TextMeasureCache measured;
        CachedText text;
        std::string shown;                    // Its text, cut to fit
        int textWidth    = 0;                 // Of all of its text
        SDL_Rect rect    = {0, 0, 0, 0};      // Its button; empty while in the overflow
        SDL_Rect chevron = {0, 0, 0, 0};      // Its chevron, a button or not; empty for none
        bool cut         = false;
    };

    bool hasChevron(size_t index) const; // A button, or a separator before the next crumb
    void placeCrumbs();
    Part partAt(int x, int y) const;
    SDL_Rect partRect(const Part& part) const;
    bool showing(const Part& part) const;         // A button of the bar as it is laid out
    std::vector<Part> focusOrder() const;         // The buttons, left to right
    std::optional<size_t> crumbOf(const Part& part) const;
    Part menuPartOf(const Part& part) const;      // The button whose menu a key on part opens; None for none
    void checkFocusPart();                        // Onto a button that shows

    void clickCrumb(size_t index);
    bool openMenu(const Part& part);
    void fillMenu();
    bool menuHover(int x, int y);
    bool menuKey(const SDL_KeyboardEvent& key);

    void closeEdit(bool takeFocus);
    void cancelEdit(bool takeFocus, bool byKey);
    void submitEdit(const std::string& text);
    void editorLostFocus();

    std::vector<Crumb> crumbs_;
    std::vector<std::unique_ptr<View>> views_; // One per crumb
    size_t firstShown_ = 0;                    // The crumbs before it are in the overflow menu
    SDL_Rect overflow_ = {0, 0, 0, 0};         // The overflow button; empty while every crumb shows
    Part hot_, pressed_, focusPart_, menuPart_;
    bool pressedEmpty_ = false;                // The left button went down on the empty room
    std::optional<size_t> contextCrumb_;
    std::unique_ptr<ContextMenu> menu_;
    EditBox* editor_ = nullptr;                // Its only child, hidden unless editing
    std::string editText_;
    bool editing_    = false;
    bool monochrome_ = false;
    TTF_Font* font_  = nullptr;                // From the last measure, for cutting text
};

} // namespace velo
