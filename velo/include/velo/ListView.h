#pragma once

#include "velo/Image.h"
#include "velo/ScrollViewer.h"
#include "velo/TextBox.h"

#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace velo {

namespace detail {
class ZoomFonts;
} // namespace detail

class ListView;

// How a ListView shows its items (ListView::setViewMode()), as Explorer's views
enum class ListViewMode {
    Details, // A row each, a cell under each column's header, a 16 px icon before the first
    Icons,   // A grid, left to right and then down: an icon of any size (setIconSize()) with the
             // name under it, or beside it below 32 px
    List,    // 16 px icons with the name beside them, in columns that flow down and then across
    Tiles,   // A grid of 48 px icons with the name and up to two lines more beside them
};

// Rows first to last, both included
struct RowRange {
    size_t first = 0;
    size_t last  = 0;

    size_t count() const { return last - first + 1; }
    bool operator==(const RowRange& o) const { return first == o.first && last == o.last; }
    bool operator!=(const RowRange& o) const { return !(*this == o); }
};

// A set of rows, kept as the ranges of rows next to each other: ascending,
// and neither overlapping nor touching. A range of a million rows takes as
// much as a single row, so selecting everything in a long list is instant.
// Its functions return true if they changed the set.
class RowSelection {
public:
    bool empty() const { return ranges_.empty(); }
    size_t count() const { return count_; } // Rows in the set
    bool contains(size_t row) const;
    const std::vector<RowRange>& ranges() const { return ranges_; }

    bool clear();
    bool set(RowRange range);    // Only range
    bool add(RowRange range);
    bool remove(RowRange range);
    bool toggle(size_t row);
    bool clampTo(size_t rows);   // Drops the rows from rows on

private:
    std::vector<RowRange> ranges_;
    size_t count_ = 0;
};

// --- ListViewColumn ---
// One column of a ListView: its header's text, its width, and how its cells'
// texts are aligned. The list view owns its columns (ListView::addColumn());
// changes show at once.
class ListViewColumn {
public:
    enum class Alignment { Left, Center, Right };

    static constexpr int kDefaultWidth    = 120;
    static constexpr int kDefaultMinWidth = 32;

    // Cut short with an ellipsis ("…") where the column is too narrow for it
    const std::string& header() const { return header_; }
    void setHeader(std::string header);

    // In logical pixels. The width is never less than the minimum width, by
    // the user or from code.
    int width() const { return width_; }
    void setWidth(int width);
    int minWidth() const { return minWidth_; }
    void setMinWidth(int minWidth);

    // Of the cells' texts and the header's; sizes are right-aligned
    Alignment alignment() const { return alignment_; }
    void setAlignment(Alignment alignment);

    // Whether the user can resize it, by dragging or double-clicking the
    // border at its right; setWidth() works either way
    bool isResizable() const { return resizable_; }
    void setResizable(bool resizable) { resizable_ = resizable; }

    // Its cells' texts in the theme's textSecondary, as Explorer shows all but
    // the name, so that the names stand out. A color or dimming of the row's
    // or the cell's own comes first.
    bool isSecondary() const { return secondary_; }
    void setSecondary(bool secondary);

    // A hidden column takes no room; its index stays
    bool isVisible() const { return visible_; }
    void setVisible(bool visible);

    ListView& listView() const { return *list_; }

private:
    friend class ListView;

    ListViewColumn(ListView& list, std::string header, int width);

    ListView* list_;
    std::string header_;
    int width_           = kDefaultWidth;
    int minWidth_        = kDefaultMinWidth;
    Alignment alignment_ = Alignment::Left;
    bool resizable_      = true;
    bool secondary_      = false;
    bool visible_        = true;

    // The header's text as drawn, from the last paint
    CachedText text_;
    std::string fitted_;
    detail::FontKey fittedFont_;
    int fittedRoom_       = -1; // -1: none yet
    int headerWidth_      = 0;  // Of the whole text
    bool headerCut_       = false; // fitted_ is short of it
};

// ============================================================================
// LIST VIEW (Rows of Cells under Column Headers, for Any Number of Rows)
// ============================================================================
// A details view like Windows 11's Explorer: one row per item, with a cell
// under each column's header, a 16 px icon before the first cell's text, and
// the header staying in place while the rows scroll.
//
// It holds no rows. The app says how many there are (setItemCount()) and the
// list view asks for what the rows in view show: cellText for a cell's text,
// rowIcon for a row's icon, rowStyle for how its text looks. What it was
// told it keeps, for the rows in view only, until the app says the data
// changed: refresh(), refreshRows() or setItemCount(). So a list of a
// million rows costs what a list of forty does: time and memory go with the
// rows in view, not with the row count.
//
// It is a ScrollViewer that scrolls its rows itself: the same bars, wheel
// step (setScrollStep()), touchpad behavior and smooth scrolling
// (setSmoothScrolling()), with a horizontal bar while the columns are wider
// than the view (the header scrolls sideways with the rows). Give it a
// height, or put it in a "*" Grid row: it wants its header and ten rows.
// Don't put it in another ScrollViewer to scroll it, and don't give it
// children.
//
// Rows are selected as in Explorer, by index: any number of rows are
// selected, one row is the focused row, which the keys move from and which
// has the focus ring while focus rings show, and one is the anchor that
// Shift selects from.
//  - Mouse: a press selects only that row; Ctrl+press toggles it; Shift+press
//    selects from the anchor to it, Ctrl+Shift+press adds those rows. A press
//    on a row that is already selected keeps the selection until the
//    release, which then selects only that row. A press on the background,
//    below the last row, right of the last column or in the strip left of
//    the first (setDetailsInset()), selects nothing, and
//    dragged from there it draws a rectangle that selects the rows it
//    touches (see "Selecting by dragging a rectangle" below). A double-click
//    on a row calls onItemInvoked. onItemPressed lets the app take a left
//    press on an item before any of this, and cellPressable outlines the
//    cell's text where it would.
//  - A right press selects only the row under it unless it is selected
//    already, or nothing on the background; the context menu then opens on
//    release, and contextRow() tells which row it is for.
//  - Keys while focused: Up/Down, PgUp/PgDn and Home/End move the focused
//    row and select it; with Shift they select from the anchor to it; with
//    Ctrl they move the focused row only, and Ctrl+Space toggles it. Space
//    selects it. Ctrl+A selects every row. Enter calls onItemInvoked, if
//    set. Left/Right scroll sideways, or in a tree (rowNode) collapse,
//    expand and move between levels. Typing selects the next row whose
//    first cell starts with what was typed (see onFindPrefix).
//  - Header: clicking a column's header calls onHeaderClicked; dragging the
//    border at a column's right resizes it, double-clicking that border fits
//    it to the rows in view (see autoSizeColumn()). With
//    setReorderableColumns(), dragging a header moves its column. A
//    right-click on it opens the header's own menu, if it has one (see
//    setHeaderContextMenu()).
// A cell whose text is cut short shows the whole text as its tooltip, unless
// rowToolTip gives the row one, or cellToolTip the cell.
//
// Rows are dragged out, and dropped on, as files in Explorer, once the app
// sets onDragStarting and onDragOver: see "Dragging rows out, and dropping
// on rows" below and docs/drag-and-drop.md.
//
// A cell is edited in place, as Explorer renames a file, when the app asks
// for it: beginEdit() puts a text box over the cell's text, Enter or the
// focus leaving commits (onEditCommitted), Esc cancels. The app is told when
// the user asks for one with a slow second click (onEditRequested) or for the
// next with Tab (onEditTabbed). See "Editing a cell in place" below.
//
// The same items show in other views too (see "Views" below): icons of any
// size with their names, a list of small icons, or tiles. Everything but the
// drawing stays: the callbacks, the selection, keys, rectangle, editing,
// drag and drop, the menu and tooltips. An "item" is a row in every view.
class ListView : public ScrollViewer {
public:
    // The sizes of the rows and the header, in logical pixels
    struct Sizes {
        int rowHeight;    // Of each row
        int headerHeight; // Of the column headers
        int cellPadding;  // Either side of a cell's text, and before the icon
        int iconGap;      // Between the icon and the first cell's text
        int shadeInsetX;  // Between the row's sides and its shading (selected, hovered, focus ring)
        int shadeInsetY;  // Between the row's top and bottom and its shading
        int barHeight;    // A selected row's accent bar
        int sortArrow;    // The sort arrow in a header
        int editPadding;  // Between the sides of the edit box and its text (see beginEdit())
        int indent;       // Of each level of a tree (see rowNode)
        int chevronWidth; // Room for a tree's chevron, before the icon
        int chevronSize;  // The chevron itself
    };
    static constexpr Sizes kRegular = {32, 32, 12, 8, 4, 2, 16, 10, 6, 20, 24, 12};
    static constexpr Sizes kCompact = {20, 24, 8, 4, 2, 1, 12, 8, 3, 16, 16, 8};
    static constexpr int kIconSize  = 16; // Either way, and in the List view

