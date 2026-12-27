#pragma once

#include "velo/Widget.h"

#include <functional>
#include <vector>

namespace velo {

class Grid;

// ============================================================================
// GRID SPLITTER (Resizes a Grid Column or Row)
// ============================================================================
// A divider the user drags to resize a column of the Grid it is in, like
// WPF's GridSplitter. Give it a column of its own (an auto column) between
// two others: it resizes the fixed-size (pixel) column next to it, the one
// before it if that has a fixed size, otherwise the one after; star columns
// take up the difference. With ResizeDirection::Rows it does the same to rows,
// in a row of its own.
//
//   <Grid columns="240,auto,*">
//       <ScrollViewer column="0"><TreeView id="outline" /></ScrollViewer>
//       <GridSplitter column="1" minsize="120" maxsize="480" />
//       <Pages column="2" />
//   </Grid>
//
//  - Mouse: dragging resizes the column, which never grows past what the star
//    columns have; Esc while dragging puts it back. Over the splitter the
//    pointer is the left-right (or up-down) resize cursor.
//  - Keys while focused: Left and Right (Up and Down for rows) move the
//    splitter kKeyStep logical pixels.
// The column's size stays within minSize() and maxSize(). Each change sets the
// grid's columns (Grid::setColumns()) and calls onResized.
//
// It draws a 1 px line down its middle in the theme's divider color, an edge
// between the panes, and a grip while hovered or dragged. Hiding it with the
// pane it resizes (Widget::setVisible()) collapses both their columns.
//
// With setCollapsible(true), dragging does that too: the column stops at
// minSize(), and once the pointer is past half of that the pane folds away.
// Dragged back before the button is released, it unfolds. setCollapsed() does
// the same from code, e.g. for a button that brings the pane back.
class GridSplitter : public Widget {
public:
    enum class ResizeDirection { Columns, Rows };

    static constexpr int kThickness = 5;  // Across the line, unless it has an explicit width (height for rows)
    static constexpr int kKeyStep   = 10; // Per arrow key press

    // After the user resized the column (or row), with its new size in logical
    // pixels, as in GridLength::pixels(): e.g. to give the same pane in every
    // tab that size. Not for changes from code.
    std::function<void(int size)> onResized;

    // After the user's dragging folded the pane away (true) or unfolded it
    // again (false), which can happen several times in one drag. Not for
    // setCollapsed().
    std::function<void(bool collapsed)> onCollapsed;

    GridSplitter() = default;
    ~GridSplitter() override;

    ResizeDirection resizeDirection() const { return direction_; }
    void setResizeDirection(ResizeDirection direction) { setField(direction_, direction); }

    // The range of sizes it gives the column, in logical pixels; a maxSize()
    // of 0 sets no limit (beyond the star columns' space)
    int minSize() const { return minSize_; }
    int maxSize() const { return maxSize_; }
    void setMinSize(int size) { minSize_ = SDL_max(size, 0); }
    void setMaxSize(int size) { maxSize_ = SDL_max(size, 0); }

    // The index of the column (or row) it resizes, from its cell and the
    // grid's tracks; -1 if it isn't in a grid or has no pixel track next to it
    int resizedTrack() const;

    // Whether dragging well past minSize() folds the pane away
    bool isCollapsible() const { return collapsible_; }
    void setCollapsible(bool collapsible) { collapsible_ = collapsible; }

    // Folds away the pane, which is the widgets in the column it resizes and
    // in no other, along with the splitter, or brings them back; the column
    // keeps its size meanwhile. Widgets that were hidden already stay so.
    // Works without setCollapsible() too, and ends a drag. Folded by a drag,
    // the splitter itself hides as the drag ends, and the column gets the size
    // back that it had as the drag began.
    bool isCollapsed() const { return collapsed_; }
    void setCollapsed(bool collapsed);

    bool isDragging() const { return dragging_; }
    bool isHovered() const { return hovered_; }

    bool acceptsFocus() const override { return true; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    void focusChanged(bool) override { invalidate(false); }

private:
    Grid* grid() const;
    bool columns() const { return direction_ == ResizeDirection::Columns; }

    // +1 if the resized track is before the splitter (moving the splitter
    // forward grows it), -1 if after
    int sign(int track) const;

    // The largest size the track can have without overflowing the grid: its
    // size now plus the star tracks', in logical pixels; -1 for no limit
    int roomFor(int track) const;

    // Gives the track size (logical pixels) within the limits and calls
    // onResized; false if that changed nothing
    bool resizeTo(int track, int size, int room);

    // Hides the widgets in the track, or shows again those it hid
    void foldPane(int track, bool fold);

    // The drag to size: folds or unfolds the pane, or resizes the track
    bool dragTo(int size);
    void endDrag();

    void updateCursor();

    ResizeDirection direction_ = ResizeDirection::Columns;
    int minSize_               = 0;
    int maxSize_               = 0;

    bool collapsible_ = false;
    bool collapsed_   = false;
    std::vector<Widget*> folded_; // What it hid; only those still in the grid are used

    bool hovered_    = false;
    bool dragging_   = false;
    int dragTrack_   = -1;
    int dragFrom_    = 0; // The pointer's coordinate along the axis when the drag began
    int startSize_   = 0; // The track's size then, logical pixels
    int dragRoom_    = -1; // roomFor() then
    SDL_Cursor* cursor_ = nullptr; // Borrowed from Application::systemCursor()
};

} // namespace velo
