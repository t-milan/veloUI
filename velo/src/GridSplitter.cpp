#include "velo/GridSplitter.h"

#include "velo/Application.h"
#include "velo/Grid.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace velo {

GridSplitter::~GridSplitter() {
    if (cursor_ && SDL_GetCursor() == cursor_) SDL_SetCursor(SDL_GetDefaultCursor());
}

Grid* GridSplitter::grid() const { return dynamic_cast<Grid*>(parent()); }

int GridSplitter::resizedTrack() const {
    const Grid* owner = grid();
    if (!owner) return -1;
    const std::vector<GridLength>& tracks = columns() ? owner->columns() : owner->rows();
    const int count = static_cast<int>(tracks.size());
    if (count == 0) return -1;

    // Its tracks, clamped as the grid clamps them
    const int start = std::clamp(columns() ? cell().column : cell().row, 0, count - 1);
    const int span  = std::clamp(columns() ? cell().columnSpan : cell().rowSpan, 1, count - start);
    const int before = start - 1, after = start + span;
    if (before >= 0 && tracks[before].unit == GridLength::Unit::Pixel) return before;
    if (after < count && tracks[after].unit == GridLength::Unit::Pixel) return after;
    return -1;
}

int GridSplitter::sign(int track) const {
    const int start = columns() ? cell().column : cell().row;
    return track < start ? 1 : -1;
}

int GridSplitter::roomFor(int track) const {
    const Grid* owner = grid();
    const std::vector<GridLength>& tracks = columns() ? owner->columns() : owner->rows();
    const std::vector<int>& sizes         = columns() ? owner->columnSizes() : owner->rowSizes();
    if (sizes.size() != tracks.size()) return -1; // Not laid out since the tracks changed
    int room     = sizes[track];
    bool stretch = false;
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (tracks[i].unit != GridLength::Unit::Star) continue;
        room += sizes[i];
        stretch = true;
    }
    if (!stretch) return -1; // Nothing gives way: the grid grows instead
    return static_cast<int>(std::floor(room / scale()));
}

bool GridSplitter::resizeTo(int track, int size, int room) {
    Grid* owner = grid();
    if (!owner) return false;
    int upper = maxSize_ > 0 ? maxSize_ : INT_MAX;
    if (room >= 0) upper = std::min(upper, room);
    size = std::max(std::min(size, upper), minSize_);

    std::vector<GridLength> tracks = columns() ? owner->columns() : owner->rows();
    if (track < 0 || track >= static_cast<int>(tracks.size())) return false;
    if (static_cast<int>(std::lround(tracks[track].value)) == size) return false;
    tracks[track] = GridLength::pixels(size);
    if (columns()) {
        owner->setColumns(std::move(tracks));
    } else {
        owner->setRows(std::move(tracks));
    }
    if (onResized) onResized(size);
    return true;
}

void GridSplitter::foldPane(int track, bool fold) {
    collapsed_        = fold;
    const Grid* owner = grid();
    if (!owner) return;
    std::vector<Widget*> folded;
    for (const auto& child : owner->getChildren()) {
        Widget* widget = child.get();
        if (widget == this) continue;
        if (!fold) {
            if (std::find(folded_.begin(), folded_.end(), widget) != folded_.end()) widget->setVisible(true);
            continue;
        }
        const int start = columns() ? widget->cell().column : widget->cell().row;
        const int span  = columns() ? widget->cell().columnSpan : widget->cell().rowSpan;
        if (start != track || span > 1 || hiddenItself(*widget)) continue;
        widget->setVisible(false);
        folded.push_back(widget);
    }
    folded_ = std::move(folded);
}

void GridSplitter::setCollapsed(bool collapsed) {
    dragging_ = false;
    if (collapsed != collapsed_) foldPane(resizedTrack(), collapsed);
    setVisible(!collapsed_);
    updateCursor();
}

bool GridSplitter::dragTo(int size) {
    const bool fold = collapsible_ && size < minSize_ / 2;
    if (fold == collapsed_) return !fold && resizeTo(dragTrack_, size, dragRoom_);
    foldPane(dragTrack_, fold);
    // Folded, it is as wide as before for when it comes back
    if (fold) resizeTo(dragTrack_, startSize_, -1);
    else resizeTo(dragTrack_, size, dragRoom_);
    if (onCollapsed) onCollapsed(fold);
    return true;
}

void GridSplitter::endDrag() {
    dragging_ = false;
    updateCursor();
    if (collapsed_) setVisible(false); // Not before: hidden, it would get no more of the drag
}