    // The Icons view's icon size (setIconSize()), in logical pixels: below
    // kSmallIconsBelow the name goes beside the icon, from it under it
    static constexpr int kMinIconSize     = 16;
    static constexpr int kMaxIconSize     = 256;
    static constexpr int kDefaultIconSize = 48;
    static constexpr int kSmallIconsBelow = 32;
    static constexpr int kTileIconSize    = 48; // In the Tiles view

    // How much larger or smaller than usual it shows (setZoom())
    static constexpr double kMinZoom = 0.5;
    static constexpr double kMaxZoom = 3.0;

    static constexpr int kDefaultRows = 10; // Rows in its desired height

    // setItemCount() takes no more: the rows' whole height stays within 32-bit
    // pixel coordinates up to 600% scale
    static constexpr size_t kMaxItemCount = 10'000'000;

    // How long after a typed character the next one still adds to what was
    // typed, rather than starting again, in milliseconds
    static constexpr int kTypeAheadTime = 1000;

    // How a row's texts look, from rowStyle
    struct RowStyle {
        bool dimmed = false;            // Greyed out, as Explorer shows hidden files: the theme's textDisabled, and a faded icon
        std::optional<SDL_Color> color; // Instead of the theme's textPrimary; a dimmed row is grey all the same

        // The icon is a picture's thumbnail: drawn with a thin frame (the
        // theme's divider color) round it, where an icon has none. Either is
        // centered in its square, keeping its aspect ratio.
        bool thumbnail = false;
    };

    // --- The data ---
    // Asked for the rows in view only (and by type-ahead without
    // onFindPrefix, see there), with row < itemCount() and column an index
    // into the columns, hidden ones included. Set them before the first
    // setItemCount(); after changing one later, call refresh().

    // A cell's text. The view may point into the app's own data: the list
    // view copies what it draws before it calls again or returns. Without
    // it, cells are empty.
    std::function<std::string_view(size_t row, int column)> cellText;

    // A row's icon, null for none, for a square of pixels window pixels: the
    // view's icon size at the window's scale (iconPixels()), 24 for 16 px at
    // 150%. An image of another size is scaled to fit, keeping its aspect
    // ratio, as Image::draw() does: a small icon may stand in while a
    // thumbnail is on its way (refreshRow() once it is there). The list view
    // holds on to the image for as long as it keeps the row (in view, and
    // about as many again lately in view) and lets go of it with the row,
    // after refresh(), setItemCount() and refreshRows(), and when the size
    // changes (see onIconSizeChanged); the app may drop its own reference at
    // any time. Rows may share an image. Asked with rowStyle, for the rows
    // drawn: those in view, never others.
    std::function<std::shared_ptr<const Image>(size_t row, int pixels)> rowIcon;

    std::function<RowStyle(size_t row)> rowStyle;

    // Makes the details view a tree with columns: a row's place in it. The
    // rows stay a flat list, in the order they show: each item followed by
    // the items under it, one level deeper, while it is expanded. The first
    // shown column indents its icon and text by the level and puts a chevron
    // before those of an expandable row. Without it, or in the other views,
    // the rows are a plain list. Asked for the rows drawn, and for a row the
    // user presses or uses a key on.
    struct RowNode {
        int level       = 0;     // 0 for the top level
        bool expandable = false; // Has items under it: shows a chevron
        bool expanded   = false; // They show below it; only for an expandable row
    };
    static constexpr int kMaxLevel = 1000; // Deeper levels are indented as this one
    std::function<RowNode(size_t row)> rowNode;

    // The user expands or collapses an expandable row: with its chevron, a
    // double-click, Right and Left, or + and - on the keypad. The list view
    // changes nothing itself: put the items under it in or take them out,
    // call setItemCount() and set the selection again (setSelection() and
    // setFocusedRow() don't scroll). The scroll position stays.
    std::function<void(size_t row, bool expand)> onExpandRequested;

    // Per-cell styling in Details view (overrides rowStyle for individual cells)
    struct CellStyle {
        std::optional<SDL_Color> textColor;
        std::optional<SDL_Color> background;
        bool dimmed = false;
    };
    std::function<CellStyle(size_t row, int column)> cellStyle;

    // Optional custom cell painter in Details view. Return true if the callback
    // rendered the cell; return false to fall back to default text rendering.
    struct CellDraw {
        RenderContext& ctx;
        size_t row     = 0;
        int column     = 0;
        SDL_Rect rect  = {0, 0, 0, 0};
        bool hovered   = false;
        bool selected  = false;
        bool enabled   = true;
        int indent     = 0; // Window pixels at the left of rect for a tree's level and chevron (see rowNode),
                            // which the list view draws itself; 0 in other columns
    };
    std::function<bool(const CellDraw& draw)> cellRender;

    // A row's tooltip, over any of its cells; empty for none, when a cell
    // whose text is cut short shows its whole text. Asked as the pointer
    // comes to rest on a row. Lines break at '\n'.
    std::function<std::string_view(size_t row)> rowToolTip;

    // A cell's own tooltip in the Details view, before the row's; empty for
    // none, when rowToolTip is asked. Asked as the pointer comes to rest on a
    // cell. For what a cell's text leaves out: a size to the byte. Lines
    // break at '\n'.
    std::function<std::string_view(size_t row, int column)> cellToolTip;

    // Type-ahead: the first row at or after startRow, going on from row 0
    // after the last, whose first column starts with text (UTF-8 as typed,
    // with ASCII letters in lowercase), compared the way the app sorts and
    // searches; nullopt if there is none. Without it the list view asks
    // cellText for the first shown column of row after row, up to all of
    // them for a key, and compares without regard to ASCII case: fine for
    // thousands of rows, slow for a million.
    std::function<std::optional<size_t>(std::string_view text, size_t startRow)> onFindPrefix;

    // --- What the user did ---

    // After the user changed which rows are selected, also at each move of
    // a rectangle that takes rows in or gives them back; not after changes
    // from code (setSelection(), refresh()...)
    std::function<void()> onSelectionChanged;

    // Enter on the focused row, or a double-click on a row (one that is
    // expandable is expanded or collapsed first, see onExpandRequested)
    std::function<void(size_t row)> onItemInvoked;

    // A cell an item is pressed at, or that the pointer is over
    struct CellAt {
        size_t row = 0;
        int column = -1;                 // In details, the index of the column whose cell it is (as cellRect() has
                                         // it, the icon's room included); -1 in the other views
        SDL_Keymod mods = SDL_KMOD_NONE; // As SDL_GetModState() has them
    };
    struct ItemPress : CellAt {
        int clicks    = 1;      // 1, or 2 for the second press of a double-click on the same item
        SDL_Point at  = {0, 0}; // Where, in window coordinates
    };

    // A left press on an item (a row in details, an item in the other
    // views), before the list view does anything with it. True takes the
    // press: the selection, the focused row and the anchor stay as they are,
    // unless the callback set them; no drag is armed and no rectangle
    // started, whatever the pointer does until the release, which does
    // nothing either, and a double-click invokes nothing. The list view still
    // takes the focus. False, or no callback, leaves the press to the list
    // view as ever. Not asked for presses on the background, the header, the
    // bars, the edit box or a tree's chevron, nor for the right button.
    std::function<bool(const ItemPress& press)> onItemPressed;

    // Whether a press on this cell with these modifier keys would be taken
    // (onItemPressed): true draws a thin outline round the cell's text (in
    // the other views, the name's) while the pointer is over it, as a hint;
    // it changes nothing else. Asked for the cell under the pointer only,
    // as the list view repaints or pressableCell() is called: when the
    // pointer has come to another cell, the modifier keys changed (whether
    // or not the list view has the focus), or refresh(), refreshRows() over
    // its row or setItemCount() was called. Never while a press, drag,
    // rectangle, column resize or edit is going on, over the background,
    // header or bars, or while the window isn't active. Answer only: don't
    // change the list view from it. After setting another, call refresh().
    std::function<bool(const CellAt& cell)> cellPressable;

    // The cell whose text has that outline: its row, and its column as
    // cellPressable was told it; nullopt while none has
    std::optional<std::pair<size_t, int>> pressableCell() const;

