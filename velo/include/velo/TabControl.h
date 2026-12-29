#pragma once

#include "velo/Image.h"
#include "velo/TextBox.h"
#include "velo/Widget.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace velo {

class TabStrip;
class Window;

namespace detail {
class TabDrag;
}

// --- TabItem ---
// One page of a TabControl: a header, shown on its tab, and the page's content,
// its children (stacked like in a plain container).
class TabItem : public Widget {
public:
    explicit TabItem(std::string header = "") : header_(std::move(header)) {}

    void setHeader(const std::string& header) {
        if (header == header_) return;
        header_      = header;
        fittedWidth_ = -1;
        invalidate(); // A new header can change the tab's size
    }
    const std::string& header() const { return header_; } // In full, also while its tab shows it cut short

    // The header as its tab was last drawn: cut short with an ellipsis ("…")
    // if it didn't fit the tab control's max tab width
    // (TabControl::setMaxTabWidth()); header() until then, or without a limit
    const std::string& shownHeader() const { return fittedWidth_ >= 0 ? fitted_ : header_; }

    // An icon before the header on its tab; null for none. Monochrome, only its
    // shape counts, drawn in the header's color.
    static constexpr int kIconSize = 16; // Logical pixels
    static constexpr int kIconGap  = 8;  // Between the icon and the header
    const std::shared_ptr<const Image>& icon() const { return icon_; }
    void setIcon(std::shared_ptr<const Image> icon) {
        if (icon == icon_) return;
        icon_ = std::move(icon);
        invalidate(); // Its tab gets longer or shorter
    }
    int iconSize() const { return iconSize_; }
    void setIconSize(int size) { setField(iconSize_, std::max(size, 1)); }
    bool isMonochromeIcon() const { return monochromeIcon_; }
    void setMonochromeIcon(bool monochrome) { setField(monochromeIcon_, monochrome, false); }

    // Whether its tab has a close button while the tab control shows them
    // (see TabControl::setCloseButtons()); true by default
    bool isClosable() const { return closable_; }
    void setClosable(bool closable) { setField(closable_, closable); }

    // Its tooltip and context menu belong to its tab: over the page, the tab control's apply
    Widget* contextTargetAt(int, int) override { return parent() ? parent() : this; }
    bool contextCoversChildren() const override { return false; }

private:
    friend class TabControl;
    friend class detail::TabDrag;

    // The header cut short to width with font, kept until either or the header changes
    const std::string& fitHeader(TTF_Font* font, int width) {
        if (width != fittedWidth_ || font != fittedFont_) {
            fitted_      = ellipsize(font, header_, width);
            fittedFont_  = font;
            fittedWidth_ = width;
        }
        return fitted_;
    }

    std::string header_;
    bool closable_       = true;
    bool monochromeIcon_ = false;
    int iconSize_        = kIconSize;
    std::shared_ptr<const Image> icon_;
    TextMeasureCache measured_;
    CachedText cache_;
    std::string fitted_; // From fitHeader()
    detail::FontKey fittedFont_;
    int fittedWidth_      = -1;         // -1: drawn in full
    int textWidth_        = 0;          // From the last measure, no more than textRoom_
    int textRoom_         = kUnbounded; // The most the header may take, from the max tab width
    int pos_              = 0;          // The tab's start along the strip, in strip coordinates
    int least_            = 0;          // The least length that shows it whole, from the last measure
    int size_             = 0;          // The tab's length along the strip: least_, or more (TabControl::fitTabs())
    float slide_          = 0.0f;       // How far past pos_ it is drawn while it slides there
};

