// ListView's views other than details: Icons, List and Tiles. The items flow
// along lines of cells (across and then down, or in the List view down and
// then across); everything but the geometry and the drawing is ListView.cpp's.
#include "velo/ListView.h"

#include "NoInline.h"
#include "TextWrap.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace velo {

namespace {

// In logical pixels
constexpr int kMargin       = 8;   // Between the viewport's edges and the cells
constexpr int kCellGap      = 4;   // Between the cells of the grid views
constexpr int kListGap      = 8;   // Between the List view's columns, and small icons' cells side by side
constexpr int kUnderPad     = 4;   // A cell with the name under its icon: at its sides, above the icon, below the name
constexpr int kUnderGap     = 4;   // Between the icon and the name under it
constexpr int kUnderExtra   = 30;  // Such a cell is as wide as its icon and this
constexpr int kUnderMin     = 76;  // and at least this
constexpr int kSmallExtra   = 184; // Small icons' cells are as wide as their icon and this: 200 at 16 px
constexpr int kTileWidth    = 256;
constexpr int kTilePad      = 8;   // A tile's sides, and above and below its icon
constexpr int kTileGap      = 12;  // Between a tile's icon and its texts
constexpr int kTileLines    = 3;   // The name and two more
constexpr int kListMinWidth = 64;  // The List view's columns
constexpr int kListMaxWidth = 320;
constexpr int kListEstimate = 160; // A column not measured yet
constexpr int kEditSlack    = 8;   // As in details: room in the edit box after its text
constexpr int kEditMinWidth = 32;
constexpr Uint8 kDimmedAlpha  = 100;
constexpr Uint8 kSelectAlpha  = 70; // The most a selected cell's shading covers: as a rectangle's fill

void setColor(SDL_Renderer* renderer, SDL_Color c) { SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a); }

// The cells k (0 to n - 1) along an axis start at margin + k * pitch and are
// length long: the first and last that overlap a to b, if any
bool touching(long long a, long long b, long long margin, long long pitch, long long length, size_t n, size_t& first,
              size_t& last) {
    if (n == 0 || b < margin || pitch <= 0) return false;
    const long long from = a - margin - length < 0 ? 0 : (a - margin - length) / pitch + 1;
    const long long to   = std::min<long long>((b - margin) / pitch, static_cast<long long>(n) - 1);
    if (from > to) return false;
    first = static_cast<size_t>(from);
    last  = static_cast<size_t>(to);
    return true;
}

// The cell nearest to at along such an axis
size_t nearest(long long at, long long margin, long long pitch, size_t n) {
    if (n == 0 || pitch <= 0 || at < margin) return 0;
    return static_cast<size_t>(std::min<long long>((at - margin) / pitch, static_cast<long long>(n) - 1));
}

int clampToInt(long long v) { return static_cast<int>(std::clamp<long long>(v, INT_MIN / 2, INT_MAX / 2)); }

} // namespace

// --- Where the items lie ---

ListView::Flow ListView::flowFor(int width, int height) const {
    Flow f;
    f.mode         = mode_;
    f.margin       = px(kMargin);
    f.icon         = px(viewIconSize());
    const Sizes& s = sizes();
    const int skip = textSkip();
    // Rows of small icons as tall as the details view's rows, or a little more for a larger icon
    const int row = std::max(rowHeight(), f.icon + 2 * px(s.shadeInsetY) + px(2));
    switch (mode_) {
    case ListViewMode::Icons:
        if (!smallIcons()) {
            f.under = true;
            f.cellW = px(std::max(iconSize_ + kUnderExtra, kUnderMin));
            f.cellH = px(kUnderPad) + f.icon + px(kUnderGap) + 2 * skip + px(kUnderPad);
            f.gapX = f.gapY = px(kCellGap);
        } else {
            f.cellW = px(iconSize_ + kSmallExtra);
            f.cellH = row;
            f.gapX  = px(kListGap);
        }
        break;
    case ListViewMode::List:
        f.cellW = px(kListEstimate);
        f.cellH = row;
        f.gapX  = px(kListGap);
        break;
    default: // Tiles
        f.cellW = px(kTileWidth);
        f.cellH = std::max(f.icon, kTileLines * skip) + 2 * px(kTilePad);
        f.gapX = f.gapY = px(kCellGap);
        break;
    }
    if (mode_ == ListViewMode::List) {
        f.perLine = static_cast<size_t>(std::max((height - 2 * f.margin + f.gapY) / (f.cellH + f.gapY), 1));
    } else {
        f.perLine = static_cast<size_t>(std::max((width - 2 * f.margin + f.gapX) / (f.cellW + f.gapX), 1));
    }
    f.lines = count_ ? (count_ - 1) / f.perLine + 1 : 0;
    return f;
}

long long ListView::listTotal(const Flow& f) const {
    if (f.lines == 0) return 0;
    // The columns measured for this many items in a column, the rest as estimated
    const long long shift = listPerLine_ == f.perLine && !listShift_.empty() ? listShift_.back() : 0;
    return 2LL * f.margin + static_cast<long long>(f.lines) * (f.cellW + f.gapX) - f.gapX + shift;
}

