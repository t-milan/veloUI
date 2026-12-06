#include "velo/ComboBox.h"

#include <algorithm>
#include <cctype>

namespace velo {

namespace {

constexpr int kArrowSize      = 12;
constexpr int kScrollbarWidth = 8; // Right of the items while the list scrolls

// The lowercase letter or digit a key types; 0 for any other key
char typedChar(SDL_Keycode key) {
    if (key >= 128 || !std::isalnum(static_cast<int>(key))) return 0;
    return static_cast<char>(std::tolower(static_cast<int>(key)));
}

void setDrawColor(SDL_Renderer* renderer, const SDL_Color& c) {
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
}

// A translucent color over an opaque one
SDL_Color over(SDL_Color top, SDL_Color bottom) {
    const float a = top.a / 255.0f;
    auto mix      = [a](Uint8 t, Uint8 b) { return static_cast<Uint8>(t * a + b * (1 - a) + 0.5f); };
    return {mix(top.r, bottom.r), mix(top.g, bottom.g), mix(top.b, bottom.b), bottom.a};
}

} // namespace

void ComboBox::addItem(std::string text) {
    items_.push_back(std::move(text));
    measured_.emplace_back();
    if (open_) place();
    invalidate(); // The items decide the width
}

void ComboBox::setItems(std::vector<std::string> items) {
    close();
    items_ = std::move(items);
    measured_.assign(items_.size(), TextMeasureCache{});
    itemCache_.clear();
    selected_ = -1;
    invalidate();
}

void ComboBox::setSelectedIndex(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size())) index = -1;
    if (index == selected_) return;
    selected_ = index;
    invalidate(false);
}

std::string ComboBox::selectedText() const {
    return selected_ >= 0 ? items_[selected_] : std::string();
}

void ComboBox::open() {
    if (open_ || items_.empty()) return;
    open_      = true;
    highlight_ = -1;
    top_       = 0;
    place();
    if (selected_ >= 0) highlight(selected_);
    invalidate(false);
}

void ComboBox::close() {
    if (open_) invalidate(false);
    open_      = false;
    highlight_ = -1;
}

void ComboBox::focusChanged(bool focused) {
    if (!focused) close();
}

SDL_Point ComboBox::measureContent(const LayoutContext& ctx, SDL_Point) {
    measured_.resize(items_.size());
    widest_   = 0;
    int lineH = 0;
    for (size_t i = 0; i < items_.size(); ++i) {
        const SDL_Point size = measured_[i].measure(ctx, items_[i]);
        widest_              = std::max(widest_, size.x);
        lineH                = std::max(lineH, size.y);
    }
    const SDL_Point hint = measuredPlaceholder_.measure(ctx, placeholder_);
    lineH                = std::max(lineH, hint.y);
    return {std::max(widest_, hint.x) + px(kPaddingX) + px(kArrowWidth),
            std::max(lineH + px(kPaddingY) * 2, px(kMinHeight))};
}

void ComboBox::layout(const SDL_Rect& rect) {
    bounds = rect;
    if (open_) place();
}

void ComboBox::offsetBounds(int dx, int dy) {
    if (bounds.w > 0 || bounds.h > 0) {
        bounds.x += dx;
        bounds.y += dy;
    }
    if (open_) place();
}

void ComboBox::setPopupArea(const SDL_Rect& area) {
    area_    = area;
    hasArea_ = area.w > 0 && area.h > 0;
    if (open_) place();
}