// ============================================================================
// TAB CONTROL (Pages Behind a Strip of Tabs)
// ============================================================================
// Shows one TabItem at a time, picked with a strip of tabs along one side:
// horizontal tabs at the top or bottom, vertical tabs on the left or right.
// Three looks (TabStyle):
//  - Folder (the default): bordered tabs with rounded outer corners, like Qt's
//    (Fusion) tabs. The selected tab stands out and joins a framed pane around
//    the page; the others sit lower and darker. The pane pads the page by
//    kPanePadding.
//  - Selector: the selected tab is shaded and marked with an accent bar, like
//    Windows 11's selector bars; a line separates the strip from the page.
//  - Joined: like a web browser's tabs. The strip is darker than the window,
//    and the selected tab has the window's color, running into the page (or
//    the toolbar, or whatever is there) without a line; the others are just
//    their headers, with a thin line between them.
// Each look comes in two sizes (Sizes): kRegular, and kCompact with shorter
// tabs, less room around their headers and the smaller caption font (13 px
// rather than 16) for them. The page gets the same room in both.
// The other pages are laid out with no size, so their widgets take no clicks
// and are no tab stops, and are not drawn.
//  - Mouse: pressing a tab selects it. With allowReorder, dragging a tab along
//    the strip moves it, the others sliding aside to make room; Esc cancels
//    the drag. With allowRename, double-clicking
//    the selected tab edits its header in place. The wheel scrolls a strip whose
//    tabs don't fit.
//  - Keys while focused: Left/Right (Up/Down for vertical tabs) select the
//    previous or next tab, Home/End the first or last; F2 renames the selected
//    tab with allowRename.
//  - Keys anywhere inside (also on a widget in a page; see Window): Ctrl+Tab and
//    Ctrl+PgDn select the next tab, Ctrl+Shift+Tab and Ctrl+PgUp the previous one,
//    wrapping around. With allowReorder, Ctrl+Shift+PgUp/PgDn move the selected
//    tab back or forward.
//  - Renaming: a text box over the tab edits the header, in the caption font
//    when compact. A click in it right after the double-click places the caret
//    (it doesn't count as a third click). Enter or moving the
//    focus away (a click elsewhere, Tab, another window) keeps the new name, Esc
//    keeps the old one; an empty name is ignored. Keys the box doesn't use end
//    the edit and then work as usual, except Up/Down, which do nothing.
// A page's widget that is focused when its tab is hidden loses the focus to the
// tab control, and focusing a widget on a hidden page from code shows its page.
// The tab control only takes focus from clicks on its tabs, not on the page.
// A disabled TabItem's tab is greyed out, can't be pressed or renamed, and the
// keys skip it; setSelectedIndex() still selects it, showing its disabled page.
// setMaxTabWidth() limits how long a tab gets: a longer header is cut short
// with an ellipsis, though renaming edits it in full. setMinTabWidth() makes
// short tabs longer while there is room for it.
// With setCloseButtons(true), closable tabs get a close button at their end;
// clicking it, or middle-clicking the tab, closes the tab (see closeTab()). A
// click on a close button doesn't select the tab or take the focus.
// A TabItem's tooltip and context menu show over its tab, not over its page;
// Shift+F10 opens the selected tab's menu (or the tab control's) below it.
// The strip can be hidden (StripVisibility), always or while there is only one
// tab: the selected page then takes the whole control, without the line or the
// folder style's pane. Ctrl+Tab and the other keys that work anywhere inside
// still switch pages, but the tab control is no tab stop, and the keys for its
// strip (arrows, Home, End, F2) do nothing.
//
// The strip can also live outside the control, in a TabStrip bound to it (see
// there): the control then shows only its pages.
//
// Tabs can be dragged between windows, as in a web browser, among tab controls
// of the same non-empty dragGroup, out of those that allowTearOff:
//  - Tearing off: pulling a dragged tab more than kTearOffDistance across the
//    strip asks onTabTearOff for a window, which the application creates (and
//    may size with a WindowPlacement); VeloUI moves the tab into that window's
//    tab control of the same drag group, and the window follows the pointer,
//    keeping the tab under it, until the button is released. A null window
//    refuses: the drag stays a reorder until the button is released. The only
//    tab of a window has nothing to tear off from: the whole window follows
//    the pointer instead, and at once if the tab is in its title bar.
//  - Dropping: while the pointer is over the strip of a tab control of the
//    group in another window (or back over the strip it came from), the tab
//    joins that strip, the other tabs making room as in a reorder, and the
//    window that followed the pointer hides; that window comes to the front.
//    Moving more than kTearOffDistance off the strip takes the tab out again.
//    Releasing there leaves the tab in that strip, selected; releasing
//    anywhere else leaves the window that followed the pointer where it is.
//  - Esc cancels: the tab goes back to its place, the window made for it
//    closes (its onClosed runs) and a window that followed the pointer goes
//    back to where it was.
//  - Once the button is released, onTabMovedOut runs on the tab control the
//    tab came from and onTabMovedIn on the one it is in, if those differ, or
//    onTabMoved if the tab only changed places. A window made for the tab that
//    it left is closed; a window left without tabs is the application's to
//    close, e.g. from onTabMovedOut.
// Under the hood, the window the drag began in keeps getting the mouse; the
// Application follows the pointer in screen coordinates (see docs/testing.md
// for driving a drag in tests). Hidden strips (StripVisibility) take no tabs.
//
// Its children are its TabItems, in tab order: add them with addTab() or in
// markup and remove them with removeTab(), not with addChild() and
// removeChild(). It is as large as its strip (if shown in it) and its largest
// page, so switching tabs doesn't resize it.
class TabControl : public Widget {
public:
    enum class Placement { Top, Bottom, Left, Right }; // Side of the tab strip
    enum class TabStyle { Folder, Selector, Joined };  // How the tabs and page look
    enum class StripVisibility { Always, Multiple, Never }; // Multiple: only with two or more tabs