    // A click on a column's header. The list view doesn't sort: sort the
    // data, then call setSortIndicator() and refresh().
    std::function<void(int column)> onHeaderClicked;

    // After the user resized a column: once when a drag of its border ends,
    // and after a double-click on it. width is the new ListViewColumn::width().
    std::function<void(int column, int width)> onColumnResized;

    // After the user dragged a column to another place
    // (setReorderableColumns()): once, on release, and only if the order
    // changed. column is its index, which stays as it was; position is its
    // new place in columnOrder(), where the whole order is, to be saved.
    std::function<void(int column, int position)> onColumnMoved;

    // A slow second click on a cell's text, as renames a file in Explorer: a
    // click on the text of the one selected and focused item, with no Ctrl,
    // Shift, Alt or Windows key, that no second press made a double-click of.
    // Call beginEdit(row, column) for a cell the user may edit, or do
    // nothing. column is the cell's in the details view, and the name's in
    // the others. It runs the system's double-click time after the release;
    // until then another press, a key, the wheel, a drag, a menu, the focus
    // leaving, and the rows or the selection changing call it off. A click
    // that gives the list view the focus, or activates its window, only does
    // that. Nor does a press the app took (onItemPressed) ask for one.
    std::function<void(size_t row, int column)> onEditRequested;

    // Tab (step 1) or Shift+Tab (-1) in the edit box: the user wants to go on
    // to another cell, as Explorer goes on to the next file's name. The edit
    // still goes on. To move on, find where to first, as committing may
    // change the rows (sort them by the new name, say), then commitEdit(),
    // see whether the text was taken, and beginEdit() there. An edit neither
    // ended nor moved goes on. Without it, Tab moves the focus as ever, which
    // commits.
    std::function<void(size_t row, int column, int step)> onEditTabbed;

    // An edit (beginEdit()) ended with Enter, the focus leaving the box or
    // commitEdit(), and text isn't what the box started with; an empty text
    // is passed on like any other. The edit is over when it runs: the box is
    // gone, and after Enter the list view has the focus. So it may open a
    // message box, change the rows, or call beginEdit() again, e.g. for the
    // same row with the text it refuses. After the focus left, or a press
    // elsewhere, it runs once the window has dealt with that input. text is
    // only valid during the call.
    std::function<void(size_t row, int column, std::string_view text)> onEditCommitted;

    // --- Dragging rows out, and dropping on rows (see docs/drag-and-drop.md) ---

    // What a drop target answers: the effect and the drag image's label, and
    // the row that shows as the target, with the drop highlight (an accent
    // outline, apart from the selection); nullopt for none, as when the drop
    // goes to the folder being shown rather than to a row. An effect of none
    // shows no highlight.
    struct DropFeedback : velo::DropFeedback {
        std::optional<size_t> row;
    };

    // A press on a row, with the left or the right button, moved further than
    // the system's drag distance: asks for what to drag, the selected rows'
    // data. nullopt refuses: no drag, and the press goes on as a press.
    // While it is set, a press on a selected row keeps the selection also
    // with Ctrl (the release then unselects the row, unless a drag began),
    // so all of it can be dragged; a press on an unselected row selects it
    // first, as ever, and a press on the background starts no drag.
    std::function<std::optional<DragData>(bool rightButton)> onDragStarting;

    // That drag ended: what the target did, none after Esc, the other button
    // or a drop that was refused. The selection is as it was when the drag
    // began, unless the app changed it.
    std::function<void(const DropResult& result)> onDragFinished;

    // Makes the list view a drop target. A drag, of this application or
    // another program, is over it: asked on each move and each change of the
    // modifier keys, and after it scrolled or the rows changed under the
    // drag. Find the row with rowAt(drag.at.x, drag.at.y).
    std::function<DropFeedback(const DragOver& drag)> onDragOver;

    // The drag left the list view or was cancelled, or was dropped where the
    // last answer was none; the highlight is gone
    std::function<void()> onDragLeave;

    // Dropped, with the effect last answered (copy, move or link). Copy what
    // the drag holds during the call; return what was done with it, for the
    // source. After a right-button drag, open the menu that asks (see
    // Window::showContextMenu()), do what it says later and return none.
    std::function<DropResult(const DragOver& drag, DropEffect effect)> onDrop;

    // The row that has the drop highlight; nullopt for none
    std::optional<size_t> dropRow() const;

    // An edit ended without a new text to commit: Esc, cancelEdit(), or the
    // data changed under it (setItemCount(), refresh(), its column removed or
    // hidden). Not after a commit of an unchanged text.
    std::function<void(size_t row, int column)> onEditCancelled;

    // An edit was committed with the text it started with: nothing to store,
    // but what waited for the edit to end can go on. It runs when
    // onEditCommitted would have. Each edit ends with one of the three.
    std::function<void(size_t row, int column)> onEditUnchanged;

    ListView();
    ~ListView() override;

    // --- Views ---
    // The items show in one of four views (ListViewMode), Details by default.
    // The others draw cells instead of rows, without the header: Icons in a
    // grid of square cells (icon, and the name under it on up to two lines,
    // or at sizes below kSmallIconsBelow beside it in cells about 200 px
    // wide), List in columns of small icons that flow down and then across
    // and scroll sideways, each column as wide as its longest name up to 320
    // px, Tiles in a grid of 48 px icons with the name and the texts of
    // setTileColumns() beside them. The name is the first shown column's
    // text (column 0's if none shows). In all of them the keys move in two
    // dimensions, the background is also the room between cells, and
    // rowRect(), rowAt() and visibleRows() are about cells; the app still
    // sorts, as the header isn't there to click.
    //
    // Switching views keeps the items, the selection, the focused item and
    // the anchor, and an edit going on (its box moves to the name); it ends a
    // rectangle being drawn, and scrolls the focused item into view. No
    // callbacks run but onIconSizeChanged and onScrolled.
    ListViewMode viewMode() const { return mode_; }
    void setViewMode(ListViewMode mode);

    // The Icons view's icon size in logical pixels, clamped to kMinIconSize
    // to kMaxIconSize (48 by default): 16 small, 48 medium, 96 large, 256
    // extra large, and anything between. The other views have their own
    // sizes, which this leaves alone.
    int iconSize() const { return iconSize_; }
    void setIconSize(int logicalPixels);

    // The size rowIcon is asked for now, in window pixels: the view's icon
    // size (16 in Details and List, iconSize() in Icons, 48 in Tiles) times
    // the window's scale and the zoom, as of the last layout. While the zoom
    // is changing, the size from before it did (setZoom()).
    int iconPixels() const;

    // After that size changed: setIconSize(), setViewMode() or a new scale
    // (the window moved to another monitor). The list view has let go of
    // every image and asks rowIcon for the rows in view again as it
    // repaints, so the app can drop what it kept for the old size. Runs
    // after the change from code too, once laid out for it. rowStyle is
    // asked again too, as whether an icon is a thumbnail may go with its size.
    std::function<void(int pixels)> onIconSizeChanged;

    // The columns whose texts (cellText) a tile shows under its name, one
    // line each in the theme's textSecondary color, as Explorer shows a
    // file's type and size; the first two count. Indexes follow columns
    // inserted and removed, as the others do.
    const std::vector<int>& tileColumns() const { return tileColumns_; }
    void setTileColumns(std::vector<int> columns);

    // --- Columns ---
    // addColumn() and insertColumn() (index clamped to 0..columnCount())
    // return the new column, which stays where it is in memory until it is
    // removed. Removing a column moves the indexes of those after it; hiding
    // it (ListViewColumn::setVisible()) doesn't.
    ListViewColumn& addColumn(std::string header, int width = ListViewColumn::kDefaultWidth);
    ListViewColumn& insertColumn(int index, std::string header, int width = ListViewColumn::kDefaultWidth);
    void removeColumn(int index);
    void clearColumns();
    int columnCount() const { return static_cast<int>(columns_.size()); }
    ListViewColumn* column(int index) const; // Null if index is out of range

    // --- The columns' order ---
    // The details view shows the columns in columnOrder(): their indexes from
    // left to right, hidden ones included; 0, 1, 2... at first. Moving a
    // column changes only that: every index, as in cellText, column(), the
    // sort indicator and the callbacks, stays with its column. So does being
    // the first shown column, which has the icon and is an item's name: that
    // goes by index, and the icon moves with it. A column inserted at an
    // index goes left of the one that had that index, or last.
    //
    // setColumnOrder() takes an order as columnOrder() gives it, such as a
    // saved one; false, changing nothing, unless it has every column exactly
    // once. moveColumn() puts a column at a position in it, clamped to
    // 0..columnCount() - 1. No callbacks run.
    const std::vector<int>& columnOrder() const { return order_; }
    bool setColumnOrder(std::vector<int> order);
    void moveColumn(int column, int position);

