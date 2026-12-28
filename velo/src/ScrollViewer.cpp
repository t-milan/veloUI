#include "velo/ScrollViewer.h"
#include "velo/Application.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <tuple>
#include <utility>

namespace velo {

namespace {

constexpr int kTrackInset = 2;  // Between the ends of a bar and its thumb's farthest positions
constexpr int kMinThumb   = 24; // Shortest thumb, however long the content
constexpr int kThinThumb  = 3;  // Thumb thickness at rest, as in the combo box list
constexpr int kThickThumb = 6;  // While the pointer is over the bar or dragging it

// Far outside any content, however far it is scrolled: where the content is
// told the pointer is while it is outside the viewport
constexpr float kFarAway = -1.0e9f;

// A glide covers the same share of what is left in the same time:
// 1 - e^(-t / tau), so a new notch on the way speeds it up smoothly. It ends
// within half a pixel of its target: a notch (48 px) after tau * ln(96), so
// tau is the smooth scroll time over ln(96). Longer glides take longer: a
// page of 1000 px about 1.7 times a notch's time.
constexpr float kNotchSettles = 4.564f; // ln(96)

// Nanoseconds between frames on the window's display, from its refresh rate
Uint64 frameDurationNs(SDL_Window* window) {
    const SDL_DisplayMode* mode = window ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)) : nullptr;
    const double hz             = mode && mode->refresh_rate > 0.0f ? static_cast<double>(mode->refresh_rate) : 60.0;
    const double ns             = 1e9 / hz;
    return static_cast<Uint64>(std::clamp(ns, 2'000'000.0, 33'333'333.0));
}

// True if an enabled scroll viewer inside widget, under x, y through the
// children on top (Widget::topChildAt()), can scroll by dx, dy
bool innerScrolls(const Widget& widget, int x, int y, float dx, float dy) {
    const Widget* child = widget.topChildAt(x, y);
    if (!child || !child->isEnabled()) return false;
    if (auto* viewer = dynamic_cast<const ScrollViewer*>(child); viewer && viewer->canScroll(dx, dy)) return true;
    return innerScrolls(*child, x, y, dx, dy);
}

// True if an enabled scroll viewer inside widget, under x, y through the
// children on top, has onZoom
bool innerZooms(const Widget& widget, int x, int y) {
    const Widget* child = widget.topChildAt(x, y);
    if (!child || !child->isEnabled()) return false;
    if (auto* viewer = dynamic_cast<const ScrollViewer*>(child); viewer && viewer->onZoom) return true;
    return innerZooms(*child, x, y);
}

} // namespace

std::pair<bool, bool> ScrollViewer::barsFor(SDL_Point wants, SDL_Point area) const {
    // A horizontal bar takes height, which can make a vertical one necessary
    const int barSize = px(kBarSize);
    // (with a bar range, the vertical bar follows the range, not the content)
    const bool rangeScrolls = barRange_ && barRange_->page < barRange_->range;
    bool v = vertical_ == ScrollBar::Visible ||
             (vertical_ == ScrollBar::Auto && (barRange_ ? rangeScrolls : wants.y > area.y));
    const bool h = horizontal_ == ScrollBar::Visible ||
                   (horizontal_ == ScrollBar::Auto && wants.x > area.x - (v ? barSize : 0));
    if (h && !v && vertical_ == ScrollBar::Auto && !barRange_ && wants.y > area.y - barSize) v = true;
    return {v, h};
}

