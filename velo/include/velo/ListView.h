#pragma once

#include "velo/Image.h"
#include "velo/ScrollViewer.h"
#include "velo/TextBox.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace velo {

class ListView;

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
    bool visible_        = true;

    // The header's text as drawn, from the last paint
    CachedText text_;
    std::string fitted_;
    TTF_Font* fittedFont_ = nullptr;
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
//    below the last row or right of the last column, selects nothing, and
//    dragged from there it draws a rectangle that selects the rows it
//    touches (see "Selecting by dragging a rectangle" below). A double-click
//    on a row calls onItemInvoked.
//  - A right press selects only the row under it unless it is selected
//    already, or nothing on the background; the context menu then opens on
//    release, and contextRow() tells which row it is for.
//  - Keys while focused: Up/Down, PgUp/PgDn and Home/End move the focused
//    row and select it; with Shift they select from the anchor to it; with
//    Ctrl they move the focused row only, and Ctrl+Space toggles it. Space
//    selects it. Ctrl+A selects every row. Enter calls onItemInvoked, if
//    set. Left/Right scroll sideways. Typing selects the next row whose
//    first cell starts with what was typed (see onFindPrefix).
//  - Header: clicking a column's header calls onHeaderClicked; dragging the
//    border at a column's right resizes it, double-clicking that border fits
//    it to the rows in view (see autoSizeColumn()).
// A cell whose text is cut short shows the whole text as its tooltip, unless
// rowToolTip gives the row one.
//
// Rows are dragged out, and dropped on, as files in Explorer, once the app
// sets onDragStarting and onDragOver: see "Dragging rows out, and dropping
// on rows" below and docs/drag-and-drop.md.
//
// A cell is edited in place, as Explorer renames a file, when the app asks
// for it: beginEdit() puts a text box over the cell's text, Enter or the
// focus leaving commits (onEditCommitted), Esc cancels. See "Editing a cell
// in place" below.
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
    };
    static constexpr Sizes kRegular = {32, 32, 12, 8, 4, 2, 16, 10, 6};
    static constexpr Sizes kCompact = {20, 24, 8, 4, 2, 1, 12, 8, 3};
    static constexpr int kIconSize  = 16; // Either way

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

    // A row's icon, drawn kIconSize square before the first shown column's
    // text; null for none. The app owns the images, which rows share, and
    // keeps each alive until the next refresh after it stops returning it.
    std::function<const Image*(size_t row)> rowIcon;

    std::function<RowStyle(size_t row)> rowStyle;

    // A row's tooltip, over any of its cells; empty for none, when a cell
    // whose text is cut short shows its whole text. Asked as the pointer
    // comes to rest on a row. Lines break at '\n'.
    std::function<std::string_view(size_t row)> rowToolTip;

    // Type-ahead: the first row at or after startRow, going on from row 0
    // after the last, whose first column starts with text (UTF-8, lowercase
    // where the keys typed letters), compared the way the app sorts and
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

    // Enter on the focused row, or a double-click on a row
    std::function<void(size_t row)> onItemInvoked;

    // A click on a column's header. The list view doesn't sort: sort the
    // data, then call setSortIndicator() and refresh().
    std::function<void(int column)> onHeaderClicked;

    // After the user resized a column: once when a drag of its border ends,
    // and after a double-click on it. width is the new ListViewColumn::width().
    std::function<void(int column, int width)> onColumnResized;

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
    // goes to the folder being shown rather than to a row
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

    ListView();
    ~ListView() override;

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

    // --- Selecting by dragging a rectangle ---
    // A left press on the background (below the last row, or right of the
    // last column) that moves further than the system's drag distance draws
    // a rectangle from where it went down to the pointer, and the rows the
    // rectangle touches are selected while it is drawn: alone, or with Ctrl
    // held at the press toggled against the selection it started with, or
    // with Shift (or Ctrl+Shift) added to it. Rows that leave it again go
    // back to what they were. The corner at the press stays with its row and
    // column as the list scrolls; holding the pointer past an edge of the
    // rows scrolls on, faster the further past it, and the wheel scrolls as
    // ever. The focused row follows the pointer's end of the rectangle.
    // onSelectionChanged runs at each change. Not in a single-select list
    // view, and never from a press on a row.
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
    // and onEditCancelled. Only the app starts an edit: call it for F2
    // (Window::onKeyDown), from a menu item, or after adding a row.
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
    TextBox& editBox() { return editor_; }
    const TextBox& editBox() const { return editor_; }

    // --- Scrolling ---
    // scrollToRow() scrolls up or down as little as it takes to show row,
    // once the list view is laid out. visibleRows() are the rows in view,
    // also those partly in view; nullopt if there are none.
    void scrollToRow(size_t row, Scroll how = Scroll::Jump);
    std::optional<RowRange> visibleRows() const;

    // kCompact sizes and the caption font: 20 px rows rather than 32, as a
    // compact TreeView
    bool isCompact() const { return compact_; } // The edit box too
    void setCompact(bool compact);
    const Sizes& sizes() const { return compact_ ? kCompact : kRegular; }

    // In window coordinates, from the last layout: a row (empty while it is
    // out of view; it may reach past the viewport), a column's header (empty
    // while hidden), a cell, and the row at x, y (nullopt if none, as over
    // the header and on the background). A row is as wide as the shown
    // columns: right of the last one is the background, as below the last
    // row.
    SDL_Rect rowRect(size_t row) const;
    SDL_Rect headerRect(int column) const;
    SDL_Rect cellRect(size_t row, int column) const;
    std::optional<size_t> rowAt(int x, int y) const;

    bool acceptsFocus() const override { return true; }
    bool takesFocusOnRightClick() const override { return true; } // The menu's commands act on its selection
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void layout(const SDL_Rect& rect) override;
    void render(RenderContext& ctx) override;
    SDL_Rect contextAnchor() const override; // The edit box or the focused row, where it is in view
    Widget* contextTargetAt(int x, int y) override; // The edit box where it is: its menu is the text's
    const std::string& toolTipAt(int x, int y, Uint64& part) override;

    // While editing, the edit box's
    bool wantsTextInput() const override { return isEditing(); }
    bool handleTextInput(std::string_view input) override;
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
        TTF_Font* font = nullptr; // What it was fitted with
        int room       = -1;      // The width it was fitted to; -1: not asked yet
        int fullWidth  = 0;       // Of the whole text
        bool cut       = false;   // shown is short of the whole text
    };

    // A row in view, or lately in view: slot row % slots_.size() holds it
    struct RowSlot {
        size_t row        = kNone;
        bool asked        = false; // icon and style are the row's
        const Image* icon = nullptr;
        RowStyle style;
        std::unique_ptr<Cell[]> cells; // By column index
        int cellCount = 0;
    };

    enum class Move { Select, Extend, FocusOnly }; // What a navigation key does on its way

    // Columns
    void columnsChanged(bool widths); // A column was added, removed, hidden or resized
    int firstShownColumn() const; // -1 if none
    int columnLeft(int column) const; // From the rows' left edge, in window pixels
    int columnWidth(int column) const; // In window pixels; 0 while hidden
    int columnsWidth() const;
    int columnAt(int x) const;  // The shown column at window x; -1 if none
    bool inHeader(int x, int y) const;
    int dividerAt(int x, int y) const; // The resizable column whose right border is at x, y in the header; -1 if none
    int headerAt(int x, int y) const;  // The column whose header is at x, y; -1 if none
    int fittingWidth(int column);      // Logical pixels, for autoSizeColumn()
    void resizeColumn(int column, int width); // Clamped; lays out again
    void updateCursor();

    // Rows
    int rowHeight() const { return px(sizes().rowHeight); }
    long long rowTop(size_t row) const; // In window coordinates, also far out of view
    int pageRows() const;               // Rows in a page, for PgUp/PgDn
    void relayout();                    // After the count or the columns changed: bars and scroll position
    void dataChanged();                 // Forgets what the rows show, and the selection
    RowSlot* slotFor(size_t row);       // Its slot, emptied if it held another row; null without slots
    RowSlot* slotOf(size_t row);        // Its slot if it holds that row; null otherwise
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

    // Editing
    enum class Tell { Now, Later }; // When the app hears of a commit: Later is once the window has dealt with the input at hand
    void closeEdit();                           // The box goes; no callbacks
    void endEdit(bool commit, Tell when);       // With callbacks; does nothing unless editing
    void editCommitted(size_t row, int column, std::string text, Tell when);
    void editCancelled(size_t row, int column);
    void placeEditor();                         // Over its cell, as it is laid out and scrolled now
    void revealEditor();                        // Scrolls its row, and where its text starts, into view
    SDL_Rect editorRect() const;                // The part of the box in view; empty for none
    bool overEditor(int x, int y) const { return isEditing() && contains(editorRect(), x, y); }
    bool editKey(const SDL_KeyboardEvent& key);
    bool pressedEditing(const SDL_MouseButtonEvent& button);

    // Selecting by a rectangle
    enum class RectMode { Replace, Toggle, Add }; // What its rows do to the selection it started with
    void armRect(int x, int y, bool ctrl, bool shift); // A left press on the background
    bool rectMotion(int x, int y);         // While one is armed or drawn; true if it took the move
    void startRect();
    void updateRect();                     // Its rows from where it is now: the selection, the focused row, scrolling
    void rebaseRect();                     // The app set the selection: it goes on from that
    bool closeRect();                      // It goes, and an armed press; no callbacks. True if one was drawn
    void endRect(bool restore, Tell when); // With callbacks; restore takes back what it selected
    void rectEnded(Tell when);
    bool rectKey(const SDL_KeyboardEvent& key);
    SDL_Rect rectInWindow() const;         // Reaching at most a little past the viewport
    SDL_FPoint rectScrollSpeed() const;    // Window pixels a second, for where the pointer is past the rows' edges

    // Selection, by the user: with callbacks
    void selectionChanged();              // Repaints and calls onSelectionChanged
    void moveFocus(size_t row, Move how); // A navigation key, or type-ahead
    void pressRow(size_t row, bool ctrl, bool shift);
    bool pressed(const SDL_MouseButtonEvent& button);
    bool released(int x, int y); // The left button
    bool startDrag();            // The armed press moved far enough; true if a drag began
    void setDropRow(size_t row);
    bool typeAhead(char c, Uint64 now);
    std::optional<size_t> findPrefix(std::string_view text, size_t startRow);
    size_t anchor() const; // The anchor row, or the focused row, or row 0
    size_t caret() const;  // The focused row, or row 0; kNone without rows
    bool updateHot();      // From pointer_; true if that changed anything

    std::vector<std::unique_ptr<ListViewColumn>> columns_;
    size_t count_       = 0;
    bool compact_       = false;
    bool single_        = false;
    int sortColumn_     = -1;
    bool sortAscending_ = true;

    RowSelection selection_;
    size_t focused_ = kNone;
    size_t anchor_  = kNone;
    std::optional<size_t> contextRow_;

    SDL_Point pointer_    = {-1000000, -1000000};
    size_t hotRow_        = kNone; // Under the pointer
    int hotHeader_        = -1;
    int hotDivider_       = -1;
    int pressedHeader_    = -1;    // The header a left press is held on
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
    size_t lastPressed_   = kNone; // The row of the last left press, for double-clicks
    SDL_Cursor* cursor_   = nullptr; // The resize cursor, made when first needed

    std::string typed_; // Type-ahead so far
    Uint64 typedAt_ = 0; // When its last character was typed, in nanoseconds

    size_t reveal_ = kNone; // To scroll to once laid out
    bool placed_   = false; // Laid out at least once

    std::vector<RowSlot> slots_;
    TTF_Font* font_ = nullptr; // The rows' font, from the last measure or paint
    std::function<SDL_Point(const std::string&)> measureText_; // LayoutContext::measureText, if set

    // Editing
    TextBox editor_;             // Over the cell while editing; a part, not a child
    size_t editRow_     = kNone; // kNone unless editing
    int editColumn_     = -1;
    bool editPressed_   = false; // A left press in the box is held: it gets the mouse until release
    std::string editInitial_;    // What the box started with: committing that tells nobody
    unsigned dataVersion_ = 0;   // Counts setItemCount() and refresh(): row numbers mean something else since

    // Selecting by a rectangle
    bool rectArmed_        = false;  // A left press on the background is held that may become one
    bool rectActive_       = false;  // One is being drawn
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
    Uint64 rectScrollDue_  = 0;      // When it next scrolls, the pointer being past an edge; 0: it isn't
    Uint64 rectScrollLast_ = 0;      // When it last did; 0: not yet
    SDL_FPoint rectCarry_  = {0, 0}; // Fractions of a pixel left over

    std::string tip_;    // The tooltip toolTipAt() last found, for part tipPart_ (0: none)
    Uint64 tipPart_ = 0;
    Uint64 tipMiss_ = 0; // The cell last found to have no tooltip (0: none)
};

} // namespace velo
