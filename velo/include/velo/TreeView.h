#pragma once

#include "velo/Image.h"
#include "velo/Widget.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace velo {

class TreeView;

// --- TreeViewItem ---
// One node of a TreeView: a text, an optional icon, and the items under it,
// its children, shown below it, indented, while it is expanded. Add and remove
// them with addItem() and removeItem(), not with addChild() and removeChild().
// Its bounds cover its row and the rows of the items shown under it; items
// under a collapsed one have no size, so they take no clicks.
//
// Items are widgets for what widgets share: an id for getById(), a tooltip
// and context menu that show over its row (not over the items under it), and
// setEnabled(): a disabled item, and the items under it, are greyed out and
// can't be selected, expanded or collapsed by the user.
class TreeViewItem : public Widget {
public:
    explicit TreeViewItem(std::string text = "") : text_(std::move(text)) {}

    // Cut short with an ellipsis ("…") where the row is too narrow for it
    const std::string& text() const { return text_; }
    void setText(const std::string& text);

    // How the text looks, as PDF bookmarks can: bold (in TextStyle::BodyStrong's
    // font, CaptionStrong's in a compact tree view), italic, and in a color of its own instead of the theme's
    // textPrimary (nullopt). A disabled item's text is textDisabled all the same.
    bool isBold() const { return bold_; }
    void setBold(bool bold) { setField(bold_, bold); }
    bool isItalic() const { return italic_; }
    void setItalic(bool italic) { setField(italic_, italic); }
    const std::optional<SDL_Color>& textColor() const { return color_; }
    void setTextColor(std::optional<SDL_Color> color);

    // Drawn before the text, kIconSize square; null for none. In its own
    // colors, or in the text's color with TreeView::setMonochromeIcons().
    const std::shared_ptr<Image>& icon() const { return icon_; }
    void setIcon(std::shared_ptr<Image> icon);

    // Whether its row has a close button while the tree view shows them
    // (see TreeView::setCloseButtons()); true by default
    bool isClosable() const { return closable_; }
    void setClosable(bool closable) { setField(closable_, closable); }

    // Collapsing an item that holds the selected item selects it instead.
    // From code, no callbacks run (see TreeView).
    bool isExpanded() const { return expanded_; }
    void setExpanded(bool expanded);
    void expandAll();   // It and every item under it
    void collapseAll(); // It and every item under it

    // Shows an expand chevron although it has no items yet, for items whose
    // children are added when the user first expands it, in
    // TreeView::onExpanding (e.g. a folder's contents). Expanding it by the
    // user clears it; if no items were added then, the chevron goes.
    bool hasUnrealizedChildren() const { return unrealized_; }
    void setHasUnrealizedChildren(bool unrealized) { setField(unrealized_, unrealized); }

    // Whether it shows an expand chevron: it has items, or unrealized children
    bool isExpandable() const { return !children.empty() || unrealized_; }

    // Items under it. addItem() returns the item it added; removeItem() takes
    // the item at index out and returns it (null if there is none), the window
    // letting go of its widgets first (see Widget::removeChild()). If the
    // selected item was in it, the next item at its level is selected, or else
    // the one before, or else its parent; no callbacks run.
    TreeViewItem& addItem(std::string text);
    TreeViewItem& addItem(std::unique_ptr<TreeViewItem> item);
    TreeViewItem& insertItem(int index, std::unique_ptr<TreeViewItem> item); // index clamped to 0..itemCount()
    std::unique_ptr<TreeViewItem> removeItem(int index);
    void clearItems();
    int itemCount() const { return static_cast<int>(children.size()); }
    TreeViewItem* item(int index) const; // Null if index is out of range
    int indexOf(const TreeViewItem& item) const; // -1 if it isn't one of its items

    TreeViewItem* parentItem() const;           // Null for a top-level item
    TreeView* treeView() const { return tree_; } // Null until it is in one
    int depth() const;                          // 0 for a top-level item