SDL_Point ScrollViewer::measureContent(const LayoutContext& ctx, SDL_Point available) {
    // Along an axis that scrolls, the content may be as long as it likes; across
    // it, it gets the space beside the bar, if there is one. That takes a guess
    // at the bars, the ones the last measure found, and a second measure if
    // the content then needs others (text wrapped beside a bar it turns out not
    // to need, or without one it does).
    const int barSize = px(kBarSize);
    const int top     = std::min(topInset(), available.y);
    const SDL_Point viewSpace = {available.x, shrink(available.y, top)};
    bool barV = measuredBarV_, barH = measuredBarH_;
    SDL_Point content = {0, 0};
    for (int pass = 0; pass < 2; ++pass) {
        const SDL_Point space = {scrolls(horizontal_) ? kUnbounded : shrink(available.x, barV ? barSize : 0),
                                 scrolls(vertical_) ? kUnbounded : shrink(viewSpace.y, barH ? barSize : 0)};
        content             = Widget::measureContent(ctx, space);
        const auto [v, h]   = barsFor(content, viewSpace);
        const bool changedW = v != barV && !scrolls(horizontal_);
        const bool changedH = h != barH && !scrolls(vertical_);
        barV                = v;
        barH                = h;
        if (!changedW && !changedH) break;
    }
    measuredBarV_ = barV;
    measuredBarH_ = barH;

    SDL_Point size = content;
    if (vertical_ == ScrollBar::Visible) size.x += barSize;
    if (horizontal_ == ScrollBar::Visible) size.y += barSize;
    return size;
}

void ScrollViewer::layout(const SDL_Rect& rect) {
    bounds                = rect;
    const SDL_Point wants = contentSize();

    const int barSize      = px(kBarSize);
    const int top          = std::min(topInset(), rect.h);
    std::tie(barV_, barH_) = barsFor(wants, {rect.w, rect.h - top});

    viewport_ = {rect.x, rect.y + top, std::max(rect.w - (barV_ ? barSize : 0), 0),
                 std::max(rect.h - top - (barH_ ? barSize : 0), 0)};

    // At another scale, the same content is scrolled the same part of the way
    const SDL_Point before = offset_;
    if (contentScale() != offsetScale_) {
        const float ratio = contentScale() / offsetScale_;
        auto rescale      = [ratio](SDL_Point p) { // In doubles: a long list is millions of pixels tall
            return SDL_Point{static_cast<int>(std::lround(static_cast<double>(p.x) * ratio)),
                             static_cast<int>(std::lround(static_cast<double>(p.y) * ratio))};
        };
        offset_      = rescale(offset_);
        target_      = rescale(target_);
        glide_       = {glide_.x * ratio, glide_.y * ratio};
        offsetScale_ = contentScale();
    }
    extent_   = {scrolls(horizontal_) ? std::max(wants.x, viewport_.w) : viewport_.w,
                 scrolls(vertical_) ? std::max(wants.y, viewport_.h) : viewport_.h};

    // The content may have shrunk, or the viewport grown
    const SDL_Point most = maxOffset();
    offset_   = {std::clamp(offset_.x, 0, most.x), std::clamp(offset_.y, 0, most.y)};
    target_   = {std::clamp(target_.x, 0, most.x), std::clamp(target_.y, 0, most.y)};
    glide_    = {std::clamp(glide_.x, 0.0, static_cast<double>(most.x)), std::clamp(glide_.y, 0.0, static_cast<double>(most.y))};
    laidOut_  = true;
    if (gliding_) startTicking(); // Gliding when it left a tree and came into this one
    arrangeContent();
    if (offset_.x != before.x || offset_.y != before.y) scrolled();
}

void ScrollViewer::setVerticalBarRange(std::optional<BarRange> range) {
    if (range == barRange_) return;
    // Showing or hiding the bar takes a layout; moving the thumb only a repaint
    auto scrolls = [](const std::optional<BarRange>& r) { return r && r->page < r->range; };
    const bool layout = range.has_value() != barRange_.has_value() || scrolls(range) != scrolls(barRange_);
    barRange_         = range;
    invalidate(layout);
}

SDL_Point ScrollViewer::contentSize() const {
    SDL_Point wants = {0, 0};
    for (const auto& child : children) {
        wants.x = std::max(wants.x, child->desiredSize().x);
        wants.y = std::max(wants.y, child->desiredSize().y);
    }
    return wants;
}

void ScrollViewer::scrolled() {
    offsetChanged();
    if (!onScrolled) return;
    notify([this] {
        if (onScrolled) onScrolled(); // May have been cleared since
    });
}

void ScrollViewer::offsetBounds(int dx, int dy) {
    if (bounds.w > 0 || bounds.h > 0) {
        bounds.x += dx;
        bounds.y += dy;
    }
    if (viewport_.w > 0 || viewport_.h > 0) {
        viewport_.x += dx;
        viewport_.y += dy;
    }
    for (auto& child : children) {
        child->offsetBounds(dx, dy);
    }
}

