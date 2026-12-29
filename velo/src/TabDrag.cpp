#include "TabDrag.h"

#include "velo/Application.h"
#include "velo/TabControl.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

namespace velo::detail {

namespace {

SDL_Point positionOf(const Window& window) {
    SDL_Point at = {0, 0};
    SDL_GetWindowPosition(window.sdlWindow(), &at.x, &at.y);
    return at;
}

SDL_Point minus(SDL_Point a, SDL_Point b) { return {a.x - b.x, a.y - b.y}; }

// The tab controls of window's content, in markup order
void collectTabControls(Widget& widget, std::vector<TabControl*>& found) {
    if (auto* tabs = dynamic_cast<TabControl*>(&widget)) found.push_back(tabs);
    for (const auto& child : widget.getChildren()) collectTabControls(*child, found);
}

std::vector<TabControl*> tabControlsOf(Window& window) {
    std::vector<TabControl*> found;
    if (Widget* root = window.document().root.get()) collectTabControls(*root, found);
    return found;
}

TabControl* groupIn(Window& window, const std::string& group) {
    for (TabControl* tabs : tabControlsOf(window)) {
        if (tabs->dragGroup == group) return tabs;
    }
    return nullptr;
}

// Drivers that know where the pointer is on the screen. Without one (SDL's
// dummy and offscreen drivers, in tests), the pointer is where the event says,
// in its window.
bool hasGlobalPointer() {
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver && std::strcmp(driver, "dummy") != 0 && std::strcmp(driver, "offscreen") != 0;
}

// Whether the strip of tabs is in its window's title bar
bool inTitleBar(const TabControl& tabs) {
    const Window* window = tabs.window();
    return window && tabs.tabStrip() && window->titleBarWidget() == tabs.tabStrip();
}

// Where the pointer goes in the window of tabs, as far along the tab at index
// as it was pressed (along), across its middle; fallback if the tab isn't shown
SDL_Point grabIn(const TabControl& tabs, int index, int along, SDL_Point fallback) {
    const SDL_Rect tab = tabs.tabRect(index);
    if (tab.w <= 0 || tab.h <= 0) return fallback;
    const bool vertical = tabs.placement() == TabControl::Placement::Left || tabs.placement() == TabControl::Placement::Right;
    return vertical ? SDL_Point{tab.x + tab.w / 2, tab.y + std::clamp(along, 0, tab.h - 1)}
                    : SDL_Point{tab.x + std::clamp(along, 0, tab.w - 1), tab.y + tab.h / 2};
}

} // namespace

TabDrag::TabDrag(Application& app, TabControl& origin) : app_(app), group_(origin.dragGroup), origin_(&origin) {}

TabDrag::~TabDrag() { restoreHints(); }

bool TabDrag::begin(TabControl& control, SDL_Point pointer) {
    Window* window = control.window();
    TabItem* item  = control.selectedTab();
    if (!window || window->parent() || !item || !control.dragging_) return false;
    if (control.tabCount() == 1 && window->isFullscreen()) return false; // The window can't follow the pointer
    Application& app = window->application();
    if (app.tabDrag_) return false;

    std::unique_ptr<TabDrag> drag(new TabDrag(app, control));
    const SDL_Point screen = {positionOf(*window).x + pointer.x, positionOf(*window).y + pointer.y};
    drag->item_         = item;
    drag->originWindow_ = window;
    drag->originIndex_  = control.dragFrom_;
    drag->input_        = window;
    drag->grabAlong_    = control.grab_;
    const int index     = control.selected_;

    drag->takeHints();

    if (control.tabCount() == 1) {
        // Nothing to tear off from: the window follows the pointer
        control.dragging_ = false;
        control.pressed_  = -1;
        drag->grab_       = grabIn(control, index, drag->grabAlong_, pointer); // Where it was pressed
        (control.vertical() ? drag->grab_.x : drag->grab_.y) = control.pressAcross_;
        drag->startPosition_ = positionOf(*window);
        if (SDL_GetWindowFlags(window->sdlWindow()) & SDL_WINDOW_MAXIMIZED) {
            // Restored first, the pointer as far across the narrower window
            int wide = 0, high = 0;
            SDL_GetWindowSize(window->sdlWindow(), &wide, &high);
            const WindowPlacement restored = window->placement();
            drag->wasMaximized_            = true;
            if (restored.position) drag->startPosition_ = *restored.position;
            SDL_RestoreWindow(window->sdlWindow());
            SDL_SyncWindow(window->sdlWindow());
            int narrow = wide;
            SDL_GetWindowSize(window->sdlWindow(), &narrow, &high);
            if (wide > 0) drag->grab_.x = drag->grab_.x * narrow / wide;
        }
        drag->floating_     = window;
        drag->floatingTabs_ = &control;
        drag->holder_       = &control;
        drag->holderWindow_ = window;
        drag->placeFloating(screen);
    } else {
        Window* made = control.onTabTearOff ? control.onTabTearOff(index, screen) : nullptr;
        TabControl* tabs = made && made != window && drag->isOpen(made) ? groupIn(*made, drag->group_) : nullptr;
        // The handler may have changed the tabs
        if (!tabs || !control.dragging_ || control.selectedTab() != item) {
            control.tearOffRefused_ = true;
            return false; // The hints go back with drag
        }
        control.dragging_ = false;
        control.pressed_  = -1;
        std::unique_ptr<TabItem> torn;
        control.slideTabs([&] { // The others close up
            control.movePage(control.selected_, drag->originIndex_); // Leaves from its place
            torn = control.removeTab(drag->originIndex_);
        });
        tabs->insertTab(std::move(torn));
        tabs->setSelectedIndex(tabs->indexOf(*item));
        drag->floating_     = made;
        drag->floatingTabs_ = tabs;
        drag->holder_       = tabs;
        drag->holderWindow_ = made;
        drag->madeWindow_   = true;

        // The pointer stays over the tab, as far along it as it was; with no
        // strip shown there, as far into the window as it was, or on the title
        // bar that the strip would be in
        made->updateLayout();
        SDL_Point into = pointer;
        if (inTitleBar(*tabs)) {
            const SDL_Rect bar = made->titleBar_->widgetArea();
            into = {std::clamp(pointer.x, bar.x, bar.x + std::max(bar.w - 1, 0)), bar.y + bar.h / 2};
        }
        drag->grab_ = grabIn(*tabs, tabs->indexOf(*item), drag->grabAlong_, into);
        drag->placeFloating(screen);
    }
    app.tabDrag_ = std::move(drag);
    return true;
}

void TabDrag::windowMoved(Window& window, WindowMove what, SDL_Point screen) {
    Application& app = window.application();
    if (!app.tabDrag_ && what == WindowMove::Moving) {
        if (!window.open_ || window.parent() || window.hasDialog()) return;
        for (TabControl* tabs : tabControlsOf(window)) {
            if (tabs->dragGroup.empty() || !tabs->allowTearOff || tabs->tabCount() != 1 || !tabs->selectedTab() ||
                !tabs->isEnabled() || !inTitleBar(*tabs)) {
                continue;
            }
            std::unique_ptr<TabDrag> drag(new TabDrag(app, *tabs));
            drag->floating_ = &window;
            if (!drag->targetAt(screen)) return; // Only a window on the move
            drag->systemMoves_  = true;
            drag->item_         = tabs->selectedTab();
            drag->input_        = &window;
            drag->originWindow_ = &window;
            drag->originIndex_  = tabs->selectedIndex();
            drag->floatingTabs_ = tabs;
            drag->holder_       = tabs;
            drag->holderWindow_ = &window;
            drag->takeHints();
            app.tabDrag_ = std::move(drag);
            break;
        }
    }
    TabDrag* drag = app.tabDrag_.get();
    if (!drag || !drag->systemMoves_ || drag->floating_ != &window || drag->released_) return;
    if (!drag->windowsOpen()) {
        drag->abandon();
        app.tabDrag_.reset();
        return;
    }
    switch (what) {
    case WindowMove::Moving:
        drag->move(screen);
        break;
    case WindowMove::Tick:
        app.runFrame(); // The event loop waits for the end of the move: the windows go on from here
        break;
    case WindowMove::Cancelled:
        drag->cancel();
        app.tabDrag_.reset();
        break;
    case WindowMove::Released:
        // The callbacks may close the window, which is still being told of the
        // move here: from the event loop
        drag->released_ = true;
        app.post([&app, drag, screen] {
            if (app.tabDrag_.get() != drag) return;
            if (drag->windowsOpen()) {
                drag->finish(screen);
            } else {
                drag->abandon();
            }
            app.tabDrag_.reset();
        });
        break;
    }
}

void TabDrag::takeHints() {
    // Windows shown and raised from now on don't take the focus, and the mouse, from input_
    hintsSet_     = true;
    hadShowHint_  = SDL_GetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN) != nullptr;
    hadRaiseHint_ = SDL_GetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_RAISED) != nullptr;
    if (hadShowHint_) showHint_ = SDL_GetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN);
    if (hadRaiseHint_) raiseHint_ = SDL_GetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_RAISED);
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_RAISED, "0");
}

