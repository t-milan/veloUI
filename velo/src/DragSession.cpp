#include "DragSession.h"

#include "OleDragDrop.h"
#include "velo/Application.h"
#include "velo/Image.h"
#include "velo/ScrollViewer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace velo {

// --- DragOver ---

const std::vector<std::string>& DragOver::files() const {
    static const std::vector<std::string> none;
    return payload_ ? payload_->files() : none;
}

bool DragOver::hasFiles() const { return payload_ && payload_->hasFiles(); }

std::optional<std::string> DragOver::format(std::string_view name) const {
    return payload_ ? payload_->format(name) : std::nullopt;
}

namespace detail {

namespace {

constexpr SDL_Keymod kDragMods = SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT;

// Scrolling under a drag held near an edge: within the margin, from the
// slowest speed at its start to the fastest at the edge and beyond it, in
// logical pixels and logical pixels a second
constexpr int kScrollMargin     = 24;
constexpr float kScrollSlowest  = 120.0f;
constexpr float kScrollFastest  = 1800.0f;
constexpr Uint64 kScrollFrame   = 16; // Milliseconds between steps
constexpr Uint64 kFrameInterval = 8;  // At most a frame this often during an OLE drag, unless asked for at once

// A DragData's own
class DataPayload final : public DragPayload {
public:
    explicit DataPayload(const DragData& data) : data_(data) {}
    const std::vector<std::string>& files() override { return data_.files; }
    bool hasFiles() override { return !data_.files.empty(); }
    std::optional<std::string> format(std::string_view name) override {
        for (const auto& [its, bytes] : data_.formats) {
            if (its == name) return bytes;
        }
        return std::nullopt;
    }

private:
    const DragData& data_;
};

// One of copy, move and link if effect is just that and allowed; none otherwise
DropEffect single(DropEffect effect, DropEffect allowed) {
    const bool one = effect == DropEffect::Copy || effect == DropEffect::Move || effect == DropEffect::Link;
    return one && allows(allowed, effect) ? effect : DropEffect::None;
}

SDL_Point positionOf(const Window& window) {
    SDL_Point at = {0, 0};
    SDL_GetWindowPosition(window.sdlWindow(), &at.x, &at.y);
    return at;
}

// Drivers that know where the pointer is on the screen; without one (SDL's
// dummy and offscreen drivers, in tests), it is where the event says, in its
// window
bool hasGlobalPointer() {
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver && std::strcmp(driver, "dummy") != 0 && std::strcmp(driver, "offscreen") != 0;
}

void blit(SDL_Surface* from, const SDL_Rect* part, SDL_Surface* to, int x, int y) {
    SDL_Rect at = {x, y, 0, 0};
    SDL_SetSurfaceBlendMode(from, SDL_BLENDMODE_BLEND);
    SDL_BlitSurface(from, part, to, &at);
}

// The image that follows the pointer: the app's own, or the pressed row's
// icon and text on a card, with a badge that counts the rows if there are
// more, all a little see-through. Null if there is nothing to show. The
// caller owns it.
SDL_Surface* makeDragImage(const DragImageSpec& spec, const DragData& data, const Theme& theme, float scale,
                           SDL_Point& hotspot) {
    if (data.image) {
        const SDL_Point size = data.image->size();
        hotspot = {static_cast<int>(std::lround(data.imageHotspot.x * scale)),
                   static_cast<int>(std::lround(data.imageHotspot.y * scale))};
        return data.image->render(std::max(static_cast<int>(std::lround(size.x * scale)), 1),
                                  std::max(static_cast<int>(std::lround(size.y * scale)), 1));
    }

    SDL_Surface* text = spec.font && !spec.text.empty()
                            ? TTF_RenderText_Blended(spec.font, spec.text.c_str(), spec.text.size(), theme.textPrimary)
                            : nullptr;
    if (!text && !spec.icon) return nullptr;
    SDL_Surface* badge = nullptr;
    if (spec.count > 1 && spec.font) {
        const std::string count = spec.count > 999 ? "999+" : std::to_string(spec.count);
        badge = TTF_RenderText_Blended(spec.font, count.c_str(), count.size(), theme.accentText);
    }

    const int pad = scaled(6, scale), gap = scaled(6, scale);
    const int iconSize = spec.icon ? scaled(16, scale) : 0;
    const int textW = text ? std::min(text->w, scaled(240, scale)) : 0;
    const int textH = text ? text->h : 0;
    const int badgeH = badge ? badge->h + scaled(2, scale) : 0;
    const int badgeW = badge ? std::max(badge->w + 2 * scaled(6, scale), badgeH) : 0;
    const int height = std::max({iconSize, textH, badgeH}) + 2 * pad;
    int width = pad + iconSize + (iconSize && text ? gap : 0) + textW + pad;
    if (badge) width += badgeW + gap;

    SDL_Surface* image = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888);
    if (image) {
        const SDL_Color bg = theme.windowBg;
        SDL_FillSurfaceRect(image, nullptr, SDL_MapSurfaceRGBA(image, bg.r, bg.g, bg.b, 235));
        int x = pad;
        if (spec.icon) {
            if (SDL_Surface* icon = spec.icon->render(iconSize, iconSize)) {
                blit(icon, nullptr, image, x, (height - iconSize) / 2);
                SDL_DestroySurface(icon);
            }
            x += iconSize + (text ? gap : 0);
        }
        if (text) {
            const SDL_Rect part = {0, 0, textW, textH};
            blit(text, &part, image, x, (height - textH) / 2);
            x += textW;
        }
        if (badge) {
            const SDL_Rect box = {x + gap, (height - badgeH) / 2, badgeW, badgeH};
            const SDL_Color accent = theme.accentNormal;
            SDL_FillSurfaceRect(image, &box, SDL_MapSurfaceRGBA(image, accent.r, accent.g, accent.b, 255));
            blit(badge, nullptr, image, box.x + (badgeW - badge->w) / 2, box.y + (badgeH - badge->h) / 2);
        }
        // Faded, as the shell's own drag images are
        if (SDL_LockSurface(image)) {
            for (int row = 0; row < image->h; ++row) {
                auto* pixels = reinterpret_cast<Uint32*>(static_cast<Uint8*>(image->pixels) + row * image->pitch);
                for (int i = 0; i < image->w; ++i) {
                    const Uint32 alpha = (pixels[i] >> 24) * 4 / 5;
                    pixels[i] = (pixels[i] & 0x00FFFFFFu) | (alpha << 24);
                }
            }
            SDL_UnlockSurface(image);
        }
        hotspot = {pad + std::max(iconSize, 2) / 2, height / 2};
    }
    if (text) SDL_DestroySurface(text);
    if (badge) SDL_DestroySurface(badge);
    return image;
}

bool isInside(const Widget* widget, const Widget& subtree) {
    for (; widget; widget = widget->parent()) {
        if (widget == &subtree) return true;
    }
    return false;
}

} // namespace