VELO_NOINLINE void ListView::layoutFlow(const SDL_Rect& rect) {
    flowing_                             = true;
    const Flow old                       = flow_;
    const bool same                      = placed_ && old.mode == mode_;
    const std::optional<RowRange> before = same ? flowVisible() : std::nullopt;
    const bool focusShown = before && focused_ != kNone && focused_ >= before->first && focused_ <= before->last;
    const int bar         = Widget::px(kBarSize);

    if (mode_ == ListViewMode::List) {
        // Scrolls sideways only. A bar along the bottom takes room from the
        // columns, so they hold fewer items and there are more of them.
        const Flow without = flowFor(rect.w, rect.h), with = flowFor(rect.w, rect.h - bar);
        bool withBar = false;
        switch (horizontalScrollBar()) {
        case ScrollBar::Visible: withBar = true; break;
        case ScrollBar::Auto:
            // A bar it has stays while the columns measured with it are too wide:
            // they would be without it too, near enough
            withBar = (same && old.perLine == with.perLine && listTotal(with) > rect.w) || listTotal(without) > rect.w;
            break;
        default: break;
        }
        flow_ = withBar ? with : without;
        if (listPerLine_ != flow_.perLine) { // Other items in each column
            listKnown_.clear();
            listShift_.clear();
            listPerLine_ = flow_.perLine;
        }
        ScrollViewer::layout(rect);
        if (measureListColumns()) {
            if (!withBar && horizontalScrollBar() == ScrollBar::Auto && listTotal(flow_) > rect.w &&
                with.perLine != without.perLine) {
                // Measured, they don't fit after all
                flow_ = with;
                listKnown_.clear();
                listShift_.clear();
                listPerLine_ = flow_.perLine;
                ScrollViewer::layout(rect);
                measureListColumns();
            }
            ScrollViewer::layout(rect); // The columns' whole width
        }
    } else {
        // Scrolls up and down only: a bar takes room from the lines
        const bool always = verticalScrollBar() == ScrollBar::Visible;
        Flow f            = flowFor(rect.w - (always ? bar : 0), rect.h);
        const auto height = [](const Flow& fl) {
            return fl.lines ? 2LL * fl.margin + static_cast<long long>(fl.lines) * (fl.cellH + fl.gapY) - fl.gapY : 0;
        };
        if (!always && verticalScrollBar() == ScrollBar::Auto && height(f) > rect.h) f = flowFor(rect.w - bar, rect.h);
        flow_ = f;
        ScrollViewer::layout(rect);
    }

    // Flowed anew: the first item in view stays at the top, the focused one in view
    if (same && old.perLine != flow_.perLine && count_ > 0) {
        keepInView(focusShown ? focused_ : kNone, before ? before->first : kNone);
    }
    flowing_ = false;
}

long long ListView::lineStart(size_t line) const {
    if (mode_ == ListViewMode::List) return listLeft(line);
    return flow_.margin + static_cast<long long>(line) * (flow_.cellH + flow_.gapY);
}

int ListView::lineLength(size_t line) const { return mode_ == ListViewMode::List ? listWidth(line) : flow_.cellH; }

long long ListView::posStart(size_t pos) const {
    if (mode_ == ListViewMode::List) return flow_.margin + static_cast<long long>(pos) * (flow_.cellH + flow_.gapY);
    return flow_.margin + static_cast<long long>(pos) * (flow_.cellW + flow_.gapX);
}

int ListView::posLength() const { return mode_ == ListViewMode::List ? flow_.cellH : flow_.cellW; }

ListView::Box ListView::itemBox(size_t item) const {
    const size_t line = item / flow_.perLine, pos = item % flow_.perLine;
    if (mode_ == ListViewMode::List) return {lineStart(line), posStart(pos), lineLength(line), flow_.cellH};
    return {posStart(pos), lineStart(line), flow_.cellW, flow_.cellH};
}

SDL_Rect ListView::toWindow(const Box& box) const {
    return {clampToInt(viewport().x - static_cast<long long>(offset().x) + box.x),
            clampToInt(viewport().y - static_cast<long long>(offset().y) + box.y), box.w, box.h};
}

bool ListView::linesTouching(long long a, long long b, size_t& first, size_t& last) const {
    if (flow_.lines == 0 || b < a) return false;
    if (mode_ != ListViewMode::List) {
        return touching(a, b, flow_.margin, flow_.cellH + flow_.gapY, flow_.cellH, flow_.lines, first, last);
    }
    if (b < listLeft(0)) return false;
    size_t from = listLineAt(a);
    if (a >= listLeft(from) + listWidth(from)) ++from; // In the gap after it
    const size_t to = listLineAt(b);
    if (from > to || from >= flow_.lines) return false;
    first = from;
    last  = to;
    return true;
}

