#pragma once

#include "velo/Widget.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace velo {

// Size of one grid row or column:
//   auto - fits the largest child placed only in this track
//   120  - fixed size in (logical) pixels
//   *    - shares the space left over after fixed and auto tracks, in
//          proportion to its weight ("2*" gets twice as much as "*")
struct GridLength {
    enum class Unit { Auto, Pixel, Star };
    Unit unit   = Unit::Star;
    float value = 1.0f; // Pixels for Pixel, weight for Star

    static GridLength autoSize() { return {Unit::Auto, 0.0f}; }
    static GridLength pixels(int px) { return {Unit::Pixel, static_cast<float>(px)}; }
    static GridLength star(float weight = 1.0f) { return {Unit::Star, weight}; }

    bool operator==(const GridLength& o) const { return unit == o.unit && value == o.value; }
    bool operator!=(const GridLength& o) const { return !(*this == o); }
};

// Parses a comma-separated track list such as "auto, 120, *, 2*" (an empty or
// blank spec gives no tracks). Returns nullopt if any entry doesn't parse or
// is negative.
std::optional<std::vector<GridLength>> parseGridLengths(std::string_view spec);

// --- Grid Widget ---
// Children pick their cell with Widget::cell (row, column, spans) and are
// arranged in it according to their alignment. Out-of-range cells are clamped
// to the last row/column. Without rows/columns the grid has a single "*" track.
// A row or column that holds widgets, all of them hidden (Widget::setVisible),
// collapses whatever its size: it takes no space, nor the spacing next to it.
class Grid : public Widget {
public:
    const std::vector<GridLength>& rows() const { return rows_; }
    const std::vector<GridLength>& columns() const { return columns_; }
    int padding() const { return padding_; }             // Around the cells, on every side
    int rowSpacing() const { return rowSpacing_; }       // Between rows
    int columnSpacing() const { return columnSpacing_; } // Between columns

    void setRows(std::vector<GridLength> rows);
    void setColumns(std::vector<GridLength> columns);
    void setPadding(int padding) { setField(padding_, padding); }
    void setRowSpacing(int spacing) { setField(rowSpacing_, spacing); }
    void setColumnSpacing(int spacing) { setField(columnSpacing_, spacing); }

    bool dragsWindowAt(int, int) const override { return true; }

    bool handleEvent(const SDL_Event& e) override;
    void layout(const SDL_Rect& rect) override;
    void offsetBounds(int dx, int dy) override;
    bool seeThrough() const override { return true; } // Draws nothing of its own

    // Track sizes from the last layout (for tests and debugging)
    const std::vector<int>& rowSizes() const { return rowSizes_; }
    const std::vector<int>& columnSizes() const { return columnSizes_; }

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    std::vector<GridLength> rows_;
    std::vector<GridLength> columns_;
    int padding_       = 0;
    int rowSpacing_    = 0;
    int columnSpacing_ = 0;

    std::vector<int> naturalRows_; // Track sizes needed by the content (measure pass)
    std::vector<int> naturalColumns_;
    std::vector<int> rowSizes_;    // Final track sizes (arrange pass)
    std::vector<int> columnSizes_;
    std::vector<int> columnX_;     // Reusable scratch buffers for layout()
    std::vector<int> rowY_;
    std::vector<uint8_t> collapsedRows_; // Tracks whose widgets are all hidden (measure pass)
    std::vector<uint8_t> collapsedColumns_;
    std::vector<int> cellGrid_;     // Flat row*cols -> child index (-1 empty) when non-overlapping
    int cellGridRows_         = 0;
    int cellGridCols_         = 0;
    size_t cellGridChildren_  = 0;
    int trackShiftX_          = 0;  // Accumulated offsetBounds() delta on columnX_/rowY_
    int trackShiftY_          = 0;
    bool singleChildPerCell_  = false;
};

} // namespace velo