void ScrollViewer::arrangeContent() {
    for (auto& child : children) {
        child->arrange({viewport_.x - offset_.x, viewport_.y - offset_.y, extent_.x, extent_.y});
    }
}

SDL_Point ScrollViewer::maxOffset() const {
    return {std::max(extent_.x - viewport_.w, 0), std::max(extent_.y - viewport_.h, 0)};
}

SDL_Point ScrollViewer::clamped(int x, int y) const {
    SDL_Point to = {scrolls(horizontal_) ? std::max(x, 0) : 0, scrolls(vertical_) ? std::max(y, 0) : 0};
    if (laidOut_) {
        const SDL_Point most = maxOffset();
        to                   = {std::min(to.x, most.x), std::min(to.y, most.y)};
    }
    return to;
}

bool ScrollViewer::scrollTo(int x, int y, Scroll how) {
    const SDL_Point to = clamped(x, y);
    if (how == Scroll::Smooth && glides()) return glideTo(to);
    stopGliding();
    if (to.x == offset_.x && to.y == offset_.y) return false;
    const SDL_Point before = offset_;
    offset_ = target_ = to;
    glide_            = {static_cast<double>(to.x), static_cast<double>(to.y)};
    if (laidOut_ && bounds.w > 0 && bounds.h > 0) {
        const int dx = before.x - offset_.x, dy = before.y - offset_.y;
        for (auto& child : children) child->offsetBounds(dx, dy);
    }
    invalidate(false); // Moves the content without re-running layout
    scrolled();
    return true;
}

void ScrollViewer::shiftOffset(int dx, int dy) {
    if (dx == 0 && dy == 0) return;
    offset_.x += dx;
    offset_.y += dy;
    target_.x += dx;
    target_.y += dy;
    glide_.x += dx;
    glide_.y += dy;
    if (dragging_ == Part::Horizontal) dragOffset_ += dx;
    if (dragging_ == Part::Vertical) dragOffset_ += dy;
    scrolled();
}

bool ScrollViewer::scrollBy(int dx, int dy, Scroll how) {
    const SDL_Point from = how == Scroll::Smooth && glides() ? target_ : offset_;
    return scrollTo(from.x + dx, from.y + dy, how);
}

void ScrollViewer::setSmoothScrollTime(int ms) {
    smoothTime_ = std::clamp(ms, kMinSmoothScrollTime, kMaxSmoothScrollTime); // A glide on its way takes the new time
}

void ScrollViewer::setScrollStep(int step) {
    step_ = std::clamp(step, kMinStep, kMaxStep); // Only later notches and keys go by it
}

void ScrollViewer::setSmoothScrolling(bool on) {
    smooth_ = on;
    if (!on && gliding_) scrollTo(target_.x, target_.y);
}

bool ScrollViewer::glides() const {
    if (!smooth_ || !laidOut_) return false;
    Window* in = window();
    return in && in->application().animations();
}

bool ScrollViewer::glideTo(SDL_Point to) {
    if (to.x == target_.x && to.y == target_.y) return false;
    target_ = to;
    if (!gliding_) {
        gliding_     = true;
        firstFrame_  = true;
        glide_       = {static_cast<double>(offset_.x), static_cast<double>(offset_.y)};
        frameNs_     = frameDurationNs(window()->sdlWindow());
        lastFrameNs_ = SDL_GetTicksNS();
    }
    startTicking();
    return true;
}

void ScrollViewer::stopGliding() {
    gliding_ = false;
    target_  = offset_;
    glide_   = {static_cast<double>(offset_.x), static_cast<double>(offset_.y)};
}