    // Whether the user can reorder the columns, off by default: a left press
    // on a header that moves sideways further than the system's drag distance
    // picks the column up: it follows the pointer, header and cells, and the
    // other columns slide aside to where they would be (at once while
    // Application::animations() is off). That only shows: headerRect(),
    // cellRect() and columnOrder() change on release. Past the sides of the
    // view the columns scroll. The release puts it there (onColumnMoved) and
    // isn't a click on the header. Esc, another button, the focus leaving,
    // a menu or dialog opening and a change of the columns or their order
    // from code cancel it.
    bool reorderableColumns() const { return reorderable_; }
    void setReorderableColumns(bool on);
    int draggedColumn() const { return draggedHeader_; } // Being dragged now; -1 for none

    // Which column's header shows the sort arrow: up for ascending, down for
    // descending. -1 while none does.
    void setSortIndicator(int column, bool ascending);
    void clearSortIndicator() { setSortIndicator(-1, true); }
    int sortColumn() const { return sortColumn_; }
    bool sortAscending() const { return sortAscending_; }

    // Makes a column as wide as its header and the widest of its cells among
    // the rows in view need, as a double-click on its border does (never
    // narrower than its minimum width). No callbacks run.
    void autoSizeColumn(int column);

    // --- Rows ---
    // setItemCount() says everything changed: how many rows there are (at
    // most kMaxItemCount) and what they show. refresh() says the same with
    // the count as it is, e.g. after sorting. Both clear the selection (set
    // it again to keep it); the focused row stays while there is such a row,
    // and so does the scroll position, as far as the rows still reach.
    // refreshRows() says rows first to last show something else, e.g. a
    // file's size changed: the selection stays. None of them calls back for
    // rows out of view, and no callbacks run but onScrolled, if the rows no
    // longer reach the scroll position.
    size_t itemCount() const { return count_; }
    void setItemCount(size_t count);
    void refresh();
    void refreshRows(size_t first, size_t last);
    void refreshRow(size_t row) { refreshRows(row, row); }

    // --- Selection, from code: no callbacks run ---
    const std::vector<RowRange>& selectedRanges() const { return selection_.ranges(); } // Ascending
    size_t selectedCount() const { return selection_.count(); }
    bool isSelected(size_t row) const { return selection_.contains(row); }

    // Rows past the last are left out. selectRow() selects only row, makes it
    // the focused row and the anchor, and scrolls to it. selectRange() selects
    // first to last, alone or (add) on top of the selection. With
    // setSingleSelect(), only the first row of what is asked for.
    void setSelection(const std::vector<RowRange>& ranges);
    void selectRow(size_t row);
    void selectRange(size_t first, size_t last, bool add = false);
    void selectAll();
    void clearSelection();

    // The row the keys move from; nullopt while there is none, as at first.
    // Setting it doesn't select it, nor scroll to it (see scrollToRow()).
    std::optional<size_t> focusedRow() const;
    void setFocusedRow(std::optional<size_t> row);

    // At most one row is selected: Ctrl and Shift select as a plain press or
    // key does, and Ctrl+A does nothing. Turning it on keeps the first
    // selected row only.
    bool isSingleSelect() const { return single_; }
    void setSingleSelect(bool single);

    // The row the context menu is for, for its onOpening and commands: the
    // row last right-pressed (nullopt on the background), or, opened by
    // Shift+F10, the Menu key or a shortcut of the menu, the focused row
    std::optional<size_t> contextRow() const { return contextRow_; }

    // The header's own context menu, for the columns, such as Explorer's
    // "Size column to fit" and a checked item for each column; null (the
    // default) for none. Releasing the right button after a right press
    // anywhere on the header in the details view opens it, at the pointer,
    // in place of the list view's menu (ContextMenu::target() is the list
    // view): over a column's header or the border between two, right of the
    // last column, and over the strip left of the first (setDetailsInset()).
    // Such a press leaves the selection, the focused row, the anchor and
    // contextRow() as they were. Shift+F10, the Menu key and the menu's
    // shortcuts don't reach it. Replaces (and destroys) the menu it had;
    // without one, a right-click on the header opens the list view's menu
    // with contextRow() empty, as on the background.
    void setHeaderContextMenu(std::unique_ptr<ContextMenu> menu);
    ContextMenu* headerContextMenu() const { return headerMenu_.get(); }

    // The column whose header the header's menu is for, for its onOpening
    // and commands: counted with the hidden columns, as cellText's. A press
    // over the border at a column's right that a drag would resize counts as
    // that column; right of the last column and over the strip left of the
    // first it is nullopt. Set by a right press on the header while the list
    // view has a header menu, and kept until the next one; inserting and
    // removing columns keeps it on its column, or empties it with its column.
    std::optional<int> contextColumn() const { return contextColumn_; }

    // --- Selecting by dragging a rectangle ---
    // A left press on the background (below the last row, right of the last
    // column, or in the strip left of the first) that moves further than the
    // system's drag distance draws
    // a rectangle from where it went down to the pointer, and the rows the
    // rectangle touches are selected while it is drawn: alone, or with Ctrl
    // held at the press toggled against the selection it started with, or
    // with Shift (or Ctrl+Shift) added to it. Rows that leave it again go
    // back to what they were. The corner at the press stays with its row and
    // column as the list scrolls; holding the pointer past an edge of the
    // rows scrolls on, faster the further past it, and the wheel scrolls as
    // ever. The focused row follows the pointer's end of the rectangle.
    // onSelectionChanged runs at each change. Not in a single-select list
    // view, and never from a press on a row, unless setRectFromUnselected()
    // lets rows that aren't selected start one.
    //
    // It goes when the button is released, and when the window is
    // deactivated, the focus leaves, a menu or dialog opens, another button
    // is pressed or the list view is disabled or hidden: the selection stays
    // as drawn. Esc takes the selection, the focused row and the anchor back
    // to what the rectangle started with. setItemCount() and refresh() end
    // it too, clearing the selection as they do. The selection calls
    // (setSelection()...) leave it be: what they set is what the rectangle
    // goes on from, at its next move.

    // True from the move that starts a rectangle until it has gone
    bool isSelectingRect() const { return rectActive_; }

    // The rectangle, in window coordinates: the part of it in the viewport.
    // nullopt while none is drawn.
    std::optional<SDL_Rect> selectionRect() const;

    // The rectangle has gone, however it ended, and isSelectingRect() is
    // false: the app may change the rows now (setItemCount()) if it held
    // that back. After the focus left, or a menu or dialog opened, it runs
    // once the window has dealt with that input.
    std::function<void()> onSelectionRectEnded;

    // "Drag only what is already selected", off by default. On, a left press
    // on a row that isn't selected, moved further than the drag distance,
    // draws a rectangle too rather than dragging the row (onDragStarting
    // isn't asked): one that starts from the selection as a press on the
    // background with the same keys would have left it (none; with Ctrl or
    // Shift, what was selected before the press), so the pressed row is taken
    // in as any other row it touches, and Esc goes back to that. The press
    // itself selects as ever, and so does a release without such a move. A
    // press on a selected row drags the selection as ever, and so does the
    // right button on any row. Not in a single-select list view. Changing
    // it counts from the next press.
    bool rectFromUnselected() const { return rectFromUnselected_; }
    void setRectFromUnselected(bool on) { rectFromUnselected_ = on; }

    // --- Editing a cell in place ---
    // What beginEdit() starts with
    struct EditOptions {
        // The part of the text that starts selected, which typing replaces:
        // bytes first up to last, clamped to the text and moved back to code
        // point boundaries; all of it by default. The caret is at last.
        // {0, 6} selects "report" of "report.txt"; {n, n} only places the
        // caret.
        struct Range {
            size_t first = 0;
            size_t last  = std::string::npos;
        };
        Range selection;

        // The text the box starts with; nullopt for the cell's, from cellText.
        // For a cell that shows something else than what is edited, such as
        // a file's name without its extension.
        std::optional<std::string> text;
    };

    static constexpr int kFirstColumn = -1; // For beginEdit(): the first shown column

