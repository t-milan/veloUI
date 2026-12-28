#include "velo/Slider.h"

#include <algorithm>
#include <cmath>

namespace velo {

namespace {

constexpr int kMaxTicks = 1000; // From tickFrequency; more would just fill the track

} // namespace

Slider::Slider() = default;

void Slider::setRange(double minimum, double maximum) {
    maximum = std::max(maximum, minimum);
    if (minimum == minimum_ && maximum == maximum_) return;
    minimum_ = minimum;
    maximum_ = maximum;
    value_   = std::clamp(value_, minimum_, maximum_);
    invalidate(false);
}

void Slider::setValue(double value) { setField(value_, std::clamp(value, minimum_, maximum_), false); }

void Slider::setTickFrequency(double frequency) { setField(tickFrequency_, frequency > 0 ? frequency : 0.0, false); }

void Slider::setTicks(std::vector<double> ticks) { setField(ticks_, ticks, false); }

// --- Geometry ---

SDL_Point Slider::measureContent(const LayoutContext&, SDL_Point) {
    return vertical() ? SDL_Point{px(kThickness), px(kDefaultLength)} : SDL_Point{px(kDefaultLength), px(kThickness)};
}

int Slider::trackStart() const {
    const int radius = px(kThumbSize) / 2;
    return vertical() ? bounds.y + bounds.h - radius : bounds.x + radius;
}

int Slider::trackEnd() const {
    const int radius = px(kThumbSize) / 2;
    return vertical() ? bounds.y + radius : bounds.x + bounds.w - radius;
}

int Slider::positionOf(double value) const {
    const double range = maximum_ - minimum_;
    const double t     = range > 0 ? (std::clamp(value, minimum_, maximum_) - minimum_) / range : 0.0;
    return trackStart() + static_cast<int>(std::lround(t * (trackEnd() - trackStart())));
}

double Slider::valueAt(int position) const {
    const int length = trackEnd() - trackStart();
    if (length == 0) return minimum_;
    const double t = std::clamp(static_cast<double>(position - trackStart()) / length, 0.0, 1.0);
    return minimum_ + t * (maximum_ - minimum_);
}

SDL_Rect Slider::thumbRect() const {
    const int size   = px(kThumbSize);
    const int along  = positionOf(value_) - size / 2;
    const int across = vertical() ? bounds.x + (bounds.w - size) / 2 : bounds.y + (bounds.h - size) / 2;
    return vertical() ? SDL_Rect{across, along, size, size} : SDL_Rect{along, across, size, size};
}

// --- Values ---

double Slider::snapped(double value) const {
    value = std::clamp(value, minimum_, maximum_);
    if (step_ <= 0) return value;
    return std::min(minimum_ + std::round((value - minimum_) / step_) * step_, maximum_);
}

bool Slider::userValue(double value) {
    if (value == value_) return false;
    value_ = value;
    invalidate(false);
    if (onValueChanged) onValueChanged();
    return true;
}

// --- Input ---

bool Slider::dragTo(int x, int y) { return userValue(snapped(valueAt((vertical() ? y : x) - dragOffset_))); }

bool Slider::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        if (dragging_) return dragTo(x, y);
        const bool over = contains(thumbRect(), x, y);
        if (over == hovered_) return false;
        hovered_ = over;
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        if (e.button.button != SDL_BUTTON_LEFT || !contains(bounds, x, y)) return false;
        // Pressing the thumb drags it from where it was pressed; the track
        // elsewhere moves the thumb under the pointer first
        const SDL_Rect thumb = thumbRect();
        const int center     = vertical() ? thumb.y + thumb.h / 2 : thumb.x + thumb.w / 2;
        dragOffset_          = contains(thumb, x, y) ? (vertical() ? y : x) - center : 0;
        dragging_            = true;
        hovered_             = true;
        dragTo(x, y);
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (e.button.button != SDL_BUTTON_LEFT || !dragging_) return false;
        dragging_ = false;
        hovered_  = contains(thumbRect(), toPixel(e.button.x), toPixel(e.button.y));
        if (onDragEnded) onDragEnded();
        return true;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        return wheel(e.wheel);
    default:
        return false;
    }
}