DragSession::DragSession(Application& app) : app_(app) { oleStart(); }

DragSession::~DragSession() {
    if (image_) SDL_DestroySurface(image_);
    if (cursorSet_) SDL_SetCursor(SDL_GetDefaultCursor());
    if (noCursor_) SDL_DestroyCursor(noCursor_);
    oleStop();
}

// --- Source ---

bool DragSession::begin(Widget& source, DragData data, bool rightButton, SDL_Point pointer, const DragImageSpec& image) {
    Window* window = source.window();
    if (!window || !window->isOpen()) return false;
    DragSession& session = *window->application().drag_;
    if (session.sourcing()) return false;
    session.source_          = &source;
    session.sourceWindow_    = window;
    session.data_            = std::move(data);
    session.rightButton_     = rightButton;
    session.startPoint_      = pointer;
    session.pending_         = true;
    session.cancelRequested_ = false;
    ++session.serial_;
    if (oleDrags(window->sdlWindow())) { // The shell shows it; the event-driven drag has none
        session.image_ = makeDragImage(image, session.data_, window->theme(), window->scale(), session.hotspot_);
    }
    return true;
}

void DragSession::start() {
    if (!std::exchange(pending_, false)) return;
    if (!source_ || !sourceWindow_ || !sourceWindow_->isOpen()) { // Gone since the press moved
        finish({});
        return;
    }
    sourceWindow_->dragStarted(); // Nothing stays pressed: the release goes to the drag

    if (oleDrags(sourceWindow_->sdlWindow())) {
        running_ = true;
        const DropResult result = oleDoDragDrop(*this, data_, rightButton_, image_, hotspot_);
        running_ = false;
        // OLE took the release, which SDL makes up for when the pointer next moves: not a click
        app_.swallowRelease_ = rightButton_ ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
        finish(result);
        return;
    }

    active_     = true;
    ownPayload_ = std::make_unique<DataPayload>(data_);
    keyMods_    = static_cast<SDL_Keymod>(SDL_GetModState() & kDragMods);
    payload_       = ownPayload_.get();
    payloadSource_ = source_;
    allowed_       = data_.allowed;
    payloadRight_  = rightButton_;
    const SDL_Point origin = positionOf(*sourceWindow_);
    moveTo({origin.x + startPoint_.x, origin.y + startPoint_.y});
}

