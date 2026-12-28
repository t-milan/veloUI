#include "velo/Window.h"

#include "DragSession.h"
#include "OleDragDrop.h"
#include "PlatformChrome.h"
#include "TabDrag.h"
#include "ToolTip.h"
#include "velo/Application.h"
#include "velo/Icon.h"
#include "velo/ScrollViewer.h"
#include "velo/TabControl.h"
#include "velo/Widgets.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace velo {

namespace {

// A mouse position outside the window, which clears the hover state of widgets
SDL_Event pointerOutside(SDL_WindowID windowID) {
    SDL_Event outside{};
    outside.type            = SDL_EVENT_MOUSE_MOTION;
    outside.motion.windowID = windowID;
    outside.motion.x        = -1.0f;
    outside.motion.y        = -1.0f;
    return outside;
}

// Drivers that know where the pointer is; without one (SDL's dummy and
// offscreen drivers, in tests), it is where the last event said, as for drags
bool hasGlobalPointer() {
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver && std::strcmp(driver, "dummy") != 0 && std::strcmp(driver, "offscreen") != 0;
}

bool onWayland() {
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver && std::strcmp(driver, "wayland") == 0;
}

// Where Wayland's compositor puts a popup of window asked for at rect: moved to
// stay on the screen. It is never drawn, so it doesn't show.
bool probePopup(SDL_Window* window, SDL_Rect& rect) {
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, window);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_TOOLTIP_BOOLEAN, true); // Takes no input
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_CONSTRAIN_POPUP_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN, true);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, rect.x);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, rect.y);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, rect.w);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, rect.h);
    SDL_Window* popup = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    if (!popup) return false;
    const bool placed = SDL_ShowWindow(popup) && SDL_GetWindowPosition(popup, &rect.x, &rect.y);
    SDL_DestroyWindow(popup);
    return placed;
}

// The part of the screen popups may cover, in window coordinates, on Wayland:
// it doesn't tell where the window is, but moves popups to stay on the screen.
// One asked for beyond the window's top left corner and one beyond its bottom
// right corner tell where the screen ends there, or that there is ample room.
// They are smaller than the screen, which they must fit on beside its panels.
// Takes about 5 ms.
bool probePopupArea(SDL_Window* window, SDL_Point screen, SDL_Rect& area) {
    int w = 0, h = 0;
    if (!SDL_GetWindowSize(window, &w, &h)) return false;
    const SDL_Point size = {screen.x * 3 / 4, screen.y * 3 / 4};
    SDL_Rect before = {-size.x, -size.y, size.x, size.y}, after = {w, h, size.x, size.y};
    if (size.x <= 0 || size.y <= 0 || !probePopup(window, before) || !probePopup(window, after)) return false;
    area = {before.x, before.y, after.x + after.w - before.x, after.y + after.h - before.y};
    return area.w > 0 && area.h > 0;
}

bool isTabStop(const Widget& widget) {
    return widget.acceptsFocus() && widget.tabStop && widget.inTabOrder() && widget.bounds.w > 0 &&
           widget.bounds.h > 0 && widget.isEnabled() && widget.isVisible();
}

struct TabGroupState {
    const void* scope;
    int kind;
    std::string_view name;
    bool hasEnabledChecked   = false;
    Widget* firstEnabledStop = nullptr;
};

struct TabCandidate {
    Widget* widget;
    int groupIndex; // -1 if ungrouped or focused
    bool checked;
};

void collectTabCandidates(Widget& widget, const Widget* focus, bool ancestorEnabled, bool ancestorVisible,
                          std::vector<TabGroupState>& groups, std::vector<TabCandidate>& candidates) {
    const bool enabled = ancestorEnabled && widget.isEnabled();
    const bool visible = ancestorVisible && widget.isVisible();
    const Widget::TabGroup tg = widget.tabGroup();
    int groupIndex            = -1;
    if (tg.scope) {
        const std::string_view name = tg.name ? std::string_view(*tg.name) : std::string_view{};
        for (size_t i = 0; i < groups.size(); ++i) {
            if (groups[i].scope == tg.scope && groups[i].kind == tg.kind && groups[i].name == name) {
                groupIndex = static_cast<int>(i);
                break;
            }
        }
        if (groupIndex < 0) {
            groupIndex = static_cast<int>(groups.size());
            groups.push_back({tg.scope, tg.kind, name});
        }
        if (enabled) {
            if (tg.checked) groups[groupIndex].hasEnabledChecked = true;
            if (!groups[groupIndex].firstEnabledStop && widget.tabStop) {
                groups[groupIndex].firstEnabledStop = &widget;
            }
        }
    }

    if (&widget == focus) {
        candidates.push_back({&widget, -1, true});
    } else if (enabled && visible && widget.acceptsFocus() && widget.tabStop && widget.bounds.w > 0 &&
               widget.bounds.h > 0) {
        if (groupIndex >= 0) {
            candidates.push_back({&widget, groupIndex, tg.checked});
        } else if (widget.inTabOrder()) {
            candidates.push_back({&widget, -1, true});
        }
    }
    for (const auto& child : widget.getChildren()) {
        // Hidden tab pages have no size, but a widget with a width and height of its own keeps it there
        collectTabCandidates(*child, focus, enabled, visible && widget.showsChild(*child), groups, candidates);
    }
}

// Tab stops in markup order, plus the focused widget even if it isn't one, so
// Tab moves on from where the focus is. Single O(W) pass with zero dynamic_cast.
void collectTabStops(Widget& widget, const Widget* focus, std::vector<Widget*>& stops) {
    std::vector<TabGroupState> groups;
    std::vector<TabCandidate> candidates;
    collectTabCandidates(widget, focus, true, true, groups, candidates);
    for (const TabCandidate& c : candidates) {
        if (c.groupIndex < 0 || c.checked) {
            stops.push_back(c.widget);
        } else {
            const TabGroupState& g = groups[c.groupIndex];
            if (!g.hasEnabledChecked && g.firstEnabledStop == c.widget) stops.push_back(c.widget);
        }
    }
}

// The innermost widget at x, y that accepts focus, through the children on
// top (Widget::topChildAt()); none inside a disabled or hidden one
Widget* focusableAt(Widget& widget, int x, int y) {
    if (!contains(widget.bounds, x, y) || !widget.isEnabled() || !widget.isVisible()) return nullptr; // Children stay inside
    if (Widget* top = widget.topChildAt(x, y)) {
        if (Widget* hit = focusableAt(*top, x, y)) return hit;
    }
    return widget.acceptsFocus() && widget.takesFocusAt(x, y) ? &widget : nullptr;
}

// The outermost widget that hides widget (a tab control with widget on a page
// that isn't shown); null if nothing does. Runs after every input event, so it
// asks showsChild() rather than looking for tab controls with dynamic_cast.
Widget* hiddenBy(Widget& widget) {
    Widget* hiding = nullptr;
    for (Widget *child = &widget, *parent = widget.parent(); parent; child = parent, parent = parent->parent()) {
        if (!parent->showsChild(*child)) hiding = parent;
    }
    return hiding;
}

// The innermost widget at x, y through the children on top
// (Widget::topChildAt()), inside the clips of the widgets around it; null if
// x, y is outside widget. Hidden tab pages and widgets have no size.
Widget* widgetAt(Widget& widget, int x, int y) {
    if (!contains(widget.bounds, x, y) || !widget.isVisible()) return nullptr; // Children stay inside
    if (Widget* top = widget.topChildAt(x, y)) return widgetAt(*top, x, y);
    return &widget;
}

[[noreturn]] void failSystemChrome() {
    throw std::logic_error("A window with system chrome can't have title bar widgets");
}

Uint32 buttonMask(Uint8 button) { return button >= 1 && button <= 32 ? SDL_BUTTON_MASK(button) : 0; }

// The first enabled, shown scroll viewer in markup order
ScrollViewer* firstScrollViewer(Widget& widget) {
    if (!widget.isEnabled() || !widget.isVisible()) return nullptr;
    if (auto* viewer = dynamic_cast<ScrollViewer*>(&widget)) return viewer;
    for (const auto& child : widget.getChildren()) {
        if (ScrollViewer* found = firstScrollViewer(*child)) return found;
    }
    return nullptr;
}

// The first enabled, shown button marked as cancel button (or else default button), in markup order
Button* findButton(Widget& widget, bool cancel) {
    if (!widget.isEnabled() || !widget.isVisible()) return nullptr;
    if (auto* button = dynamic_cast<Button*>(&widget)) {
        if (cancel ? button->isCancel() : button->isDefault()) return button;
    }
    for (const auto& child : widget.getChildren()) {
        if (Button* found = findButton(*child, cancel)) return found;
    }
    return nullptr;
}

} // namespace