    // The sizes of the tabs, in logical pixels
    struct Sizes {
        int tabHeight;     // Horizontal strip (at least), and each vertical tab
        int textGap;       // Above and below a horizontal tab's header together, at least
        int paddingX;      // Either side of a horizontal tab's header
        int minTabWidth;
        int verticalInset; // Either side of a vertical tab's header, room for the accent bar
        int minStripWidth; // Vertical strip
        int folderDrop;    // Folder style: how much lower than the selected tab the others sit
        int closeButton;   // A close button's width and height, square
    };
    static constexpr Sizes kRegular = {36, 12, 12, 48, 16, 96, 3, 20};
    static constexpr Sizes kCompact = {28, 8, 8, 40, 10, 72, 2, 16};

    static constexpr int kDragThreshold  = 4;   // Pointer movement that turns a press on a tab into a drag
    static constexpr int kWheelStep      = 48;  // Strip scrolled per wheel notch
    static constexpr int kMinRenameWidth = 120; // Rename box over a narrower horizontal tab
    static constexpr int kPanePadding    = 8;   // Folder style: inside the pane's border, around the page
    static constexpr int kJoinedInset    = 4;   // Joined style: the strip above the tabs (beside vertical ones)
    static constexpr int kCloseGlyph     = 8;   // The cross on a close button
    static constexpr int kTearOffDistance = 24; // Across the strip, from where a dragged tab tears off

    bool allowReorder   = false; // Tabs can be dragged to another place
    bool allowRename    = false; // Double-click or F2 edits a tab's header
    bool allowTearOff   = false; // Tabs can be dragged out into a window (needs allowReorder and a dragGroup)

    // Tabs move between windows only among tab controls of the same drag
    // group; empty, the default, keeps them in this one
    std::string dragGroup;

    // A tab is being torn off: return the window it should go into, made
    // for it, with a tab control of the same drag group, or null to refuse.
    // index is the tab's, screen the pointer, in SDL screen coordinates.
    std::function<Window*(int index, SDL_Point screen)> onTabTearOff;

    // After a drag between windows ended: the tab at index left this tab
    // control (it had that index here), or arrived as the tab at index
    std::function<void(int index)> onTabMovedOut;
    std::function<void(int index)> onTabMovedIn;

    // After the user changed them, not after setSelectedIndex(), moveTab() or setHeader()
    std::function<void()> onSelectionChanged;
    std::function<void(int from, int to)> onTabMoved; // A tab moved from index from to index to
    std::function<void(int index)> onTabRenamed;      // The tab at index has a new header