bool TabDrag::windowsOpen() const {
    return isOpen(input_) && isOpen(holderWindow_) && isOpen(originWindow_) && isOpen(floating_);
}

bool TabDrag::handleEvent(const SDL_Event& event) {
    if (systemMoves_) return false; // It has the mouse
    if (!windowsOpen()) {
        abandon(); // A window it needs went
        return false;
    }
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const SDL_Point screen = screenPointer(event);
        if (!(event.motion.state & SDL_BUTTON_LMASK)) {
            finish(screen); // The release went elsewhere
            return false;
        }
        move(screen);
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.button != SDL_BUTTON_LEFT) return true;
        finish(screenPointer(event));
        return false; // Its window takes the release too: nothing there stays pressed
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
        return true;
    case SDL_EVENT_KEY_DOWN:
        if (event.key.key == SDLK_ESCAPE) cancel();
        return true;
    default:
        return false;
    }
}

SDL_Point TabDrag::screenPointer(const SDL_Event& event) const {
    if (hasGlobalPointer()) {
        float x = 0, y = 0;
        SDL_GetGlobalMouseState(&x, &y);
        return {toPixel(x), toPixel(y)};
    }
    const bool motion   = event.type == SDL_EVENT_MOUSE_MOTION;
    const SDL_WindowID id = motion ? event.motion.windowID : event.button.windowID;
    Window* window      = app_.findWindow(id);
    const SDL_Point at  = window ? positionOf(*window) : SDL_Point{0, 0};
    const float x       = motion ? event.motion.x : event.button.x;
    const float y       = motion ? event.motion.y : event.button.y;
    return {at.x + toPixel(x), at.y + toPixel(y)};
}