Window::Window(Application& app, UIDocument document, Window* parent, const WindowPlacement* placement)
    : app_(app), parent_(parent), doc_(std::move(document)), toolTip_(std::make_unique<detail::ToolTip>()) {
    ctx_.theme = app_.theme_;

    // Widget setters report their changes here, through Widget::invalidate()
    if (doc_.root) doc_.root->host_ = this;
    if (doc_.menu) doc_.menu->host_ = this;

    const bool customChrome = doc_.customChrome;
    if (!customChrome && (doc_.titleBarWidget || doc_.titleBarAfterWidget || doc_.titleBarEndWidget)) failSystemChrome();
    const bool dialog       = parent_ != nullptr;

    // The scale where the window will open: on its parent's display, the
    // display at its placed position, or centered on the primary display.
    // Checked again once the window exists.
    const WindowPlacement place = placement ? *placement : WindowPlacement{};
    float displayScale          = 0.0f;
    if (dialog) {
        displayScale = SDL_GetWindowDisplayScale(parent_->window_);
    } else {
        const SDL_DisplayID display = place.position ? SDL_GetDisplayForPoint(&*place.position) : 0;
        displayScale = SDL_GetDisplayContentScale(display ? display : SDL_GetPrimaryDisplay());
    }
    if (displayScale <= 0.0f) displayScale = 1.0f;
    zoom_ = wantedZoom();
    useScale(displayScale * app_.scaleFactor_ * static_cast<float>(zoom_));

    // The title bar's icon is drawn for the scale; the system's icons follow
    // once the window exists. Dialogs have none: they belong to their
    // parent's taskbar button.
    if (customChrome) {
        createTitleBar();
        updateTitleBarIcon();
    }

    // The document keeps its declared size; custom chrome and a menu bar add their
    // height above it. width/height="auto" take the content's own size, but never
    // narrower than the title bar and the menu bar need. With a width, an auto
    // height fits text wrapped to that width.
    int width = 0, height = 0;
    const auto findSize = [&] {
        const int chromeHeight = (customChrome ? scaled(TitleBar::kHeight, scale_) : 0) +
                                 (showsMenu() ? scaled(MenuBar::kHeight, scale_) : 0);
        width                  = scaled(doc_.width, scale_);
        height                 = scaled(doc_.height, scale_);
        if (place.size) { // The whole window
            width  = scaled(place.size->x, scale_);
            height = std::max(scaled(place.size->y, scale_), 1);
        } else if (width <= 0 || height <= 0) {
            const SDL_Point space   = {width > 0 ? width : kUnbounded, height > 0 ? height : kUnbounded};
            const SDL_Point content = doc_.root ? doc_.root->measure(layoutCtx_, space) : SDL_Point{0, 0};
            if (width <= 0) {
                width = content.x;
                if (titleBar_) width = std::max(width, titleBar_->minimumWidth(layoutCtx_));
                if (doc_.menu) width = std::max(width, doc_.menu->measure(layoutCtx_).x);
            }
            if (height <= 0) height = content.y;
        }
        width = std::max(width, 1);
        if (!place.size) height += chromeHeight;
    };
    findSize();

    // Zoomed in, a window may not fit the display it would at 1: one that can
    // be resized opens smaller, another at less zoom
    SDL_Rect usable{};
    const SDL_DisplayID on = dialog           ? SDL_GetDisplayForWindow(parent_->window_)
                             : place.position ? SDL_GetDisplayForPoint(&*place.position)
                                              : SDL_GetPrimaryDisplay();
    if (zoom_ > 1 && !place.size && on && SDL_GetDisplayUsableBounds(on, &usable) && usable.w > 0 && usable.h > 0) {
        if (doc_.resizable) {
            width  = std::min(width, usable.w);
            height = std::min(height, usable.h);
        }
        // Again, as a text may wrap otherwise at another zoom
        for (int tries = 0; tries < 4 && zoom_ > 1 && (width > usable.w || height > usable.h); ++tries) {
            const double fits = std::min(static_cast<double>(usable.w) / width, static_cast<double>(usable.h) / height);
            zoomMost_         = std::max(std::floor(zoom_ * fits * 100) / 100, 1.0);
            zoom_             = zoomMost_;
            useScale(displayScale * app_.scaleFactor_ * static_cast<float>(zoom_));
            if (customChrome) updateTitleBarIcon();
            findSize();
        }
    }

    // Created hidden and shown after the renderer exists, so renderer creation
    // never shows as an empty window
    SDL_WindowFlags flags = SDL_WINDOW_HIDDEN;
    if (doc_.resizable) flags |= SDL_WINDOW_RESIZABLE;
    if (doc_.alwaysOnTop && !dialog) {
        flags |= SDL_WINDOW_ALWAYS_ON_TOP;
        alwaysOnTop_ = true;
    }
    if (customChrome) {
        detail::prepareBorderlessWindow();
        flags |= SDL_WINDOW_BORDERLESS;
    }

    int x = SDL_WINDOWPOS_CENTERED, y = SDL_WINDOWPOS_CENTERED;
    if (place.position) {
        x = place.position->x;
        y = place.position->y;
    } else if (dialog) {
        int parentX, parentY, parentW, parentH;
        SDL_GetWindowPosition(parent_->window_, &parentX, &parentY);
        SDL_GetWindowSize(parent_->window_, &parentW, &parentH);
        x = parentX + (parentW - width) / 2;
        y = parentY + (parentH - height) / 2;
    }

    auto create = [&](bool modal) {
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, doc_.title.c_str());
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, x);
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, y);
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, width);
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, height);
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, flags);
        if (dialog) {
            SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, parent_->window_);
            SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_MODAL_BOOLEAN, modal);
        }
        SDL_Window* window = SDL_CreateWindowWithProperties(props);
        SDL_DestroyProperties(props);
        return window;
    };
    // The system's modality (the parent is disabled) is a bonus: VeloUI blocks
    // input to a window with an open dialog itself, also where SDL can't
    window_ = create(true);
    if (!window_ && dialog) window_ = create(false);
    if (!window_) throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    updateSystemIcon();
    dropTarget_    = detail::oleRegisterDropTarget(*this, window_, *app_.drag_);
    restoredScale_ = scale_;
    trackRestored(); // Where a maximized window restores to

    if (!createRenderer()) {
        std::string error = SDL_GetError();
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        throw std::runtime_error("SDL_CreateRenderer failed: " + error);
    }

    detail::setDarkFrame(window_, ctx_.theme.isDark);
    if (!parent_) detail::keepOrderOnHover(window_); // For while it is always on top
    if (titleBar_) {
        detail::styleBorderlessWindow(window_);
        SDL_SetWindowHitTest(window_, &Window::hitTest, this);
        if (doc_.resizable) detail::installBorderlessMaximizeFix(window_);
        // Dragged by the title bar, a window can go into another's tabs
        if (!parent_) {
            detail::watchWindowMoves(window_, [](void* data, detail::WindowMove what, SDL_Point screen) {
                detail::TabDrag::windowMoved(*static_cast<Window*>(data), what, screen);
            }, this);
        }
    }
    if (doc_.menu && createPopup()) doc_.menu->dropdownInWindow = false;
    updatePopupArea();

    // The display's scale can differ from the guess, e.g. for a dialog of a
    // window that straddles two monitors
    if (!updateScale(true)) updateMinimumSize();
    relayout();
    if (dialog) setFocus(nextTabStop(false)); // Needs the layout: empty widgets are no tab stops
    if (place.maximized && doc_.resizable && !dialog) {
        // SDL maximizes a hidden window as it shows it; it is laid out for
        // that size before its first frame
        SDL_MaximizeWindow(window_);
        SDL_ShowWindow(window_);
        SDL_SyncWindow(window_);
        maximized_ = (SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) != 0;
        if (titleBar_) titleBar_->setMaximized(maximized_);
        relayout();
        renderFrame();
    } else {
        // Paint the first frame before showing so the window never flashes blank
        renderFrame();
        SDL_ShowWindow(window_);
    }
    dirty_      = false;
    popupDirty_ = false;
}

Window::~Window() {
    app_.releaseFonts(this);
    // The trees go now: their ticking widgets needn't tell the window
    for (Widget* widget : ticking_) widget->ticking_ = false;
    ticking_.clear();

    // Widgets hold textures of this window's renderers: destroy them first
    titleBar_.reset();
    doc_.menu.reset();
    doc_.root.reset();
    doc_.idRegistry.clear();
    toolTip_->releaseTextures();
    for (SubmenuPopup& popup : submenuPopups_) {
        SDL_DestroyRenderer(popup.renderer);
        SDL_DestroyWindow(popup.window);
    }
    if (popupRenderer_) SDL_DestroyRenderer(popupRenderer_);
    if (popup_) SDL_DestroyWindow(popup_);
    detail::oleRevokeDropTarget(dropTarget_);
    textEngine_.reset(nullptr);
    ctx_.textEngine = nullptr;
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
}

bool Window::createRenderer() {
    // The software renderer unless the markup asks for the GPU: it opens the window
    // at once, where a GPU renderer takes ~155 ms and ~35 MB. Hardware has vsync and
    // falls back to software. SDL_RENDER_DRIVER, if set, overrides the choice.
    if (SDL_GetHint(SDL_HINT_RENDER_DRIVER) || doc_.renderer == RenderBackend::Hardware) {
        renderer_ = Application::createGpuRenderer(window_);
        if (renderer_) SDL_SetRenderVSync(renderer_, 1);
    }
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, SDL_SOFTWARE_RENDERER);
    ctx_.renderer      = renderer_;
    ctx_.rendererProps = renderer_ ? SDL_GetRendererProperties(renderer_) : 0;
    if (!renderer_) {
        textEngine_.reset(nullptr);
        ctx_.textEngine = nullptr;
        return false;
    }
    textEngine_.reset(renderer_);
    ctx_.textEngine = textEngine_.engine() ? &textEngine_ : nullptr;
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    rendererCreated_ = SDL_GetTicksNS();
    return true;
}

void Window::replaceRenderer(const SDL_Event& event) {
    // A popup's renderer is always software, which SDL never resets
    if (event.render.windowID != SDL_GetWindowID(window_)) return;
    // Queued before the renderer was replaced, e.g. a second reset: the new one is fine
    if (event.render.timestamp < rendererCreated_) return;
    // A reset GPU device keeps the renderer but loses every texture; a lost one
    // can't draw at all. Either way a new renderer: the widgets' textures (text,
    // shapes, images, the title bar's icon) see it isn't the one they were made
    // for, and are made again as the next frame draws them.
    textEngine_.reset(nullptr);
    ctx_.textEngine = nullptr;
    SDL_DestroyRenderer(renderer_);
    renderer_ = nullptr;
    if (!createRenderer()) SDL_ClearError(); // renderFrame() tries again
    dirty_ = true;
}

void Window::createTitleBar() {
    // Dialogs can't be minimized on their own; fixed-size windows can't be maximized
    titleBar_        = std::make_unique<TitleBar>(doc_.title, parent_ == nullptr, doc_.resizable);
    titleBar_->host_ = this;
    titleBar_->setWidget(std::move(doc_.titleBarWidget));
    titleBar_->setAfterWidget(std::move(doc_.titleBarAfterWidget));
    titleBar_->setEndWidget(std::move(doc_.titleBarEndWidget));
    titleBar_->onMinimize       = [this]() { SDL_MinimizeWindow(window_); };
    titleBar_->onToggleMaximize = [this]() {
        if (SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) {
            SDL_RestoreWindow(window_);
        } else {
            SDL_MaximizeWindow(window_);
        }
    };
    titleBar_->onClose = [this]() { requestClose(); };
}

double Window::zoomWithin(double most) const { return std::min(app_.zoom_, most); }

void Window::setFollowsZoom(bool follows) {
    if (follows == followsZoom_) return;
    followsZoom_ = follows;
    if (follows && open_) updateScale(true);
}

void Window::useScale(float scale) {
    Application::Fonts* fonts = &app_.fontsFor(scale, this);
    layoutCtx_.zoom           = zoom_;
    ctx_.zoom                 = zoom_;
    scale_                    = scale;
    layoutCtx_.scale          = scale;
    layoutCtx_.font           = fonts->font;
    layoutCtx_.captionFont    = fonts->captionFont;
    ctx_.scale                = scale;
    ctx_.font                 = fonts->font;
    ctx_.captionFont          = fonts->captionFont;
    Application* app          = &app_;
    layoutCtx_.styleFonts     = [app, fonts](TextStyle style) { return app->styleFont(*fonts, style); };
    ctx_.styleFonts           = layoutCtx_.styleFonts;
    layoutCtx_.italicFonts    = [app, fonts](TextStyle style) { return app->italicFont(*fonts, style); };
    ctx_.italicFonts          = layoutCtx_.italicFonts;
}

bool Window::updateScale(bool resizeWindow) {
    const float display = SDL_GetWindowDisplayScale(window_);
    const double zoom   = wantedZoom();
    const float scale   = (display > 0.0f ? display : 1.0f) * app_.scaleFactor_ * static_cast<float>(zoom);
    if (scale == scale_) return false;
    float ratio = scale / scale_;
    if (doc_.resizable && !parent_) { // Keeps its size at another zoom, also the one it restores to
        const double zoomed = zoom / zoom_;
        ratio               = static_cast<float>(ratio / zoomed);
        restoredScale_      = static_cast<float>(restoredScale_ * zoomed);
    }
    zoom_ = zoom;
    useScale(scale);

    // SDL keeps the window's size in pixels when it moves to another display:
    // grow or shrink it with the UI, unless it fills the screen. The size is
    // read first, as a larger minimum size grows the window at once.
    int w, h;
    SDL_GetWindowSize(window_, &w, &h);
    if (titleBar_) titleBar_->measure(layoutCtx_); // The minimum follows its sizes; laid out below
    updateMinimumSize(); // Before resizing: the old one could keep the window from shrinking
    const SDL_WindowFlags flags = SDL_GetWindowFlags(window_);
    if (resizeWindow && !(flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN))) {
        SDL_SetWindowSize(window_, std::max(static_cast<int>(SDL_lroundf(w * ratio)), 1),
                          std::max(static_cast<int>(SDL_lroundf(h * ratio)), 1));
    }
    updateIcon();
    if (focus_) focus_->closePopup(); // Its placement was for the old sizes
    if (doc_.menu) doc_.menu->close();
    closeContextMenu();
    hideToolTip(false);
    markDirty();
    relayout(); // Again with SDL_EVENT_WINDOW_RESIZED, where resizing takes a while
    if (const auto callback = onScaleChanged) callback(); // A copy: it may set another
    return true;
}