Uint64 ScrollViewer::nextTick() const {
    if (!gliding_) return 0;
    // The first frame is due at once, so the repaint after the input shows it
    if (firstFrame_) return std::max<Uint64>(lastFrameNs_ / 1'000'000ULL, 1);
    return std::max<Uint64>((lastFrameNs_ + frameNs_ + 500'000ULL) / 1'000'000ULL, 1);
}

bool ScrollViewer::tick(Uint64 now) {
    if (!gliding_ || now < nextTick()) return false;
    // Use nanosecond clock for sub-ms frame pacing on high-refresh displays, while
    // respecting synthetic millisecond timestamps passed by unit tests.
    const Uint64 realNs  = SDL_GetTicksNS();
    const Uint64 realMs  = realNs / 1'000'000ULL;
    const bool useRealNs = (now >= realMs ? now - realMs : realMs - now) <= 2 &&
                           realNs >= lastFrameNs_ + (firstFrame_ ? 0 : frameNs_ / 2);
    const Uint64 nowNs     = useRealNs ? realNs : now * 1'000'000ULL;
    const Uint64 elapsedNs = firstFrame_ ? frameNs_ : (nowNs > lastFrameNs_ ? nowNs - lastFrameNs_ : frameNs_);
    const double elapsedMs = static_cast<double>(elapsedNs) / 1e6;
    const double tau       = static_cast<double>(smoothTime_) / static_cast<double>(kNotchSettles);
    const double keep      = std::exp(-elapsedMs / tau);
    firstFrame_            = false;
    lastFrameNs_           = nowNs;
    glide_               = {target_.x + (glide_.x - target_.x) * keep, target_.y + (glide_.y - target_.y) * keep};
    if (std::fabs(glide_.x - target_.x) < 0.5 && std::fabs(glide_.y - target_.y) < 0.5) {
        glide_   = {static_cast<double>(target_.x), static_cast<double>(target_.y)};
        gliding_ = false; // There
    }
    const SDL_Point at = {static_cast<int>(std::lround(glide_.x)), static_cast<int>(std::lround(glide_.y))};
    if (at.x == offset_.x && at.y == offset_.y) return false;
    const SDL_Point before = offset_;
    offset_                = at;
    // On a page that isn't shown (a tab control's), the content keeps its empty
    // bounds; the layout that shows it again arranges it
    if (bounds.w > 0 && bounds.h > 0) {
        const int dx = before.x - offset_.x, dy = before.y - offset_.y;
        for (auto& child : children) child->offsetBounds(dx, dy);
    }
    scrolled(); // Last: onScrolled may remove this scroll viewer
    return true;
}

bool ScrollViewer::canScroll(float dx, float dy) const {
    const SDL_Point most = maxOffset();
    return (dx < 0 && target_.x > 0) || (dx > 0 && target_.x < most.x) || (dy < 0 && target_.y > 0) ||
           (dy > 0 && target_.y < most.y);
}

bool ScrollViewer::bringIntoView(const SDL_Rect& rect, Scroll how) {
    // Along one axis: the least movement that shows [start, start + size), its
    // start if it can't fit, unless it already fills the view
    auto axis = [](int offset, int start, int size, int viewStart, int viewSize) {
        if (start <= viewStart && start + size >= viewStart + viewSize) return offset;
        if (start < viewStart) return offset - (viewStart - start);
        const int past = start + size - (viewStart + viewSize);
        return past > 0 ? offset + std::min(past, start - viewStart) : offset;
    };
    // A glide goes on from where it is going: rect is where it will be then
    const SDL_Point from = how == Scroll::Smooth && glides() ? target_ : offset_;
    const int x = rect.x - (from.x - offset_.x), y = rect.y - (from.y - offset_.y);
    const SDL_Point to = {axis(from.x, x, rect.w, viewport_.x, viewport_.w), axis(from.y, y, rect.h, viewport_.y, viewport_.h)};
    if (to.x == from.x && to.y == from.y) return false; // Shown already (a glide on its way goes on)
    return scrollTo(to.x, to.y, how);
}

bool scrollIntoView(Widget& widget, SDL_Rect rect, ScrollViewer::Scroll how) {
    bool scrolled = false;
    for (Widget* parent = widget.parent(); parent; parent = parent->parent()) {
        auto* viewer = dynamic_cast<ScrollViewer*>(parent);
        if (!viewer) continue;
        const SDL_Point before = viewer->offset();
        if (viewer->bringIntoView(rect, how)) scrolled = true;
        // It moves with the content, to where that is going
        rect.x -= viewer->targetOffset().x - before.x;
        rect.y -= viewer->targetOffset().y - before.y;
        SDL_Rect visible;
        if (SDL_GetRectIntersection(&rect, &viewer->viewport(), &visible)) rect = visible;
    }
    return scrolled;
}

int ScrollViewer::page(bool vertical) const {
    // A page less a step, so a little of what was in view stays in view
    const int view = vertical ? viewport_.h : viewport_.w;
    return std::max(view - px(step_), view / 2);
}

bool ScrollViewer::scrollByKey(const SDL_KeyboardEvent& key) {
    if (!key.down || (key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI))) return false;
    const int step = px(step_);
    switch (key.key) {
    case SDLK_UP:       return scrollBy(0, -step, Scroll::Smooth);
    case SDLK_DOWN:     return scrollBy(0, step, Scroll::Smooth);
    case SDLK_LEFT:     return scrollBy(-step, 0, Scroll::Smooth);
    case SDLK_RIGHT:    return scrollBy(step, 0, Scroll::Smooth);
    case SDLK_PAGEUP:   return scrollBy(0, -page(true), Scroll::Smooth);
    case SDLK_PAGEDOWN: return scrollBy(0, page(true), Scroll::Smooth);
    case SDLK_HOME:     return scrollTo(target_.x, 0, Scroll::Smooth);
    case SDLK_END:      return scrollTo(target_.x, INT_MAX, Scroll::Smooth);
    default:            return false;
    }
}

// --- Mouse ---

bool ScrollViewer::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        if (dragging_ != Part::None) return dragTo(x, y);
        const Part hot = barAt(x, y);
        bool dirty     = hot != hot_;
        hot_           = hot;
        dirty |= passToContent(e, x, y);
        return dirty;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        if (e.button.button == SDL_BUTTON_LEFT) {
            if (const Part part = barAt(x, y); part != Part::None) return pressBar(part, x, y);
            if (contains(viewport_, x, y)) contentPressed_ = true;
        }
        return passToContent(e, x, y);
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        if (e.button.button == SDL_BUTTON_LEFT) {
            if (dragging_ != Part::None) {
                dragging_ = Part::None;
                hot_      = barAt(x, y);
                return true; // The thumb thins again if the pointer left the bar
            }
            if (std::exchange(contentPressed_, false)) return Widget::handleEvent(e);
        }
        return passToContent(e, x, y);
    }
    case SDL_EVENT_MOUSE_WHEEL:
        return wheel(e);
    default:
        return Widget::handleEvent(e);
    }
}