    // Puts a text box over a cell's text and gives it the keys: the row is
    // scrolled into view, and the list view takes the focus if it didn't have
    // it. The box starts where the cell's text does, in the same font, so the
    // text stays put (in a centered or right-aligned column it moves to the
    // left); it is as wide as the cell and grows with the text, as far as the
    // viewport's right edge, and longer text scrolls inside it. It scrolls
    // with its row, also out of view; a key or typed text brings it back.
    //
    // Returns false, doing nothing, for a row or column that doesn't exist, a
    // hidden column, and a list view that can't take the focus (outside a
    // window, disabled or hidden). Returns true, leaving the edit as it is,
    // for the cell that is being edited already; an edit of another cell is
    // committed first.
    //
    // While editing, the keys are the box's (see TextBox) and none are the
    // list view's: Enter commits, Esc cancels, Up/Down and PgUp/PgDn do
    // nothing. The focus leaving the list view, a press outside the box (which
    // then does what it does anyway, such as selecting a row), a menu or
    // dialog opening and the window being deactivated commit; pressing a
    // scroll bar and the wheel scroll without ending it. See onEditCommitted
    // and onEditCancelled, and onEditTabbed for Tab. Only the app starts an
    // edit: call it for F2 (Window::onKeyDown), from a menu item, after adding
    // a row, or when the user asks with a slow second click (onEditRequested).
    bool beginEdit(size_t row, int column, const EditOptions& options);
    bool beginEdit(size_t row, int column = kFirstColumn);

    bool isEditing() const { return editRow_ != kNone; }
    std::optional<size_t> editingRow() const; // nullopt unless editing
    int editingColumn() const { return editColumn_; } // -1 unless editing

    // End the edit as Enter and Esc do, with their callbacks, run before
    // they return; they do nothing unless editing
    void commitEdit();
    void cancelEdit();

    // The box that edits the cell: its text and selection while editing, and
    // where it is (bounds; empty while its row is out of view)
    TextBox& editBox() { return ensureEditor(); }
    const TextBox& editBox() const { return const_cast<ListView*>(this)->ensureEditor(); }

    // --- Scrolling ---
    // scrollToRow() scrolls as little as it takes to show row (sideways in
    // the List view), once the list view is laid out. visibleRows() are the
    // rows in view, also those partly in view, in every view: in the grid
    // views every item of a line of cells in view, in the List view of a
    // column; nullopt if there are none. onScrolled runs when they change,
    // also when the items flow anew (the view resized, another view or icon
    // size) without scrolling, so the app can fetch what shows first.
    void scrollToRow(size_t row, Scroll how = Scroll::Jump);
    std::optional<RowRange> visibleRows() const;

    // kCompact sizes and the caption font: 20 px rows rather than 32, as a
    // compact TreeView
    bool isCompact() const { return compact_; } // The edit box too
    void setCompact(bool compact);

    // Everything in it larger or smaller together, on top of the window's
    // scale: the rows and the header, the space in them, the columns, the
    // icons and the texts, in every view; not the scroll bars. 1 is the usual
    // size; clamped to kMinZoom to kMaxZoom. Any value goes, so a slider can
    // zoom it smoothly: the first item in view stays at the top meanwhile, and
    // the icons are drawn scaled, asked for at their new size (rowIcon) once
    // the zoom has stayed for kZoomSettle ms. Column widths, iconSize() and
    // the other sizes set and read stay as they are at 1.
    static constexpr Uint64 kZoomSettle = 150;
    double zoom() const { return zoom_; }
    void setZoom(double zoom);

    // Window pixels per logical pixel in it: the window's scale times the
    // zoom. For what an app draws in its cells (cellRender).
    float itemScale() const { return itemScaleFor(scale(), windowZoom_); }

    // Whether it stays as large as it is when the window is zoomed
    // (Application::setZoom()), but for its scroll bars and lines: for an app
    // that lets the user size its list and the rest apart. Off by default.
    bool ignoresWindowZoom() const { return ignoresWindowZoom_; }
    void setIgnoresWindowZoom(bool ignores) { setField(ignoresWindowZoom_, ignores); }
    const Sizes& sizes() const { return compact_ ? kCompact : kRegular; }

    // Subtle horizontal and vertical spreadsheet dividers between cells in Details view
    bool gridLines() const { return gridLines_; }
    void setGridLines(bool show) { setField(gridLines_, show, false); }

    // A blank strip left of the first shown column in the details view, in
    // logical pixels (0 by default, at most kMaxDetailsInset), as Explorer
    // leaves one: background, as right of the last column, so a rectangle
    // can start right next to the names in a full folder. The header's
    // columns start after it too, the part above it is blank header, and it
    // scrolls sideways with the columns (the content is that much wider).
    // The same in regular and compact; the other views keep their own
    // margin, and setting it while one shows is kept for the details view.
    static constexpr int kMaxDetailsInset = 1000;
    int detailsInset() const { return detailsInset_; }
    void setDetailsInset(int pixels);

    // In window coordinates, from the last layout: a row (empty while it is
    // out of view; it may reach past the viewport), a column's header (empty
    // while hidden), a cell, and the row at x, y (nullopt if none, as over
    // the header and on the background). A row is as wide as the shown
    // columns: right of the last one is the background, as below the last
    // row, and so is the strip left of the first (setDetailsInset()), which
    // the row starts after. In the other views rowRect() and cellRect() are the item's cell,
    // the header has none, and rowAt() finds cells (and the focused item's
    // whole name where it shows over the items below).
    SDL_Rect rowRect(size_t row) const;
    SDL_Rect headerRect(int column) const;
    SDL_Rect cellRect(size_t row, int column) const;
    SDL_Rect chevronRect(size_t row) const; // Where a press expands or collapses it; empty if it has no chevron
    std::optional<size_t> rowAt(int x, int y) const;

    bool acceptsFocus() const override { return true; }
    bool takesFocusOnRightClick() const override { return true; } // The menu's commands act on its selection
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void layout(const SDL_Rect& rect) override;
    void offsetBounds(int dx, int dy) override;
    void render(RenderContext& ctx) override;
    SDL_Rect contextAnchor() const override; // The edit box or the focused row, where it is in view
    Widget* contextTargetAt(int x, int y) override; // The edit box where it is: its menu is the text's
    ContextMenu* partContextMenu() const override { return headerMenu_.get(); } // headerContextMenu()
    bool partMenuAt(int x, int y) const override; // On the header, in the details view
    const std::string& toolTipAt(int x, int y, Uint64& part) override;

    // Text input is on while it has the focus, for type-ahead: without an
    // on-screen keyboard, and with input method windows at the focused row
    // (or the top left). While editing, the edit box's.
    bool wantsTextInput() const override { return true; }
    bool handleTextInput(std::string_view input) override;
    bool textInputShowsKeyboard() const override { return isEditing(); }
    SDL_Rect textInputArea() const override;

    // The drop target and drag source, passed on to the callbacks above
    bool acceptsDrops() const override { return onDragOver != nullptr; }
    velo::DropFeedback dragOver(const DragOver& drag) override;
    void dragLeave() override;
    DropResult drop(const DragOver& drag, DropEffect effect) override;
    void dragFinished(const DropResult& result) override;
    Uint64 nextTick() const override;
    bool tick(Uint64 now) override;
    void closePopup() override; // A menu or dialog opens: commits

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    SDL_Point contentSize() const override; // The columns' widths, and the rows' whole height
    int topInset() const override;          // The header
    void offsetChanged() override;
    void focusChanged(bool focused) override;

private:
    friend class ListViewColumn;

    static constexpr size_t kNone = static_cast<size_t>(-1); // No row

    // What a cell shows, as last asked and drawn
    struct Cell {
        std::string shown;        // The text, cut short to fit
        CachedText text;          // shown, rendered
        detail::FontKey font; // What it was fitted with
        int room       = -1;      // The width it was fitted to; -1: not asked yet
        int fullWidth  = 0;       // Of the whole text
        bool cut       = false;   // shown is short of the whole text
    };

    // An item's name under its icon (the Icons view), as last asked and drawn:
    // up to two lines, the second cut short with an ellipsis
    struct Label {
        detail::FontKey font; // What it was wrapped with
        int room       = -1;      // The width it was wrapped to; -1: not asked yet
        int count      = 0;       // Lines
        bool cut       = false;   // The name doesn't all show
        std::string lines[2];
        CachedText texts[2];
    };

    // A row in view, or lately in view: slot row % slots_.size() holds it.
    // Its cells live in ListView::slotCells_ (one contiguous buffer for all slots).
    struct RowSlot {
        size_t row     = kNone;
        bool asked     = false; // style is the row's
        bool iconAsked = false; // icon is the row's, at iconPixels_
        std::shared_ptr<const Image> icon;
        RowStyle style;
        RowNode node; // With style
        std::unique_ptr<Label> label; // Made when the Icons view first draws the name under the icon

