#include "velo/Grid.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>

namespace velo {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

std::optional<GridLength> parseGridLength(std::string_view token) {
    token = trim(token);
    if (equalsIgnoreCase(token, "auto")) return GridLength::autoSize();

    std::string number(token);
    const bool star = !number.empty() && number.back() == '*';
    if (star) number.pop_back();
    if (star && trim(number).empty()) return GridLength::star(1.0f);

    char* end   = nullptr;
    float value = std::strtof(number.c_str(), &end);
    if (end == number.c_str() || *end != '\0' || !std::isfinite(value) || value < 0.0f) return std::nullopt;
    return star ? GridLength::star(value) : GridLength::pixels(static_cast<int>(std::lround(value)));
}

const std::vector<GridLength>& tracksOrDefault(const std::vector<GridLength>& tracks) {
    static const std::vector<GridLength> kSingleStar = {GridLength::star(1.0f)};
    return tracks.empty() ? kSingleStar : tracks;
}

// A child's placement along one axis, clamped to the existing tracks
struct Span {
    int start = 0;
    int count = 1;
};

Span clampSpan(int start, int count, int trackCount) {
    start = std::clamp(start, 0, trackCount - 1);
    count = std::clamp(count, 1, trackCount - start);
    return {start, count};
}

struct AxisItem {
    Span span;
    int size = 0; // Desired size along this axis
};

int sum(const std::vector<int>& sizes, int start, int count) {
    int total = 0;
    for (int i = start; i < start + count; ++i) total += sizes[i];
    return total;
}

// Tracks that hold widgets, all of them hidden, collapse: they take no
// space, nor the spacing next to them. Empty tracks keep their size.
using Collapsed = std::vector<uint8_t>;

// The spacing between the tracks of span that haven't collapsed
int gaps(const Collapsed& collapsed, Span span, int spacing) {
    int shown = 0;
    for (int i = span.start; i < span.start + span.count; ++i) {
        if (!collapsed[i]) ++shown;
    }
    return shown > 1 ? spacing * (shown - 1) : 0;
}

int gaps(const Collapsed& collapsed, int spacing) {
    return gaps(collapsed, {0, static_cast<int>(collapsed.size())}, spacing);
}

// Track sizes the content needs: fixed tracks keep their size (logical pixels,
// scaled), auto and star tracks fit their largest single-track child. A
// spanning child that doesn't fit in its tracks grows the last auto track it
// spans, if any. Collapsed tracks need nothing.
std::vector<int> naturalSizes(const std::vector<GridLength>& tracks, const Collapsed& collapsed,
                              const std::vector<AxisItem>& items, int spacing, float scale) {
    std::vector<int> sizes(tracks.size(), 0);
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (tracks[i].unit == GridLength::Unit::Pixel && !collapsed[i]) {
            sizes[i] = scaled(static_cast<int>(std::lround(tracks[i].value)), scale);
        }
    }
    for (const AxisItem& item : items) {
        int track = item.span.start;
        if (item.span.count == 1 && tracks[track].unit != GridLength::Unit::Pixel) {
            sizes[track] = std::max(sizes[track], item.size);
        }
    }
    for (const AxisItem& item : items) {
        if (item.span.count == 1) continue;
        int available = sum(sizes, item.span.start, item.span.count) + gaps(collapsed, item.span, spacing);
        int lastAuto  = -1;
        for (int i = item.span.start; i < item.span.start + item.span.count; ++i) {
            if (tracks[i].unit == GridLength::Unit::Auto && !collapsed[i]) lastAuto = i;
        }
        if (lastAuto >= 0 && item.size > available) sizes[lastAuto] += item.size - available;
    }
    return sizes;
}