    bool showsChild(const Widget&) const override { return expanded_; }
    bool contextCoversChildren() const override { return false; } // Its tooltip and menu are its row's
    void render(RenderContext&) override {}                       // The tree view draws its row

protected:
    SDL_Point measureContent(const LayoutContext&, SDL_Point) override { return {0, 0}; }

private:
    friend class TreeView;

    bool setSubtreeExpanded(bool expanded);

    std::string text_;
    std::shared_ptr<Image> icon_;
    bool expanded_   = false;
    bool unrealized_ = false;
    bool bold_       = false;
    bool italic_     = false;
    bool closable_   = true;
    std::optional<SDL_Color> color_;

    TreeView* tree_ = nullptr; // The tree view it is in, set for the whole subtree
    int row_        = 0;       // Its row, from the last time the shown rows were listed
    int depth_      = 0;
    TextMeasureCache measured_;
    int textWidth_        = 0; // From the last measure
    uint32_t textVersion_ = 0; // Bumped on setText() for TreeView's visible-slot pool
};

// ============================================================================
// TREE VIEW (Collapsible Hierarchy)
// ============================================================================
// A hierarchy of TreeViewItems, one row each, like Windows 11's tree view: an
// item's items show below it, indented, while it is expanded, and a chevron
// before its text expands or collapses it. One item at a time is selected:
// shaded and marked with an accent bar.
//
// It is as tall as its shown rows and as wide as the widest, so put it in a
// ScrollViewer to scroll a long tree (keyboard moves scroll the selected row
// into view). It draws only the rows in view, so large trees stay cheap. A
// row narrower than its text, as in a scroll viewer that doesn't scroll
// sideways (the default), cuts the text short with an ellipsis ("…").
//  - Mouse: pressing a row selects it and calls onItemClicked; pressing its
//    chevron expands or collapses it without selecting it. Double-clicking a
//    row expands or collapses it and calls onItemInvoked.
//  - Keys while focused: Up/Down select the previous or next row, Home/End
//    the first or last, PgUp/PgDn a page of rows up or down. Right expands
//    the selected item, or if it is expanded selects its first item; Left
//    collapses it, or if it is collapsed selects its parent. + and - (also on
//    the keypad) expand and collapse it, * on the keypad expands it and every
//    item under it. A letter or digit selects the next row starting with it.
//    Enter calls onItemInvoked, if set (otherwise Enter is left for the
//    default button). The keys skip disabled rows.
// Collapsing an item that holds the selected item selects it.
// Items are dragged out, and dropped on, once the app sets onDragStarting and
// onDragOver; a left press then selects on its release (see there, and
// docs/drag-and-drop.md).
// Shift+F10 and the Menu key open the selected item's context menu below its
// row, or the tree view's.
//
// Its children are its top-level items: add them with addItem() or in markup.
class TreeView : public Widget {
public:
    // The sizes of the rows, in logical pixels
    struct Sizes {
        int rowHeight;    // Of each row
        int indent;       // Per level
        int chevronWidth; // Room for the chevron, before every item's icon or text
        int chevronSize;  // The chevron glyph
        int iconGap;      // Between an icon and the text
        int paddingX;     // Before the chevron of a top-level row, and after the text
        int shadeInsetX;  // Between the row's sides and its shading (selected, hovered, focus ring)
        int shadeInsetY;  // Between the row's top and bottom and its shading
        int barHeight;    // The selected row's accent bar
        int closeButton;  // A close button's width and height, square
    };
    static constexpr Sizes kRegular   = {32, 20, 24, 12, 8, 8, 4, 2, 16, 20};
    static constexpr Sizes kCompact   = {20, 16, 16, 8, 4, 4, 2, 1, 12, 16};
    static constexpr int kIconSize    = 16; // Either way
    static constexpr int kCloseGlyph  = 8;  // The cross on a close button

    // After the user changed it, not after setSelectedItem() or a removal
    std::function<void()> onSelectionChanged;

    // Enter on the selected item, or a double-click on a row
    std::function<void(TreeViewItem& item)> onItemInvoked;