ListView::Block ListView::blockTouching(long long x0, long long y0, long long x1, long long y1) const {
    Block block;
    const bool list    = mode_ == ListViewMode::List;
    const long long a0 = list ? x0 : y0, a1 = list ? x1 : y1; // Along the lines
    const long long b0 = list ? y0 : x0, b1 = list ? y1 : x1; // Across them
    size_t first = 0, last = 0, from = 0, to = 0;
    if (!linesTouching(a0, a1, first, last)) return block;
    if (!touching(b0, b1, flow_.margin, posLength() + (list ? flow_.gapY : flow_.gapX), posLength(), flow_.perLine, from,
                  to)) {
        return block;
    }
    if (first * flow_.perLine + from >= count_) return block; // Past the last item, on the last line
    block.first = first;
    block.last  = last;
    block.from  = from;
    block.to    = to;
    return block;
}

size_t ListView::nearestInBlock(long long x, long long y, const Block& block) const {
    const bool list = mode_ == ListViewMode::List;
    size_t line     = list ? listLineAt(x) : nearest(y, flow_.margin, flow_.cellH + flow_.gapY, flow_.lines);
    size_t pos      = list ? nearest(y, flow_.margin, flow_.cellH + flow_.gapY, flow_.perLine)
                           : nearest(x, flow_.margin, flow_.cellW + flow_.gapX, flow_.perLine);
    line            = std::clamp(line, block.first, block.last);
    pos             = std::clamp(pos, block.from, block.to);
    return std::min(line * flow_.perLine + pos, count_ - 1);
}

size_t ListView::flowItemAt(int x, int y) const {
    if (count_ == 0 || flow_.lines == 0) return kNone;
    const long long cx = static_cast<long long>(x) - viewport().x + offset().x;
    const long long cy = static_cast<long long>(y) - viewport().y + offset().y;
    if (showsWholeName()) { // Over the items below it
        const Box& box = whole_.box;
        if (cx >= box.x && cx < box.x + box.w && cy >= box.y && cy < box.y + box.h) return focused_;
    }
    const Block block = blockTouching(cx, cy, cx, cy);
    if (block.empty()) return kNone; // The background: a margin, or between cells
    const size_t item = block.first * flow_.perLine + block.from;
    return item < count_ ? item : kNone;
}

std::optional<RowRange> ListView::flowVisible() const {
    const SDL_Rect& view = viewport();
    if (count_ == 0 || view.w <= 0 || view.h <= 0) return std::nullopt;
    const bool list    = mode_ == ListViewMode::List;
    const long long at = list ? offset().x : offset().y;
    size_t first = 0, last = 0;
    if (!linesTouching(at, at + (list ? view.w : view.h) - 1, first, last)) return std::nullopt;
    return RowRange{first * flow_.perLine, std::min((last + 1) * flow_.perLine, count_) - 1};
}

size_t ListView::flowMove(SDL_Keycode key, size_t at) const {
    const size_t perLine = flow_.perLine, last = count_ - 1, lastLine = last / perLine;
    const bool list      = mode_ == ListViewMode::List;
    const auto lineDown  = [&](size_t item, size_t by) -> size_t { // Lines on, at the same place in them as far as it goes
        if (item / perLine >= lastLine) return item;
        const size_t to = item / perLine + by >= lastLine ? lastLine * perLine + item % perLine : item + by * perLine;
        if (to <= last) return to;
        return lastLine - 1 > item / perLine ? to - perLine : last; // The last line is shorter
    };
    const auto lineUp = [&](size_t item, size_t by) -> size_t {
        const size_t line = item / perLine;
        return line >= by ? item - by * perLine : item % perLine;
    };
    // Lines a page holds: those wholly in view, at least one
    size_t page = 1;
    if (!list) {
        page = static_cast<size_t>(std::max(viewport().h / std::max(flow_.cellH + flow_.gapY, 1), 1));
    } else if (const auto shown = flowVisible()) {
        size_t whole = 0;
        for (size_t line = shown->first / perLine; line <= shown->last / perLine; ++line) {
            const long long left = listLeft(line) - offset().x;
            whole += left >= 0 && left + listWidth(line) <= viewport().w ? 1 : 0;
        }
        page = std::max<size_t>(whole, 1);
    }
    switch (key) {
    case SDLK_LEFT:     return list ? lineUp(at, 1) : at > 0 ? at - 1 : 0;
    case SDLK_RIGHT:    return list ? lineDown(at, 1) : std::min(at + 1, last);
    case SDLK_UP:       return list ? (at > 0 ? at - 1 : 0) : lineUp(at, 1);
    case SDLK_DOWN:     return list ? std::min(at + 1, last) : lineDown(at, 1);
    case SDLK_HOME:     return 0;
    case SDLK_END:      return last;
    case SDLK_PAGEUP:   return lineUp(at, page);
    case SDLK_PAGEDOWN: return lineDown(at, page);
    default:            return kNone;
    }
}

