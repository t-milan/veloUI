#pragma once

#include "velo/Widget.h"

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
};

// Parses a comma-separated track list such as "auto, 120, *, 2*" (an empty or
// blank spec gives no tracks). Returns nullopt if any entry doesn't parse or
// is negative.
std::optional<std::vector<GridLength>> parseGridLengths(std::string_view spec);

// --- Grid Widget ---
// Children pick their cell with Widget::cell (row, column, spans) and are
// arranged in it according to their alignment. Out-of-range cells are clamped
// to the last row/column. Without rows/columns the grid has a single "*" track.
class Grid : public Widget {
public:
    std::vector<GridLength> rows;
    std::vector<GridLength> columns;
    int padding       = 0;
    int rowSpacing    = 0;
    int columnSpacing = 0;

    void layout(const SDL_Rect& rect) override;

    // Track sizes from the last layout (for tests and debugging)
    const std::vector<int>& rowSizes() const { return rowSizes_; }
    const std::vector<int>& columnSizes() const { return columnSizes_; }

protected:
    SDL_Point measureContent(const LayoutContext& ctx) override;

private:
    std::vector<int> naturalRows_; // Track sizes needed by the content (measure pass)
    std::vector<int> naturalColumns_;
    std::vector<int> rowSizes_;    // Final track sizes (arrange pass)
    std::vector<int> columnSizes_;
};

} // namespace velo