// Final track sizes within the available length: fixed and auto tracks get
// their natural size, star tracks share the remainder by weight. Collapsed
// tracks get nothing. Writes into `sizes` reusing its capacity.
void computeFinalSizes(const std::vector<GridLength>& tracks, const Collapsed& collapsed,
                       const std::vector<int>& natural, int available, std::vector<int>& sizes) {
    sizes.assign(tracks.size(), 0);
    int used          = 0;
    float totalWeight = 0.0f;
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (collapsed[i]) continue;
        if (tracks[i].unit == GridLength::Unit::Star) {
            totalWeight += tracks[i].value;
        } else {
            sizes[i] = natural[i];
            used += sizes[i];
        }
    }

    if (totalWeight > 0.0f) {
        const int remaining = std::max(available - used, 0);
        int given           = 0;
        int lastStar        = -1;
        for (size_t i = 0; i < tracks.size(); ++i) {
            if (tracks[i].unit != GridLength::Unit::Star || collapsed[i]) continue;
            sizes[i] = static_cast<int>(remaining * (tracks[i].value / totalWeight));
            given += sizes[i];
            lastStar = static_cast<int>(i);
        }
        sizes[lastStar] += remaining - given; // Rounding leftovers
    }
}

std::vector<int> finalSizes(const std::vector<GridLength>& tracks, const Collapsed& collapsed,
                            const std::vector<int>& natural, int available) {
    std::vector<int> sizes;
    computeFinalSizes(tracks, collapsed, natural, available, sizes);
    return sizes;
}

bool spansUnit(const std::vector<GridLength>& tracks, Span span, GridLength::Unit unit) {
    for (int i = span.start; i < span.start + span.count; ++i) {
        if (tracks[i].unit == unit) return true;
    }
    return false;
}

bool spansStar(const std::vector<GridLength>& tracks, Span span) {
    return spansUnit(tracks, span, GridLength::Unit::Star);
}

bool hasStar(const std::vector<GridLength>& tracks) { return spansStar(tracks, {0, static_cast<int>(tracks.size())}); }

// Each track's length before the star tracks share out the space: a fixed
// track's size (logical pixels, scaled), unbounded for auto and star tracks
std::vector<int> fixedLengths(const std::vector<GridLength>& tracks, float scale) {
    std::vector<int> lengths(tracks.size(), kUnbounded);
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (tracks[i].unit == GridLength::Unit::Pixel) {
            lengths[i] = scaled(static_cast<int>(std::lround(tracks[i].value)), scale);
        }
    }
    return lengths;
}

// The length a child spanning span can have: its tracks' lengths and the gaps
// between them, unbounded if one of them is
int spanLength(const std::vector<int>& lengths, const Collapsed& collapsed, Span span, int spacing) {
    if (span.count == 1) return lengths[span.start];
    int length = gaps(collapsed, span, spacing);
    for (int i = span.start; i < span.start + span.count; ++i) {
        if (lengths[i] == kUnbounded) return kUnbounded;
        length += lengths[i];
    }
    return length;
}

// Where each track starts; a collapsed one where the next one does
void computeTrackOffsets(const std::vector<int>& sizes, const Collapsed& collapsed, int start, int spacing,
                         std::vector<int>& offsets) {
    offsets.resize(sizes.size());
    for (size_t i = 0; i < sizes.size(); ++i) {
        offsets[i] = start;
        if (!collapsed[i]) start += sizes[i] + spacing;
    }
}

// The tracks that hold widgets, all of them hidden; spanOf gives a child's
// tracks, hidden whether it is hidden
template <typename Children, typename SpanOf, typename IsHidden>
Collapsed collapsedTracks(const Children& children, int trackCount, SpanOf spanOf, IsHidden hidden) {
    enum State : char { Empty, Hidden, Shown };
    std::vector<char> states(trackCount, Empty);
    for (const auto& child : children) {
        const Span span    = spanOf(*child);
        const bool visible = !hidden(*child);
        for (int i = span.start; i < span.start + span.count; ++i) {
            if (visible) {
                states[i] = Shown;
            } else if (states[i] == Empty) {
                states[i] = Hidden;
            }
        }
    }
    Collapsed collapsed(trackCount);
    for (int i = 0; i < trackCount; ++i) collapsed[i] = states[i] == Hidden;
    return collapsed;
}

} // namespace