void Window::updateMinimumSize() {
    if (!titleBar_ || !doc_.resizable) return;
    const int chromeHeight = scaled(TitleBar::kHeight, scale_) + (doc_.menu ? scaled(MenuBar::kHeight, scale_) : 0);
    leastWidth_ = titleBar_->leastWidth(); // First: growing the window lays it out
    SDL_SetWindowMinimumSize(window_, std::max(scaled(TitleBar::kButtonWidth * 3 + 120, scale_), leastWidth_),
                             chromeHeight + scaled(60, scale_));
}

SDL_Surface* Window::renderIcon(int size) const {
    SDL_Surface* icon = doc_.icon.render(size);
    return icon ? icon : createDefaultIcon(size, ctx_.theme.accentNormal);
}

void Window::updateTitleBarIcon() {
    if (titleBar_ && !parent_) titleBar_->setIcon(renderIcon(scaled(TitleBar::kIconSize, scale_)));
}

void Window::updateSystemIcon() {
    if (parent_ || !window_) return;
    // At the sizes the system shows them, for the display (VELO_SCALE aside):
    // Windows' small and big icons are 16 and 32 px at 100%
    const float display = SDL_GetWindowDisplayScale(window_);
    const float scale   = display > 0.0f ? display : 1.0f;
    SDL_Surface* small  = renderIcon(scaled(16, scale));
    SDL_Surface* big    = renderIcon(scaled(32, scale));
    detail::setWindowIcon(window_, small, big);
    SDL_DestroySurface(small);
    SDL_DestroySurface(big);
}

void Window::updateIcon() {
    updateTitleBarIcon();
    updateSystemIcon();
}

void Window::applyTheme(const Theme& theme) {
    ctx_.theme = theme;
    detail::setDarkFrame(window_, theme.isDark);
    if (popup_) detail::setDarkFrame(popup_, theme.isDark);
    for (SubmenuPopup& popup : submenuPopups_) detail::setDarkFrame(popup.window, theme.isDark);
    if (doc_.icon.empty()) updateIcon(); // The built-in icon is drawn in the accent color
    dirty_ = true;
}

void Window::setTitle(const std::string& title) {
    doc_.title = title;
    SDL_SetWindowTitle(window_, title.c_str());
    if (titleBar_) titleBar_->setTitle(title);
    dirty_ = true;
}

std::unique_ptr<Widget> Window::setTitleBarWidget(std::unique_ptr<Widget> widget) {
    if (!titleBar_) failSystemChrome();
    return titleBar_->setWidget(std::move(widget));
}

std::unique_ptr<Widget> Window::setTitleBarAfterWidget(std::unique_ptr<Widget> widget) {
    if (!titleBar_) failSystemChrome();
    return titleBar_->setAfterWidget(std::move(widget));
}

std::unique_ptr<Widget> Window::setTitleBarEndWidget(std::unique_ptr<Widget> widget) {
    if (!titleBar_) failSystemChrome();
    return titleBar_->setEndWidget(std::move(widget));
}

Window& Window::openDialog(std::string_view markup) {
    return openDialog(UIFactory::loadFromMarkup(markup));
}

Window& Window::openDialog(UIDocument document) {
    // This window takes no more input until the dialog closes: close its menu,
    // and leave nothing hovered or pressed
    if (doc_.menu) doc_.menu->close();
    closeContextMenu();
    releasePointer();
    buttonsHeld_ = 0; // The dialog gets the release
    sidePress_   = 0;
    return app_.addWindow(std::move(document), this, nullptr);
}

bool Window::hasDialog() const {
    return std::any_of(app_.windows_.begin(), app_.windows_.end(), [this](const auto& window) {
        return window->open_ && window->parent_ == this;
    });
}

void Window::close() {
    if (!open_) return;
    // Its dialogs first, newest first (indexed: an onClosed may open windows)
    for (size_t i = app_.windows_.size(); i-- > 0;) {
        if (i >= app_.windows_.size()) continue;
        Window& window = *app_.windows_[i];
        if (window.open_ && window.parent_ == this) window.close();
    }

    open_ = false;
    updateTextInput();
    if (doc_.menu) doc_.menu->close();
    closeContextMenu();
    hideToolTip(false);
    if (popupShown_) {
        SDL_HideWindow(popup_);
        popupShown_ = false;
    }
    hideSubmenuPopups();
    if (parent_) SDL_SetWindowModal(window_, false); // Re-enables the parent right away
    SDL_HideWindow(window_);
    if (parent_ && parent_->open_) SDL_RaiseWindow(parent_->window_);

    if (onClosed) onClosed();
    app_.windowClosed(*this); // The window object itself goes once control returns to the event loop
}

void Window::requestClose() {
    // An open dialog has to be dealt with first, as with native modal dialogs
    for (size_t i = app_.windows_.size(); i-- > 0;) {
        Window& window = *app_.windows_[i];
        if (window.open_ && window.parent_ == this) {
            SDL_RaiseWindow(window.window_);
            return;
        }
    }
    if (onCloseRequested && !onCloseRequested()) return;
    close();
}

void Window::handleEvent(const SDL_Event& event) {
    if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST) {
        handleWindowEvent(event);
    } else if (event.type == SDL_EVENT_DROP_FILE) {
        // Where the window has no drop target of the system's: there, drops come through the drag session
        if (!hasDialog() && onFileDropped && event.drop.data) {
            onFileDropped(event.drop.data, {toPixel(event.drop.x), toPixel(event.drop.y)});
            dirty_ = true;
        }
    } else if (event.type == SDL_EVENT_RENDER_DEVICE_RESET || event.type == SDL_EVENT_RENDER_DEVICE_LOST) {
        replaceRenderer(event); // Also under a dialog: the window still draws
    } else if (!hasDialog()) { // Modal: while a dialog is open, input belongs to it
        checkMenu();        // Code may have disabled the open menu since the last repaint
        checkContextMenu(); // Or the widget with the open context menu
        checkToolTip();     // Or hidden the widget with the tooltip
        checkFocus();       // Or the focused widget
        dispatch(event);
        checkFocus(); // The input may have switched tabs or disabled the focused widget
    }
    if (!later_.empty()) runLater();
}

void Window::handleWindowEvent(const SDL_Event& event) {
    if (isPopupEvent(event)) {
        if (event.type == SDL_EVENT_WINDOW_EXPOSED) {
            markPopupDirty();
        } else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
            pointerLeft(); // Clears the item highlight
        }
        return;
    }

    switch (event.type) {
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        requestClose();
        break;
    case SDL_EVENT_WINDOW_MOVED:
        trackRestored();
        updatePopupArea();
        break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        updatePopupArea();
        break;
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: // Moved to another monitor, or the user changed the scale
        updateScale(true);
        break;
    case SDL_EVENT_WINDOW_RESIZED: {
        trackRestored();
        int w = 0, h = 0;
        SDL_GetWindowSize(window_, &w, &h);
        const bool alreadyRendered = !layoutDirty_ && !dirty_ && w == laidOutSize_.x && h == laidOutSize_.y &&
                                     w == renderedSize_.x && h == renderedSize_.y;
        relayout(); // No-op if the live resize watch already laid out this size
        if (popupFailed_) updatePopupArea(); // Popups stay inside the window
        if (!alreadyRendered) dirty_ = true;
        break;
    }
    case SDL_EVENT_WINDOW_EXPOSED:
        dirty_ = true; // Repaint only: the size, and so the layout, is unchanged
        break;
    case SDL_EVENT_WINDOW_MAXIMIZED:
    case SDL_EVENT_WINDOW_RESTORED: {
        const SDL_WindowFlags flags = SDL_GetWindowFlags(window_);
        if (!fullscreen_ && !(flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED))) {
            maximized_ = (flags & SDL_WINDOW_MAXIMIZED) != 0;
        }
        if (titleBar_) {
            titleBar_->setMaximized((flags & SDL_WINDOW_MAXIMIZED) != 0);
            dirty_ = true;
        }
        break;
    }
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        checkFullscreen();
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        setActive(event.type == SDL_EVENT_WINDOW_FOCUS_GAINED);
        if (titleBar_) {
            titleBar_->setActive(event.type == SDL_EVENT_WINDOW_FOCUS_GAINED);
            dirty_ = true;
        }
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            if (doc_.menu) doc_.menu->close(); // Native menus close when the window is deactivated
            closeContextMenu();
            buttonsHeld_ = 0; // The release may go elsewhere
            sidePress_   = 0;
            keyMods_     = SDL_KMOD_NONE; // SDL lets go of the keys
            dirty_       = true;
        }
        hoverAgain(); // What shows only while it is active, such as a list view's outlined cell
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        pointerLeft();
        break;
    default:
        break;
    }
}

// SDL clamps the pointer's last position to the window edge when it leaves,
// which can leave an edge widget hovered (e.g. the close button after restoring
// from maximized), so widgets are told it is outside instead. While the dropdown
// popup is shown, dispatch() replaces that with the pointer's actual position.
void Window::pointerLeft() {
    dispatch(pointerOutside(SDL_GetWindowID(window_)));
}

// The popups never take focus, so this is their mouse and window events
bool Window::isPopupEvent(const SDL_Event& event) const {
    if (!popup_) return false;
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:      return popupRectOf(event.motion.windowID) != nullptr;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:   return popupRectOf(event.button.windowID) != nullptr;
    case SDL_EVENT_MOUSE_WHEEL:       return popupRectOf(event.wheel.windowID) != nullptr;
    default:
        return event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST &&
               popupRectOf(event.window.windowID) != nullptr;
    }
}

const SDL_Rect* Window::popupRectOf(SDL_WindowID id) const {
    if (id == popupID_) return &popupRect_;
    for (const SubmenuPopup& popup : submenuPopups_) {
        if (id == popup.id) return &popup.rect;
    }
    return nullptr;
}