    // A left press on an item's row (not on its chevron), once the item is
    // selected; also if it already was, unlike onSelectionChanged. For
    // acting on a click but not on the arrow keys, which only select: a
    // document outline jumps to an item on a click, or on Enter with
    // onItemInvoked. Both presses of a double-click call it.
    std::function<void(TreeViewItem& item)> onItemClicked;

    // Before the user expands item, e.g. to add its items when it has
    // unrealized children. Not for setExpanded() from code.
    std::function<void(TreeViewItem& item)> onExpanding;

    // After the user expanded or collapsed item (see TreeViewItem::isExpanded())
    std::function<void(TreeViewItem& item)> onExpandedChanged;

    // The user asked to close item, with its close button or a middle-click
    // (while setCloseButtons(true) and item.isClosable()). Clicking a close
    // button doesn't select the item, expand or collapse it, or take the focus.
    std::function<void(TreeViewItem& item)> onItemCloseRequested;

    // --- Dragging items out, and dropping on items (see docs/drag-and-drop.md) ---

    // What a drop target answers: the effect and the drag image's label, the
    // item that shows as the target (null for none), and how:
    //  - On: the drop highlight on item (an accent outline, apart from the
    //    selection), for a drop into it
    //  - Before, After: an insertion line in the gap above or below item's
    //    row instead, for a drop between two items, as when the user reorders
    //    them. In the accent color, from the start of item's icon (its
    //    level's indent) to the row's right edge; before the first row and
    //    after the last it stays inside the tree view. Before an item and
    //    after the one above it are the same gap: the line is in the same
    //    place, starting at the level of the item answered.
    // An effect of none shows neither.
    struct DropFeedback : velo::DropFeedback {
        enum class Place { On, Before, After };
        TreeViewItem* item = nullptr;
        Place place        = Place::On;
    };
    using DropPlace = DropFeedback::Place;

    // A press on item's row (not on its chevron), with the left or the right
    // button, moved further than the system's drag distance: asks for what
    // to drag. nullopt refuses: no drag, and the press goes on as a press.
    // While it is set, a left press on a row neither selects the item nor
    // calls onItemClicked: the release does, over the same row, if no drag
    // began. So dragging a folder doesn't navigate to it. The chevron still
    // acts on the press, and so does the second press of a double-click.
    std::function<std::optional<DragData>(TreeViewItem& item, bool rightButton)> onDragStarting;

    // That drag ended: what the target did, none after Esc, the other button
    // or a drop that was refused
    std::function<void(const DropResult& result)> onDragFinished;

    // Makes the tree view a drop target. A drag, of this application or
    // another program, is over it: asked on each move and each change of the
    // modifier keys, and after the tree scrolled or an item expanded under
    // the drag. Find the item with itemAt(drag.at.x, drag.at.y), and which
    // part of its row the pointer is in with rowRect(). A drag held over a
    // collapsed item with a chevron for Application::DragTimes::expandDelay
    // expands it, as the user would (onExpanding, onExpandedChanged), unless
    // the last answer was Before or After an item: hovering over a gap to
    // reorder never opens a folder.
    std::function<DropFeedback(const DragOver& drag)> onDragOver;

    // The drag left the tree view or was cancelled, or was dropped where the
    // last answer was none; the highlight or line is gone
    std::function<void()> onDragLeave;

    // Dropped, with the effect last answered (copy, move or link). Copy what
    // the drag holds during the call; return what was done with it, for the
    // source.
    std::function<DropResult(const DragOver& drag, DropEffect effect)> onDrop;

    // The item that shows as the drop target, as last answered (null for
    // none, also after an effect of none), and how: with the highlight (On)
    // or with the insertion line before or after it
    TreeViewItem* dropItem() const { return dropItem_; }
    DropPlace dropPlace() const { return dropPlace_; }

    // In window coordinates, from the last layout: the insertion line, from
    // the start of the item's icon (a ring just before it marks its start);
    // empty while there is none
    SDL_Rect dropLineRect() const;

    // In logical pixels: the line's thickness, and the ring before it
    static constexpr int kDropLineThickness = 2;
    static constexpr int kDropMarkSize      = 6;

    TreeView() = default;