bool Slider::wheel(const SDL_MouseWheelEvent& e) {
    if (wheelStep_ <= 0 || !contains(bounds, toPixel(e.mouse_x), toPixel(e.mouse_y))) {
        wheelRest_ = 0;
        return false;
    }
    if (dragging_) return true; // The thumb is where the pointer holds it
    wheelRest_ += e.y != 0.0f ? e.y : e.x; // Up, or right, for more
    const double notches = std::trunc(wheelRest_);
    wheelRest_ -= notches;
    if (notches != 0 && userValue(snapped(value_ + notches * wheelStep_))) {
        hovered_ = contains(thumbRect(), toPixel(e.mouse_x), toPixel(e.mouse_y)); // It moved under the pointer
    }
    return true; // Taken, so that nothing around it scrolls
}

bool Slider::handleKey(const SDL_KeyboardEvent& key) {
    if (!key.down || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) return false;
    const double small = step_ > 0 ? step_ : (maximum_ - minimum_) / 100;
    switch (key.key) {
    case SDLK_LEFT:
    case SDLK_DOWN:     userValue(snapped(value_ - small)); return true;
    case SDLK_RIGHT:
    case SDLK_UP:       userValue(snapped(value_ + small)); return true;
    case SDLK_PAGEDOWN: userValue(snapped(value_ - pageStep_)); return true;
    case SDLK_PAGEUP:   userValue(snapped(value_ + pageStep_)); return true;
    case SDLK_HOME:     userValue(minimum_); return true;
    case SDLK_END:      userValue(maximum_); return true;
    default:            return false;
    }
}

// --- Drawing ---

void Slider::render(RenderContext& ctx) {
    const Theme& theme = ctx.theme;
    const bool enabled = isEnabled();
    const bool vert    = vertical();
    const int width    = px(kTrackWidth);
    const int across   = vert ? bounds.x + (bounds.w - width) / 2 : bounds.y + (bounds.h - width) / 2;
    const int center   = positionOf(value_);

    // The whole track, then the accent part from the minimum to the thumb
    const SDL_Rect track = vert ? SDL_Rect{across, bounds.y, width, bounds.h} : SDL_Rect{bounds.x, across, bounds.w, width};
    fillRoundedRect(ctx.renderer, track, width / 2, enabled ? theme.sliderTrack : theme.borderDisabled);
    const SDL_Rect filled = vert ? SDL_Rect{across, center, width, bounds.y + bounds.h - center}
                                 : SDL_Rect{bounds.x, across, center - bounds.x, width};
    if (filled.w > 0 && filled.h > 0) {
        fillRoundedRect(ctx.renderer, filled, width / 2, enabled ? theme.accentNormal : theme.accentDisabled);
    }

    // Ticks across the track, under the thumb
    const int tickLength = px(kTickLength), tickWidth = px(1);
    const SDL_Color tickColor = enabled ? theme.sliderTick : theme.borderDisabled;
    SDL_SetRenderDrawColor(ctx.renderer, tickColor.r, tickColor.g, tickColor.b, tickColor.a);
    auto tick = [&](double value) {
        if (value < minimum_ || value > maximum_) return;
        const int at        = positionOf(value) - tickWidth / 2;
        const int tickStart = across + width / 2 - tickLength / 2;
        fillRect(ctx.renderer, vert ? SDL_Rect{tickStart, at, tickLength, tickWidth} : SDL_Rect{at, tickStart, tickWidth, tickLength});
    };
    if (tickFrequency_ > 0) {
        for (int i = 0; i <= kMaxTicks; ++i) {
            const double value = minimum_ + i * tickFrequency_;
            if (value > maximum_ + tickFrequency_ * 1e-9) break;
            tick(std::min(value, maximum_));
        }
    }
    for (double value : ticks_) tick(value);

    // The thumb: a disc with an accent dot that grows under the pointer and
    // shrinks while dragged, as on Windows 11
    const SDL_Rect thumb = thumbRect();
    fillRoundedRectWithBorder(ctx.renderer, thumb, thumb.w / 2, enabled ? theme.sliderThumb : theme.controlDisabled,
                              enabled ? theme.sliderThumbBorder : theme.borderDisabled, px(1));
    const int dot = px(dragging_ ? 10 : (hovered_ && enabled ? 14 : 12));
    const SDL_Color dotColor = !enabled ? theme.accentDisabled
                               : dragging_ ? theme.accentActive
                               : hovered_  ? theme.accentHover
                                           : theme.accentNormal;
    fillRoundedRect(ctx.renderer, {thumb.x + (thumb.w - dot) / 2, thumb.y + (thumb.h - dot) / 2, dot, dot}, dot / 2,
                    dotColor);

    if (isFocused() && ctx.focusVisible) {
        strokeRoundedRect(ctx.renderer, bounds, px(theme.cornerRadius), theme.focusRing, px(1));
    }
}

} // namespace velo