void DragSession::finish(const DropResult& result) {
    Widget* source = std::exchange(source_, nullptr);
    sourceWindow_  = nullptr;
    pending_ = active_ = running_ = false;
    cancelRequested_ = false;
    if (ownPayload_) {
        if (payload_ == ownPayload_.get()) {
            leaveTarget();
            payload_       = nullptr;
            payloadSource_ = nullptr;
        }
        ownPayload_.reset();
    }
    if (image_) SDL_DestroySurface(std::exchange(image_, nullptr));
    data_ = DragData{};
    updateCursor();
    if (source) source->dragFinished(result);
}

void DragSession::cancel() {
    if (running_) {
        cancelRequested_ = true; // DoDragDrop() ends at its next query
    } else if (active_ || pending_) {
        leaveTarget();
        finish({});
    }
}

SDL_Point DragSession::screenPointer(const SDL_Event& event) const {
    if (hasGlobalPointer()) {
        float x = 0, y = 0;
        SDL_GetGlobalMouseState(&x, &y);
        return {toPixel(x), toPixel(y)};
    }
    const bool motion     = event.type == SDL_EVENT_MOUSE_MOTION;
    const SDL_WindowID id = motion ? event.motion.windowID : event.button.windowID;
    Window* window        = app_.findWindow(id);
    const SDL_Point at    = window ? positionOf(*window) : SDL_Point{0, 0};
    const float x         = motion ? event.motion.x : event.button.x;
    const float y         = motion ? event.motion.y : event.button.y;
    return {at.x + toPixel(x), at.y + toPixel(y)};
}

Window* DragSession::windowAt(SDL_Point screen, SDL_Point& local) const {
    // The window that keeps the input of a modal dialog's parent is the
    // dialog: newest windows first, which are also more likely on top
    for (auto it = app_.windows_.rbegin(); it != app_.windows_.rend(); ++it) {
        Window& window = **it;
        if (!window.isOpen()) continue;
        if (SDL_GetWindowFlags(window.sdlWindow()) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) continue;
        const SDL_Point origin = positionOf(window);
        int w = 0, h = 0;
        SDL_GetWindowSize(window.sdlWindow(), &w, &h);
        if (!contains({origin.x, origin.y, w, h}, screen.x, screen.y)) continue;
        local = {screen.x - origin.x, screen.y - origin.y};
        return &window;
    }
    return nullptr;
}

void DragSession::moveTo(SDL_Point screen) {
    SDL_Point local = {0, 0};
    if (Window* window = windowAt(screen, local)) {
        over(*window, local, keyMods_);
    } else {
        leaveTarget(); // Over none of the application's windows: no drop
    }
    updateCursor();
}