void Window::dispatch(const SDL_Event& input) {
    if (input.type == SDL_EVENT_KEY_DOWN || input.type == SDL_EVENT_KEY_UP) {
        keyPressed_ |= input.type == SDL_EVENT_KEY_DOWN;
        const SDL_Keymod mods = input.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI);
        const bool modsChanged = mods != keyMods_;
        keyMods_               = mods;
        dispatchKey(input);
        // What the pointer is over may look otherwise with other keys held,
        // as a list view's cell it would take a Ctrl+press on
        if (modsChanged) hoverAgain();
        return;
    }
    if (input.type == SDL_EVENT_MOUSE_BUTTON_DOWN) keyPressed_ = false;
    if (input.type == SDL_EVENT_TEXT_INPUT) {
        // Text follows its key press. If the menu took that key (an access key,
        // which may also have closed the menu), the text isn't typed.
        const bool menuHasKeys = dropText_ || (doc_.menu && doc_.menu->capturesInput()) || openContextMenu();
        if (!menuHasKeys && focus_ && input.text.text && focus_->handleTextInput(input.text.text)) dirty_ = true;
        return;
    }

    SDL_Event event = input;
    if (popupShown_ && !popupHoldsToolTip_ &&
        (event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
         event.type == SDL_EVENT_MOUSE_BUTTON_UP || event.type == SDL_EVENT_MOUSE_WHEEL)) {
        // SDL can't tell reliably which of the window and the popup the pointer is
        // over: moving from one to the other also makes the first report that it
        // left, and SDL then takes the pointer to be over neither. The menu works in
        // window coordinates anyway, so use where the pointer actually is.
        float x, y;
        int windowX, windowY;
        SDL_GetGlobalMouseState(&x, &y);
        SDL_GetWindowPosition(window_, &windowX, &windowY);
        x -= static_cast<float>(windowX);
        y -= static_cast<float>(windowY);
        if (event.type == SDL_EVENT_MOUSE_MOTION) {
            event.motion.x        = x;
            event.motion.y        = y;
            event.motion.windowID = SDL_GetWindowID(window_);
        } else if (event.type == SDL_EVENT_MOUSE_WHEEL) { // Scrolls the menu under the pointer
            event.wheel.mouse_x  = x;
            event.wheel.mouse_y  = y;
            event.wheel.windowID = SDL_GetWindowID(window_);
        } else {
            event.button.x        = x;
            event.button.y        = y;
            event.button.windowID = SDL_GetWindowID(window_);
        }
    } else if (isPopupEvent(event)) {
        // Late input from a popup after it was hidden: into window coordinates
        // like all menu geometry
        const SDL_WindowID windowID = SDL_GetWindowID(window_);
        if (event.type == SDL_EVENT_MOUSE_MOTION) {
            const SDL_Rect& rect = *popupRectOf(event.motion.windowID);
            event.motion.x += static_cast<float>(rect.x);
            event.motion.y += static_cast<float>(rect.y);
            event.motion.windowID = windowID;
        } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            const SDL_Rect& rect = *popupRectOf(event.button.windowID);
            event.button.x += static_cast<float>(rect.x);
            event.button.y += static_cast<float>(rect.y);
            event.button.windowID = windowID;
        } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
            const SDL_Rect& rect = *popupRectOf(event.wheel.windowID);
            event.wheel.mouse_x += static_cast<float>(rect.x);
            event.wheel.mouse_y += static_cast<float>(rect.y);
            event.wheel.windowID = windowID;
        }
    }

    pointerInput(event);
    const bool rightButton = (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
                             event.button.button == SDL_BUTTON_RIGHT;
    if (rightButton && event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) rightPress_ = false; // Unless it reaches the content
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) sidePress_ = 0; // Likewise; and any other press calls it off

    // While the focused widget's popup is open, all mouse input belongs to the
    // widget, including the click outside that closes the popup
    if (const SDL_Rect* popup = focus_ ? focus_->popup() : nullptr) {
        const bool passes = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && focus_->popupPassesPresses() &&
                            !contains(*popup, toPixel(event.button.x), toPixel(event.button.y));
        if (!passes) {
            dirty_ |= focus_->handleEvent(event);
            return;
        }
        // A press outside closes it and then goes on, as if it hadn't been open
        focus_->closePopup();
        refreshHover(); // The widgets under the pointer weren't told it moved
        dirty_ = true;
    }
    // So it does to an open context menu, except that a right press which
    // closes it goes on, to open the menu where it is released, as on Windows
    if (ContextMenu* contextMenu = openContextMenu()) {
        const bool changed = contextMenu->handleEvent(event);
        if (changed) {
            if (contextMenu->isOpen()) {
                markPopupDirty(); // Only the popup changed while the menu stays open
            } else {
                dirty_ = true;
            }
        }
        if (!rightButton || event.type != SDL_EVENT_MOUSE_BUTTON_DOWN || contextMenu->isOpen()) return;
    }
    if (MenuBar* menu = doc_.menu.get()) {
        // While a menu is open or has keyboard focus, input belongs to it alone,
        // including the click outside that closes it
        const bool captured = menu->capturesInput();
        const bool wasOpen  = menu->isOpen();
        const int prevIndex = menu->openIndex();
        const bool changed  = menu->handleEvent(event);
        if (changed) {
            const bool popupOnly = wasOpen && menu->isOpen() && menu->openIndex() == prevIndex &&
                                   (event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_WHEEL);
            if (popupOnly) {
                markPopupDirty();
            } else {
                dirty_ = true;
            }
        }
        if (captured) return;
        if (menu->capturesInput()) {
            releasePointer(); // Just opened: nothing under the menu stays hovered or pressed
            return;
        }
    }
    Widget* trailing = menuTrailing();
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        // Before the widget reacts to the press
        const int x = toPixel(event.button.x), y = toPixel(event.button.y);
        if (event.button.button == SDL_BUTTON_LEFT) {
            focusAt(x, y, false);
        } else if (rightButton) {
            rightPress_   = (doc_.root && contains(doc_.root->bounds, x, y)) || chromeWidgetAt(x, y);
            rightPressAt_ = {x, y};
            focusAt(x, y, true);
        } else if ((event.button.button == SDL_BUTTON_X1 || event.button.button == SDL_BUTTON_X2) &&
                   buttonsHeld_ == buttonMask(event.button.button)) {
            sidePress_ = event.button.button;
        }
    }
    if (showsTitleBar()) dirty_ |= titleBar_->handleEvent(event);
    if (trailing && trailing->isEnabled() && trailing->isVisible()) dirty_ |= trailing->handleEvent(event);
    if (doc_.root && doc_.root->isEnabled() && doc_.root->isVisible()) dirty_ |= doc_.root->handleEvent(event);

    // Context menus open on release, like native ones
    if (rightButton && event.type == SDL_EVENT_MOUSE_BUTTON_UP && std::exchange(rightPress_, false)) {
        openContextMenuAt(toPixel(event.button.x), toPixel(event.button.y));
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && sidePress_ && event.button.button == sidePress_) {
        const auto& clicked = std::exchange(sidePress_, Uint8(0)) == SDL_BUTTON_X1 ? onMouseBack : onMouseForward;
        if (clicked) {
            clicked();
            dirty_ = true;
        }
    }
}

void Window::dispatchKey(const SDL_Event& event) {
    const SDL_KeyboardEvent& key = event.key;
    MenuBar* menu                = doc_.menu.get();
    if (key.down) {
        dropText_ = false;
        hideToolTip(true);
    }

    // While a context menu is open, keys belong to it alone
    if (ContextMenu* contextMenu = openContextMenu()) {
        contextMenu->handleKey(key);
        if (contextMenu->isOpen()) {
            markPopupDirty();
        } else {
            dirty_ = true;
        }
        dropText_ |= key.down; // An access key that closed it isn't typed
        return;
    }

    // While a menu is open or has keyboard focus, keys belong to it alone
    if (menu && menu->capturesInput()) {
        dirty_ |= menu->handleEvent(event);
        dropText_ |= key.down;
        return;
    }

    if (key.down && onPreviewKeyDown && onPreviewKeyDown(key)) {
        if (menu) menu->cancelAltTap();
        dirty_    = true;
        dropText_ = true;
        return;
    }

    // The focused widget comes first, even before menu shortcuts, so that e.g. an
    // Edit menu's Del shortcut can't take the key from a widget that uses it.
    // Left Alt always goes to the menu bar.
    if (focus_ && key.key != SDLK_LALT && focus_->handleKey(key)) {
        if (menu) menu->cancelAltTap();
        if (Widget* next = std::exchange(focus_->focusRequest_, nullptr); next && setFocus(next)) {
            focusVisible_ = true; // Moved by the keyboard, e.g. with arrow keys between radio buttons
        }
        dirty_ = true;
        return;
    }

    // Then the shortcuts of the context menus around the focused widget, innermost first
    if (key.down && contextShortcut(key)) {
        if (menu) menu->cancelAltTap();
        dirty_    = true;
        dropText_ = true;
        return;
    }

    if (menu) {
        const bool shortcut = key.down && menu->findShortcut(key);
        dirty_ |= menu->handleEvent(event);
        if (shortcut) {
            dropText_ = true;
            return;
        }
        if (menu->capturesInput()) {
            releasePointer(); // Opened or focused by the keyboard
            dropText_ = true;
            return;
        }
    }
    if (!key.down) return;

    // Shift+F10 and the Menu key open a context menu, as on Windows
    const SDL_Keymod others = key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI);
    if (!others && !key.repeat &&
        (key.key == SDLK_APPLICATION || (key.key == SDLK_F10 && (key.mod & SDL_KMOD_SHIFT))) &&
        openContextMenuByKey()) {
        return;
    }

    // Ctrl+Tab and the like for the tab controls around the focused widget, innermost first
    if (focus_ && (key.mod & SDL_KMOD_CTRL)) {
        for (Widget* widget = focus_->parent(); widget; widget = widget->parent()) {
            auto* tabs = dynamic_cast<TabControl*>(widget);
            if (tabs && tabs->handleTabKey(key)) {
                dirty_ = true;
                return;
            }
        }
    }

    const bool plainOrShift = !(key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI));
    if (key.key == SDLK_TAB && plainOrShift && moveFocus((key.mod & SDL_KMOD_SHIFT) != 0)) return;

    // Enter and Esc click the default and cancel buttons, as in native dialogs
    const bool enter  = key.key == SDLK_RETURN || key.key == SDLK_KP_ENTER;
    const bool escape = key.key == SDLK_ESCAPE;
    if ((enter || escape) && plainOrShift && !(key.mod & SDL_KMOD_SHIFT) && doc_.root) {
        if (Button* button = findButton(*doc_.root, escape)) {
            if (!key.repeat) button->click();
            dirty_ = true;
            return;
        }
    }
    if (scrollByKey(key)) {
        refreshHover();
        dirty_ = true;
        return;
    }
    // A key the app took types nothing, as one a menu took
    if (onKeyDown && onKeyDown(key)) dropText_ = true;
}

bool Window::scrollByKey(const SDL_KeyboardEvent& key) {
    // The focused widget if it is a scroll viewer, then the ones around it,
    // innermost first; with nothing focused, the first one in the window
    if (!focus_) {
        ScrollViewer* viewer = doc_.root ? firstScrollViewer(*doc_.root) : nullptr;
        return viewer && viewer->scrollByKey(key);
    }
    for (Widget* widget = focus_; widget; widget = widget->parent()) {
        auto* viewer = dynamic_cast<ScrollViewer*>(widget);
        if (viewer && viewer->scrollByKey(key)) return true;
    }
    return false;
}

void Window::reveal(Widget& widget) {
    if (layoutDirty_) layoutWindow(laidOutSize_.x, laidOutSize_.y);
    // On a hidden page, its tabs first, innermost first: selecting an outer tab
    // lays out the inner tab controls again
    for (Widget *child = &widget, *parent = widget.parent(); parent; child = parent, parent = parent->parent()) {
        auto* tabs = dynamic_cast<TabControl*>(parent);
        if (!tabs || tabs->selectedTab() == child) continue;
        if (const int index = tabs->indexOf(*child); index >= 0) {
            tabs->setSelectedIndex(index);
            dirty_ = true;
        }
    }

    // A little room around it for focus rings drawn past the bounds
    const int room   = scaled(4, scale_);
    const SDL_Rect b = widget.focusRect();
    if (scrollIntoView(widget, {b.x - room, b.y - room, b.w + room * 2, b.h + room * 2}, ScrollViewer::Scroll::Smooth)) {
        refreshHover();
        dirty_ = true;
    }
}

void Window::refreshHover() {
    if (SDL_GetMouseFocus() != window_) return;
    Widget* trailing      = menuTrailing();
    const bool menuOpen   = doc_.menu && doc_.menu->capturesInput();
    const bool toTrailing = trailing && trailing->isEnabled() && trailing->isVisible() && !menuOpen;
    const bool toTitleBar = showsTitleBar() && (titleBarWidget() || titleBarAfterWidget() || titleBarEndWidget()) && !menuOpen;
    const bool toRoot     = doc_.root && doc_.root->isEnabled() && doc_.root->isVisible();
    if (!toTrailing && !toTitleBar && !toRoot) return;
    SDL_Event motion = pointerOutside(SDL_GetWindowID(window_));
    if (hasGlobalPointer()) {
        SDL_GetMouseState(&motion.motion.x, &motion.motion.y);
    } else {
        // SDL's dummy and offscreen drivers, in tests: the pointer is where the last event said
        motion.motion.x = static_cast<float>(tipPointer_.x);
        motion.motion.y = static_cast<float>(tipPointer_.y);
    }
    pointerInput(motion); // Another widget's tooltip may apply now
    if (toTitleBar) dirty_ |= titleBar_->handleEvent(motion);
    if (toTrailing) dirty_ |= trailing->handleEvent(motion);
    if (toRoot) dirty_ |= doc_.root->handleEvent(motion);
}