void ComboBox::place() {
    const int count  = static_cast<int>(items_.size());
    const int chrome = px(1) * 2 + px(kListPadding) * 2; // Border and padding
    const int itemH  = px(kItemHeight), gap = px(kListGap);
    auto fit         = [=](int space) { return std::max((space - chrome) / itemH, 0); };

    // Below the box if all items fit there, else above if they fit there,
    // else on the side with more room, scrolling
    int rows        = std::min(count, kMaxVisibleItems);
    bool below      = true;
    const int downY = bounds.y + bounds.h + gap;
    if (hasArea_) {
        const int roomBelow = fit(area_.y + area_.h - downY);
        const int roomAbove = fit(bounds.y - gap - area_.y);
        if (rows > roomBelow) {
            if (rows <= roomAbove) {
                below = false;
            } else {
                below = roomBelow >= roomAbove;
                rows  = std::max(below ? roomBelow : roomAbove, 1);
            }
        }
    }
    rows_ = rows;

    const int h = rows * itemH + chrome;
    int w       = std::max(bounds.w, widest_ + px(kPaddingX) * 2 + px(1) * 2 + (count > rows ? px(kScrollbarWidth) : 0));
    int x       = bounds.x;
    if (hasArea_) {
        w = std::min(w, area_.w);
        x = std::max(area_.x, std::min(x, area_.x + area_.w - w)); // Shifted left at the area's right edge
    }
    list_ = {x, below ? downY : bounds.y - gap - h, w, h};
    scrollTo(top_);
}

void ComboBox::scrollTo(int top) {
    top_ = std::clamp(top, 0, std::max(static_cast<int>(items_.size()) - rows_, 0));
}

void ComboBox::highlight(int index) {
    if (items_.empty()) return;
    highlight_ = std::clamp(index, 0, static_cast<int>(items_.size()) - 1);
    if (highlight_ < top_) {
        top_ = highlight_;
    } else if (highlight_ >= top_ + rows_) {
        top_ = highlight_ - rows_ + 1;
    }
}

void ComboBox::pick(int index) {
    if (index == selected_) return;
    selected_ = index;
    if (onSelectionChanged) onSelectionChanged();
}

void ComboBox::commit() {
    const int index = highlight_;
    close(); // First: onSelectionChanged sees the list closed
    if (index >= 0) pick(index);
}

SDL_Rect ComboBox::itemRect(int index) const {
    if (!open_ || index < top_ || index >= top_ + rows_ || index >= static_cast<int>(items_.size())) {
        return {0, 0, 0, 0};
    }
    const int border = px(1), itemH = px(kItemHeight);
    return {list_.x + border, list_.y + border + px(kListPadding) + (index - top_) * itemH, list_.w - border * 2,
            itemH};
}

int ComboBox::itemAt(int x, int y) const {
    if (!open_ || !contains(list_, x, y)) return -1;
    const int firstY = list_.y + px(1) + px(kListPadding);
    if (y < firstY) return -1;
    const int row   = (y - firstY) / px(kItemHeight);
    const int index = top_ + row;
    return row < rows_ && index < static_cast<int>(items_.size()) ? index : -1;
}

int ComboBox::nextStartingWith(char c, int after) const {
    const int count = static_cast<int>(items_.size());
    for (int i = 1; i <= count; ++i) {
        const int index = ((after + i) % count + count) % count;
        const std::string& item = items_[index];
        if (!item.empty() && std::tolower(static_cast<unsigned char>(item[0])) == c) return index;
    }
    return -1;
}

bool ComboBox::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        bool dirty  = false;
        if (contains(bounds, x, y) != hovered_) {
            hovered_ = !hovered_;
            dirty    = true;
        }
        const int item = itemAt(x, y);
        if (item >= 0 && item != highlight_) { // Leaving the list keeps the highlight
            highlight_ = item;
            dirty      = true;
        }
        return dirty;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        if (open_) {
            if (contains(list_, x, y)) return false; // Items are picked on release
            close(); // Any other press only closes the list, a press on the box too
            return true;
        }
        if (e.button.button != SDL_BUTTON_LEFT || !contains(bounds, x, y)) return false;
        open();
        return open_;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (!open_ || e.button.button != SDL_BUTTON_LEFT) return false;
        const int item = itemAt(toPixel(e.button.x), toPixel(e.button.y));
        if (item < 0) return false;
        close();
        pick(item);
        return true;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
        if (!open_) return false;
        const int notches = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.integer_y : e.wheel.integer_y;
        const int before  = top_;
        scrollTo(top_ - notches * kWheelItems);
        return top_ != before;
    }
    default:
        return false;
    }
}