void ListView::scrollToItem(size_t item, Scroll how) {
    // Two passes in the List view: columns measured as they come into view
    // may move the item
    for (int pass = 0; pass < (mode_ == ListViewMode::List ? 2 : 1); ++pass) {
        const SDL_Point from = how == Scroll::Smooth ? targetOffset() : offset();
        const bool list      = mode_ == ListViewMode::List;
        const size_t line    = item / flow_.perLine;
        // The first and last lines with the margin beyond them
        const long long start = line == 0 ? 0 : lineStart(line);
        const long long end   = lineStart(line) + lineLength(line) + (line + 1 == flow_.lines ? flow_.margin : 0);
        const int view        = list ? viewport().w : viewport().h;
        const long long at    = list ? from.x : from.y;
        long long to          = at;
        if (start < at || end - start >= view) {
            to = start;
        } else if (end > at + view) {
            to = end - view;
        }
        if (to == at) return;
        const int target = static_cast<int>(std::clamp<long long>(to, 0, INT_MAX));
        if (list) {
            scrollTo(target, from.y, how);
        } else {
            scrollTo(from.x, target, how);
        }
        if (how == Scroll::Smooth) return; // Columns come into view on its way
    }
}

// --- Drawing ---

void ListView::wrapName(std::string_view name, int room, TTF_Font* font, std::vector<std::string_view>& lines,
                        size_t maxLines) const {
    lines.clear();
    detail::wrapParagraph(name, std::max(room, 1), [&](std::string_view part) { return textWidth(part, font); }, lines,
                          maxLines);
    if (lines.empty()) lines.push_back(name);
}

ListView::Label& ListView::prepareLabel(RowSlot& slot, int room, TTF_Font* font) {
    if (slot.label && slot.label->room == room && slot.label->font == font) return *slot.label;
    return fillLabel(slot, room, font);
}

VELO_NOINLINE ListView::Label& ListView::fillLabel(RowSlot& slot, int room, TTF_Font* font) {
    if (!slot.label) slot.label = std::make_unique<Label>();
    Label& label                = *slot.label;
    const std::string_view name = cellText ? cellText(slot.row, nameColumn()) : std::string_view();
    std::vector<std::string_view> lines;
    wrapName(name, room, font, lines, 3);
    label.room  = room;
    label.font  = font;
    label.count = static_cast<int>(std::min<size_t>(lines.size(), 2));
    label.cut   = lines.size() > 2;
    label.lines[0].assign(lines[0].data(), lines[0].size());
    if (lines.size() == 2) {
        label.lines[1].assign(lines[1].data(), lines[1].size());
    } else if (lines.size() > 2) {
        // The rest on the second line, cut short
        fitText(label.lines[1], name.substr(static_cast<size_t>(lines[1].data() - name.data())), room, font);
    }
    return label;
}

bool ListView::showsWholeName() const {
    return flow_.under && isFocused() && focused_ != kNone && whole_.row == focused_ && editRow_ != focused_ &&
           whole_.lines.size() > 2;
}

SDL_Rect ListView::wholeNameRect() const { return showsWholeName() ? toWindow(whole_.box) : SDL_Rect{0, 0, 0, 0}; }

void ListView::drawIcon(RenderContext& ctx, const RowSlot& slot, const SDL_Rect& square, bool dimmed) const {
    if (!slot.icon) return;
    const Uint8 alpha = dimmed ? kDimmedAlpha : 255;
    const SDL_Point size = slot.icon->size();
    if (!slot.style.thumbnail || size.x <= 0 || size.y <= 0) {
        slot.icon->draw(ctx.renderer, square, alpha); // Fitted to the square, centered
        return;
    }
    // A thumbnail: centered at its aspect ratio, in a thin frame
    const double k = std::min(static_cast<double>(square.w) / size.x, static_cast<double>(square.h) / size.y);
    const int w = std::max(static_cast<int>(std::lround(size.x * k)), 1), h = std::max(static_cast<int>(std::lround(size.y * k)), 1);
    const SDL_Rect picture = {square.x + (square.w - w) / 2, square.y + (square.h - h) / 2, w, h};
    slot.icon->draw(ctx.renderer, picture, alpha);
    const int line = hairline();
    setColor(ctx.renderer, ctx.theme.divider);
    fillRect(ctx.renderer, {picture.x - line, picture.y - line, w + 2 * line, line});
    fillRect(ctx.renderer, {picture.x - line, picture.y + h, w + 2 * line, line});
    fillRect(ctx.renderer, {picture.x - line, picture.y, line, h});
    fillRect(ctx.renderer, {picture.x + w, picture.y, line, h});
}

SDL_Color ListView::selectedShade(const RenderContext& ctx) const {
    if (!isEnabled()) return ctx.theme.menuHighlight;
    if (!ctx.windowActive) return ctx.theme.selectionInactive;
    SDL_Color shade = ctx.theme.selectionBg; // Opaque in some themes, where it is drawn behind text
    shade.a         = std::min(shade.a, kSelectAlpha);
    return shade;
}