    // The user asked to close the tab at index, with its close button or a
    // middle-click, or code called closeTab(). Return false to keep it, e.g.
    // to ask about unsaved changes first and remove it later with
    // removeTab(); without a handler, or returning true, the tab is removed.
    std::function<bool(int index)> onTabCloseRequested;

    TabControl() = default;
    ~TabControl() override;

    Placement placement() const { return placement_; }
    void setPlacement(Placement placement) { setField(placement_, placement); }

    TabStyle tabStyle() const { return tabStyle_; }
    void setTabStyle(TabStyle style) { setField(tabStyle_, style); } // The folder style's pane takes room

    bool isCompact() const { return compact_; }
    void setCompact(bool compact) { // kCompact sizes and the caption font, also in the rename box
        setField(compact_, compact);
        if (editor_) editor_->setCaptionFont(compact);
    }
    const Sizes& sizes() const { return compact_ ? kCompact : kRegular; }

    // Whether the strip shows: Always (the default), only with two or more tabs
    // (Multiple), or Never, e.g. for pages switched from code
    StripVisibility stripVisibility() const { return stripVisibility_; }
    void setStripVisibility(StripVisibility visibility);
    bool isStripShown() const; // With the current tabs, in the control or its TabStrip; the layout follows

    // The TabStrip that shows its tabs elsewhere; null while the strip is part
    // of the control. Bind one with TabStrip::setTabControl().
    TabStrip* tabStrip() const { return stripWidget_; }

    // A close button at the end of each closable tab (TabItem::setClosable())
    bool hasCloseButtons() const { return closeButtons_; }
    void setCloseButtons(bool show) { setField(closeButtons_, show); }

    // The longest a tab can be, in logical pixels, its padding and close
    // button included; for vertical tabs, the strip's width. A header too long
    // for it is cut short with an ellipsis ("…"), only where drawn: header()
    // and renaming keep it whole (see TabItem::shownHeader()). It never cuts a
    // tab below minTabWidth (minStripWidth). 0, the default: no limit.
    int maxTabWidth() const { return maxTabWidth_; }
    void setMaxTabWidth(int logical) { setField(maxTabWidth_, std::max(logical, 0)); }

    // The shortest a horizontal tab is while the strip has room, in logical
    // pixels, its padding and close button included. As the strip fills up,
    // the minimum goes down, the same for every tab, so that they still fit,
    // until each is only as long as its header needs; from then on the strip
    // scrolls. No more than maxTabWidth(), and no less than minTabWidth, which
    // 0, the default, leaves as the minimum. For vertical tabs, the least
    // width of the strip.
    int minTabWidth() const { return minTabWidth_; }
    void setMinTabWidth(int logical) { setField(minTabWidth_, std::max(logical, 0)); }

    // Adds a page with content (may be null) as the last tab. The first tab added
    // is selected.
    TabItem& addTab(std::string header, std::unique_ptr<Widget> content = nullptr);

    // Takes the tab at index out and returns it; null if there is none. The
    // window lets go of its widgets first (see Widget::removeChild()). If it
    // was selected, the next tab is, or the one before if it was the last.
    // No callbacks run.
    std::unique_ptr<TabItem> removeTab(int index);

    // Adds item, one taken out with removeTab(), with its header, page,
    // tooltip, context menu and state, as the tab at index (clamped; -1: the
    // last). Also into a tab control in another window, at another scale: its
    // widgets start over there, nothing pressed, hovered or focused. getById()
    // finds widgets in it in neither window. Doesn't select it, unless it is
    // the only tab; the selection stays on the same tab. Like removeTab(), it
    // ends a drag or rename in progress; no other callbacks run. item must not
    // be null.
    TabItem& insertTab(std::unique_ptr<TabItem> item, int index = -1);

    // Closes the tab at index as its close button does: asks
    // onTabCloseRequested, then removes the tab unless that returned false.
    // Also works for tabs without a close button, e.g. for a Close Tab menu
    // item (Ctrl+W). Returns true if the tab was removed. A close by the user
    // that selects another tab calls onSelectionChanged.
    bool closeTab(int index);