void TabDrag::move(SDL_Point screen) {
    if (attached_) {
        if (stillOver(*holder_, screen)) {
            dragIn(*holder_, screen);
            return;
        }
        detach(screen);
        return;
    }
    if (TabControl* target = targetAt(screen)) {
        attach(*target, screen);
        return;
    }
    placeFloating(screen);
}

void TabDrag::attach(TabControl& target, SDL_Point screen) {
    holder_->dragging_ = false;
    holder_->pressed_  = -1;
    std::unique_ptr<TabItem> tab = holder_->removeTab(holder_->indexOf(*item_));
    showFloating(false);

    entered_ = dropArea(target);
    target.insertTab(std::move(tab));
    target.setSelectedIndex(target.indexOf(*item_));
    Window* window = target.window();
    window->updateLayout(); // Its header measured for the drag
    if (systemMoves_) grabAlong_ = item_->size_ / 2; // It wasn't pressed: the pointer goes to its middle
    target.pressed_ = target.selected_;
    target.grab_    = std::clamp(grabAlong_, 0, std::max(item_->size_ - 1, 0));
    target.beginDrag();
    holder_       = &target;
    holderWindow_ = window;
    attached_     = true;
    dragIn(target, screen);
    SDL_RaiseWindow(window->sdlWindow()); // Without taking the focus
}