// The content only sees the pointer inside the viewport, unless a press there
// is still held (e.g. selecting text by dragging out of view)
bool ScrollViewer::passToContent(const SDL_Event& e, int x, int y) {
    const bool inside = contains(viewport_, x, y);
    if (contentPressed_ || inside) {
        if (e.type == SDL_EVENT_MOUSE_MOTION) pointerInside_ = inside;
        return Widget::handleEvent(e);
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION && !pointerInside_) return false;
    if (e.type == SDL_EVENT_MOUSE_MOTION) pointerInside_ = false;
    SDL_Event outside = e;
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        outside.motion.x = outside.motion.y = kFarAway;
    } else {
        outside.button.x = outside.button.y = kFarAway;
    }
    return Widget::handleEvent(outside);
}

bool ScrollViewer::wheel(const SDL_Event& event) {
    const SDL_MouseWheelEvent& e = event.wheel;
    const int x = toPixel(e.mouse_x), y = toPixel(e.mouse_y);
    if (!contains(bounds, x, y)) return false;

    // Ctrl+wheel zooms the innermost scroll viewer that zooms
    if ((SDL_GetModState() & SDL_KMOD_CTRL) && e.y != 0.0f) {
        if (contains(viewport_, x, y) && innerZooms(*this, x, y)) return Widget::handleEvent(event);
        if (onZoom) {
            onZoom(e.y, {x, y});
            return true;
        }
    }
    // Wheel up (positive y) scrolls up; Shift+wheel scrolls sideways. With the
    // system's natural scrolling the amounts are turned around already, which
    // SDL_MOUSEWHEEL_FLIPPED only tells of: turning them back would undo it.
    float dx = e.x, dy = -e.y;
    if ((SDL_GetModState() & SDL_KMOD_SHIFT) && dx == 0.0f) std::swap(dx, dy);

    // The innermost scroll viewer that can still move that way takes the wheel
    if (contains(viewport_, x, y) && innerScrolls(*this, x, y, dx, dy)) return Widget::handleEvent(event);

    // A wheel's whole notches glide, adding up while it turns; the window
    // hovers what comes under the pointer as the content moves
    if (dx == std::trunc(dx) && dy == std::trunc(dy) && glides()) {
        wheelRest_ = {0, 0};
        return scrollBy(static_cast<int>(dx) * px(step_), static_cast<int>(dy) * px(step_), Scroll::Smooth);
    }

    // Touchpads (and free-spinning wheels) scroll smoothly already, by
    // fractions of a notch: follow at once, keeping what is less than a pixel
    wheelRest_.x += dx * px(step_);
    wheelRest_.y += dy * px(step_);
    const int byX = static_cast<int>(wheelRest_.x), byY = static_cast<int>(wheelRest_.y);
    wheelRest_.x -= static_cast<float>(byX);
    wheelRest_.y -= static_cast<float>(byY);
    if (!scrollBy(byX, byY)) {
        if (byX || byY) wheelRest_ = {0, 0}; // At the end: don't save up movement past it
        return false;
    }

    // The content moved under the pointer: hover what is now there
    SDL_Event motion{};
    motion.type            = SDL_EVENT_MOUSE_MOTION;
    motion.motion.windowID = e.windowID;
    motion.motion.x        = e.mouse_x;
    motion.motion.y        = e.mouse_y;
    passToContent(motion, x, y);
    return true;
}