void Window::hoverAgain() {
    if (!open_ || hasDialog() || openContextMenu() || (doc_.menu && doc_.menu->capturesInput()) || (focus_ && focus_->popup())) {
        return; // The mouse is theirs
    }
    refreshHover();
}

void Window::releasePointer() {
    if (focus_) focus_->closePopup();
    const SDL_Event outside = pointerOutside(SDL_GetWindowID(window_));
    if (titleBar_) titleBar_->handleEvent(outside);
    if (Widget* trailing = menuTrailing()) trailing->handleEvent(outside);
    if (doc_.root) doc_.root->handleEvent(outside);
    dirty_ = true;
}

Widget* Window::menuTrailing() const {
    return doc_.menu ? doc_.menu->trailing() : nullptr;
}

std::array<Widget*, 4> Window::chromeWidgets() const {
    return {titleBarWidget(), titleBarAfterWidget(), titleBarEndWidget(), menuTrailing()};
}

Widget* Window::chromeWidgetAt(int x, int y) const {
    for (Widget* widget : chromeWidgets()) {
        if (widget && contains(widget->bounds, x, y)) return widget; // Not one in a hidden bar: it has no size
    }
    return nullptr;
}

Widget* Window::contentAt(int x, int y) const {
    if (Widget* chrome = chromeWidgetAt(x, y)) return widgetAt(*chrome, x, y);
    return doc_.root ? widgetAt(*doc_.root, x, y) : nullptr;
}

bool Window::setFocus(Widget* widget) {
    if (!focusOn(widget)) return false;
    if (widget) reveal(*widget);
    return true;
}

bool Window::focusOn(Widget* widget) {
    if (widget && (!widget->acceptsFocus() || !widget->isEnabled() || !widget->isVisible())) return false;
    if (widget == focus_) return true;
    Widget* old = focus_;
    if (old) old->setFocused(false);
    focus_ = widget;
    if (focus_) {
        focus_->setPopupArea(popupArea_);
        focus_->setFocused(active_);
    }
    updateTextInput();
    dirty_ = true;
    if (old) old->focusLeft(); // Last: it may hide itself, as a breadcrumb bar's edit box does
    return true;
}

void Window::checkFocus() {
    if (!focus_) return;
    if (Widget* hiding = hiddenBy(*focus_)) {
        while (hiding && !hiding->acceptsFocus()) hiding = hiding->parent(); // A tab control does
        if (!focusOn(hiding)) focusOn(nullptr);
    }
    if (focus_ && (!focus_->isEnabled() || !focus_->isVisible())) {
        if (layoutDirty_) layoutWindow(laidOutSize_.x, laidOutSize_.y); // Empty widgets are no tab stops
        focusOn(nextTabStop(false)); // Null if there is none
    }
}

void Window::checkMenu() {
    if (doc_.menu && doc_.menu->closeDisabled()) dirty_ = true;
}

void Window::checkContextMenu() {
    ContextMenu* menu = openContextMenu();
    if (!menu) return;
    // A TabItem's menu is its tab's, which shows while another tab is selected
    Widget* shown = contextOwner_;
    if (shown->parent() && dynamic_cast<TabItem*>(shown)) shown = shown->parent();
    if (hiddenBy(*shown) || !contextOwner_->isVisible() || (menu->target() && !menu->target()->isVisible())) {
        menu->close(); // On a tab page that was switched away from, or hidden
        dirty_ = true;
    } else if (menu->closeDisabled()) {
        dirty_ = true;
    }
}

bool Window::moveFocus(bool backward) {
    Widget* next = nextTabStop(backward);
    if (!next) return false;
    setFocus(next);
    focusVisible_ = true;
    dirty_        = true;
    return true;
}

Widget* Window::nextTabStop(bool backward) const {
    std::vector<Widget*> stops;
    for (Widget* widget : chromeWidgets()) { // The title bar and the menu row come first
        if (widget && widget->isEnabled() && widget->isVisible()) collectTabStops(*widget, focus_, stops);
    }
    if (doc_.root) collectTabStops(*doc_.root, focus_, stops);
    const auto current = std::find(stops.begin(), stops.end(), focus_);
    if (current == stops.end()) {
        if (stops.empty()) return nullptr;
        return backward ? stops.back() : stops.front();
    }
    const size_t count = stops.size();
    const size_t index = static_cast<size_t>(current - stops.begin());
    Widget* next       = stops[backward ? (index + count - 1) % count : (index + 1) % count];
    return next == focus_ && !isTabStop(*next) ? nullptr : next; // No tab stop besides the focus itself
}

void Window::focusAt(int x, int y, bool rightClick) {
    Widget* chrome = chromeWidgetAt(x, y);
    Widget* widget = chrome      ? focusableAt(*chrome, x, y)
                     : doc_.root ? focusableAt(*doc_.root, x, y)
                                 : nullptr;
    if (!widget) return; // Clicking where nothing takes focus keeps it, as in native dialogs
    if (rightClick && !widget->takesFocusOnRightClick()) return;
    focusOn(widget);     // Without scrolling it into view: the press that follows must land where it was aimed
    if (focusVisible_) {
        focusVisible_ = false;
        dirty_        = true;
    }
}

void Window::setActive(bool active) {
    const bool activated = active && !active_;
    active_              = active;
    if (focus_) focus_->setFocused(active);
    updateTextInput();
    if (activated && onActivated) onActivated();
    if (activated && menuTarget_) openPendingMenu();
}

// --- Drag and drop ---
void Window::dragStarted() {
    hideToolTip(true);
    buttonsHeld_ = 0;
    rightPress_  = false; // A right drag ends in a drop, not in a context menu
    if (titleBar_) titleBar_->letGo();
    if (Widget* trailing = menuTrailing()) trailing->letGo();
    if (doc_.root) doc_.root->letGo();
    dirty_ = true;
}

Widget* Window::dropTargetAt(int x, int y) {
    if (!open_ || hasDialog()) return nullptr; // Modal: no drops while a dialog is open
    if (layoutDirty_ && !inLayout_) layoutWindow(laidOutSize_.x, laidOutSize_.y); // E.g. a tree item just expanded
    if (openContextMenu() || (doc_.menu && doc_.menu->capturesInput()) || (focus_ && focus_->popup())) return nullptr;
    for (Widget* widget = contentAt(x, y); widget; widget = widget->parent()) {
        if (widget->acceptsDrops()) return widget->isEnabled() && widget->isVisible() ? widget : nullptr;
    }
    return nullptr;
}

bool Window::takesFileDrops() const { return open_ && onFileDropped && !hasDialog(); }

void Window::openPendingMenu() {
    Widget* target = std::exchange(menuTarget_, nullptr);
    if (target && SDL_GetTicks() <= menuUntil_) showMenu(*target, menuAnchor_, menuDropdown_);
}

void Window::trackRestored() {
    // Read when the event is handled: a move that maximizing caused comes
    // once the window is maximized, and is skipped
    if (SDL_GetWindowFlags(window_) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN)) return;
    SDL_GetWindowPosition(window_, &restored_.x, &restored_.y);
    SDL_GetWindowSize(window_, &restored_.w, &restored_.h);
    restoredScale_ = scale_;
}

WindowPlacement Window::placement() const {
    WindowPlacement placement;
    const SDL_WindowFlags flags = SDL_GetWindowFlags(window_);
    placement.maximized         = fullscreen_ ? maximized_ : (flags & SDL_WINDOW_MAXIMIZED) != 0;
    SDL_Rect rect = restored_;
    float scale   = restoredScale_;
    if (!fullscreen_ && !(flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN))) {
        SDL_GetWindowPosition(window_, &rect.x, &rect.y); // Where it is now, also before SDL reports a move
        SDL_GetWindowSize(window_, &rect.w, &rect.h);
        scale = scale_;
    }
    const auto logical = [scale](int pixels) { return std::max(static_cast<int>(SDL_lroundf(pixels / scale)), 1); };
    placement.position = SDL_Point{rect.x, rect.y};
    placement.size     = SDL_Point{logical(rect.w), logical(rect.h)};
    return placement;
}

void Window::setFullscreen(bool fullscreen) {
    if (!open_ || parent_ || fullscreen == fullscreen_) return;
    if (fullscreen) {
        const SDL_WindowFlags flags = SDL_GetWindowFlags(window_);
        if (!(flags & SDL_WINDOW_MINIMIZED)) maximized_ = (flags & SDL_WINDOW_MAXIMIZED) != 0;
        trackRestored(); // Where it is now, before SDL reports the last move
    }
    // Before the window changes size: the live resize watch lays it out for
    // the new state already
    applyFullscreen(fullscreen);
    SDL_SetWindowFullscreenMode(window_, nullptr); // Borderless, at the desktop's resolution
    if (!SDL_SetWindowFullscreen(window_, fullscreen)) {
        applyFullscreen(!fullscreen);
        return;
    }
    SDL_SyncWindow(window_);
    if (!fullscreen && maximized_ && doc_.resizable && !(SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED)) {
        SDL_MaximizeWindow(window_); // Where SDL doesn't go back to maximized itself
        SDL_SyncWindow(window_);
    }
    styleChrome();
    relayout();
    updatePopupArea();
    refreshHover();
}

void Window::applyFullscreen(bool fullscreen) {
    fullscreen_ = fullscreen;
    if (titleBar_) titleBar_->setVisible(!fullscreen); // Its widgets with it: no focus, no size
    if (doc_.menu) doc_.menu->close();
    closeContextMenu();
    hideToolTip(false);
    releasePointer(); // Closes the focused widget's popup; the content moves under the pointer
    markDirty();
}

void Window::styleChrome() {
    if (!titleBar_) return;
    // After SDL has changed the window: it sets the corner preference itself
    // as the window goes in and out of fullscreen, and its default leaves a
    // borderless window square
    detail::styleBorderlessWindow(window_, !fullscreen_);
    titleBar_->setMaximized((SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) != 0);
}

void Window::checkFullscreen() {
    const bool fullscreen = (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) != 0;
    if (!open_ || fullscreen == fullscreen_) return; // Also for setFullscreen()'s own change
    applyFullscreen(fullscreen);
    styleChrome();
    relayout();
    updatePopupArea();
    refreshHover();
    if (onFullscreenChanged) onFullscreenChanged();
}

void Window::setAlwaysOnTop(bool on) {
    if (!open_ || parent_ || on == alwaysOnTop_) return;
    alwaysOnTop_ = on;
    SDL_SetWindowAlwaysOnTop(window_, on);
}

void Window::setPosition(SDL_Point screen) {
    if (!open_) return;
    SDL_SetWindowPosition(window_, screen.x, screen.y);
    trackRestored();
}

void Window::bringToFront() {
    if (!open_) return;
    Window* top = this;
    while (top->parent_) top = top->parent_;
    if (SDL_GetWindowFlags(top->window_) & SDL_WINDOW_MINIMIZED) SDL_RestoreWindow(top->window_); // Its dialogs too
    SDL_RaiseWindow(top->window_);

    // A modal dialog keeps the input: the newest one, of the newest one...
    Window* target = top;
    for (bool found = true; found;) {
        found = false;
        for (size_t i = app_.windows_.size(); i-- > 0;) {
            Window& window = *app_.windows_[i];
            if (window.open_ && window.parent_ == target) {
                target = &window;
                found  = true;
                break;
            }
        }
    }
    if (target != top) SDL_RaiseWindow(target->window_);
    if (!detail::isForegroundWindow(target->window_)) SDL_FlashWindow(target->window_, SDL_FLASH_UNTIL_FOCUSED);
}