    int tabCount() const { return static_cast<int>(children.size()); }
    TabItem* tab(int index) const; // Null if index is out of range
    int indexOf(const Widget& item) const; // -1 if item isn't one of its tabs

    int selectedIndex() const { return selected_; } // -1 without tabs
    TabItem* selectedTab() const { return tab(selected_); }
    void setSelectedIndex(int index); // Clamped to the tabs

    // Moves the tab at from to index to (both clamped), keeping the selection on
    // the same tab
    void moveTab(int from, int to);

    // Edits the header of the tab at index in place, as a double-click does.
    // Needs allowRename; the window only sends keys to its focused widget, so
    // focus the tab control (its TabStrip, if it has one) first. Returns false
    // if it can't start.
    bool startRename(int index);
    void endRename(bool keep); // Keeps or drops the new name; does nothing unless renaming
    bool isRenaming() const { return renaming_ >= 0; }
    int renamingIndex() const { return renaming_; } // -1 unless renaming
    TextBox& renameBox() { return ensureEditor(); } // The box that edits the header

    bool isDragging() const { return dragging_; } // A tab is being dragged

    // The tab strip, the page area and a tab's rect, in window coordinates, from
    // the last layout. A tab can be partly or wholly outside the strip while the
    // strip scrolls; a dragged tab's rect is where it is drawn, following the pointer,
    // and so is that of a tab sliding into its place.
    // While the strip is hidden, its rect and the tabs' and close buttons' are empty.
    // With a TabStrip, the strip is the TabStrip's bounds (empty while it or
    // the tab control is hidden).
    SDL_Rect stripRect() const { return stripBox(); }
    const SDL_Rect& pageRect() const { return content_; }
    SDL_Rect tabRect(int index) const;
    int tabAt(int x, int y) const; // The tab at x, y; -1 if none
    SDL_Rect closeButtonRect(int index) const; // Empty if the tab has no close button
    int closeButtonAt(int x, int y) const;     // The usable tab whose close button is at x, y; -1 if none
    int stripOffset() const { return offset_; } // How far the strip is scrolled

    // Ctrl+Tab and the other keys that work anywhere inside it. Returns true if used.
    bool handleTabKey(const SDL_KeyboardEvent& key);

    bool showsChild(const Widget& child) const override { return &child == selectedTab(); }
    // Also with the strip hidden or in a TabStrip: the focus from a page that is
    // hidden comes here, where Ctrl+Tab still works, though Tab skips it
    bool acceptsFocus() const override { return true; }
    bool inTabOrder() const override { return stripInside(); }
    bool takesFocusAt(int x, int y) const override {
        return !stripWidget_ && usable(tabAt(x, y)) && closeButtonAt(x, y) < 0;
    }
    Widget* contextTargetAt(int x, int y) override; // The TabItem of the tab at x, y
    SDL_Rect contextAnchor() const override;        // The selected tab, where it is visible
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    bool wantsTextInput() const override { return isRenaming() && !stripWidget_; }
    bool handleTextInput(std::string_view input) override;
    SDL_Rect textInputArea() const override { return isRenaming() && editor_ ? editor_->bounds : bounds; }
    Uint64 nextTick() const override;
    bool tick(Uint64 now) override;
    void layout(const SDL_Rect& rect) override;
    void offsetBounds(int dx, int dy) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    void focusChanged(bool focused) override;

private:
    friend class TabStrip;
    friend class detail::TabDrag;