bool DragSession::handleEvent(const SDL_Event& event) {
    if (!active_) return false;
    if (!source_ || !sourceWindow_ || !sourceWindow_->isOpen()) {
        cancel(); // What it came from went
        return false;
    }
    const Uint8 dragButton = rightButton_ ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        moveTo(screenPointer(event));
        return true;
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (event.button.button != dragButton) return true;
        moveTo(screenPointer(event));
        DropResult result;
        if (overWindow_) result = drop(*overWindow_, at_, keyMods_);
        finish(result);
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event.button.button != dragButton) cancel(); // The other button, as in Explorer
        return true;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (event.key.down && event.key.key == SDLK_ESCAPE) {
            cancel();
            return true;
        }
        // Ctrl, Shift and Alt change what a drop does
        if (const auto mods = static_cast<SDL_Keymod>(event.key.mod & kDragMods); mods != keyMods_) {
            keyMods_ = mods;
            if (overWindow_) over(*overWindow_, at_, keyMods_);
            updateCursor();
        }
        return true;
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_TEXT_INPUT:
        return true;
    default:
        return false;
    }
}

void DragSession::updateCursor() {
    // The event-driven drag only: OLE shows its own cursors
    const bool no = active_ && feedback_.effect == DropEffect::None;
    if (no == cursorSet_) return;
    if (no && !noCursor_) noCursor_ = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_NOT_ALLOWED);
    if (no && !noCursor_) return;
    if (no) {
        SDL_SetCursor(noCursor_);
    } else if (SDL_GetCursor() == noCursor_) {
        SDL_SetCursor(SDL_GetDefaultCursor());
    }
    cursorSet_ = no;
}

// --- Target ---

DragOver DragSession::info() const {
    DragOver drag;
    drag.at          = at_;
    drag.mods        = mods_;
    drag.rightButton = payloadRight_;
    drag.allowed     = allowed_;
    drag.source      = payloadSource_;
    drag.payload_    = payload_;
    return drag;
}

DropEffect DragSession::enter(Window& window, DragPayload& payload, Widget* source, DropEffect allowed,
                              bool rightButton, SDL_Point at, SDL_Keymod mods) {
    if (payload_ && payload_ != &payload) leave(); // One drag at a time
    payload_       = &payload;
    payloadSource_ = source;
    allowed_       = allowed;
    payloadRight_  = rightButton;
    return over(window, at, mods);
}

DropEffect DragSession::over(Window& window, SDL_Point at, SDL_Keymod mods) {
    if (!payload_) return DropEffect::None;
    if (&window != overWindow_) {
        leaveTarget();
        overWindow_ = &window;
    }
    at_   = at;
    mods_ = static_cast<SDL_Keymod>(mods & kDragMods);

    Widget* target = window.dropTargetAt(at.x, at.y);
    if (target != target_) {
        Widget* left = std::exchange(target_, target);
        holdPart_ = heldPart_ = 0;
        scrollDue_ = scrollLast_ = 0;
        if (left) left->dragLeave();
        if (target_ != target || overWindow_ != &window) return feedback_.effect; // A callback changed things
    }

    DropFeedback feedback;
    fileFallback_ = false;
    if (target_) {
        feedback        = target_->dragOver(info());
        feedback.effect = single(feedback.effect, allowed_);
    } else if (window.takesFileDrops() && allows(allowed_, DropEffect::Copy) && payload_ && payload_->hasFiles()) {
        feedback.effect = DropEffect::Copy; // As SDL's own drop target answers
        fileFallback_   = true;
    }
    feedback_ = std::move(feedback);

    // What reacts to the drag being held here
    const Uint64 now = SDL_GetTicks();
    const Application::DragTimes& times = app_.dragTimes();
    const Uint64 part = target_ ? target_->dragHoldPart(at.x, at.y) : 0;
    if (part != heldPart_) heldPart_ = 0;
    if (part != holdPart_) {
        holdPart_ = part == heldPart_ ? 0 : part;
        holdDue_  = now + times.expandDelay;
    }
    if (scrollPlan().viewer) {
        if (!scrollDue_) {
            scrollDue_  = std::max<Uint64>(now + times.scrollDelay, 1);
            scrollLast_ = 0;
            carryX_ = carryY_ = 0;
        }
    } else {
        scrollDue_ = 0;
    }
    return feedback_.effect;
}