void ListView::drawItem(RenderContext& ctx, RowSlot& slot, const SDL_Rect& cell, TTF_Font* font, bool whole) {
    SDL_Renderer* renderer = ctx.renderer;
    const Theme& theme     = ctx.theme;
    const size_t row       = slot.row;
    const bool enabled     = isEnabled();
    const int radius       = px(theme.cornerRadius);

    // Shaded as a row is: selected, under the pointer, the focus ring and the drop highlight
    SDL_Rect face = cell;
    if (flow_.gapY == 0) { // Cells one under the other keep apart
        const int inset = px(sizes().shadeInsetY);
        face.y += inset;
        face.h -= 2 * inset;
    }
    if (whole) fillRoundedRect(renderer, face, radius, theme.windowBg); // Over the items below
    if (selection_.contains(row)) {
        fillRoundedRect(renderer, face, radius, selectedShade(ctx));
    }
    if (row == hotRow_ && enabled) fillRoundedRect(renderer, face, radius, theme.menuHighlight);
    if (row == caret() && isFocused() && ctx.focusVisible) strokeRoundedRect(renderer, face, radius, theme.focusRing, hairline());
    if (row == dropRow_) {
        fillRoundedRect(renderer, face, radius, theme.toolChecked);
        strokeRoundedRect(renderer, face, radius, theme.accentNormal, hairline());
    }

    const bool dimmed   = !enabled || slot.style.dimmed;
    const SDL_Color ink = dimmed ? theme.textDisabled : slot.style.color ? *slot.style.color : theme.textPrimary;
    const int skip      = textSkip();
    const int icon      = flow_.icon;
    if (flow_.under) {
        // The icon at the top, the name centered under it
        drawIcon(ctx, slot, {cell.x + (cell.w - icon) / 2, cell.y + px(kUnderPad), icon, icon}, dimmed);
        if (row == editRow_) return; // The edit box shows the name
        const int room = cell.w - 2 * px(kUnderPad);
        const int top  = cell.y + px(kUnderPad) + icon + px(kUnderGap);
        if (room <= 0) return;
        // Round the lines drawn, for the outline of cellPressable
        int left = cell.x + cell.w / 2, right = left, bottom = top + skip;
        const auto drawLine = [&](CachedText& text, int i) {
            if (!text.ready()) return;
            const SDL_Rect at = {cell.x + (cell.w - text.width) / 2, top + i * skip, text.width, text.height};
            text.draw(ctx, at.x, at.y);
            left   = std::min(left, at.x);
            right  = std::max(right, at.x + at.w);
            bottom = std::max(bottom, at.y + at.h);
        };
        if (whole) {
            for (size_t i = 0; i < whole_.lines.size(); ++i) {
                CachedText& text = whole_.texts[i];
                text.prepare(ctx, whole_.lines[i], ink, font);
                drawLine(text, static_cast<int>(i));
            }
        } else {
            Label& label = prepareLabel(slot, room, font);
            for (int i = 0; i < label.count; ++i) {
                label.texts[i].prepare(ctx, label.lines[i], ink, font);
                drawLine(label.texts[i], i);
            }
        }
        if (row == boxDrawn_) drawBox(ctx, {left, top, right - left, bottom - top}, face);
        return;
    }

    // The icon at the left, the texts beside it: the name, and in a tile the
    // texts of the tile columns under it
    const bool tile = mode_ == ListViewMode::Tiles;
    const int pad   = tile ? px(kTilePad) : px(sizes().cellPadding);
    drawIcon(ctx, slot, {cell.x + pad, cell.y + (cell.h - icon) / 2, icon, icon}, dimmed);
    const int textX = cell.x + pad + icon + (tile ? px(kTileGap) : px(sizes().iconGap));
    const int room  = cell.x + cell.w - pad - textX;
    if (room <= 0) return;
    int columns[kTileLines] = {nameColumn(), -1, -1};
    int lines               = 1;
    if (tile) {
        for (const int column : tileColumns_) {
            if (lines == kTileLines) break;
            if (column >= 0 && column < slotColumns_) columns[lines++] = column;
        }
    }
    const int top = cell.y + (cell.h - lines * skip) / 2;
    for (int i = 0; i < lines; ++i) {
        if (i == 0 && row == editRow_) continue; // The edit box shows the name
        Cell& text = prepareCell(slot, columns[i], room, font);
        text.text.prepare(ctx, text.shown, i == 0 ? ink : dimmed ? theme.textDisabled : theme.textSecondary, font);
        const bool boxed = i == 0 && row == boxDrawn_; // The outline of cellPressable, round the name
        if (!text.text.ready() && !boxed) continue;
        const int h       = text.text.ready() ? text.text.height : skip;
        const SDL_Rect at = {textX, top + i * skip + (skip - h) / 2, text.text.ready() ? text.text.width : 0, h};
        if (text.text.ready()) text.text.draw(ctx, at.x, at.y);
        if (boxed) drawBox(ctx, at, {cell.x + px(2), cell.y, cell.w - px(4), cell.h});
    }
}