void GridSplitter::updateCursor() {
    if (hovered_ || dragging_) {
        Window* host = window();
        SDL_Cursor* wanted =
            host ? host->application().systemCursor(columns() ? SDL_SYSTEM_CURSOR_EW_RESIZE : SDL_SYSTEM_CURSOR_NS_RESIZE)
                 : nullptr;
        cursor_ = wanted;
        if (cursor_) SDL_SetCursor(cursor_);
    } else if (cursor_ && SDL_GetCursor() == cursor_) { // Unless another widget set its own since
        SDL_SetCursor(SDL_GetDefaultCursor());
    }
}

bool GridSplitter::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        const bool hovered = contains(bounds, x, y) && resizedTrack() >= 0;
        bool dirty         = false;
        if (hovered != hovered_) {
            hovered_ = hovered;
            updateCursor();
            dirty = true;
        }
        if (!dragging_) return dirty;
        const int moved = ((columns() ? x : y) - dragFrom_) * sign(dragTrack_);
        const int delta = static_cast<int>(std::lround(moved / scale()));
        return dragTo(startSize_ + delta) || dirty;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        if (e.button.button != SDL_BUTTON_LEFT) return false;
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        if (!contains(bounds, x, y)) return false;
        const int track = resizedTrack();
        if (track < 0) return false;
        const Grid* owner = grid();
        dragging_  = true;
        dragTrack_ = track;
        dragFrom_  = columns() ? x : y;
        startSize_ = static_cast<int>(std::lround((columns() ? owner->columns() : owner->rows())[track].value));
        dragRoom_  = roomFor(track);
        updateCursor();
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button != SDL_BUTTON_LEFT || !dragging_) return false;
        endDrag();
        return true;
    default:
        return false;
    }
}

bool GridSplitter::handleKey(const SDL_KeyboardEvent& key) {
    if (!key.down || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) return false;
    if (key.key == SDLK_ESCAPE && dragging_) {
        const bool unfold = collapsed_;
        if (unfold) foldPane(dragTrack_, false);
        resizeTo(dragTrack_, startSize_, -1); // Back to where it was
        endDrag();
        if (unfold && onCollapsed) onCollapsed(false);
        return true;
    }
    const SDL_Keycode back = columns() ? SDLK_LEFT : SDLK_UP, forward = columns() ? SDLK_RIGHT : SDLK_DOWN;
    if (key.key != back && key.key != forward) return false;
    const int track = resizedTrack();
    if (track < 0 || dragging_) return track >= 0;
    const Grid* owner = grid();
    const int size    = static_cast<int>(std::lround((columns() ? owner->columns() : owner->rows())[track].value));
    const int step    = (key.key == forward ? kKeyStep : -kKeyStep) * sign(track);
    resizeTo(track, size + step, roomFor(track));
    return true; // Also at a limit: the scroll viewers around don't scroll instead
}

SDL_Point GridSplitter::measureContent(const LayoutContext&, SDL_Point) {
    return columns() ? SDL_Point{px(kThickness), 0} : SDL_Point{0, px(kThickness)};
}

void GridSplitter::render(RenderContext& ctx) {
    SDL_Renderer* renderer = ctx.renderer;
    const Theme& theme     = ctx.theme;
    const int line         = px(1);
    const SDL_Color divider = theme.divider;
    SDL_SetRenderDrawColor(renderer, divider.r, divider.g, divider.b, divider.a);
    if (columns()) {
        fillRect(renderer, {bounds.x + (bounds.w - line) / 2, bounds.y, line, bounds.h});
    } else {
        fillRect(renderer, {bounds.x, bounds.y + (bounds.h - line) / 2, bounds.w, line});
    }

    // A grip in the middle while hovered or dragged
    if ((hovered_ || dragging_) && isEnabled()) {
        const int thick = std::min(px(3), columns() ? bounds.w : bounds.h), length = px(24);
        const SDL_Rect grip = columns() ? SDL_Rect{bounds.x + (bounds.w - thick) / 2, bounds.y + (bounds.h - length) / 2,
                                                   thick, std::min(length, bounds.h)}
                                        : SDL_Rect{bounds.x + (bounds.w - length) / 2, bounds.y + (bounds.h - thick) / 2,
                                                   std::min(length, bounds.w), thick};
        fillRoundedRect(renderer, grip, thick / 2, dragging_ ? theme.accentNormal : theme.textSecondary);
    }
    if (isFocused() && ctx.focusVisible) strokeRoundedRect(renderer, bounds, px(2), theme.focusRing, px(1));
}

} // namespace velo