void DragSession::leaveTarget() {
    Widget* left  = std::exchange(target_, nullptr);
    overWindow_   = nullptr;
    fileFallback_ = false;
    feedback_     = DropFeedback{};
    holdPart_ = heldPart_ = 0;
    scrollDue_ = 0;
    if (left) left->dragLeave();
}

void DragSession::leave() {
    leaveTarget();
    payload_       = nullptr;
    payloadSource_ = nullptr;
    simulated_.reset();
}

DropResult DragSession::drop(Window& window, SDL_Point at, SDL_Keymod mods) {
    DropResult result;
    if (!payload_) return result;
    if (&window != overWindow_) over(window, at, mods); // Dropped where it never was: asked there first
    at_   = at;
    mods_ = static_cast<SDL_Keymod>(mods & kDragMods);

    const DropEffect effect = feedback_.effect;
    Widget* target          = std::exchange(target_, nullptr);
    const bool files        = std::exchange(fileFallback_, false);
    holdPart_ = heldPart_ = 0;
    scrollDue_ = 0;
    if (effect == DropEffect::None) {
        if (target) target->dragLeave(); // Refused: it ends as a drag that left
    } else if (target) {
        dropping_ = true;
        result    = target->drop(info(), effect);
        dropping_ = false;
        result.effect = single(result.effect, allowed_);
        if (result.effect != DropEffect::Move) result.movedByTarget = false;
    } else if (files && window.isOpen() && window.onFileDropped) {
        const std::vector<std::string> paths = payload_->files(); // A callback may end the drag's data
        for (const std::string& path : paths) {
            if (!window.isOpen() || !window.onFileDropped) break;
            window.onFileDropped(path, at);
        }
        window.markDirty();
        result.effect = DropEffect::Copy;
    }
    overWindow_ = nullptr;
    feedback_   = DropFeedback{};
    if (payload_ != ownPayload_.get()) { // Its own drag ends with finish()
        payload_       = nullptr;
        payloadSource_ = nullptr;
        simulated_.reset();
    }
    return result;
}

std::string DragSession::label() const {
    std::string text = feedback_.message;
    if (const size_t at = text.find("%1"); at != std::string::npos) text.replace(at, 2, feedback_.insert);
    return text;
}

DropEffect DragSession::simulateEnter(Window& window, DragData data, SDL_Point at, SDL_Keymod mods, bool rightButton) {
    if (payload_) leave();
    // The payload keeps its data
    struct Simulated final : DragPayload {
        explicit Simulated(DragData d) : data(std::move(d)), payload(data) {}
        const std::vector<std::string>& files() override { return payload.files(); }
        bool hasFiles() override { return payload.hasFiles(); }
        std::optional<std::string> format(std::string_view name) override { return payload.format(name); }
        DragData data;
        DataPayload payload;
    };
    auto payload             = std::make_unique<Simulated>(std::move(data));
    const DropEffect allowed = payload->data.allowed;
    Simulated& held          = *payload;
    simulated_               = std::move(payload);
    return enter(window, held, nullptr, allowed, rightButton, at, mods);
}

DropEffect DragSession::simulateOver(Window& window, SDL_Point at, SDL_Keymod mods) {
    return simulated_ && payload_ == simulated_.get() ? over(window, at, mods) : DropEffect::None;
}

void DragSession::simulateLeave() {
    if (simulated_ && payload_ == simulated_.get()) leave();
}

DropResult DragSession::simulateDrop() {
    if (!simulated_ || payload_ != simulated_.get()) return {};
    if (!overWindow_) {
        leave();
        return {};
    }
    return drop(*overWindow_, at_, mods_);
}

// --- Scrolling and expanding ---