    // The strip's parts that a TabStrip shares
    void attachStrip(TabStrip* strip);         // Binds or (null) unbinds it, ending a drag or rename
    SDL_Point measureStrip(const LayoutContext& ctx, int room); // Measures the headers, for a strip room long; {length, thickness}
    void placeStrip();                          // After the strip's rect changed
    bool handleStripEvent(const SDL_Event& e, bool& dirty); // True if the strip used the event up
    bool handleStripKey(const SDL_KeyboardEvent& key);
    void stripFocusChanged(bool focused);
    void renderStrip(RenderContext& ctx);
    bool stripInside() const { return isStripShown() && !stripWidget_; } // The strip takes room in the control
    bool stripFocused() const; // The control, or its TabStrip
    SDL_Rect stripBox() const; // Where the strip is now: in the control or the TabStrip; empty while hidden

    bool vertical() const { return placement_ == Placement::Left || placement_ == Placement::Right; }
    TabItem& item(int index) const { return static_cast<TabItem&>(*children[index]); }
    bool usable(int index) const { return tab(index) && item(index).isEnabled(); } // Its tab can be picked
    int usableTabAt(int x, int y) const {
        const int index = tabAt(x, y);
        return usable(index) ? index : -1;
    }
    int closeButtonIn(int index, int x, int y) const {
        return index >= 0 && !dragging_ && contains(closeButtonRect(index), x, y) ? index : -1;
    }
    int nextUsable(int from, int step, bool wrap) const; // The next usable tab after from; -1 if none

    void select(int index, bool byUser);
    void arrangePages();   // The selected page in the content area, the others with no size
    int fitTabs(int room); // The tabs' sizes in a strip room long; returns their length together
    int minTab() const;    // minTabWidth() within its bounds, or a vertical strip's; in pixels of the last measure
    void placeTabs();      // Tab positions along the strip, from their sizes
    int stripLength() const;
    int stripView() const; // The strip's visible length
    bool scrollStrip(int to);
    void scrollToTab(int index);
    void placeEditor();
    void measureHeader(TabItem& tab, const LayoutContext& ctx); // Sizes the tab at ctx's scale
    bool hasCloseButton(const TabItem& tab) const { return closeButtons_ && tab.closable_; }
    // At scale: a TabStrip measured before the control knows the scale from its own pass
    int closeRoom(const TabItem& tab, float scale) const {
        return hasCloseButton(tab) ? scaled(sizes().closeButton, scale) : 0;
    }
    int closeRoom(const TabItem& tab) const { return closeRoom(tab, scale()); }
    // The icon and the gap after it
    static int iconRoom(const TabItem& tab, float scale) {
        if (!tab.icon_) return 0;
        return scaled(tab.iconSize_, scale) + (tab.header_.empty() ? 0 : scaled(TabItem::kIconGap, scale));
    }
    // Where the tab is drawn: the folder style's other tabs sit lower, and the joined style's all do
    SDL_Rect tabFace(int index) const;
    bool tabEnabled(const TabItem& tab) const; // Drawn enabled: not while the control or its TabStrip is disabled
    bool closeByUser(int index);       // closeTab(), calling onSelectionChanged
    // The headers' font: the caption font when compact; null for the body font
    template <typename Context> TTF_Font* headerFont(const Context& ctx) const {
        return compact_ ? ctx.captionFont : nullptr;
    }
    void renderTab(RenderContext& ctx, int index);
    void renderFolderTab(RenderContext& ctx, int index);
    void renderJoinedTab(RenderContext& ctx, int index);
    void renderPane(RenderContext& ctx); // The folder style's frame around the page
    void renderHeader(RenderContext& ctx, int index, const SDL_Rect& face, SDL_Color color);
    void renderCloseButton(RenderContext& ctx, int index, SDL_Color color);
    bool folder() const { return tabStyle_ == TabStyle::Folder; }
    bool joined() const { return tabStyle_ == TabStyle::Joined; }
    // r with its edge on the strip's side of the control (the top edge for Top
    // tabs) moved out by stripSide, and the opposite edge by pageSide
    SDL_Rect growAcross(SDL_Rect r, int stripSide, int pageSide) const;
    int along(int x, int y) const { return vertical() ? y : x; }
    int across(int x, int y) const { return vertical() ? x : y; }
    int stripStart() const {
        const SDL_Rect strip = stripBox();
        return vertical() ? strip.y : strip.x;
    }