        void forget(Cell* cells, int cellCount); // Holds no row: lets go of its icon, its texts are asked for again
    };

    // Where the items lie in a view other than details, in window pixels.
    // They go along lines: across and then down in the grid views (a line
    // is a row of cells), down and then across in the List view (a line is
    // a column). Positions are in the content, from its top-left corner.
    struct Flow {
        int cellW   = 0; // A cell; in the List view, a column not measured yet
        int cellH   = 0;
        int gapX    = 0; // Between cells
        int gapY    = 0;
        int margin  = 0; // Around them all
        int icon    = 0; // The icon's square
        size_t perLine = 1; // Items in a line
        size_t lines   = 0;
        bool under     = false; // The name is under the icon (Icons view, 32 px and up)
        ListViewMode mode = ListViewMode::Details; // The view it is for
    };

    // A rectangle in the content, which may be far from the viewport
    struct Box {
        long long x = 0, y = 0;
        int w = 0, h = 0;
    };

    // Cells a rectangle touches: lines first to last, and in each of them
    // positions from to to; first > last for none
    struct Block {
        size_t first = 1, last = 0;
        size_t from = 0, to = 0;
        bool empty() const { return first > last; }
        bool operator==(const Block& o) const {
            return (empty() && o.empty()) || (first == o.first && last == o.last && from == o.from && to == o.to);
        }
    };

    enum class Move { Select, Extend, FocusOnly }; // What a navigation key does on its way

    // Columns
    void columnsChanged(bool widths); // A column was added, removed, hidden or resized
    int firstShownColumn() const; // -1 if none
    int columnLeft(int column) const; // From the rows' left edge, in window pixels
    int leftmostColumn() const; // The shown column furthest left; -1 if none
    int columnWidth(int column) const; // In window pixels; 0 while hidden
    int columnsWidth() const;
    int insetPixels() const { return flows() ? 0 : px(detailsInset_); } // The strip before the columns
    int rowsLeft() const { return viewport().x - offset().x + insetPixels(); } // The rows' left edge, in window x
    int columnAt(int x) const;  // The shown column at window x; -1 if none
    bool inHeader(int x, int y) const;
    int dividerAt(int x, int y) const; // The resizable column whose right border is at x, y in the header; -1 if none
    int headerAt(int x, int y) const;  // The column whose header is at x, y; -1 if none
    RowNode nodeOf(size_t row) const;  // As rowNode has it, with a level in range; a plain row without a tree
    int treeRoom(const RowNode& node) const; // Before the first column's icon, in window pixels; 0 without a tree
    bool overChevron(size_t row, int x, int y) const { return rowNode && contains(chevronRect(row), x, y); }
    void requestExpand(size_t row, bool expand);
    bool treeKey(const SDL_KeyboardEvent& key); // Right, Left, + and - in a tree; true if it took the key
    int fittingWidth(int column);      // Logical pixels, for autoSizeColumn()
    void resizeColumn(int column, int width); // Clamped; lays out again
    void updateCursor();
    void orderChanged();

    // Dragging a header (setReorderableColumns())
    bool headerMotion(int x, int y);      // While a header is pressed; true if a drag has the move
    void endHeaderDrag();                 // Cancels it, with its press; a press alone stays a click
    void dropHeader();                    // Released: the column goes where the gap is
    int dropBefore() const;               // The column it would go left of; -1: after the last, itself: it stays
    void previewDrop();                   // The pointer or the columns moved: where the others slide to
    void startSliding();                  // To where slides_ go, or there at once without animations
    void stopSliding();                   // Every column is in its place now
    bool slide(Uint64 now);               // A frame of it; true to repaint
    int drawnLeft(int column, int left) const { // Where it shows, its place being at window x left
        if (column == draggedHeader_) return headerPointer_.x - headerGrab_;
        return slides_.empty() ? left : left + static_cast<int>(std::lround(slides_[column].at));
    }
    void renderHeader(RenderContext& ctx, int column, int x, const SDL_Rect& header, TTF_Font* font);
    void renderLiftedHeader(RenderContext& ctx, int x, const SDL_Rect& header, TTF_Font* font);

    // Zoomed, unlike the Widget's own: everything here is in these but the
    // scroll bars, and lines, which stay as thin as any other
    int px(int logical) const { return scaled(logical, itemScale()); }
    int hairline() const { return Widget::px(1); }

    // itemScale() in a window at scale, windowZoom of which is its zoom.
    // Rounded finely, so that a size doesn't flicker between two pixels as
    // the window's zoom is taken out of its scale again.
    float itemScaleFor(float scale, double windowZoom, double zoom) const {
        const double times = ignoresWindowZoom_ ? zoom / windowZoom : zoom;
        return times == 1.0 ? scale : static_cast<float>(std::round(scale * times * 4096) / 4096);
    }
    float itemScaleFor(float scale, double windowZoom) const { return itemScaleFor(scale, windowZoom, zoom_); }
    float contentScale() const override { return itemScale(); }

    // The zoom
    void useFont(const LayoutContext& ctx);          // font_ and lineSkip_, from ctx and the zoom
    TTF_Font* zoomFontAt(float scale);               // The rows' font at scale; null for none
    void giveBackZoomFont();
    void forgetTexts();                              // What was drawn with zoomFont_: it has another size now
    template <typename Context> TTF_Font* rowsFont(const Context& ctx) {
        const float at   = itemScaleFor(ctx.scale, ctx.zoom);
        TTF_Font* zoomed = at == ctx.scale ? nullptr : zoomFontAt(at);
        return zoomed ? zoomed : ctx.fontFor(textStyle());
    }
    // A context for the edit box, to be as large as the rows
    template <typename Context> Context zoomedContext(const Context& ctx, TTF_Font* font) const {
        Context zoomed    = ctx;
        zoomed.scale      = itemScaleFor(ctx.scale, ctx.zoom);
        zoomed.font       = font;
        zoomed.styleFonts = [font](TextStyle) { return font; };
        return zoomed;
    }

    // Rows
    int rowHeight() const { return px(sizes().rowHeight); }
    long long rowTop(size_t row) const; // In window coordinates, also far out of view
    int pageRows() const;               // Rows in a page, for PgUp/PgDn
    void relayout();                    // After the count or the columns changed: bars and scroll position
    void dataChanged();                 // Forgets what the rows show, and the selection
    RowSlot* slotFor(size_t row);       // Its slot, emptied if it held another row; null without slots
    RowSlot* slotOf(size_t row);        // Its slot if it holds that row; null otherwise
    Cell* cellsOf(RowSlot& slot) {
        return &slotCells_[static_cast<size_t>(&slot - slots_.data()) * static_cast<size_t>(slotColumns_)];
    }
    const Cell* cellsOf(const RowSlot& slot) const {
        return &slotCells_[static_cast<size_t>(&slot - slots_.data()) * static_cast<size_t>(slotColumns_)];
    }
    void forgetSlot(RowSlot& slot) { slot.forget(cellsOf(slot), slotColumns_); }
    void ensureSlots(size_t rowsInView);
    Cell& prepareCell(RowSlot& slot, int column, int room, TTF_Font* font); // Asks for its text unless it has it
    int textWidth(std::string_view text, TTF_Font* font) const; // With font, or else with measureText_
    int measuredWidth(std::string_view text) const;
    size_t rowIndexAt(int x, int y) const; // rowAt(), kNone for none
    void renderRows(RenderContext& ctx, TTF_Font* font, int originX, int firstColumn, int iconRoom);
    void findToolTip(size_t row, int column, Uint64 rowPart, Uint64 cellPart);
    void fitText(std::string& out, std::string_view text, int room, TTF_Font* font) const;
    int textRoom(int column, bool icon) const; // Width for a cell's text, in window pixels
    TextStyle textStyle() const { return compact_ ? TextStyle::Caption : TextStyle::Body; }
    void askSlot(RowSlot& slot); // Its style and icon, unless it has them
    void fillSlot(RowSlot& slot); // askSlot()'s asking
    void forgetIcons();          // Every slot lets go of its icon: another size
    void updateIconPixels();     // After the view, icon size or scale changed: onIconSizeChanged
    int viewIconSize() const;    // Logical pixels, in the view as it is