// --- Scroll bars ---

SDL_Rect ScrollViewer::barRect(Part part) const {
    if (part == Part::Vertical && barV_) return {viewport_.x + viewport_.w, viewport_.y, px(kBarSize), viewport_.h};
    if (part == Part::Horizontal && barH_) return {bounds.x, viewport_.y + viewport_.h, viewport_.w, px(kBarSize)};
    return {0, 0, 0, 0};
}

SDL_Rect ScrollViewer::thumbRect(Part part) const {
    const SDL_Rect bar  = barRect(part);
    const bool vertical = part == Part::Vertical;
    const int inset     = px(kTrackInset);
    const int track     = (vertical ? bar.h : bar.w) - inset * 2;

    // How much is in view of the whole, and how far along: the content's
    // offset, or the app's range
    double view, whole, at;
    if (vertical && barRange_) {
        view  = std::max(barRange_->page, 0.0);
        whole = barRange_->range;
        at    = barRange_->position;
    } else {
        view  = vertical ? viewport_.h : viewport_.w;
        whole = vertical ? extent_.y : extent_.x;
        at    = vertical ? offset_.y : offset_.x;
    }
    const double most = whole - view;
    if (bar.w <= 0 || bar.h <= 0 || !(most > 0) || track <= 0) return {0, 0, 0, 0};
    at = at > 0 ? std::min(at, most) : 0.0; // Also NaN

    const int length = std::min(std::max(static_cast<int>(track * view / whole), px(kMinThumb)), track);
    const int start  = inset + static_cast<int>((track - length) * at / most);
    return vertical ? SDL_Rect{bar.x, bar.y + start, bar.w, length} : SDL_Rect{bar.x + start, bar.y, length, bar.h};
}

ScrollViewer::Part ScrollViewer::barAt(int x, int y) const {
    if (contains(barRect(Part::Vertical), x, y)) return Part::Vertical;
    if (contains(barRect(Part::Horizontal), x, y)) return Part::Horizontal;
    return Part::None;
}

bool ScrollViewer::pressBar(Part part, int x, int y) {
    const SDL_Rect thumb = thumbRect(part);
    if (thumb.w <= 0) return false; // The content fits: nothing to scroll
    const bool vertical = part == Part::Vertical;
    const int along     = vertical ? y : x;
    const int start     = vertical ? thumb.y : thumb.x;
    const int length    = vertical ? thumb.h : thumb.w;

    // Pressing the track pages towards the pointer; pressing the thumb drags it
    if (along < start || along >= start + length) {
        if (vertical && barRange_) {
            moveBar(barRange_->position + (along < start ? -barRange_->page : barRange_->page));
            return false; // The thumb moves when the app sets the new position
        }
        const int by = along < start ? -page(vertical) : page(vertical);
        return vertical ? scrollBy(0, by, Scroll::Smooth) : scrollBy(by, 0, Scroll::Smooth);
    }
    dragging_ = part;
    startDrag(along);
    return true; // The thumb thickens while dragged
}