size_t ListView::slotsWanted() const {
    // The items in view, and some: in the List view as many as columns of
    // the narrowest width would show, so measuring them never runs out
    const SDL_Rect& view = viewport();
    if (mode_ == ListViewMode::List) {
        return (static_cast<size_t>(std::max(view.w, 0) / (px(kListMinWidth) + flow_.gapX)) + 2) * flow_.perLine;
    }
    return (static_cast<size_t>(std::max(view.h, 0) / std::max(flow_.cellH + flow_.gapY, 1)) + 2) * flow_.perLine;
}

void ListView::renderFlow(RenderContext& ctx, TTF_Font* font) {
    SDL_Renderer* renderer = ctx.renderer;
    const SDL_Rect view    = viewport();
    ClipScope clip(renderer, view);
    if (clip.empty() || count_ == 0) return;
    const std::optional<RowRange> shown = flowVisible();
    if (!shown) return;
    ensureSlots(slotsWanted());

    SDL_Rect visible;
    SDL_GetRenderClipRect(renderer, &visible); // Inside whatever clips the list view
    const bool isList    = mode_ == ListViewMode::List;
    size_t cachedLine    = kNone;
    long long cachedLeft = 0;
    int cachedWidth      = 0;
    for (size_t item = shown->first; item <= shown->last; ++item) {
        SDL_Rect cell;
        if (isList) {
            const size_t line = item / flow_.perLine, pos = item % flow_.perLine;
            if (line != cachedLine) {
                cachedLine  = line;
                cachedLeft  = listLeft(line);
                cachedWidth = listWidth(line);
            }
            cell = toWindow({cachedLeft, posStart(pos), cachedWidth, flow_.cellH});
        } else {
            cell = toWindow(itemBox(item));
        }
        if (!SDL_HasRectIntersection(&cell, &visible)) continue;
        RowSlot& slot = *slotFor(item);
        askSlot(slot);
        drawItem(ctx, slot, cell, font, false);
    }

    // The focused item's whole name, over the items below it, where it is cut short
    if (!flow_.under || !isFocused() || focused_ == kNone || editRow_ == focused_) return;
    if (focused_ < shown->first || focused_ > shown->last) return;
    RowSlot* slot = slotOf(focused_);
    if (!slot || !slot->label || !slot->label->cut) return;
    const Box cell = itemBox(focused_);
    const int room = cell.w - 2 * px(kUnderPad);
    if (whole_.row != focused_ || whole_.room != room || whole_.font != font) {
        const std::string_view name = cellText ? cellText(focused_, nameColumn()) : std::string_view();
        std::vector<std::string_view> lines;
        wrapName(name, room, font, lines);
        whole_.row  = focused_;
        whole_.room = room;
        whole_.font = font;
        whole_.lines.assign(lines.begin(), lines.end());
        whole_.texts.resize(lines.size());
    }
    const int below = px(kUnderPad) + flow_.icon + px(kUnderGap) + static_cast<int>(whole_.lines.size()) * textSkip() +
                      px(kUnderPad);
    whole_.box = {cell.x, cell.y, cell.w, std::max(below, cell.h)};
    if (showsWholeName()) drawItem(ctx, *slot, toWindow(whole_.box), font, true);
}

// --- Editing ---

// The name as drawItem() lays it out
VELO_NOINLINE SDL_Rect ListView::flowTextRect(size_t row, const SDL_Rect& cell) const {
    const std::string_view name = cellText(row, nameColumn());
    if (name.empty()) return {0, 0, 0, 0};
    const int skip = textSkip(), grip = px(4);
    if (flow_.under) {
        const int room = cell.w - 2 * px(kUnderPad);
        if (room <= 0) return {0, 0, 0, 0};
        const bool whole = row == focused_ && showsWholeName();
        std::vector<std::string_view> lines;
        wrapName(name, room, font_, lines, whole ? 0 : 3);
        int width = 0;
        for (const std::string_view line : lines) width = std::max(width, textWidth(line, font_));
        width           = std::min(width, room);
        const int count = static_cast<int>(whole ? lines.size() : std::min<size_t>(lines.size(), 2));
        return {cell.x + (cell.w - width) / 2 - grip, cell.y + px(kUnderPad) + flow_.icon + px(kUnderGap),
                width + 2 * grip, count * skip};
    }
    const bool tile = mode_ == ListViewMode::Tiles;
    const int pad   = tile ? px(kTilePad) : px(sizes().cellPadding);
    const int x     = cell.x + pad + flow_.icon + (tile ? px(kTileGap) : px(sizes().iconGap));
    const int room  = cell.x + cell.w - pad - x;
    if (room <= 0) return {0, 0, 0, 0};
    const int width = std::min(textWidth(name, font_), room);
    if (!tile) return {x - grip, cell.y, width + 2 * grip, cell.h};
    int lines = 1; // The name is the first of the tile's
    for (const int column : tileColumns_) lines += lines < kTileLines && column >= 0 && column < std::max(columnCount(), 1);
    return {x - grip, cell.y + (cell.h - lines * skip) / 2, width + 2 * grip, skip};
}