    // Views other than details (ListViewViews.cpp)
    bool flows() const { return mode_ != ListViewMode::Details; }
    bool smallIcons() const { return mode_ == ListViewMode::Icons && iconSize_ < kSmallIconsBelow; }
    int nameColumn() const;               // Whose text is an item's name
    Flow flowFor(int width, int height) const; // For a viewport that size; List: how many lines too
    void layoutFlow(const SDL_Rect& rect); // ScrollViewer::layout(), with the items flowed for it
    long long lineStart(size_t line) const; // Along the lines' axis (down; List: across)
    int lineLength(size_t line) const;
    long long posStart(size_t pos) const;   // Across them
    int posLength() const;
    Box itemBox(size_t item) const;         // Its cell, in the content
    SDL_Rect toWindow(const Box& box) const;
    Block blockTouching(long long x0, long long y0, long long x1, long long y1) const; // Content coordinates
    size_t flowItemAt(int x, int y) const;  // rowIndexAt() for the other views
    std::optional<RowRange> flowVisible() const;
    size_t flowMove(SDL_Keycode key, size_t at) const; // Where a navigation key goes; kNone: not one of them
    void scrollToItem(size_t item, Scroll how);
    void renderFlow(RenderContext& ctx, TTF_Font* font);
    SDL_Color selectedShade(const RenderContext& ctx) const; // Behind a selected row or cell, translucent
    void drawItem(RenderContext& ctx, RowSlot& slot, const SDL_Rect& cell, TTF_Font* font, bool whole);
    void drawIcon(RenderContext& ctx, const RowSlot& slot, const SDL_Rect& square, bool dimmed) const;
    bool linesTouching(long long a, long long b, size_t& first, size_t& last) const; // Lines overlapping a to b, along them
    size_t slotsWanted() const;            // Slots for the items in view, and some
    long long listTotal(const Flow& f) const; // The List view's whole width, with the columns measured for f
    Label& prepareLabel(RowSlot& slot, int room, TTF_Font* font);
    Label& fillLabel(RowSlot& slot, int room, TTF_Font* font);
    void wrapName(std::string_view name, int room, TTF_Font* font, std::vector<std::string_view>& lines,
                  size_t maxLines = 0) const;
    SDL_Rect wholeNameRect() const;         // Where the focused item's whole name shows; empty if it doesn't
    bool showsWholeName() const;            // Whether the focused item's name shows whole, over the items below
    int textSkip() const { return lineSkip_ > 0 ? lineSkip_ : 16; }
    void placeFlowEditor();
    SDL_Rect flowTextRect(size_t row, const SDL_Rect& cell) const; // textRect() in the other views: the name's
    void keepInView(size_t item, size_t top); // After the items flowed anew
    void shownRowsChanged(std::optional<RowRange> rows); // Other rows in view without scrolling: onScrolled

    // The List view's columns, measured as they come into view: the widths
    // known by column, ascending, and before each, how much wider than
    // flow_.cellW the known columns before it are together
    int listWidth(size_t line) const;
    long long listLeft(size_t line) const;
    size_t listLineAt(long long x) const; // The last column starting at or before x
    void setListWidth(size_t line, int width);
    void forgetListWidths(size_t firstItem, size_t lastItem); // Of the columns holding these items
    bool measureListColumns(); // Those in view not measured yet; true if a width changed
    int measureListColumn(size_t line);

    // Editing
    enum class Tell { Now, Later }; // When the app hears of a commit: Later is once the window has dealt with the input at hand
    TextBox& ensureEditor();                    // Allocates and adopts editor_ on first use
    void closeEdit();                           // The box goes; no callbacks
    void endEdit(bool commit, Tell when);       // With callbacks; does nothing unless editing
    void editCommitted(size_t row, int column, std::string text, Tell when);
    void editCancelled(size_t row, int column);
    void editUnchanged(size_t row, int column, Tell when);
    void placeEditor();                         // Over its cell, as it is laid out and scrolled now
    void arrangeEditor();                       // Its part that doesn't tell the box where the pointer is
    void revealEditor();                        // Scrolls its row, and where its text starts, into view
    SDL_Rect editorRect() const;                // The part of the box in view; empty for none
    bool overEditor(int x, int y) const { return isEditing() && contains(editorRect(), x, y); }
    bool editKey(const SDL_KeyboardEvent& key);
    bool pressedEditing(const SDL_MouseButtonEvent& button);

    // The slow second click that asks for an edit (onEditRequested)
    bool asksForEdit(const SDL_MouseButtonEvent& button, size_t row, SDL_Keymod mods) const; // This press may
    bool onlySelected(size_t row) const { return focused_ == row && selection_.count() == 1 && selection_.contains(row); }
    SDL_Rect textRect(size_t row, int column) const; // Where the cell's text shows, as it was last drawn; empty for none
    void forgetSlowClick() { slowRow_ = kNone; slowDue_ = 0; }
    void requestEdit(); // It is due

    // Selecting by a rectangle
    enum class RectMode { Replace, Toggle, Add }; // What its rows do to the selection it started with
    void armRect(int x, int y, bool ctrl, bool shift); // A left press on the background, or on an unselected row
    bool rectMotion(int x, int y);         // While one is armed or drawn; true if it took the move
    void startRect();
    void updateRect();                     // Its rows from where it is now: the selection, the focused row, scrolling
    void rebaseRect();                     // The app set the selection: it goes on from that
    bool applyBlock(const Block& block);   // The other views, cells of some lines: true if the selection changed
    size_t nearestInBlock(long long x, long long y, const Block& block) const; // The item there, in the content
    bool closeRect();                      // It goes, and an armed press; no callbacks. True if one was drawn
    void endRect(bool restore, Tell when); // With callbacks; restore takes back what it selected
    void rectEnded(Tell when);
    bool rectKey(const SDL_KeyboardEvent& key);
    SDL_Rect rectInWindow() const;         // Reaching at most a little past the viewport
    SDL_FPoint edgeScrollSpeed() const;    // Window pixels a second, for where the pointer is past the rows' edges; also while a header is dragged
    void updateEdgeScroll();               // The pointer moved: starts or stops that
    bool edgeScrolls() const { return rectActive_ || draggedHeader_ >= 0; }

    // Selection, by the user: with callbacks
    void selectionChanged();              // Repaints and calls onSelectionChanged
    void moveFocus(size_t row, Move how); // A navigation key, or type-ahead
    void pressRow(size_t row, bool ctrl, bool shift);
    bool pressed(const SDL_MouseButtonEvent& button);
    bool released(int x, int y); // The left button
    bool startDrag();            // The armed press moved far enough; true if a drag began
    void setDropRow(size_t row);
    bool typeAhead(std::string_view input, Uint64 now); // Text input as it came
    bool typing(Uint64 now) const; // Within kTypeAheadTime of the last typed text
    std::optional<size_t> findPrefix(std::string_view text, size_t startRow);
    size_t anchor() const; // The anchor row, or the focused row, or row 0
    size_t caret() const;  // The focused row, or row 0; kNone without rows
    bool updateHot();      // From pointer_; true if that changed anything

    // The outline of cellPressable: the cell it would be for now, as the
    // pointer and the state are (row kNone for none), and the answer for it
    struct BoxTarget {
        size_t row      = kNone;
        int column      = -1;
        SDL_Keymod mods = SDL_KMOD_NONE;
        bool operator==(const BoxTarget& o) const { return row == o.row && column == o.column && mods == o.mods; }
        bool operator!=(const BoxTarget& o) const { return !(*this == o); }
    };
    BoxTarget boxTarget() const;

    // What a left press was on, for pairing presses into double-clicks: a
    // row, or a column's border in the header (row kNone)
    struct PressTarget {
        size_t row  = kNone;
        int divider = -1;
        bool operator==(const PressTarget& o) const { return row == o.row && divider == o.divider; }
    };
    detail::PressPairs<PressTarget> presses_;
    bool trackBox();         // After the pointer or the state changed: true if the cell to ask for did
    bool boxShown() const;   // Asks cellPressable if the answer it has is for another cell or stale
    void boxStale(size_t first, size_t last); // The data of these rows changed
    void drawBox(RenderContext& ctx, SDL_Rect text, const SDL_Rect& cell) const; // Round text, within cell