void ScrollViewer::startDrag(int along) {
    const bool vertical = dragging_ == Part::Vertical;
    dragsRange_         = vertical && barRange_;
    if (!dragsRange_) stopGliding(); // The content follows the thumb from where it is
    dragStart_          = along;
    dragOffset_         = vertical ? offset_.y : offset_.x;
    dragPosition_ = barMovedTo_ = dragsRange_ ? barRange_->position : 0.0;
}

double ScrollViewer::clampToBar(double position) const {
    const double most = std::max(barRange_->range - barRange_->page, 0.0);
    return position > 0 ? std::min(position, most) : 0.0; // Also NaN
}

void ScrollViewer::moveBar(double position) {
    position = clampToBar(position);
    if (position == barRange_->position || !onVerticalBarMoved) return;
    notify([this, position] {
        if (onVerticalBarMoved) onVerticalBarMoved(position);
    });
}

bool ScrollViewer::dragTo(int x, int y) {
    const bool vertical  = dragging_ == Part::Vertical;
    const SDL_Rect bar   = barRect(dragging_);
    const SDL_Rect thumb = thumbRect(dragging_);
    const int travel     = (vertical ? bar.h - thumb.h : bar.w - thumb.w) - px(kTrackInset) * 2;
    if (thumb.w <= 0 || travel <= 0) return false;

    // A bar range set or cleared during the drag: go on from here
    if (vertical && dragsRange_ != barRange_.has_value()) startDrag(y);

    // The thumb follows the pointer: its travel spans the whole offset range
    const int moved = (vertical ? y : x) - dragStart_;
    if (vertical && barRange_) {
        const double to = clampToBar(dragPosition_ + moved * (barRange_->range - barRange_->page) / travel);
        if (to == barMovedTo_) return false; // Reported once, even if the app keeps another position
        barMovedTo_ = to;
        moveBar(to);
        return false;
    }
    const int most = vertical ? maxOffset().y : maxOffset().x;
    const int to   = dragOffset_ + static_cast<int>(static_cast<long long>(moved) * most / travel);
    return vertical ? scrollTo(offset_.x, to) : scrollTo(to, offset_.y);
}

// --- Rendering ---

void ScrollViewer::render(RenderContext& ctx) {
    {
        ClipScope clip(ctx.renderer, viewport_);
        if (!clip.empty()) Widget::render(ctx);
    }
    renderBars(ctx);
}

void ScrollViewer::renderBars(RenderContext& ctx) {
    // Windows 11 style: a thin thumb that thickens, over a shaded track, while
    // the pointer is over the bar
    for (const Part part : {Part::Vertical, Part::Horizontal}) {
        const SDL_Rect bar = barRect(part);
        if (bar.w <= 0 || bar.h <= 0) continue;
        const bool active = hot_ == part || dragging_ == part;
        if (active) {
            const SDL_Color& shade = ctx.theme.menuHighlight;
            SDL_SetRenderDrawColor(ctx.renderer, shade.r, shade.g, shade.b, shade.a);
            fillRect(ctx.renderer, bar);
        }
        const SDL_Rect thumb = thumbRect(part);
        if (thumb.w <= 0) continue; // A bar that is always visible shows no thumb while the content fits
        const int thickness = px(active ? kThickThumb : kThinThumb);
        const SDL_Rect shape = part == Part::Vertical
                                   ? SDL_Rect{thumb.x + (thumb.w - thickness) / 2, thumb.y, thickness, thumb.h}
                                   : SDL_Rect{thumb.x, thumb.y + (thumb.h - thickness) / 2, thumb.w, thickness};
        const SDL_Color& color = isEnabled() ? ctx.theme.textSecondary : ctx.theme.textDisabled;
        fillRoundedRect(ctx.renderer, shape, thickness / 2, color);
    }
}

} // namespace velo