    // Its top-level items, as for TreeViewItem
    TreeViewItem& addItem(std::string text);
    TreeViewItem& addItem(std::unique_ptr<TreeViewItem> item);
    TreeViewItem& insertItem(int index, std::unique_ptr<TreeViewItem> item);
    std::unique_ptr<TreeViewItem> removeItem(int index);
    void clearItems();
    int itemCount() const { return static_cast<int>(children.size()); }
    TreeViewItem* item(int index) const;
    int indexOf(const TreeViewItem& item) const;

    void expandAll();
    void collapseAll();

    // Null while nothing is selected. setSelectedItem() expands the items around
    // item and scrolls it into view; null, or an item of another tree, selects
    // nothing. No callbacks run.
    TreeViewItem* selectedItem() const { return selected_; }
    void setSelectedItem(TreeViewItem* item);

    // Expands the items around item and scrolls the scroll viewers around the
    // tree view to its row, once the tree view is laid out
    void bringIntoView(TreeViewItem& item);

    // Icons drawn in the text's color, following the theme, like
    // IconButton::setMonochrome()
    bool monochromeIcons() const { return monochrome_; }
    void setMonochromeIcons(bool monochrome) { setField(monochrome_, monochrome, false); }

    // A close button at the end of each closable item (TreeViewItem::setClosable())
    bool hasCloseButtons() const { return closeButtons_; }
    void setCloseButtons(bool show);

    // kCompact sizes and the caption fonts (TextStyle::Caption, CaptionStrong
    // for bold items), for a dense tree such as a document outline: 20 px rows
    // rather than 32
    bool isCompact() const { return compact_; }
    void setCompact(bool compact) { setField(compact_, compact); }
    const Sizes& sizes() const { return compact_ ? kCompact : kRegular; }

    // The shown items, top to bottom, as of now (a change from code shows at
    // once, before the next layout)
    int rowCount() const;
    TreeViewItem* rowItem(int row) const; // Null if row is out of range

    // In window coordinates, from the last layout: an item's row (empty while it
    // is hidden), its chevron (empty if it has none), its close button (empty if
    // it has none), and the item whose row or close button is at x, y (null if none)
    SDL_Rect rowRect(const TreeViewItem& item) const;
    SDL_Rect chevronRect(const TreeViewItem& item) const;
    SDL_Rect closeButtonRect(const TreeViewItem& item) const;
    TreeViewItem* itemAt(int x, int y) const;
    TreeViewItem* closeButtonAt(int x, int y) const;