    std::vector<std::unique_ptr<ListViewColumn>> columns_;
    std::vector<int> order_; // Their indexes, from left to right
    bool reorderable_   = false; // setReorderableColumns()
    size_t count_       = 0;
    ListViewMode mode_  = ListViewMode::Details;
    int iconSize_       = kDefaultIconSize;
    int iconPixels_     = 0; // What rowIcon is asked for; 0 until the first measure
    std::vector<int> tileColumns_;
    Flow flow_;
    int lineSkip_       = 0; // Of the rows' font, from the last measure
    float measuredScale_ = 0.0f; // itemScale() at the last measure
    std::optional<RowRange> shownRows_; // visibleRows() as onScrolled last told
    std::vector<std::pair<size_t, int>> listKnown_; // The List view's measured columns: line, width
    std::vector<long long> listShift_;              // Before each of them, and after the last
    size_t listPerLine_ = 0;     // The items in a column listKnown_ was measured for
    bool listMeasuring_ = false; // measureListColumns() is on its way
    bool flowing_       = false; // layoutFlow() is on its way
    bool compact_       = false;
    double zoom_        = 1.0;
    double windowZoom_  = 1.0; // Of the last measure
    bool ignoresWindowZoom_ = false;
    double iconZoom_    = 1.0; // The zoom rowIcon is asked for: zoom_, once that has settled
    Uint64 iconsDue_    = 0;   // When it has; 0: it did
    std::shared_ptr<detail::ZoomFonts> zoomFonts_; // Whose zoomFont_ is
    TTF_Font* zoomFont_ = nullptr;                 // The rows' while zoomed; kept after
    TextStyle zoomStyle_ = TextStyle::Body;
    float zoomScale_     = 0.0f; // What it is sized for
    // Where the last setZoom() put the first row in view, in rows, and the
    // offset it got: the next one goes on from there, so that rounding to
    // pixels doesn't add up over a drag of a slider
    double zoomTop_      = 0.0;
    double zoomLeft_     = 0.0;
    SDL_Point zoomOffset_ = {-1, -1};
    bool gridLines_     = false;
    int detailsInset_   = 0; // setDetailsInset(), logical pixels
    bool single_        = false;
    int sortColumn_     = -1;
    bool sortAscending_ = true;

    RowSelection selection_;
    size_t focused_ = kNone;
    size_t anchor_  = kNone;
    std::optional<size_t> contextRow_;
    std::unique_ptr<ContextMenu> headerMenu_; // setHeaderContextMenu()
    std::optional<int> contextColumn_;

    SDL_Point pointer_    = {-1000000, -1000000};
    size_t hotRow_        = kNone; // Under the pointer
    int hotHeader_        = -1;
    int hotDivider_       = -1;
    int pressedHeader_    = -1;    // The header a left press is held on
    bool headerArmed_     = false; // That press may still become a drag
    SDL_Point headerFrom_ = {0, 0}; // Where that press went down
    int headerGrab_       = 0;     // How far into the header, from its left
    int draggedHeader_    = -1;    // pressedHeader_ once it is being dragged
    SDL_Point headerPointer_ = {0, 0}; // Where the pointer has dragged it

    // Columns sliding while one is dragged, and into place after it, in
    // window pixels right of their places. Only where they are drawn: nothing
    // is laid out or asked of the app for it.
    struct Slide {
        float at = 0.0f;
        int to   = 0;
    };
    std::vector<Slide> slides_;    // By column index; empty while every column is in its place
    int lifted_           = -1;    // The column drawn over the others: dragged, or on its way into place
    Uint64 slideDue_      = 0;     // The next frame; 0: nothing moves
    Uint64 slideLast_     = 0;     // The last one; 0: not yet
    int resizing_         = -1;    // The column whose border is being dragged
    int resizeFrom_       = 0;     // The pointer's x when the drag began
    int resizeWidth_      = 0;     // The column's width then
    size_t pendingSelect_ = kNone; // A press on a selected row: the release selects only it
    bool pendingToggle_   = false; // That press was with Ctrl: the release unselects it instead
    bool dragArmed_       = false; // A press on a row is held that may become a drag
    bool dragRight_       = false; // It is with the right button
    SDL_Point dragFrom_   = {0, 0}; // Where it went down
    size_t dragRow_       = kNone;  // On which row
    size_t dropRow_       = kNone;  // The row with the drop highlight
    Uint32 held_          = 0;     // The buttons pressed in the list view and not released yet (SDL_BUTTON_MASK)
    SDL_Cursor* cursor_   = nullptr; // The resize cursor, made when first needed

    // The outline of cellPressable
    BoxTarget boxTarget_;              // The cell it is for, as last tracked
    mutable BoxTarget boxAsked_;       // The cell the answer is for
    mutable bool boxAnswer_ = false;
    mutable bool boxFresh_  = false;   // boxAnswer_ holds for boxAsked_
    size_t boxDrawn_        = kNone;   // The row it is drawn on in this paint

    std::string typed_; // Type-ahead so far
    Uint64 typedAt_ = 0; // When its last character was typed, in nanoseconds

    // Of the last key press, for the text input that follows it
    Uint64 keyAt_  = 0;    // When; 0 once text took it
    bool keyTypes_ = true; // Its text is typed: not with Ctrl, Alt alone or the Windows key, nor Space that selected

    size_t reveal_ = kNone; // To scroll to once laid out
    bool placed_   = false; // Laid out at least once

    // The focused item's whole name, as the Icons view last showed it over
    // the items below
    struct WholeName {
        size_t row     = kNone; // Whose; kNone: to be found again
        int room       = -1;
        detail::FontKey font;
        std::vector<std::string> lines;
        std::vector<CachedText> texts;
        Box box; // The cell grown downwards to hold it
    };
    WholeName whole_;

    std::vector<RowSlot> slots_;
    std::vector<Cell> slotCells_; // Contiguous [slots_.size() * slotColumns_] buffer
    int slotColumns_ = 0;
    detail::FontKey font_; // The rows' font, from the last measure or paint
    std::function<SDL_Point(const std::string&)> measureText_; // LayoutContext::measureText, if set
    LayoutContext layoutCtx_; // From the last measure: for the edit box, made late, and a new zoom
    bool hasMeasured_ = false;

    // Editing
    std::unique_ptr<TextBox> editor_; // Over the cell while editing; allocated lazily on first use
    size_t editRow_     = kNone;      // kNone unless editing
    int editColumn_     = -1;
    bool editPressed_   = false; // A left press in the box is held: it gets the mouse until release
    std::string editInitial_;    // What the box started with: committing that is onEditUnchanged

    // The slow second click
    size_t slowRow_      = kNone;  // The row pressed; kNone: there is none
    int slowColumn_      = -1;
    SDL_Point slowFrom_  = {0, 0}; // Where
    Uint64 slowDue_      = 0;      // When it asks for the edit, in milliseconds; 0 while the button is held
    Uint64 focusedAt_    = 0;      // When the list view last got the focus, in nanoseconds
    unsigned dataVersion_ = 0;   // Counts setItemCount() and refresh(): row numbers mean something else since

    // Selecting by a rectangle
    bool rectFromUnselected_ = false; // setRectFromUnselected()
    bool rectArmed_        = false;  // A left press is held that may become one: on the background, or on a row (rectFromRow_)
    bool rectActive_       = false;  // One is being drawn
    bool rectFromRow_      = false;  // The press was on an unselected row: it starts from rectPrior_, not from what the press selected
    RowSelection rectPrior_;         // What a press on the background would have left selected; from its start to its first move, what the press did select
    size_t rectPriorFocused_ = kNone; // The focused row and the anchor before that press
    size_t rectPriorAnchor_  = kNone;
    RectMode rectMode_     = RectMode::Replace; // From the modifier keys at the press
    SDL_Point rectFrom_    = {0, 0}; // Where the press went down, in window coordinates
    int rectAnchorX_       = 0;      // And in the rows: from their left edge
    long long rectAnchorY_ = 0;      // and from the first row's top
    SDL_Point rectPointer_ = {0, 0}; // Its other corner, in window coordinates; also outside the viewport
    RowSelection rectBase_;          // The selection it started with, or the app set since
    size_t rectFocused_    = kNone;  // The focused row and the anchor it started with
    size_t rectAnchorRow_  = kNone;
    size_t rectFirst_      = kNone;  // The rows it touches, as applied to the selection; kNone for none
    size_t rectLast_       = kNone;
    Block rectBlock_;                // In the other views: the cells it touches, as applied

    // Scrolling on while the pointer is held past an edge, by a rectangle or a dragged header
    Uint64 edgeScrollDue_  = 0;      // When it next scrolls, the pointer being past an edge; 0: it isn't
    Uint64 edgeScrollLast_ = 0;      // When it last did; 0: not yet
    SDL_FPoint edgeCarry_  = {0, 0}; // Fractions of a pixel left over

    std::string tip_;    // The tooltip toolTipAt() last found, for part tipPart_ (0: none)
    Uint64 tipPart_ = 0;
    int tipColumn_  = -1; // The column it was found over
    Uint64 tipMiss_ = 0; // The cell last found to have no tooltip (0: none)
};

} // namespace velo