void Window::updateTextInput() {
    const bool wanted   = open_ && active_ && focus_ && focus_->wantsTextInput();
    const bool keyboard = wanted && focus_->textInputShowsKeyboard();
    // From a text box to a list view's type-ahead or back, it starts again:
    // stopping hides an on-screen keyboard SDL showed
    if (textInput_ && (!wanted || keyboard != textKeyboard_)) {
        textInput_ = false;
        SDL_StopTextInput(window_);
    }
    if (!wanted) return;
    // Where input method windows (e.g. for Chinese or Japanese) appear;
    // also kept up to date when the box moves (paint())
    const SDL_Rect area = focus_->textInputArea();
    if (!textInput_ || !SDL_RectsEqual(&area, &textInputArea_)) {
        textInputArea_ = area;
        SDL_SetTextInputArea(window_, &textInputArea_, 0);
    }
    if (textInput_) return;
    textInput_    = true;
    textKeyboard_ = keyboard;
    // SDL reads the hint as text input starts. One the app set is its own.
    const bool noKeyboard = !keyboard && !SDL_GetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD);
    if (noKeyboard) SDL_SetHintWithPriority(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0", SDL_HINT_OVERRIDE);
    SDL_StartTextInput(window_);
    if (noKeyboard) SDL_ResetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD);
}

Uint64 Window::nextTick() const {
    if (!open_) return 0;
    auto earlier = [](Uint64 a, Uint64 b) { return !a || (b && b < a) ? b : a; }; // 0 is never
    Uint64 due   = earlier(active_ && focus_ ? focus_->nextTick() : 0, toolTipTick());
    if (doc_.menu) due = earlier(due, doc_.menu->nextTick()); // A submenu's hover delay
    if (ContextMenu* menu = openContextMenu()) due = earlier(due, menu->nextTick());
    for (const Widget* widget : ticking_) due = earlier(due, widget->nextTick());
    return due;
}

void Window::tick(Uint64 now) {
    if (active_ && focus_) {
        const Uint64 due = focus_->nextTick();
        if (due && now >= due) dirty_ |= focus_->tick(now);
    }
    if (doc_.menu && doc_.menu->tick(now, layoutCtx_)) markPopupDirty(); // Opens/closes submenu or measures next batch
    if (ContextMenu* menu = openContextMenu(); menu && menu->tick(now, layoutCtx_)) markPopupDirty();

    // Callbacks a tick raises (a scroll viewer's onScrolled) may remove
    // widgets, this one included: look at the list afresh after each
    bool moved = false;
    for (size_t i = 0; i < ticking_.size();) {
        Widget* widget   = ticking_[i];
        const Uint64 due = widget->nextTick();
        if (due && now >= due) moved |= widget->tick(now);
        if (i >= ticking_.size() || ticking_[i] != widget) continue; // It left: look at what is there now
        if (widget->nextTick()) {
            ++i;
        } else {
            widget->ticking_ = false;
            ticking_.erase(ticking_.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    if (moved) {
        dirty_ = true;
        refreshHover(); // Content may have moved under the pointer
    }
    updateToolTip(now);
}

void Window::startTicking(Widget& widget) {
    if (widget.ticking_) return;
    widget.ticking_ = true;
    ticking_.push_back(&widget);
}

void Window::stopTicking(Widget& widget) {
    widget.ticking_ = false;
    ticking_.erase(std::remove(ticking_.begin(), ticking_.end(), &widget), ticking_.end());
}

// --- Context menus ---
template <typename Has>
Widget* Window::contextSource(Widget* target, Has has) {
    // One pass, checking isEnabled() on the way: tooltips look this up for
    // every batch of mouse motion
    Widget* found = nullptr;
    for (Widget* widget = target; widget; widget = widget->parent()) {
        if (!widget->enabled_) return nullptr; // It, or one around it, is disabled
        if (!found && has(*widget) && (widget == target || widget->contextCoversChildren())) found = widget;
    }
    return found;
}

ContextMenu* Window::contextMenuOf(Widget& widget) {
    return widget.contextMenu() ? widget.contextMenu() : widget.standardContextMenu();
}

ContextMenu* Window::menuOfOwner() const {
    if (!contextOwner_) return nullptr;
    switch (ownerMenu_) {
    case OwnerMenu::Dropdown: return contextOwner_->dropdownMenu();
    case OwnerMenu::Part: return contextOwner_->partContextMenu();
    case OwnerMenu::Context: break;
    }
    return contextMenuOf(*contextOwner_);
}

ContextMenu* Window::openContextMenu() const {
    ContextMenu* menu = menuOfOwner(); // It may have been given another menu since
    return menu && menu->isOpen() ? menu : nullptr;
}

bool Window::openContextMenuAt(int x, int y) {
    Widget* hit = contentAt(x, y);
    if (!hit || !hit->isEnabled()) return false;
    Widget& target = *hit->contextTargetAt(x, y);
    // A press on a part with a menu of its own, such as a list view's header
    const bool part = target.partContextMenu() && target.partMenuAt(rightPressAt_.x, rightPressAt_.y);
    return openContextMenuFor(target, {x, y, 0, 0}, false, part ? OwnerMenu::Part : OwnerMenu::Context);
}

bool Window::openContextMenuByKey() {
    if (!doc_.root) return false;
    if (!focus_) {
        const SDL_Rect& content = doc_.root->bounds;
        return openContextMenuFor(*doc_.root, {content.x, content.y, 0, 0}, true);
    }
    return openContextMenuFor(*keyboardContextTarget(), visibleAnchor(*focus_), true); // Below the focused widget
}

// The part of the widget's anchor that the scroll viewers around it show; all
// of it if they show none
SDL_Rect Window::visibleAnchor(Widget& widget) const {
    const SDL_Rect anchor = widget.contextAnchor();
    SDL_Rect visible      = anchor;
    for (Widget* around = widget.parent(); around; around = around->parent()) {
        const SDL_Rect clip = around->childClip();
        if (!SDL_GetRectIntersection(&visible, &clip, &visible)) return anchor;
    }
    return visible;
}

Widget* Window::keyboardContextTarget() const {
    if (!focus_) return doc_.root.get();
    const SDL_Rect anchor = focus_->contextAnchor();
    return focus_->contextTargetAt(anchor.x + anchor.w / 2, anchor.y + anchor.h / 2);
}

bool Window::contextShortcut(const SDL_KeyboardEvent& key) {
    Widget* target = keyboardContextTarget();
    if (!target || !target->isEnabled()) return false; // A disabled widget blocks the menus around it too
    for (Widget* widget = target; widget; widget = widget->parent()) {
        if (widget != target && !widget->contextCoversChildren()) continue;
        ContextMenu* menu = contextMenuOf(*widget);
        if (menu && menu->activateShortcut(*target, key)) {
            addCommandOwner(*widget);
            return true;
        }
    }
    return false;
}

void Window::addCommandOwner(Widget& owner) {
    if (std::find(commandOwners_.begin(), commandOwners_.end(), &owner) == commandOwners_.end()) {
        commandOwners_.push_back(&owner);
    }
}

bool Window::showContextMenu(Widget& target) {
    return showContextMenu(target, visibleAnchor(target));
}

bool Window::showContextMenu(Widget& target, const SDL_Rect& anchor) {
    return showMenu(target, anchor, false);
}

bool Window::showDropdownMenu(Widget& owner, const SDL_Rect& anchor) {
    return showMenu(owner, anchor, true);
}

bool Window::showMenu(Widget& target, const SDL_Rect& anchor, bool dropdown) {
    if (!open_ || hasDialog() || target.window() != this || !target.isVisible() || hiddenBy(target)) return false;
    if (!active_) {
        // Dropped from another program, or from another of the application's
        // windows: the menu a drop opens waits until the window is active
        if (!app_.drag_->dropping() || !target.isEnabled()) return false;
        menuTarget_   = &target;
        menuAnchor_   = anchor;
        menuDropdown_ = dropdown;
        menuUntil_    = SDL_GetTicks() + 1000;
        bringToFront();
        return true;
    }
    menuTarget_ = nullptr;
    if (doc_.menu) doc_.menu->close();
    closeContextMenu(); // Its own included: it opens again at anchor
    dirty_ = true;
    // False also for a disabled target
    return openContextMenuFor(target, anchor, keyPressed_, dropdown ? OwnerMenu::Dropdown : OwnerMenu::Context);
}

bool Window::openContextMenuFor(Widget& target, const SDL_Rect& anchor, bool byKeyboard, OwnerMenu kind) {
    Widget* owner = nullptr;
    switch (kind) {
    case OwnerMenu::Dropdown: owner = target.dropdownMenu() && target.isEnabled() ? &target : nullptr; break;
    case OwnerMenu::Part: owner = target.partContextMenu() && target.isEnabled() ? &target : nullptr; break;
    case OwnerMenu::Context:
        owner = contextSource(&target, [](Widget& widget) { return contextMenuOf(widget) != nullptr; });
        break;
    }
    if (!owner) return false;
    ensurePopup(); // Before placing the menu: without a popup window, it stays inside this one
    refreshPopupArea();
    hideToolTip(false);
    const bool dropdown = kind == OwnerMenu::Dropdown;
    ContextMenu* menu   = dropdown                 ? owner->dropdownMenu()
                          : kind == OwnerMenu::Part ? owner->partContextMenu()
                                                    : contextMenuOf(*owner);
    if (!menu->open(target, anchor, popupArea_, layoutCtx_, byKeyboard, dropdown)) return false;
    contextOwner_ = owner;
    ownerMenu_    = kind;
    addCommandOwner(*owner);
    releasePointer(); // Nothing under the menu stays hovered or pressed
    return true;
}

void Window::closeContextMenu() {
    if (ContextMenu* menu = openContextMenu()) {
        menu->close();
        dirty_ = true;
    }
}

// --- Tooltips ---
Widget* Window::toolTipWidget() const {
    return toolTip_->shown() ? tipWidget_ : nullptr;
}

const SDL_Rect* Window::toolTipRect() const {
    return toolTip_->shown() ? &toolTip_->rect() : nullptr;
}

Widget* Window::toolTipAt(int x, int y, Uint64& part) const {
    part        = 0;
    Widget* hit = contentAt(x, y);
    if (!hit) return nullptr;
    return contextSource(hit->contextTargetAt(x, y), [&](Widget& widget) {
        if (!widget.partToolTips_) return !widget.toolTip_.empty();
        Uint64 its = 0;
        if (widget.toolTipAt(x, y, its).empty()) return false;
        part = its;
        return true;
    });
}

const std::string& Window::toolTipText() const {
    Uint64 part = 0;
    return tipWidget_->partToolTips_ ? tipWidget_->toolTipAt(tipPointer_.x, tipPointer_.y, part) : tipWidget_->toolTip_;
}

bool Window::toolTipsAllowed() const {
    return open_ && active_ && !buttonsHeld_ && !(doc_.menu && doc_.menu->capturesInput()) && !openContextMenu() &&
           !(focus_ && focus_->popup()) && !hasDialog();
}

void Window::pointerInput(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        tipPointer_ = {toPixel(event.motion.x), toPixel(event.motion.y)};
        tipMoved_   = true;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        buttonsHeld_ |= buttonMask(event.button.button);
        hideToolTip(true);
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        buttonsHeld_ &= ~buttonMask(event.button.button);
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        hideToolTip(true);
        break;
    default:
        break;
    }
}

void Window::hideToolTip(bool block) {
    if (block) tipBlock_ = true; // The widget under the pointer, once updateToolTip() knows which
    if (!toolTip_->shown()) return;
    toolTip_->hide();
    markPopupDirty();
}

void Window::checkToolTip() {
    if (!tipWidget_ || tipWidget_->isVisible()) return;
    hideToolTip(false); // Hidden since: looked up again where the pointer is
    tipWidget_ = nullptr;
    tipMoved_  = true;
}

void Window::updateToolTip(Uint64 now) {
    checkToolTip();
    if (!tipWidget_ && !tipMoved_) {
        tipBlock_ = false; // Nothing to block
        return;
    }
    const Application::ToolTipTimes& times = app_.toolTipTimes();
    const bool allowed                     = toolTipsAllowed();
    if (tipMoved_ || !allowed) {
        tipMoved_  = false;
        Uint64 part = 0;
        Widget* at  = allowed ? toolTipAt(tipPointer_.x, tipPointer_.y, part) : nullptr;
        if (at != tipWidget_ || part != tipPart_) {
            if (toolTip_->shown()) {
                toolTip_->hide();
                markPopupDirty();
                reshowUntil_ = now + times.initialDelay; // The next one follows sooner
            }
            tipWidget_  = at;
            tipPart_    = part;
            tipBlocked_ = false;
            tipDue_     = now + (now < reshowUntil_ ? times.reshowDelay : times.initialDelay);
        }
    }
    if (std::exchange(tipBlock_, false)) tipBlocked_ = true;
    if (!tipWidget_ || tipBlocked_) return;

    const std::string& text = toolTipText();
    if (!toolTip_->shown()) {
        if (now < tipDue_) return;
        if (text.empty()) { // Taken away since
            tipBlocked_ = true;
            return;
        }
        ensurePopup(); // Before placing the tooltip: without a popup window, it stays inside this one
        refreshPopupArea();
        tipShownAt_    = now;
        tipShownPoint_ = tipPointer_;
        toolTip_->show(text, tipShownPoint_, popupArea_, layoutCtx_);
        markPopupDirty();
    } else if ((times.duration && now - tipShownAt_ >= times.duration) || text.empty()) {
        toolTip_->hide();
        tipBlocked_ = true;
        markPopupDirty();
    } else if (text != toolTip_->text()) {
        toolTip_->show(text, tipShownPoint_, popupArea_, layoutCtx_); // Changed while up: in place
        markPopupDirty();
    }
}

Uint64 Window::toolTipTick() const {
    if (!tipWidget_ || tipBlocked_) return 0;
    if (!toolTip_->shown()) return std::max<Uint64>(tipDue_, 1);
    const Uint32 duration = app_.toolTipTimes().duration;
    return duration ? tipShownAt_ + duration : 0;
}

// Dropdowns and widget popups go in a popup window so they can extend past the
// window's edges. It never takes focus (keys stay with the window, which stays
// active) and uses the software renderer: ~0.2 ms to create and a few MB, where
// a GPU renderer would take ~155 ms and tens of MB for a small, rarely drawn
// window. If it can't be created, they are drawn inside the window instead.
bool Window::ensurePopup() {
    if (popup_) return true;
    if (popupFailed_) return false;
    if (createPopup()) return true;
    updatePopupArea(); // From now on popups are drawn inside the window
    return false;
}

bool Window::createPopup() {
    if (!createPopupWindow(popup_, popupRenderer_)) {
        popupFailed_ = true;
        return false;
    }
    popupRendererProps_ = SDL_GetRendererProperties(popupRenderer_);
    popupID_            = SDL_GetWindowID(popup_);
    return true;
}

bool Window::createPopupWindow(SDL_Window*& window, SDL_Renderer*& renderer, const SDL_Rect& rect) {
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, window_);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_MENU_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FOCUSABLE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_CONSTRAIN_POPUP_BOOLEAN, false); // Its owner places it
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN, true);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, rect.x); // Relative to the window
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, rect.y);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, rect.w);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, rect.h);
    window = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    renderer = window ? SDL_CreateRenderer(window, SDL_SOFTWARE_RENDERER) : nullptr;
    if (!renderer) {
        if (window) SDL_DestroyWindow(window);
        window = nullptr;
        return false;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    detail::styleDropdownPopup(window);
    detail::setDarkFrame(window, ctx_.theme.isDark);
    return true;
}