bool ComboBox::handleKey(const SDL_KeyboardEvent& key) {
    if (!key.down) return false;
    const bool ctrlOrGui = (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
    const bool alt       = (key.mod & SDL_KMOD_ALT) != 0;
    const bool toggle    = !ctrlOrGui && ((key.key == SDLK_F4 && !alt) ||
                                       (alt && (key.key == SDLK_UP || key.key == SDLK_DOWN)));
    const int count      = static_cast<int>(items_.size());

    if (open_) {
        if (toggle) {
            commit();
            return true;
        }
        if (ctrlOrGui || alt) {
            close(); // Menu access keys and shortcuts work as usual
            return false;
        }
        const int page = std::max(rows_ - 1, 1);
        switch (key.key) {
        case SDLK_ESCAPE:   close(); return true;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE:    commit(); return true;
        case SDLK_TAB:      commit(); return false; // The window moves the focus on
        case SDLK_UP:       highlight(highlight_ < 0 ? 0 : highlight_ - 1); return true;
        case SDLK_DOWN:     highlight(highlight_ + 1); return true;
        case SDLK_HOME:     highlight(0); return true;
        case SDLK_END:      highlight(count - 1); return true;
        case SDLK_PAGEUP:   highlight(highlight_ - page); return true;
        case SDLK_PAGEDOWN: highlight(highlight_ < 0 ? page : highlight_ + page); return true;
        default:
            if (const char c = typedChar(key.key)) {
                const int index = nextStartingWith(c, highlight_);
                if (index >= 0) highlight(index);
            }
            return true; // The open list keeps plain keys to itself
        }
    }

    if (toggle) {
        open();
        return true;
    }
    if (ctrlOrGui || alt || count == 0) return false;
    const int page = std::max(std::min(count, kMaxVisibleItems) - 1, 1);
    int index      = -1;
    switch (key.key) {
    case SDLK_SPACE:    open(); return true;
    case SDLK_UP:       index = std::max(selected_ - 1, 0); break;
    case SDLK_DOWN:     index = std::min(selected_ + 1, count - 1); break;
    case SDLK_HOME:     index = 0; break;
    case SDLK_END:      index = count - 1; break;
    case SDLK_PAGEUP:   index = std::max(selected_ - page, 0); break;
    case SDLK_PAGEDOWN: index = std::min(selected_ < 0 ? page : selected_ + page, count - 1); break;
    default:
        if (const char c = typedChar(key.key)) index = nextStartingWith(c, selected_);
        if (index < 0) return false;
        break;
    }
    pick(index);
    return true;
}

void ComboBox::render(RenderContext& ctx) {
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;

    // Styled like a text box, shaded like a menu item while hovered or open
    const bool enabled = isEnabled();
    SDL_Color bg       = enabled ? theme.inputBg : theme.controlDisabled;
    if (hovered_ || open_) bg = over(theme.menuHighlight, bg);
    const int radius = px(theme.cornerRadius);
    fillRoundedRectWithBorder(renderer, bounds, radius, bg, enabled ? theme.inputBorder : theme.borderDisabled, px(1));
    if (isFocused() && ctx.focusVisible) {
        const int inset = px(3);
        strokeRoundedRect(renderer, {bounds.x + inset, bounds.y + inset, bounds.w - inset * 2, bounds.h - inset * 2},
                          std::max(radius - inset, 0), theme.focusRing, px(1));
    }

    const int cy = bounds.y + bounds.h / 2;
    if (selected_ >= 0) {
        textCache_.update(ctx, items_[selected_], enabled ? theme.textPrimary : theme.textDisabled);
    } else {
        textCache_.update(ctx, placeholder_, enabled ? theme.inputPlaceholder : theme.textDisabled);
    }
    const int arrowWidth    = px(kArrowWidth);
    const SDL_Rect textArea = {bounds.x + px(kPaddingX), bounds.y, std::max(bounds.w - px(kPaddingX) - arrowWidth, 0),
                               bounds.h};
    if (textCache_.texture && textArea.w > 0) {
        ClipScope scope(renderer, textArea);
        drawTexture(renderer, textCache_.texture,
                    {textArea.x, cy - textCache_.height / 2, textCache_.width, textCache_.height});
    }

    const int arrowSize = px(kArrowSize);
    const int arrowX    = bounds.x + bounds.w - arrowWidth + (arrowWidth - arrowSize) / 2;
    drawGlyph(renderer, Glyph::ChevronDown, {arrowX, cy - arrowSize / 2, arrowSize, arrowSize},
              enabled ? theme.textSecondary : theme.textDisabled);
}

void ComboBox::renderPopup(RenderContext& ctx, SDL_Point origin) {
    if (!open_) return;
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;

    // Window coordinates to target coordinates
    auto toTarget = [&origin](SDL_Rect r) {
        r.x -= origin.x;
        r.y -= origin.y;
        return r;
    };
    const SDL_Rect box = toTarget(list_);
    const int border   = px(1);
    setDrawColor(renderer, theme.menuBg);
    fillRect(renderer, box);
    strokeRoundedRect(renderer, box, 0, theme.menuBorder, border);

    const int count     = static_cast<int>(items_.size());
    const bool scrolls  = count > rows_;
    const int scrollbar = px(kScrollbarWidth), radius = px(theme.cornerRadius), padding = px(kPaddingX);
    itemCache_.resize(items_.size());
    for (int i = top_; i < std::min(top_ + rows_, count); ++i) {
        const SDL_Rect slot = toTarget(itemRect(i));
        const SDL_Rect hot  = {slot.x + px(3), slot.y + px(2), slot.w - px(6) - (scrolls ? scrollbar : 0), slot.h - px(4)};
        const int cy        = slot.y + slot.h / 2;

        // The selected item is shaded and marked with an accent bar, as on
        // Windows 11; the highlight shades on top
        if (i == selected_) fillRoundedRect(renderer, hot, radius, theme.menuHighlight);
        if (i == highlight_) fillRoundedRect(renderer, hot, radius, theme.menuHighlight);
        if (i == selected_) fillRoundedRect(renderer, {hot.x, cy - px(8), px(3), px(16)}, px(1), theme.accentNormal);

        auto& cache = itemCache_[i];
        if (!cache) cache = std::make_unique<CachedText>();
        cache->update(ctx, items_[i], theme.menuText);
        const SDL_Rect clip = {box.x + padding, slot.y, hot.x + hot.w - (box.x + padding), slot.h};
        if (cache->texture && clip.w > 0) {
            const SDL_Rect dst = {clip.x, cy - cache->height / 2, cache->width, cache->height};
            if (cache->width > clip.w || cache->height > clip.h) {
                ClipScope scope(renderer, clip);
                drawTexture(renderer, cache->texture, dst);
            } else {
                drawTexture(renderer, cache->texture, dst);
            }
        }
    }

    // A thin scroll thumb shows where the visible items are in the list
    if (scrolls) {
        const int pad        = px(kListPadding);
        const SDL_Rect track = {box.x + box.w - border - scrollbar + px(2), box.y + border + pad, px(3),
                                box.h - border * 2 - pad * 2};
        const int thumbH     = std::max(track.h * rows_ / count, px(16));
        const int thumbY     = track.y + (track.h - thumbH) * top_ / (count - rows_);
        fillRoundedRect(renderer, {track.x, thumbY, track.w, thumbH}, px(1), theme.textSecondary);
    }
}

} // namespace velo
