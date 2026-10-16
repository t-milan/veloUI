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

int gaps(int trackCount, int spacing) { return trackCount > 1 ? spacing * (trackCount - 1) : 0; }

// Track sizes the content needs: fixed tracks keep their size (logical pixels,
// scaled), auto and star tracks fit their largest single-track child. A
// spanning child that doesn't fit in its tracks grows the last auto track it
// spans, if any.
std::vector<int> naturalSizes(const std::vector<GridLength>& tracks, const std::vector<AxisItem>& items, int spacing,
                              float scale) {
    std::vector<int> sizes(tracks.size(), 0);
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (tracks[i].unit == GridLength::Unit::Pixel) {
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
        int available = sum(sizes, item.span.start, item.span.count) + gaps(item.span.count, spacing);
        int lastAuto  = -1;
        for (int i = item.span.start; i < item.span.start + item.span.count; ++i) {
            if (tracks[i].unit == GridLength::Unit::Auto) lastAuto = i;
        }
        if (lastAuto >= 0 && item.size > available) sizes[lastAuto] += item.size - available;
    }
    return sizes;
}

// Final track sizes within the available length: fixed and auto tracks get
// their natural size, star tracks share the remainder by weight.
std::vector<int> finalSizes(const std::vector<GridLength>& tracks, const std::vector<int>& natural, int available) {
    std::vector<int> sizes(tracks.size(), 0);
    int used          = 0;
    float totalWeight = 0.0f;
    for (size_t i = 0; i < tracks.size(); ++i) {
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
            if (tracks[i].unit != GridLength::Unit::Star) continue;
            sizes[i] = static_cast<int>(remaining * (tracks[i].value / totalWeight));
            given += sizes[i];
            lastStar = static_cast<int>(i);
        }
        sizes[lastStar] += remaining - given; // Rounding leftovers
    }
    return sizes;
}

bool spansStar(const std::vector<GridLength>& tracks, Span span) {
    for (int i = span.start; i < span.start + span.count; ++i) {
        if (tracks[i].unit == GridLength::Unit::Star) return true;
    }
    return false;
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
int spanLength(const std::vector<int>& lengths, Span span, int spacing) {
    if (span.count == 1) return lengths[span.start];
    int length = gaps(span.count, spacing);
    for (int i = span.start; i < span.start + span.count; ++i) {
        if (lengths[i] == kUnbounded) return kUnbounded;
        length += lengths[i];
    }
    return length;
}

std::vector<int> trackOffsets(const std::vector<int>& sizes, int start, int spacing) {
    std::vector<int> offsets(sizes.size());
    for (size_t i = 0; i < sizes.size(); ++i) {
        offsets[i] = start;
        start += sizes[i] + spacing;
    }
    return offsets;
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

    // What the tracks share: the space inside the padding, less the gaps
    const int pad       = px(padding_);
    const int tracksW   = shrink(available.x, pad * 2 + gaps(columnCount, columnGap));
    const int tracksH   = shrink(available.y, pad * 2 + gaps(rowCount, rowGap));
    const bool limitedW = tracksW != kUnbounded, limitedH = tracksH != kUnbounded;

    // Children outside star tracks first. A child in a star track gets the
    // track's share of the space, known once the others have sized the auto
    // tracks; with no limit on that axis, it may be as long as it likes.
    const bool starColumns = limitedW && hasStar(columnTracks), starRows = limitedH && hasStar(rowTracks);
    const std::vector<int> fixedWidths  = fixedLengths(columnTracks, scale());
    const std::vector<int> fixedHeights = fixedLengths(rowTracks, scale());
    auto spansOf = [&](const Widget& child) {
        return std::make_pair(clampSpan(child.cell().row, child.cell().rowSpan, rowCount),
                              clampSpan(child.cell().column, child.cell().columnSpan, columnCount));
    };
    std::vector<AxisItem> rowItems, columnItems;
    rowItems.reserve(children.size());
    columnItems.reserve(children.size());
    std::vector<size_t> inStars; // Children that wait for the star tracks' share
    for (size_t i = 0; i < children.size(); ++i) {
        const auto [rows, columns] = spansOf(*children[i]);
        if ((starColumns && spansStar(columnTracks, columns)) || (starRows && spansStar(rowTracks, rows))) {
            inStars.push_back(i);
            continue;
        }
        const SDL_Point space = {spanLength(fixedWidths, columns, columnGap), spanLength(fixedHeights, rows, rowGap)};
        const SDL_Point size  = children[i]->measure(ctx, space);
        rowItems.push_back({rows, size.y});
        columnItems.push_back({columns, size.x});
    }
    if (!inStars.empty()) {
        const std::vector<int> widths =
            starColumns ? finalSizes(columnTracks, naturalSizes(columnTracks, columnItems, columnGap, scale()), tracksW)
                        : fixedWidths;
        const std::vector<int> heights =
            starRows ? finalSizes(rowTracks, naturalSizes(rowTracks, rowItems, rowGap, scale()), tracksH)
                     : fixedHeights;
        for (size_t i : inStars) {
            const auto [rows, columns] = spansOf(*children[i]);
            const bool inStarColumn    = starColumns && spansStar(columnTracks, columns);
            const bool inStarRow       = starRows && spansStar(rowTracks, rows);
            const SDL_Point space      = {spanLength(inStarColumn ? widths : fixedWidths, columns, columnGap),
                                          spanLength(inStarRow ? heights : fixedHeights, rows, rowGap)};
            const SDL_Point size = children[i]->measure(ctx, space);
            rowItems.push_back({rows, size.y});
            columnItems.push_back({columns, size.x});
        }
    }
    naturalRows_    = naturalSizes(rowTracks, rowItems, rowGap, scale());
    naturalColumns_ = naturalSizes(columnTracks, columnItems, columnGap, scale());

    return {sum(naturalColumns_, 0, columnCount) + gaps(columnCount, columnGap) + pad * 2,
            sum(naturalRows_, 0, rowCount) + gaps(rowCount, rowGap) + pad * 2};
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

    const int pad = px(padding_), rowGap = px(rowSpacing_), columnGap = px(columnSpacing_);
    columnSizes_ = finalSizes(columnTracks, naturalColumns_, rect.w - pad * 2 - gaps(columnCount, columnGap));
    rowSizes_    = finalSizes(rowTracks, naturalRows_, rect.h - pad * 2 - gaps(rowCount, rowGap));

    const std::vector<int> columnX = trackOffsets(columnSizes_, rect.x + pad, columnGap);
    const std::vector<int> rowY    = trackOffsets(rowSizes_, rect.y + pad, rowGap);

    for (auto& child : children) {
        Span r = clampSpan(child->cell().row, child->cell().rowSpan, rowCount);
        Span c = clampSpan(child->cell().column, child->cell().columnSpan, columnCount);
        child->arrange({columnX[c.start], rowY[r.start],
                        sum(columnSizes_, c.start, c.count) + gaps(c.count, columnGap),
                        sum(rowSizes_, r.start, r.count) + gaps(r.count, rowGap)});
    }
}

} // namespace velo