std::optional<std::vector<GridLength>> parseGridLengths(std::string_view spec) {
    std::vector<GridLength> tracks;
    if (trim(spec).empty()) return tracks;

    size_t pos = 0;
    while (true) {
        size_t comma = spec.find(',', pos);
        auto track   = parseGridLength(spec.substr(pos, comma == std::string_view::npos ? comma : comma - pos));
        if (!track) return std::nullopt;
        tracks.push_back(*track);
        if (comma == std::string_view::npos) break;
        pos = comma + 1;
    }
    return tracks;
}

void Grid::setRows(std::vector<GridLength> rows) {
    if (rows == rows_) return;
    rows_ = std::move(rows);
    invalidate();
}

void Grid::setColumns(std::vector<GridLength> columns) {
    if (columns == columns_) return;
    columns_ = std::move(columns);
    invalidate();
}

SDL_Point Grid::measureContent(const LayoutContext& ctx, SDL_Point available) {
    const auto& rowTracks    = tracksOrDefault(rows_);
    const auto& columnTracks = tracksOrDefault(columns_);
    const int rowCount       = static_cast<int>(rowTracks.size());
    const int columnCount    = static_cast<int>(columnTracks.size());
    const int rowGap = px(rowSpacing_), columnGap = px(columnSpacing_);
    const auto hidden = [](const Widget& child) { return hiddenItself(child); };
    collapsedRows_ = collapsedTracks(children, rowCount, [&](const Widget& child) {
        return clampSpan(child.cell().row, child.cell().rowSpan, rowCount);
    }, hidden);
    collapsedColumns_ = collapsedTracks(children, columnCount, [&](const Widget& child) {
        return clampSpan(child.cell().column, child.cell().columnSpan, columnCount);
    }, hidden);
    const Collapsed &collapsedRows = collapsedRows_, &collapsedColumns = collapsedColumns_;

    // What the tracks share: the space inside the padding, less the gaps
    const int pad       = px(padding_);
    const int tracksW   = shrink(available.x, pad * 2 + gaps(collapsedColumns, columnGap));
    const int tracksH   = shrink(available.y, pad * 2 + gaps(collapsedRows, rowGap));
    const bool limitedW = tracksW != kUnbounded, limitedH = tracksH != kUnbounded;

    // A child in a star track gets the track's share of the space, known once
    // the children in the other tracks have sized them; with no limit on that
    // axis, it may be as long as it likes. The children are measured in groups
    // by whether they're in a star column and a star row, in WPF's order:
    // those in neither, then those in only a star column at the columns'
    // shares, then those in a star row at the rows' shares. Children in only a
    // star row (auto or fixed columns) size columns too, so they go before the
    // star columns are shared out, at the rows' shares; if a child in only a
    // star column sizes an auto row, that isn't known yet, so they're measured
    // at an unbounded height first and again once the rows are shared out.
    const bool starColumns = limitedW && hasStar(columnTracks), starRows = limitedH && hasStar(rowTracks);
    const std::vector<int> fixedWidths  = fixedLengths(columnTracks, scale());
    const std::vector<int> fixedHeights = fixedLengths(rowTracks, scale());
    enum Group { Neither, StarRow, StarColumn, Both };
    struct Placed {
        Span rows, columns;
        Group group;
        bool measured  = false;
        SDL_Point size = {0, 0};
    };
    std::vector<Placed> placed;
    placed.reserve(children.size());
    int inGroup[4]    = {};
    bool autoRowsWait = false; // A child in only a star column sizes an auto row
    for (const auto& child : children) {
        const Span rows         = clampSpan(child->cell().row, child->cell().rowSpan, rowCount);
        const Span columns      = clampSpan(child->cell().column, child->cell().columnSpan, columnCount);
        const bool inStarColumn = starColumns && spansStar(columnTracks, columns);
        const bool inStarRow    = starRows && spansStar(rowTracks, rows);
        const Group group       = inStarColumn ? (inStarRow ? Both : StarColumn) : (inStarRow ? StarRow : Neither);
        placed.push_back({rows, columns, group});
        ++inGroup[group];
        if (group == StarColumn && spansUnit(rowTracks, rows, GridLength::Unit::Auto)) autoRowsWait = true;
    }
    auto measureGroup = [&](Group group, const std::vector<int>& widths, const std::vector<int>& heights) {
        for (size_t i = 0; inGroup[group] > 0 && i < placed.size(); ++i) {
            Placed& p = placed[i];
            if (p.group != group) continue;
            p.size     = children[i]->measure(ctx, {spanLength(widths, collapsedColumns, p.columns, columnGap),
                                                    spanLength(heights, collapsedRows, p.rows, rowGap)});
            p.measured = true;
        }
    };
    // Track sizes the children measured so far need
    std::vector<AxisItem> items;
    items.reserve(placed.size());
    auto natural = [&](bool rows) {
        items.clear();
        for (const Placed& p : placed) {
            if (p.measured) items.push_back(rows ? AxisItem{p.rows, p.size.y} : AxisItem{p.columns, p.size.x});
        }
        return rows ? naturalSizes(rowTracks, collapsedRows, items, rowGap, scale())
                    : naturalSizes(columnTracks, collapsedColumns, items, columnGap, scale());
    };
    std::vector<int> sharedWidths, sharedHeights;
    auto shareRows = [&]() -> const std::vector<int>& {
        if (starRows) sharedHeights = finalSizes(rowTracks, collapsedRows, natural(true), tracksH);
        return starRows ? sharedHeights : fixedHeights;
    };
    auto shareColumns = [&]() -> const std::vector<int>& {
        if (starColumns) sharedWidths = finalSizes(columnTracks, collapsedColumns, natural(false), tracksW);
        return starColumns ? sharedWidths : fixedWidths;
    };

    measureGroup(Neither, fixedWidths, fixedHeights);
    const bool inStarColumns = inGroup[StarColumn] + inGroup[Both] > 0;
    const std::vector<int>* widths = &fixedWidths;
    if (!autoRowsWait || inGroup[StarRow] == 0) {
        if (inGroup[StarRow] > 0) measureGroup(StarRow, fixedWidths, shareRows());
        if (inStarColumns) widths = &shareColumns();
        measureGroup(StarColumn, *widths, fixedHeights);
    } else {
        measureGroup(StarRow, fixedWidths, fixedHeights);
        widths = &shareColumns();
        measureGroup(StarColumn, *widths, fixedHeights);
        measureGroup(StarRow, fixedWidths, shareRows());
        if (inGroup[Both] > 0) widths = &shareColumns();
    }
    if (inGroup[Both] > 0) measureGroup(Both, *widths, shareRows());
    naturalRows_    = natural(true);
    naturalColumns_ = natural(false);

    return {sum(naturalColumns_, 0, columnCount) + gaps(collapsedColumns, columnGap) + pad * 2,
            sum(naturalRows_, 0, rowCount) + gaps(collapsedRows, rowGap) + pad * 2};
}