void TabDrag::detach(SDL_Point screen) {
    holder_->dragging_ = false;
    holder_->pressed_  = -1;
    std::unique_ptr<TabItem> tab;
    holder_->slideTabs([&] { tab = holder_->removeTab(holder_->indexOf(*item_)); }); // The others close up
    floatingTabs_->insertTab(std::move(tab));
    floatingTabs_->setSelectedIndex(floatingTabs_->indexOf(*item_));
    holder_       = floatingTabs_;
    holderWindow_ = floating_;
    attached_     = false;
    entered_      = {0, 0, 0, 0};
    showFloating(true);
    placeFloating(screen);
    if (!madeWindow_) SDL_RaiseWindow(floating_->sdlWindow()); // Over the window it left, raised as the tab went in
}

void TabDrag::dragIn(TabControl& control, SDL_Point screen) {
    const SDL_Point local = minus(screen, positionOf(*holderWindow_));
    control.dragTo(control.along(local.x, local.y));
    control.invalidate(false);
}

void TabDrag::finish(SDL_Point screen) {
    move(screen);
    TabControl* holder = holder_;
    Window* window     = holderWindow_;
    const int at       = holder->indexOf(*item_);
    if (attached_) {
        holder->settleDrag(at);
        holder->scrollToTab(at);
        holder->invalidate(false);
    }
    // A window made for the tab that it left goes; the application is told by its onClosed
    Window* made = madeWindow_ && holder != floatingTabs_ ? floating_ : nullptr;
    Window* followed = madeWindow_ ? nullptr : floating_; // The window that followed the pointer, its own
    TabControl* origin = origin_;
    Window* originWindow = originWindow_;
    const int from       = originIndex_;
    end();
    SDL_RaiseWindow(window->sdlWindow()); // Active now
    if (made && isOpen(made)) made->close();

    if (holder != origin) {
        if (isOpen(originWindow) && origin->onTabMovedOut) origin->onTabMovedOut(from);
        if (isOpen(window) && holder->onTabMovedIn) holder->onTabMovedIn(at);
    } else if (at != from && holder->onTabMoved) {
        holder->onTabMoved(from, at);
    }
    // A window whose only tab moved shows again, unless it was closed
    if (followed && isOpen(followed)) SDL_SetWindowOpacity(followed->sdlWindow(), 1.0f);
}

void TabDrag::cancel() {
    TabControl& holder = *holder_;
    if (&holder == origin_) {
        if (holder.dragging_) holder.settleDrag(originIndex_);
        holder.invalidate(false);
    } else {
        holder.dragging_ = false;
        holder.pressed_  = -1;
        std::unique_ptr<TabItem> tab;
        holder.slideTabs([&] { tab = holder.removeTab(holder.indexOf(*item_)); });
        origin_->slideTabs([&] { origin_->insertTab(std::move(tab), originIndex_); }); // The others make room
        item_->slide_ = 0.0f; // Itself, it is there at once
    }
    origin_->setSelectedIndex(originIndex_);
    origin_->scrollToTab(originIndex_);
    Window* made = madeWindow_ ? floating_ : nullptr;
    if (!madeWindow_) {
        showFloating(true);
        if (!systemMoves_) floating_->setPosition(startPosition_); // Else the system puts it back
        if (wasMaximized_) SDL_MaximizeWindow(floating_->sdlWindow());
    }
    end();
    SDL_RaiseWindow(originWindow_->sdlWindow());
    if (made && isOpen(made)) made->close();
}

void TabDrag::abandon() {
    if (done_) return;
    if (attached_ && isOpen(holderWindow_)) {
        holder_->dragging_ = false;
        holder_->pressed_  = -1;
        holder_->invalidate(false);
    }
    if (isOpen(floating_)) showFloating(true);
    end();
}