    bool movesWindow() const; // The only tab, in its window's title bar: dragging it moves the window
    void beginDrag();
    void dragTo(int pointer);
    void endDrag(bool keep);
    void settleDrag(int to); // The dragged tab is let go of and slides into place at index to; no callbacks
    bool tearsOff(int x, int y) const; // A drag to x, y is far enough across the strip to tear off
    void movePage(int from, int to); // Reorders the children; no callbacks

    // Tabs sliding along the strip to their new places after a reorder by the
    // user: only where they are drawn (and hit), their pos_ is there already
    template <typename Change> void slideTabs(Change change) { // change moves or removes tabs
        for (int i = 0; i < tabCount(); ++i) item(i).slide_ += static_cast<float>(item(i).pos_);
        change();
        for (int i = 0; i < tabCount(); ++i) item(i).slide_ -= static_cast<float>(item(i).pos_);
        startSliding();
    }
    void startSliding(); // Or there at once without animations
    void stopSliding();
    bool slide(Uint64 now); // A frame of it; true to repaint
    void updateHot();       // From pointer_

    Placement placement_ = Placement::Top;
    TabStyle tabStyle_   = TabStyle::Folder;
    bool compact_        = false;
    bool closeButtons_   = false;
    int maxTabWidth_     = 0; // Logical; 0: no limit
    int minTabWidth_     = 0; // Logical; 0: only the sizes' own
    StripVisibility stripVisibility_ = StripVisibility::Always;
    TabStrip* stripWidget_ = nullptr; // Shows the strip elsewhere
    int selected_ = -1;
    int hot_      = -1; // The tab under the pointer
    int offset_   = 0;  // How far the strip is scrolled along
    SDL_Rect strip_   = {0, 0, 0, 0}; // In the control; a TabStrip's bounds are used instead
    SDL_Rect pane_    = {0, 0, 0, 0}; // Beside the strip: the page with its line, or the folder style's frame
    SDL_Rect content_ = {0, 0, 0, 0}; // The shown page
    int thickness_    = kRegular.tabHeight; // Of the strip, across it, from the last measure
    bool laidOut_     = false;
    float wheelRest_  = 0; // Fractions of a pixel left from smooth (touchpad) scrolling

    // A press on a tab, and dragging it
    int pressed_   = -1; // The pressed tab, until release
    int pressAt_   = 0;  // Pointer along the strip at the press
    int pressAcross_ = 0; // And across it
    int grab_      = 0;  // Pointer's distance from the tab's start at the press
    bool dragging_ = false;
    int dragFrom_  = 0;  // The dragged tab's index when the drag started
    int dragStart_ = 0;  // Where the dragged tab is drawn, in strip coordinates
    bool tearOffRefused_ = false; // onTabTearOff refused during this press

    // Sliding (see slideTabs())
    bool settling_    = false; // The selected tab was dragged and is on its way into place: drawn as while dragged
    Uint64 slideDue_  = 0;     // The next frame; 0: nothing moves
    Uint64 slideLast_ = 0;     // The last one; 0: not yet
    SDL_Point pointer_ = {-1000000, -1000000};

    // Close buttons: the tab whose button is under the pointer, the one whose
    // button is pressed, and a middle-pressed tab, until release
    int closeHot_      = -1;
    int closePressed_  = -1;
    int middlePressed_ = -1;

    // Renaming
    TextBox& ensureEditor();
    std::unique_ptr<TextBox> editor_; // Allocated lazily on first rename or renameBox() call
    int renaming_     = -1;
    int renameClicks_ = 0; // Of the double-click that started renaming: not the box's clicks
    bool hasMeasured_ = false;

    LayoutContext metrics_; // From the last measure pass, to re-measure a renamed header
};