void Grid::layout(const SDL_Rect& rect) {
    bounds = rect;
    const auto& rowTracks    = tracksOrDefault(rows_);
    const auto& columnTracks = tracksOrDefault(columns_);
    const int rowCount       = static_cast<int>(rowTracks.size());
    const int columnCount    = static_cast<int>(columnTracks.size());

    // Tracks may have changed since the last measure pass
    naturalRows_.resize(rowCount, 0);
    naturalColumns_.resize(columnCount, 0);
    collapsedRows_.resize(rowCount, 0);
    collapsedColumns_.resize(columnCount, 0);

    const int pad = px(padding_), rowGap = px(rowSpacing_), columnGap = px(columnSpacing_);
    computeFinalSizes(columnTracks, collapsedColumns_, naturalColumns_,
                      rect.w - pad * 2 - gaps(collapsedColumns_, columnGap), columnSizes_);
    computeFinalSizes(rowTracks, collapsedRows_, naturalRows_,
                      rect.h - pad * 2 - gaps(collapsedRows_, rowGap), rowSizes_);

    computeTrackOffsets(columnSizes_, collapsedColumns_, rect.x + pad, columnGap, columnX_);
    computeTrackOffsets(rowSizes_, collapsedRows_, rect.y + pad, rowGap, rowY_);
    trackShiftX_        = 0;
    trackShiftY_        = 0;
    singleChildPerCell_ = false;
    cellGrid_.clear();

    const bool trackSpatial = children.size() > 8 &&
                              static_cast<size_t>(rowCount) * static_cast<size_t>(columnCount) <= children.size() * 2 + 16;
    if (trackSpatial) {
        singleChildPerCell_ = true;
        cellGridRows_       = rowCount;
        cellGridCols_       = columnCount;
        cellGridChildren_   = children.size();
        cellGrid_.assign(static_cast<size_t>(rowCount) * static_cast<size_t>(columnCount), -1);
    }

    for (size_t i = 0; i < children.size(); ++i) {
        auto& child = children[i];
        Span r      = clampSpan(child->cell().row, child->cell().rowSpan, rowCount);
        Span c      = clampSpan(child->cell().column, child->cell().columnSpan, columnCount);
        child->arrange({columnX_[c.start], rowY_[r.start],
                        sum(columnSizes_, c.start, c.count) + gaps(collapsedColumns_, c, columnGap),
                        sum(rowSizes_, r.start, r.count) + gaps(collapsedRows_, r, rowGap)});
        if (singleChildPerCell_) {
            if (r.count > 1 || c.count > 1) {
                singleChildPerCell_ = false;
            } else {
                int& slot = cellGrid_[static_cast<size_t>(r.start) * static_cast<size_t>(columnCount) +
                                      static_cast<size_t>(c.start)];
                if (slot >= 0) {
                    singleChildPerCell_ = false;
                } else {
                    slot = static_cast<int>(i);
                }
            }
        }
    }
    if (!singleChildPerCell_) cellGrid_.clear();
}