DragSession::ScrollPlan DragSession::scrollPlan() const {
    // The innermost scroll viewer around the target that the pointer is near
    // an edge of, and that can still scroll that way
    for (Widget* widget = target_; widget; widget = widget->parent()) {
        auto* viewer = dynamic_cast<ScrollViewer*>(widget);
        if (!viewer || !contains(viewer->bounds, at_.x, at_.y)) continue;
        const SDL_Rect& view = viewer->viewport();
        const float scale    = viewer->scale();
        // How far into the margin, 0 to 1; the header above a list view's rows counts as past the edge
        const auto strength = [&](int at, int start, int length) {
            const int margin = std::min(scaled(kScrollMargin, scale), std::max(length / 3, 1));
            if (at < start + margin) return -std::min(static_cast<float>(start + margin - at) / margin, 1.0f);
            if (at >= start + length - margin) return std::min(static_cast<float>(at - (start + length - margin) + 1) / margin, 1.0f);
            return 0.0f;
        };
        float x = strength(at_.x, view.x, view.w), y = strength(at_.y, view.y, view.h);
        if (x != 0.0f && !viewer->canScroll(x, 0)) x = 0.0f;
        if (y != 0.0f && !viewer->canScroll(0, y)) y = 0.0f;
        if (x == 0.0f && y == 0.0f) continue;
        const auto speed = [scale](float s) {
            if (s == 0.0f) return 0.0f;
            const float fast = (kScrollSlowest + (kScrollFastest - kScrollSlowest) * std::fabs(s)) * scale;
            return s < 0 ? -fast : fast;
        };
        return {viewer, speed(x), speed(y)};
    }
    return {};
}

Uint64 DragSession::nextTick() const {
    if (!overWindow_) return 0;
    Uint64 due = holdPart_ ? std::max<Uint64>(holdDue_, 1) : 0;
    if (scrollDue_ && (!due || scrollDue_ < due)) due = scrollDue_;
    return due;
}

void DragSession::tick(Uint64 now) {
    if (!overWindow_ || !payload_) return;
    bool again = false;
    if (holdPart_ && now >= holdDue_) {
        heldPart_ = std::exchange(holdPart_, 0);
        if (target_) target_->dragHeld(heldPart_);
        again = true;
    }
    if (scrollDue_ && now >= scrollDue_ && overWindow_) {
        const ScrollPlan plan = scrollPlan();
        if (!plan.viewer) {
            scrollDue_ = 0;
        } else {
            const Uint64 elapsed = scrollLast_ ? std::min<Uint64>(now - scrollLast_, 100) : kScrollFrame;
            carryX_ += plan.x * static_cast<float>(elapsed) / 1000.0f;
            carryY_ += plan.y * static_cast<float>(elapsed) / 1000.0f;
            const int dx = static_cast<int>(carryX_), dy = static_cast<int>(carryY_);
            carryX_ -= static_cast<float>(dx);
            carryY_ -= static_cast<float>(dy);
            scrollLast_ = now;
            scrollDue_  = now + kScrollFrame;
            if (dx || dy) again |= plan.viewer->scrollBy(dx, dy);
        }
    }
    // Another row is under the pointer now
    if (again && overWindow_ && payload_) {
        Window& window = *overWindow_;
        window.markDirty();
        over(window, at_, mods_);
        updateCursor();
    }
}

void DragSession::frame(bool now) {
    if (inFrame_) return;
    const Uint64 ticks = SDL_GetTicks();
    if (!now && ticks - lastFrame_ < kFrameInterval) return;
    lastFrame_ = ticks;
    inFrame_   = true;
    app_.runFrame();
    inFrame_ = false;
}

void DragSession::removing(Widget& subtree) {
    if (isInside(target_, subtree)) {
        target_ = nullptr; // Not told: it is on its way out
        feedback_ = DropFeedback{};
        holdPart_ = heldPart_ = 0;
        scrollDue_ = 0;
    }
    if (isInside(payloadSource_, subtree)) payloadSource_ = nullptr;
    if (isInside(source_, subtree)) {
        source_ = nullptr;
        if (active_ || pending_) cancel(); // Nobody to tell
    }
}

void DragSession::windowClosed(Window& window) {
    if (overWindow_ == &window) leaveTarget();
    if (sourceWindow_ == &window) {
        source_       = nullptr;
        sourceWindow_ = nullptr;
        if (active_ || pending_) cancel();
        if (running_) cancelRequested_ = true;
    }
}

} // namespace detail
} // namespace velo