    bool acceptsFocus() const override { return true; }
    bool takesFocusAt(int x, int y) const override { return closeButtonAt(x, y) == nullptr; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void layout(const SDL_Rect& rect) override;
    void offsetBounds(int dx, int dy) override;
    void render(RenderContext& ctx) override;
    Widget* contextTargetAt(int x, int y) override; // The item at x, y
    SDL_Rect contextAnchor() const override;        // The selected row
    SDL_Rect focusRect() const override;            // The selected row

    // The drop target and drag source, passed on to the callbacks above
    bool acceptsDrops() const override { return onDragOver != nullptr; }
    velo::DropFeedback dragOver(const DragOver& drag) override;
    void dragLeave() override;
    DropResult drop(const DragOver& drag, DropEffect effect) override;
    Uint64 dragHoldPart(int x, int y) override; // A collapsed item with a chevron
    void dragHeld(Uint64 part) override;        // Expands it
    void dragFinished(const DropResult& result) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    void focusChanged(bool) override { invalidate(false); }

private:
    friend class TreeViewItem;

    using Items = std::vector<std::unique_ptr<Widget>>;

    // Shared by TreeView and TreeViewItem, which both hold items in their children
    static TreeViewItem& insertInto(Widget& owner, Items& items, TreeView* tree, int index,
                                    std::unique_ptr<TreeViewItem> item);
    static std::unique_ptr<TreeViewItem> removeFrom(Widget& owner, Items& items, TreeView* tree, int index);
    static void clearFrom(Widget& owner, Items& items, TreeView* tree);
    static void attach(TreeViewItem& item, TreeView* tree); // Sets the tree of the whole subtree, which has no size yet
    static void hideSubtree(TreeViewItem& item);            // No size for the items under item
    static void listRows(const Items& items, int depth, std::vector<TreeViewItem*>& rows); // The shown ones

    void changed();                       // The shown rows may have changed
    void ensureRows() const;              // Lists the shown rows again if they changed
    bool isShown(const TreeViewItem& item) const; // In this tree, with every item around it expanded
    int rowOf(const TreeViewItem& item) const;    // -1 while hidden
    int placeSubtree(TreeViewItem& item, int rowHeight); // Sets the bounds; returns its last shown row
    void removing(TreeViewItem& item);    // Before item leaves the tree: moves the selection off it
    void clearing(Widget& owner);         // Before all items of owner are cleared in bulk
    bool collapsing(TreeViewItem& item);  // Before item collapses: true if that moved the selection to it

    // By the user, with callbacks
    void select(TreeViewItem* item);
    void toggle(TreeViewItem& item);
    void expand(TreeViewItem& item);
    void collapse(TreeViewItem& item);
    void expandSubtree(TreeViewItem& item);

    void scrollToRow(int row);
    int caretRow() const;   // The selected row, or the first while nothing is selected; -1 without rows
    int pageRows() const;   // Rows in a page, for PgUp/PgDn
    bool usable(int row) const { return rows_[row]->isEnabled(); }
    int nextUsableRow(int from, int step) const; // After from, that way; -1 if none
    int usableRowNear(int row, int step) const;  // row or the next usable one that way, else the other way
    int rowStartingWith(char c, int after) const; // Wrapping; -1 if none
    int rowAt(int x, int y) const;
    int indentOf(const TreeViewItem& item) const; // From the row's left edge to its chevron
    bool hasCloseButton(const TreeViewItem& item) const { return closeButtons_ && item.closable_; }
    bool updateHot();                             // From pointer_; true if that changed it
    bool pressed(const SDL_MouseButtonEvent& button);
    bool startDrag();                             // The armed press moved far enough; true if a drag began
    void setDropItem(TreeViewItem* item, DropPlace place = DropPlace::On);
    TextStyle textStyle(const TreeViewItem& item) const; // Its font's style

    // Bounded visible-slot text/ellipsis pool (bounds texture memory for huge trees)
    struct RowCache {
        const TreeViewItem* item = nullptr;
        uint32_t textVersion     = 0;
        TTF_Font* font           = nullptr;
        int room                 = -1;
        std::string fitted;
        CachedText text;
    };
    std::vector<RowCache> rowCaches_;

    mutable std::vector<TreeViewItem*> rows_;
    mutable bool rowsDirty_ = true;

    TreeViewItem* selected_      = nullptr;
    TreeViewItem* hot_           = nullptr; // Under the pointer
    TreeViewItem* closeHot_      = nullptr; // Whose close button is under the pointer
    TreeViewItem* closePressed_  = nullptr; // Whose close button the left button went down on
    TreeViewItem* middlePressed_ = nullptr; // Closable row the middle button went down on
    TreeViewItem* reveal_        = nullptr; // To scroll into view after the next layout
    TreeViewItem* pressed_  = nullptr; // The item a press is held on, which the release selects (with onDragStarting)
    TreeViewItem* dropItem_ = nullptr; // The item with the drop highlight or line
    DropPlace dropPlace_    = DropPlace::On;
    bool dropBetween_       = false;   // The last answer was before or after an item, of any effect: no expanding
    bool dragArmed_         = false;   // That press may become a drag
    bool dragRight_         = false;   // It is with the right button
    SDL_Point dragFrom_     = {0, 0};  // Where it went down
    detail::PressPairs<TreeViewItem*> presses_; // Left presses on items, paired into double-clicks
    TTF_Font* font_         = nullptr; // The rows' font, from the last paint: the drag image's
    SDL_Point pointer_      = {-1, -1};
    bool monochrome_        = false;
    bool compact_           = false;
    bool closeButtons_      = false;
    bool layoutPending_     = true;    // The rows changed since the last layout
};

} // namespace velo