void Grid::offsetBounds(int dx, int dy) {
    Widget::offsetBounds(dx, dy);
    trackShiftX_ += dx;
    trackShiftY_ += dy;
}

bool Grid::handleEvent(const SDL_Event& e) {
    // O(log R + log C) spatial dispatch for unpressed mouse motion in non-overlapping grids
    if (e.type == SDL_EVENT_MOUSE_MOTION && e.motion.state == 0 && canFastHover() &&
        singleChildPerCell_ && !cellGrid_.empty() && cellGridChildren_ == children.size()) {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        Widget* target = nullptr;
        if (contains(bounds, x, y) && !rowY_.empty() && !columnX_.empty()) {
            const int localX = x - trackShiftX_;
            const int localY = y - trackShiftY_;
            const auto rowIt = std::upper_bound(rowY_.begin(), rowY_.end(), localY);
            const auto colIt = std::upper_bound(columnX_.begin(), columnX_.end(), localX);
            if (rowIt != rowY_.begin() && colIt != columnX_.begin()) {
                const int r   = static_cast<int>((rowIt - rowY_.begin()) - 1);
                const int c   = static_cast<int>((colIt - columnX_.begin()) - 1);
                const int idx = cellGrid_[static_cast<size_t>(r) * static_cast<size_t>(cellGridCols_) +
                                          static_cast<size_t>(c)];
                if (idx >= 0 && static_cast<size_t>(idx) < children.size()) {
                    Widget* candidate = children[static_cast<size_t>(idx)].get();
                    if (candidate->isVisible() && contains(candidate->bounds, x, y)) target = candidate;
                }
            }
        }
        bool dirty  = false;
        Widget* hot = hoveredChild();
        if (hot && hot != target) {
            if (hot->isEnabled() && hot->isVisible()) dirty |= hot->handleEvent(e);
        }
        setHoveredChild(target);
        if (target && target->isEnabled() && target->isVisible()) dirty |= target->handleEvent(e);
        return dirty;
    }
    return Widget::handleEvent(e);
}

} // namespace velo