bool Window::placePopupWindow(SDL_Window*& window, SDL_Renderer*& renderer, const SDL_Rect& rect) {
    // On Wayland, SDL (3.4.22) keeps presenting a resized popup at its old
    // size at first: a menu is black when it opens, or keeps the size of the
    // one before it, until something repaints it. A window made at the right
    // size has no such trouble.
    int w = 0, h = 0;
    if (onWayland() && !(window && SDL_GetWindowSize(window, &w, &h) && w == rect.w && h == rect.h)) {
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
        window   = nullptr;
        renderer = nullptr;
        return createPopupWindow(window, renderer, rect);
    }
    SDL_SetWindowPosition(window, rect.x, rect.y); // Relative to the window
    SDL_SetWindowSize(window, rect.w, rect.h);
    return true;
}

void Window::updatePopupArea() {
    if (popupFailed_) {
        int w, h;
        SDL_GetWindowSize(window_, &w, &h);
        popupArea_ = {0, 0, w, h};
    } else {
        SDL_Rect usable;
        int x, y;
        const SDL_DisplayID display = SDL_GetDisplayForWindow(window_);
        // A fullscreen window covers the taskbar: popups may too
        const bool bounds = display && (fullscreen_ ? SDL_GetDisplayBounds(display, &usable)
                                                    : SDL_GetDisplayUsableBounds(display, &usable));
        if (!bounds || !SDL_GetWindowPosition(window_, &x, &y)) return;
        const bool shown = (SDL_GetWindowFlags(window_) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) == 0;
        if (!onWayland() || !shown || !probePopupArea(window_, {usable.w, usable.h}, popupArea_)) {
            popupArea_ = {usable.x - x, usable.y - y, usable.w, usable.h};
        }
        if (popup_ && doc_.menu && doc_.menu->isOpen()) doc_.menu->setDropdownArea(popupArea_);
    }
    if (focus_) focus_->setPopupArea(popupArea_);
    if (popupShown_ || openPopup()) markPopupDirty();
}

void Window::refreshPopupArea() {
    if (!popupShown_ && !popupFailed_ && onWayland()) updatePopupArea();
}

const SDL_Rect* Window::openPopup() const {
    if (doc_.menu && doc_.menu->isOpen()) return doc_.menu->openDropdown();
    if (ContextMenu* menu = openContextMenu()) return menu->openRect();
    if (focus_ && focus_->popup()) return focus_->popup();
    return toolTipRect();
}

void Window::syncPopup() {
    checkMenu();        // A dropdown that code has disabled closes before it is shown again
    checkContextMenu(); // So does a context menu
    // A context menu and the tooltip were placed in it as they opened
    if (!popupShown_ && ((doc_.menu && doc_.menu->isOpen()) || (!openContextMenu() && focus_ && focus_->popup()))) {
        refreshPopupArea();
    }
    if (popup_ && doc_.menu && doc_.menu->isOpen()) doc_.menu->setDropdownArea(popupArea_);
    if (!popupShown_ && !openPopup()) return;
    if (layoutDirty_) layoutWindow(laidOutSize_.x, laidOutSize_.y); // Popup placement is part of layout

    const SDL_Rect* rect = ensurePopup() ? openPopup() : nullptr;
    popupHoldsToolTip_   = rect && rect == toolTipRect();
    if (!rect) {
        if (popupShown_) {
            SDL_HideWindow(popup_);
            popupShown_ = false;
        }
        hideSubmenuPopups();
        return;
    }
    if (!popupShown_ || !SDL_RectsEqual(rect, &popupRect_)) {
        popupRect_ = *rect;
        const bool placed = placePopupWindow(popup_, popupRenderer_, popupRect_);
        popupRendererProps_ = placed ? SDL_GetRendererProperties(popupRenderer_) : 0;
        if (const SDL_WindowID id = placed ? SDL_GetWindowID(popup_) : 0; id != popupID_) { // Another window, hidden
            popupID_    = id;
            popupShown_ = false;
        }
        if (!placed) { // From now on popups are drawn inside the window
            popupFailed_ = true;
            if (doc_.menu) doc_.menu->dropdownInWindow = true;
            hideSubmenuPopups();
            updatePopupArea();
            dirty_ = true;
            return;
        }
        markPopupDirty();
    }
    if (!popupShown_) {
        SDL_ShowWindow(popup_);
        popupShown_ = true;
    }
    syncSubmenuPopups();
}

int Window::openMenuLevels() const {
    if (doc_.menu && doc_.menu->isOpen()) return doc_.menu->openLevels(); // As openPopup() picks
    if (ContextMenu* menu = openContextMenu()) return menu->openLevels();
    return 0;
}

const SDL_Rect* Window::openMenuLevel(int level) const {
    if (doc_.menu && doc_.menu->isOpen()) return doc_.menu->levelRect(level);
    if (ContextMenu* menu = openContextMenu()) return menu->levelRect(level);
    return nullptr;
}

void Window::renderMenuLevel(RenderContext& ctx, int level, SDL_Point origin) {
    if (doc_.menu && doc_.menu->isOpen()) {
        doc_.menu->renderLevel(ctx, level, origin);
    } else if (ContextMenu* menu = openContextMenu()) {
        menu->renderLevel(ctx, level, origin);
    }
}

void Window::syncSubmenuPopups() {
    const int submenus = popupHoldsToolTip_ ? 0 : std::max(openMenuLevels() - 1, 0);
    for (int i = 0; i < submenus; ++i) {
        if (i == static_cast<int>(submenuPopups_.size())) {
            SubmenuPopup popup;
            if (!createPopupWindow(popup.window, popup.renderer)) break; // The submenu works, unseen
            popup.rendererProps = SDL_GetRendererProperties(popup.renderer);
            popup.id            = SDL_GetWindowID(popup.window);
            submenuPopups_.push_back(popup);
        }
        SubmenuPopup& popup  = submenuPopups_[i];
        const SDL_Rect& rect = *openMenuLevel(i + 1);
        if (!popup.shown || !SDL_RectsEqual(&rect, &popup.rect)) {
            popup.rect = rect;
            const bool placed   = placePopupWindow(popup.window, popup.renderer, rect);
            popup.rendererProps = placed ? SDL_GetRendererProperties(popup.renderer) : 0;
            if (const SDL_WindowID id = placed ? SDL_GetWindowID(popup.window) : 0; id != popup.id) { // Another, hidden
                popup.id    = id;
                popup.shown = false;
            }
            if (!placed) break; // The submenu works, unseen
            markPopupDirty();
        }
        if (!popup.shown) {
            SDL_ShowWindow(popup.window); // Over the menu it overlaps, which was shown before it
            popup.shown = true;
        }
    }
    for (size_t i = static_cast<size_t>(submenus); i < submenuPopups_.size(); ++i) {
        if (!submenuPopups_[i].shown) continue;
        SDL_HideWindow(submenuPopups_[i].window);
        submenuPopups_[i].shown = false;
    }
}

void Window::hideSubmenuPopups() {
    for (SubmenuPopup& popup : submenuPopups_) {
        if (!popup.shown) continue;
        SDL_HideWindow(popup.window);
        popup.shown = false;
    }
}

bool Window::runPendingCommands() {
    bool ran = doc_.menu && doc_.menu->runPendingCommands();
    std::vector<Widget*> owners;
    owners.swap(commandOwners_); // Commands may queue more
    runningOwners_.push_back(&owners); // A command may remove an owner, e.g. Remove on a toolbar button: removing() nulls it
    for (Widget*& owner : owners) {
        if (ContextMenu* menu = owner ? contextMenuOf(*owner) : nullptr) ran |= menu->runPendingCommands();
        if (ContextMenu* menu = owner ? owner->dropdownMenu() : nullptr) ran |= menu->runPendingCommands();
        if (ContextMenu* menu = owner ? owner->partContextMenu() : nullptr) ran |= menu->runPendingCommands();
    }
    runningOwners_.pop_back();
    if (openContextMenu()) addCommandOwner(*contextOwner_); // Still open, or opened by a command
    return ran;
}