VELO_NOINLINE void ListView::placeFlowEditor() {
    if (!editor_) return;
    const SDL_Rect cell = toWindow(itemBox(editRow_)), view = viewport();
    if (!SDL_HasRectIntersection(&cell, &view)) {
        editor_->arrange({0, 0, 0, 0}); // Its item is out of view
        return;
    }
    const int padding = px(sizes().editPadding);
    if (flow_.under) {
        // Over the name, its lines where the name's are: as wide as the cell,
        // and as tall as the text wraps to
        const int x = cell.x + px(kUnderPad) - padding;
        const int w = cell.w - 2 * px(kUnderPad) + 2 * padding;
        const int y = cell.y + px(kUnderPad) + flow_.icon + px(kUnderGap) - hairline() - px(2); // Its border and padding
        editor_->arrange({x, y, w, editor_->heightFor(w)});
        return;
    }
    // On one line where the name is, beside the icon, growing to the right as in details
    const bool tile   = mode_ == ListViewMode::Tiles;
    const int pad     = tile ? px(kTilePad) : px(sizes().cellPadding);
    const int textX   = cell.x + pad + flow_.icon + (tile ? px(kTileGap) : px(sizes().iconGap));
    int lines         = 1;
    if (tile) {
        for (const int column : tileColumns_) lines += lines < kTileLines && column >= 0 && column < std::max(columnCount(), 1);
    }
    const int skip    = textSkip();
    const int centerY = cell.y + (cell.h - lines * skip) / 2 + skip / 2;
    const int line    = std::max(editor_->lineHeight(), 1);
    const int h       = std::min(std::max(cell.h - 2 * px(sizes().shadeInsetY), line + 2 * hairline()), line + 2 * padding);
    const int x       = textX - padding;
    const int needs   = textWidth(editor_->getText(), font_) + 2 * padding + hairline() + px(kEditSlack);
    const int right   = std::min(std::max(cell.x + cell.w - pad + padding, x + needs), view.x + view.w);
    editor_->arrange({x, centerY - h / 2, std::max(right - x, px(kEditMinWidth)), h});
}

// --- The List view's columns ---

int ListView::listWidth(size_t line) const {
    const auto it = std::lower_bound(listKnown_.begin(), listKnown_.end(), line,
                                     [](const std::pair<size_t, int>& known, size_t l) { return known.first < l; });
    return it != listKnown_.end() && it->first == line ? it->second : flow_.cellW;
}

long long ListView::listLeft(size_t line) const {
    const auto it = std::lower_bound(listKnown_.begin(), listKnown_.end(), line,
                                     [](const std::pair<size_t, int>& known, size_t l) { return known.first < l; });
    const long long shift = listShift_.empty() ? 0 : listShift_[static_cast<size_t>(it - listKnown_.begin())];
    return flow_.margin + static_cast<long long>(line) * (flow_.cellW + flow_.gapX) + shift;
}