// ============================================================================
// TAB STRIP (A Tab Control's Tabs, Placed Elsewhere)
// ============================================================================
// Shows the tabs of the TabControl it is bound to wherever it is placed, e.g.
// in the title bar (Window::setTitleBarWidget()), the menu bar's row
// (MenuBar::setTrailing()) or a toolbar, and the tab control then shows only
// its pages. The tabs look and work as they would in
// the control: its placement, style, compact sizes, close buttons, min and max tab
// width, reordering and renaming apply, and so do its callbacks. The strip
// draws only the tabs, without the selector style's line or the folder style's
// pane. In a menu bar's row with a bottom line (MenuBar::setBottomLine()),
// folder tabs at the Top sit on that line and the selected one is drawn over
// it, joining the page below as it would join the pane; setOpenOntoLine(false)
// keeps the line unbroken under every tab, the selected one still lighter and
// a little higher. Joined tabs do the same there, and in the title bar the
// whole bar gets the strip's color (see showsJoinedTabs()); anywhere else that
// is only behind the strip.
//  - Mouse: selecting, dragging, closing, double-clicking to rename and the
//    wheel, as in the tab control. A press on a tab focuses the strip.
//  - Keys while the strip is focused: those of a focused tab control (arrows,
//    Home, End, F2, Ctrl+Tab...). Ctrl+Tab and the like still work from the
//    widgets on the pages, through the tab control.
//  - Tooltips and context menus: over a tab, its TabItem's, or else the tab
//    control's (ContextMenu::target() is the TabItem); over the rest of the
//    strip, the strip's own. Shift+F10 opens the selected tab's.
// It follows the tab control's StripVisibility: while the strip isn't shown
// (StripVisibility::Multiple with one tab), it takes no room, draws nothing
// and is no tab stop. It is as long as its tabs and as thick as the strip.
// It draws nothing while the tab control is hidden. A disabled strip greys out
// its tabs and takes no input.
//
// Binding works both ways: tabControl() and TabControl::tabStrip(). A tab
// control has one strip at most: binding another unbinds the first. Either
// one destroyed unbinds the other; remove both, or unbind them, together.
class TabStrip : public Widget {
public:
    explicit TabStrip(TabControl* control = nullptr) { setTabControl(control); }
    ~TabStrip() override;

    TabControl* tabControl() const { return control_; }
    void setTabControl(TabControl* control); // Null unbinds; the tabs go back into the control

    // Whether the selected folder or joined tab is drawn over a menu bar's bottom line
    // under the strip, opening onto the page below; on by default. Off, the
    // line runs unbroken under every tab.
    bool opensOntoLine() const { return openOntoLine_; }
    void setOpenOntoLine(bool open) { setField(openOntoLine_, open, false); }

    // Tabs of the joined style show here now. A title bar with the strip in
    // its main widget is then drawn in Theme::tabStripBg, unless the theme has
    // a titleBarBg; without tabs to show, it looks as it does without a strip.
    bool showsJoinedTabs() const { return control_ && control_->joined() && control_->isStripShown(); }

    bool acceptsFocus() const override { return control_ != nullptr; }
    bool inTabOrder() const override { return control_ && control_->isStripShown(); }
    bool takesFocusAt(int x, int y) const override;
    Widget* contextTargetAt(int x, int y) override; // The TabItem of the tab at x, y
    SDL_Rect contextAnchor() const override;        // The selected tab, where it is visible
    bool dragsWindowAt(int x, int y) const override { return !control_ || control_->tabAt(x, y) < 0; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    bool wantsTextInput() const override { return control_ && control_->isRenaming(); }
    bool handleTextInput(std::string_view input) override;
    SDL_Rect textInputArea() const override;
    Uint64 nextTick() const override;
    bool tick(Uint64 now) override;
    void layout(const SDL_Rect& rect) override;
    void offsetBounds(int dx, int dy) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    void focusChanged(bool focused) override;

private:
    friend class TabControl;

    // Folder or joined style with Top placement, right above a menu bar's bottom line
    // (MenuBar::setBottomLine()), and opensOntoLine(): the selected tab is
    // drawn over the line
    bool drawsOverLine() const;
    bool inTitleBar() const;

    TabControl* control_ = nullptr;
    bool openOntoLine_   = true;
};

} // namespace velo