void Window::updateLayout() {
    if (!inLayout_ && layoutDirty_) layoutWindow(laidOutSize_.x, laidOutSize_.y);
}

void Window::layoutWindow(int w, int h) {
    layoutPasses(w, h);
    if (titleBar_ && titleBar_->leastWidth() != leastWidth_) updateMinimumSize();
}

void Window::layoutPasses(int w, int h) {
    // Callbacks raised during layout run once it is done; if they change
    // widgets, the window lays out again, a few times at most
    constexpr int kPasses = 4;
    for (int pass = 0; pass < kPasses; ++pass) {
        layoutTrees(w, h);
        if (notifications_.empty()) return;
        runNotifications();
        if (!layoutDirty_) return;
    }
}

void Window::layoutTrees(int w, int h) {
    inLayout_      = true;
    int contentTop = 0;
    if (titleBar_) { // Hidden in fullscreen: no size
        layoutTree(*titleBar_, {0, 0, w, scaled(TitleBar::kHeight, scale_)}, layoutCtx_);
        contentTop = titleBar_->bounds.h;
    }
    if (doc_.menu) {
        // A hidden menu bar keeps no row, and its trailing widget no bounds
        const int menuHeight = showsMenu() ? scaled(MenuBar::kHeight, scale_) : 0;
        layoutTree(*doc_.menu, {0, contentTop, w, menuHeight}, layoutCtx_);
        contentTop += menuHeight;
    }
    if (doc_.root) {
        layoutTree(*doc_.root, {0, contentTop, w, h - contentTop}, layoutCtx_);
    }
    if (ContextMenu* menu = openContextMenu()) menu->relayout(layoutCtx_); // Its items may have changed
    laidOutSize_ = {w, h};
    layoutDirty_ = false;
    inLayout_    = false;
}

// --- The widget trees ---
void Window::invalidated(bool layout) {
    dirty_ = true;
    if (layout) layoutDirty_ = true;
}

void Window::notify(Widget& widget, std::function<void()> callback) {
    if (!callback) return;
    if (inLayout_) {
        notifications_.emplace_back(&widget, std::move(callback));
    } else {
        callback();
    }
}

void Window::runNotifications() {
    Notifications due;
    due.swap(notifications_); // Callbacks may lay out again, raising more
    runningNotifications_.push_back(&due);
    for (size_t i = 0; i < due.size(); ++i) {
        if (due[i].first) due[i].second(); // Null once its widget was removed
    }
    runningNotifications_.pop_back();
}

void Window::notifyLater(Widget& widget, std::function<void()> callback) {
    if (callback) later_.emplace_back(&widget, std::move(callback));
}

void Window::runLater() {
    // Until none is left: one may raise another, which is as due as it was
    while (!later_.empty()) {
        Notifications due;
        due.swap(later_);
        runningNotifications_.push_back(&due);
        for (size_t i = 0; i < due.size(); ++i) {
            if (due[i].first) due[i].second(); // Null once its widget was removed
        }
        runningNotifications_.pop_back();
    }
    checkFocus(); // A callback may have disabled or hidden the focused widget
}

void Window::removing(Widget& subtree) {
    const auto inside = [&subtree](const Widget* widget) {
        for (; widget; widget = widget->parent()) {
            if (widget == &subtree) return true;
        }
        return false;
    };

    // Nothing inside stays pressed, dragged or hovered, should it go into
    // another tree (or window)
    subtree.letGo();
    app_.drag_->removing(subtree);
    if (inside(menuTarget_)) menuTarget_ = nullptr;

    // The focus goes to the nearest widget around it that can take it
    if (inside(focus_)) {
        focus_->closePopup();
        Widget* to = subtree.parent();
        while (to && !(to->acceptsFocus() && to->isEnabled())) to = to->parent();
        focusOn(to); // Clears the focus if there is none
    }
    if (inside(tipWidget_)) {
        hideToolTip(false);
        tipWidget_ = nullptr;
        tipMoved_  = true; // Looked up again where the pointer is
    }

    // Its context menus close and their commands don't run; menus around it
    // that targeted a widget in it target their own widget instead
    if (ContextMenu* menu = openContextMenu(); menu && (inside(contextOwner_) || inside(menu->target()))) {
        closeContextMenu();
    }
    if (inside(contextOwner_)) contextOwner_ = nullptr;
    commandOwners_.erase(std::remove_if(commandOwners_.begin(), commandOwners_.end(), inside), commandOwners_.end());
    for (std::vector<Widget*>* running : runningOwners_) {
        for (Widget*& owner : *running) {
            if (inside(owner)) owner = nullptr;
        }
    }
    std::vector<Widget*> pending = {doc_.root.get(), doc_.menu.get(), titleBar_.get()}; // The bars for their widgets
    while (!pending.empty()) {
        Widget* widget = pending.back();
        pending.pop_back();
        if (!widget || widget == &subtree) continue;
        if (ContextMenu* menu = widget->contextMenu(); menu && inside(menu->target_)) menu->target_ = widget;
        for (const auto& child : widget->getChildren()) pending.push_back(child.get());
    }

    // Widgets ticking in it stop; one that goes into a tree again starts again
    ticking_.erase(std::remove_if(ticking_.begin(), ticking_.end(),
                                  [&](Widget* widget) {
                                      if (!inside(widget)) return false;
                                      widget->ticking_ = false;
                                      return true;
                                  }),
                   ticking_.end());

    // Callbacks waiting for the end of a layout, and ids
    for (Notifications* batch : runningNotifications_) {
        for (auto& notification : *batch) {
            if (inside(notification.first)) notification.first = nullptr;
        }
    }
    for (auto& notification : notifications_) {
        if (inside(notification.first)) notification.first = nullptr;
    }
    for (auto& notification : later_) {
        if (inside(notification.first)) notification.first = nullptr;
    }
    for (auto it = doc_.idRegistry.begin(); it != doc_.idRegistry.end();) {
        it = inside(it->second) ? doc_.idRegistry.erase(it) : std::next(it);
    }
    dirty_ = true;
}

void Window::relayout() {
    int w, h;
    SDL_GetWindowSize(window_, &w, &h);
    if (layoutDirty_ || w != laidOutSize_.x || h != laidOutSize_.y) {
        layoutWindow(w, h);
    }
}

void Window::markPopupDirty() {
    if (popup_) {
        popupDirty_ = true;
    } else {
        dirty_ = true;
    }
}

void Window::paint() {
    if (!later_.empty()) runLater(); // Raised outside an event, by the app's own calls
    if (!dirty_ && !popupDirty_) return;
    if (layoutDirty_) layoutWindow(laidOutSize_.x, laidOutSize_.y);
    checkMenu();        // Code may have disabled the open menu
    checkContextMenu(); // Or the widget with the open context menu
    checkToolTip();     // Or hidden the widget with the tooltip
    checkFocus();       // Or switched tabs, disabled or hid the focused widget
    if (!later_.empty()) runLater(); // What the focus leaving a widget raised, before the repaint
    if (layoutDirty_) layoutWindow(laidOutSize_.x, laidOutSize_.y); // Moving the focus ended a tab rename

    updateTextInput();  // The text box may have moved (e.g. scrolled), or the focus started or stopped wanting text
    renderFrame(dirty_, dirty_ || popupDirty_);
    dirty_      = false;
    popupDirty_ = false;
}

void Window::renderFrame(bool main, bool popups) {
    const SDL_Color bg = background();
    if (main) {
        // None since the GPU device went and no renderer could be made: perhaps now
        if (!renderer_ && !createRenderer()) {
            SDL_ClearError();
            return;
        }
        SDL_SetRenderDrawColor(renderer_, bg.r, bg.g, bg.b, 255);
        SDL_RenderClear(renderer_);
        ctx_.focusVisible = focusVisible_;
        ctx_.windowActive = active_;
        if (doc_.root && doc_.root->isVisible()) {
            doc_.root->render(ctx_);
        }
        if (showsTitleBar()) {
            titleBar_->render(ctx_); // Drawn after the content so it never overlaps the chrome
        }
        if (showsMenu()) {
            doc_.menu->render(ctx_); // An in-window dropdown covers the content
        }
        if (!popup_) { // Without a popup window: over everything else
            if (ContextMenu* menu = openContextMenu()) {
                menu->renderMenu(ctx_, {0, 0}, true);
            } else if (focus_ && focus_->popup()) {
                focus_->renderPopup(ctx_, {0, 0});
            } else {
                toolTip_->render(ctx_, {0, 0});
            }
        }
        if (parent_) {
            // Dialogs share their parent's background: a border shows where they end
            strokeRoundedRect(renderer_, {0, 0, laidOutSize_.x, laidOutSize_.y}, 0, ctx_.theme.dialogBorder,
                              scaled(1, scale_));
        }
        SDL_RenderPresent(renderer_);
        renderedSize_ = laidOutSize_;
    }

    if (!popups) return;
    if (popupShown_) {
        RenderContext popupCtx = ctx_; // Same fonts and theme
        popupCtx.renderer      = popupRenderer_;
        popupCtx.rendererProps = popupRendererProps_;
        SDL_SetRenderDrawColor(popupRenderer_, bg.r, bg.g, bg.b, 255);
        SDL_RenderClear(popupRenderer_);
        const SDL_Point origin = {popupRect_.x, popupRect_.y};
        if (doc_.menu && doc_.menu->isOpen()) {
            doc_.menu->renderDropdown(popupCtx, origin);
        } else if (ContextMenu* menu = openContextMenu()) {
            menu->renderMenu(popupCtx, origin, false);
        } else if (focus_ && focus_->popup()) {
            focus_->renderPopup(popupCtx, origin);
        } else {
            toolTip_->render(popupCtx, origin);
        }
        SDL_RenderPresent(popupRenderer_);
    }
    for (size_t i = 0; i < submenuPopups_.size(); ++i) {
        SubmenuPopup& popup = submenuPopups_[i];
        if (!popup.shown) continue;
        RenderContext popupCtx = ctx_;
        popupCtx.renderer      = popup.renderer;
        popupCtx.rendererProps = popup.rendererProps;
        SDL_SetRenderDrawColor(popup.renderer, bg.r, bg.g, bg.b, 255);
        SDL_RenderClear(popup.renderer);
        renderMenuLevel(popupCtx, static_cast<int>(i) + 1, {popup.rect.x, popup.rect.y});
        SDL_RenderPresent(popup.renderer);
    }
}

SDL_HitTestResult SDLCALL Window::hitTest(SDL_Window*, const SDL_Point* point, void* data) {
    return static_cast<Window*>(data)->hitTestAt(*point);
}

SDL_HitTestResult Window::hitTestAt(SDL_Point at) const {
    if (!titleBar_ || !open_) return SDL_HITTEST_NORMAL;
    // While a menu or a popup has the input, a click anywhere (even on the title
    // bar or an edge) must reach it so it can close. With a dialog open, nothing
    // may move or resize the window, where the system doesn't disable it; nor
    // anything a fullscreen one.
    if (fullscreen_ || (doc_.menu && doc_.menu->capturesInput()) || (focus_ && focus_->popup()) || openContextMenu() ||
        hasDialog()) {
        return SDL_HITTEST_NORMAL;
    }
    int w, h;
    SDL_GetWindowSize(window_, &w, &h);
    const bool resizable = doc_.resizable && (SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) == 0;
    return chromeHitTest(*titleBar_, at.x, at.y, w, h, resizable);
}

} // namespace velo