size_t ListView::listLineAt(long long x) const {
    if (flow_.lines == 0) return 0;
    const long long pitch = flow_.cellW + flow_.gapX;
    if (pitch <= 0) return 0;
    if (listKnown_.empty()) {
        if (x <= flow_.margin) return 0;
        return static_cast<size_t>(
            std::min<long long>((x - flow_.margin) / pitch, static_cast<long long>(flow_.lines) - 1));
    }
    // Direct O(log M) binary search over measured columns instead of nested O(log(lines)*log(M))
    size_t lo = 0, hi = listKnown_.size();
    while (lo < hi) {
        const size_t mid     = lo + (hi - lo) / 2;
        const long long left = flow_.margin + static_cast<long long>(listKnown_[mid].first) * pitch + listShift_[mid];
        if (left <= x) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    const size_t upperBound = lo < listKnown_.size() ? listKnown_[lo].first - 1 : flow_.lines - 1;
    if (lo == 0) {
        if (x <= flow_.margin) return 0;
        return static_cast<size_t>(std::min<long long>((x - flow_.margin) / pitch, static_cast<long long>(upperBound)));
    }
    const size_t prevLine    = listKnown_[lo - 1].first;
    const long long prevLeft = flow_.margin + static_cast<long long>(prevLine) * pitch + listShift_[lo - 1];
    const long long nextLeft = prevLeft + listKnown_[lo - 1].second + flow_.gapX;
    if (x < nextLeft || prevLine >= upperBound) return prevLine;
    const long long line = (x - flow_.margin - listShift_[lo]) / pitch;
    return static_cast<size_t>(
        std::clamp<long long>(line, static_cast<long long>(prevLine + 1), static_cast<long long>(upperBound)));
}

void ListView::setListWidth(size_t line, int width) {
    auto it = std::lower_bound(listKnown_.begin(), listKnown_.end(), line,
                               [](const std::pair<size_t, int>& known, size_t l) { return known.first < l; });
    if (it != listKnown_.end() && it->first == line) {
        it->second = width;
    } else {
        it = listKnown_.insert(it, {line, width});
    }
    // How much wider than estimated the known columns before each are
    const size_t from = static_cast<size_t>(it - listKnown_.begin());
    listShift_.resize(listKnown_.size() + 1);
    if (from == 0) listShift_[0] = 0;
    for (size_t i = from; i < listKnown_.size(); ++i) listShift_[i + 1] = listShift_[i] + listKnown_[i].second - flow_.cellW;
}

void ListView::forgetListWidths(size_t firstItem, size_t lastItem) {
    if (listKnown_.empty() || listPerLine_ == 0) return;
    const size_t first = firstItem / listPerLine_, last = lastItem / listPerLine_;
    listKnown_.erase(std::remove_if(listKnown_.begin(), listKnown_.end(),
                                    [&](const std::pair<size_t, int>& known) { return known.first >= first && known.first <= last; }),
                     listKnown_.end());
    listShift_.assign(listKnown_.size() + 1, 0);
    for (size_t i = 0; i < listKnown_.size(); ++i) listShift_[i + 1] = listShift_[i] + listKnown_[i].second - flow_.cellW;
}

int ListView::measureListColumn(size_t line) {
    const size_t first = line * flow_.perLine, last = std::min(first + flow_.perLine, count_) - 1;
    const int extra    = 2 * px(sizes().cellPadding) + flow_.icon + px(sizes().iconGap);
    const int most     = px(kListMaxWidth);
    const int room     = most - extra;
    int widest         = 0;
    for (size_t item = first; item <= last; ++item) {
        RowSlot* slot = slotFor(item);
        if (!slot) break;
        widest = std::max(widest, std::min(prepareCell(*slot, nameColumn(), room, font_).fullWidth, room));
    }
    return std::clamp(widest + extra, px(kListMinWidth), most);
}

VELO_NOINLINE bool ListView::measureListColumns() {
    if (mode_ != ListViewMode::List || count_ == 0 || listMeasuring_ || viewport().w <= 0 || flow_.lines == 0) return false;
    listMeasuring_ = true;
    if (listPerLine_ != flow_.perLine) {
        listKnown_.clear();
        listShift_.clear();
        listPerLine_ = flow_.perLine;
    }
    ensureSlots(slotsWanted());
    const auto known = [this](size_t line) {
        return std::binary_search(listKnown_.begin(), listKnown_.end(), std::pair<size_t, int>(line, 0),
                                  [](const std::pair<size_t, int>& a, const std::pair<size_t, int>& b) { return a.first < b.first; });
    };
    constexpr size_t kMaxListKnown = 512;
    bool changed                   = false;
    std::vector<std::pair<size_t, int>> batch;
    for (int pass = 0; pass < 8; ++pass) { // Narrower columns bring more into view
        size_t first = 0, last = 0;
        const long long at = offset().x;
        if (!linesTouching(at, at + viewport().w - 1, first, last)) break;
        // The first column in view measured before stays where it is on
        // screen: the content doesn't move as columns left of it are measured
        size_t anchor = kNone;
        for (size_t line = first; line <= last && anchor == kNone; ++line) {
            if (known(line)) anchor = line;
        }
        // Cap listKnown_ on far jumps into unmeasured regions so repeated jumps
        // across huge lists never accumulate unbounded O(M) shifts
        if (anchor == kNone && listKnown_.size() >= kMaxListKnown) {
            listKnown_.clear();
            listShift_.clear();
            if (!linesTouching(at, at + viewport().w - 1, first, last)) break;
        }
        const long long before = anchor != kNone ? listLeft(anchor) : 0;
        batch.clear();
        for (size_t line = first; line <= last; ++line) {
            if (known(line)) continue;
            batch.emplace_back(line, measureListColumn(line));
        }
        if (batch.empty()) break;
        // Batch-insert newly measured columns and rebuild listShift_ once per pass
        size_t minFrom = listKnown_.size();
        for (const auto& entry : batch) {
            auto it = std::lower_bound(listKnown_.begin(), listKnown_.end(), entry.first,
                                       [](const std::pair<size_t, int>& k, size_t l) { return k.first < l; });
            if (it != listKnown_.end() && it->first == entry.first) {
                it->second = entry.second;
            } else {
                it = listKnown_.insert(it, entry);
            }
            minFrom = std::min(minFrom, static_cast<size_t>(it - listKnown_.begin()));
        }
        listShift_.resize(listKnown_.size() + 1);
        if (minFrom == 0) listShift_[0] = 0;
        for (size_t i = minFrom; i < listKnown_.size(); ++i) {
            listShift_[i + 1] = listShift_[i] + listKnown_[i].second - flow_.cellW;
        }
        changed = true;
        if (anchor != kNone) {
            const long long shift = listLeft(anchor) - before;
            if (shift != 0) shiftOffset(static_cast<int>(shift), 0);
        }
    }
    listMeasuring_ = false;
    return changed;
}

} // namespace velo