void TabDrag::showFloating(bool show) {
    if (!isOpen(floating_)) return;
    SDL_Window* window = floating_->sdlWindow();
    if (floating_ == input_) {
        // Hidden, it could lose the mouse: see-through instead
        SDL_SetWindowOpacity(window, show ? 1.0f : 0.0f);
    } else if (show) {
        SDL_ShowWindow(window);
    } else {
        SDL_HideWindow(window);
    }
}

void TabDrag::placeFloating(SDL_Point screen) {
    if (!systemMoves_ && isOpen(floating_)) floating_->setPosition(minus(screen, grab_));
}

void TabDrag::restoreHints() {
    if (!std::exchange(hintsSet_, false)) return;
    if (hadShowHint_) {
        SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, showHint_.c_str());
    } else {
        SDL_ResetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN);
    }
    if (hadRaiseHint_) {
        SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_RAISED, raiseHint_.c_str());
    } else {
        SDL_ResetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_RAISED);
    }
}

void TabDrag::end() {
    restoreHints();
    done_ = true;
}

SDL_Rect TabDrag::dropArea(const TabControl& control) {
    // In the title bar a strip is only as long as its tabs: what is close to
    // them takes a tab too, as does the title in place of a lone tab
    const bool lone = !control.isStripShown() && control.stripVisibility() == TabControl::StripVisibility::Multiple;
    if (inTitleBar(control) && control.tabStrip()->isVisible() && (control.isStripShown() || lone)) {
        const TitleBar& bar = *control.window()->titleBar_;
        const SDL_Rect room = bar.widgetArea();
        SDL_Rect area       = bar.headArea();
        area.w              = std::min(area.x + area.w + control.px(TabControl::kTearOffDistance), room.x + room.w) - area.x;
        return area;
    }
    return control.stripRect(); // Empty while it is hidden
}

bool TabDrag::stillOver(const TabControl& control, SDL_Point screen) const {
    SDL_Rect strip = dropArea(control);
    if (strip.w <= 0 || strip.h <= 0) return false;
    // The title it went in on may be longer than the tabs that came for it
    if (inTitleBar(control) && entered_.w > strip.w) strip.w = entered_.w;
    const SDL_Point local = minus(screen, positionOf(*holderWindow_));
    const int distance    = control.px(TabControl::kTearOffDistance);
    const SDL_Rect near   = {strip.x - distance, strip.y - distance, strip.w + distance * 2, strip.h + distance * 2};
    return contains(near, local.x, local.y);
}

TabControl* TabDrag::targetAt(SDL_Point screen) const {
    // Newest windows first: more likely on top
    for (auto it = app_.windows_.rbegin(); it != app_.windows_.rend(); ++it) {
        Window& window = **it;
        if (!window.open_ || window.parent() || &window == floating_ || window.hasDialog()) continue;
        if (SDL_GetWindowFlags(window.sdlWindow()) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) continue;
        const SDL_Point local = minus(screen, positionOf(window));
        int w = 0, h = 0;
        SDL_GetWindowSize(window.sdlWindow(), &w, &h);
        if (local.x < 0 || local.y < 0 || local.x >= w || local.y >= h) continue;
        for (TabControl* tabs : tabControlsOf(window)) {
            if (tabs->dragGroup != group_ || !tabs->isVisible() || !tabs->isEnabled()) continue;
            if (!contains(dropArea(*tabs), local.x, local.y)) continue;
            if (!isCoveredAt(window.sdlWindow(), screen, floating_ ? floating_->sdlWindow() : nullptr)) return tabs;
        }
    }
    return nullptr;
}

bool TabDrag::isOpen(const Window* window) const {
    return window && std::any_of(app_.windows_.begin(), app_.windows_.end(), [window](const auto& w) {
               return w.get() == window && w->open_;
           });
}

} // namespace velo::detail
