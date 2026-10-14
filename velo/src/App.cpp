#include "velo/App.h"

#include "PlatformChrome.h"
#include "velo/Icon.h"

#include <iostream>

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

} // namespace

// Layout needs font metrics, so the first layout happens in run()
App::App(std::string_view markup, const Theme& theme) : theme_(theme) {
    doc_ = UIFactory::loadFromMarkup(markup, theme_);
}

const char* App::defaultFontPath() {
#if defined(_WIN32)
    return "C:/Windows/Fonts/segoeui.ttf";
#elif defined(__APPLE__)
    return "/System/Library/Fonts/Supplemental/Arial.ttf";
#else
    return "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
}

SDL_Renderer* App::createGpuRenderer(SDL_Window* window) {
    SDL_Renderer* renderer = nullptr;
#if defined(_WIN32)
    if (!SDL_GetHint(SDL_HINT_RENDER_DRIVER)) renderer = SDL_CreateRenderer(window, "direct3d");
#endif
    if (!renderer) renderer = SDL_CreateRenderer(window, nullptr); // SDL's choice, or SDL_RENDER_DRIVER
    return renderer;
}

// Event-driven SDL application loop
int App::run(const char* fontPath) {
    if (!fontPath) fontPath = defaultFontPath();

    // SDL3 makes Windows processes per-monitor DPI aware, so on a scaled display
    // the UI would be drawn at its unscaled pixel size. Until VeloUI scales itself,
    // let Windows scale the window, as with SDL2. An environment variable of the
    // same name (e.g. "permonitorv2") still takes precedence.
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "unaware");

    if (!SDL_Init(SDL_INIT_VIDEO) || !TTF_Init()) {
        std::cerr << "SDL/TTF Init Error: " << SDL_GetError() << "\n";
        return 1;
    }

    // Created hidden and shown just before the first paint, so renderer creation
    // never shows as an empty window
    const bool customChrome     = doc_.customChrome;
    SDL_WindowFlags windowFlags = SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE;
    if (customChrome) {
        detail::prepareBorderlessWindow();
        windowFlags |= SDL_WINDOW_BORDERLESS;
    }

    // The document keeps its declared size; custom chrome and a menu bar add their height above it
    const int chromeHeight = (customChrome ? TitleBar::kHeight : 0) + (doc_.menu ? MenuBar::kHeight : 0);
    window_ = SDL_CreateWindow(doc_.title.c_str(), doc_.width, doc_.height + chromeHeight, windowFlags);
    if (!window_) {
        std::cerr << "SDL_CreateWindow Error: " << SDL_GetError() << "\n";
        TTF_Quit();
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    // A GPU renderer with vsync, falling back to software for very old PCs, unless
    // the markup asks for software. SDL_RENDER_DRIVER, if set, overrides both.
    const bool driverOverride = SDL_GetHint(SDL_HINT_RENDER_DRIVER) != nullptr;
    SDL_Renderer* renderer    = nullptr;
    if (driverOverride || doc_.renderer == RenderBackend::Hardware) {
        renderer = createGpuRenderer(window_);
        if (renderer) SDL_SetRenderVSync(renderer, 1);
    }
    if (!renderer) {
        renderer = SDL_CreateRenderer(window_, SDL_SOFTWARE_RENDERER);
    }
    if (!renderer) {
        std::cerr << "SDL_CreateRenderer Error: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        TTF_Quit();
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    TTF_Font* font = TTF_OpenFont(fontPath, 16);
    if (!font) {
        std::cerr << "Warning: Could not load font at '" << fontPath
                  << "'. Text will not render (" << SDL_GetError() << ").\n";
    }
    TTF_Font* captionFont = font ? TTF_OpenFont(fontPath, 13) : nullptr;

    // Window icon (taskbar, Alt+Tab, and the custom title bar)
    SDL_Surface* icon = nullptr;
    if (!doc_.iconPath.empty()) {
        icon = SDL_LoadBMP(doc_.iconPath.c_str());
        if (!icon) {
            std::cerr << "Warning: Could not load icon '" << doc_.iconPath << "' (" << SDL_GetError() << ").\n";
        }
    }
    if (!icon) icon = createDefaultIcon(32, theme_.btnNormal);
    if (icon) SDL_SetWindowIcon(window_, icon);

    if (customChrome) {
        createTitleBar();
        titleBar_->setIcon(icon); // Title bar takes ownership
        SDL_SetWindowHitTest(window_, &App::hitTest, this);
        SDL_SetWindowMinimumSize(window_, TitleBar::kButtonWidth * 3 + 120, chromeHeight + 60);
        detail::installBorderlessMaximizeFix(window_);
    } else if (icon) {
        SDL_DestroySurface(icon);
    }

    RenderContext ctx;
    ctx.renderer    = renderer;
    ctx.font        = font;
    ctx.theme       = theme_;
    ctx.captionFont = captionFont;
    ctx_            = &ctx;
    layoutCtx_.font        = font;
    layoutCtx_.captionFont = captionFont;

    if (doc_.menu) createDropdownPopup();

    // Repaint while the user drags a window edge: Windows runs a modal loop during
    // resizing, so the main loop below doesn't get control back until release.
    SDL_AddEventWatch(&App::liveResizeWatch, this);

    bool running = true;
    auto paint   = [&]() {
        if (layoutDirty_) layoutWindow(laidOutSize_.x, laidOutSize_.y);
        renderFrame(ctx);
        dirty_ = false;
    };

    // Initial paint
    relayout();
    SDL_ShowWindow(window_);
    renderFrame(ctx);
    dirty_ = false;

    // Demand-driven loop: sleeps at 0% CPU until an input or window event arrives
    SDL_Event event;
    while (running && SDL_WaitEvent(&event)) {
        do {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (isPopupEvent(event)) {
                if (event.type == SDL_EVENT_WINDOW_EXPOSED) {
                    dirty_ = true;
                } else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
                    pointerLeft(); // Clears the item highlight
                } else if (event.type < SDL_EVENT_WINDOW_FIRST || event.type > SDL_EVENT_WINDOW_LAST) {
                    dispatch(event);
                }
            } else if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST) {
                switch (event.type) {
                case SDL_EVENT_WINDOW_MOVED:
                case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                    updateDropdownArea();
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                    relayout(); // No-op if the resize watch already laid out this size
                    dirty_ = true;
                    break;
                case SDL_EVENT_WINDOW_EXPOSED:
                    dirty_ = true; // Repaint only: the size, and so the layout, is unchanged
                    break;
                case SDL_EVENT_WINDOW_MAXIMIZED:
                case SDL_EVENT_WINDOW_RESTORED:
                    if (titleBar_) {
                        titleBar_->setMaximized((SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) != 0);
                        dirty_ = true;
                    }
                    break;
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    if (titleBar_) {
                        titleBar_->setActive(event.type == SDL_EVENT_WINDOW_FOCUS_GAINED);
                        dirty_ = true;
                    }
                    if (doc_.menu && event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                        doc_.menu->close(); // Native menus close when the window is deactivated
                        dirty_ = true;
                    }
                    break;
                case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                    pointerLeft();
                    break;
                default:
                    break;
                }
            } else {
                dispatch(event);
            }
        } while (SDL_PollEvent(&event)); // Drain queued events before rendering once

        if (running) syncDropdownPopup();
        if (dirty_ && running) paint();

        // Menu commands run once the closed menu is on screen, so a command that
        // blocks (e.g. a message box) doesn't leave a stale dropdown behind it
        if (doc_.menu && running && doc_.menu->runPendingCommands() && dirty_) paint();
    }

    SDL_RemoveEventWatch(&App::liveResizeWatch, this);
    ctx_ = nullptr;

    // Destroy widgets (and their cached SDL_Textures) BEFORE destroying the renderer
    titleBar_.reset();
    doc_.menu.reset();
    doc_.root.reset();
    doc_.idRegistry.clear();
    if (captionFont) TTF_CloseFont(captionFont);
    if (font) TTF_CloseFont(font);
    if (popup_) {
        SDL_DestroyRenderer(popupRenderer_);
        SDL_DestroyWindow(popup_);
        popup_         = nullptr;
        popupRenderer_ = nullptr;
        popupShown_    = false;
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    TTF_Quit();
    SDL_Quit();
    return 0;
}

void App::createTitleBar() {
    titleBar_ = std::make_unique<TitleBar>(doc_.title);

    SDL_Window* window          = window_;
    titleBar_->onMinimize       = [window]() { SDL_MinimizeWindow(window); };
    titleBar_->onToggleMaximize = [window]() {
        if (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) {
            SDL_RestoreWindow(window);
        } else {
            SDL_MaximizeWindow(window);
        }
    };
    titleBar_->onClose = &App::quit;
}

void App::quit() {
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
}

// SDL clamps the pointer's last position to the window edge when it leaves,
// which can leave an edge widget hovered (e.g. the close button after restoring
// from maximized), so widgets are told it is outside instead. While the dropdown
// popup is shown, dispatch() replaces that with the pointer's actual position.
void App::pointerLeft() {
    dispatch(pointerOutside(SDL_GetWindowID(window_)));
}

// The dropdown popup never takes focus, so this is its mouse and window events
bool App::isPopupEvent(const SDL_Event& event) const {
    if (!popup_) return false;
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:      return event.motion.windowID == popupID_;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:   return event.button.windowID == popupID_;
    case SDL_EVENT_MOUSE_WHEEL:       return event.wheel.windowID == popupID_;
    default:
        return event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST &&
               event.window.windowID == popupID_;
    }
}

void App::dispatch(const SDL_Event& input) {
    SDL_Event event = input;
    if (popupShown_ && (event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                        event.type == SDL_EVENT_MOUSE_BUTTON_UP)) {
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
            event.motion.x = x;
            event.motion.y = y;
            event.motion.windowID = SDL_GetWindowID(window_);
        } else {
            event.button.x = x;
            event.button.y = y;
            event.button.windowID = SDL_GetWindowID(window_);
        }
    } else if (isPopupEvent(event)) {
        // Late input from the popup after it was hidden: into window coordinates
        // like all menu geometry
        const SDL_WindowID windowID = SDL_GetWindowID(window_);
        if (event.type == SDL_EVENT_MOUSE_MOTION) {
            event.motion.x += static_cast<float>(popupRect_.x);
            event.motion.y += static_cast<float>(popupRect_.y);
            event.motion.windowID = windowID;
        } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            event.button.x += static_cast<float>(popupRect_.x);
            event.button.y += static_cast<float>(popupRect_.y);
            event.button.windowID = windowID;
        }
    }

    if (MenuBar* menu = doc_.menu.get()) {
        // While a menu is open or has keyboard focus, input belongs to it alone,
        // including the click outside that closes it
        const bool captured = menu->capturesInput();
        dirty_ |= menu->handleEvent(event);
        if (captured) return;
        if (menu->capturesInput()) {
            // Just opened: nothing under the menu stays hovered or pressed
            const SDL_Event outside = pointerOutside(SDL_GetWindowID(window_));
            if (titleBar_) titleBar_->handleEvent(outside);
            if (doc_.root) doc_.root->handleEvent(outside);
            dirty_ = true;
            return;
        }
    }
    if (titleBar_) dirty_ |= titleBar_->handleEvent(event);
    if (doc_.root) dirty_ |= doc_.root->handleEvent(event);
}

// Dropdowns go in a popup window so they can extend past the window's edges.
// It never takes focus (keys stay with the main window, which stays active) and
// uses the software renderer: ~0.2 ms to create and a few MB, where a GPU
// renderer would take ~170 ms and tens of MB for a small, rarely drawn window.
// If it can't be created, dropdowns are drawn inside the window instead.
void App::createDropdownPopup() {
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, window_);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_MENU_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FOCUSABLE_BOOLEAN, false);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_CONSTRAIN_POPUP_BOOLEAN, false); // MenuBar places it
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIDDEN_BOOLEAN, true);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, 0); // Relative to the main window
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, 0);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, 1);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, 1);
    popup_ = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    if (popup_) popupRenderer_ = SDL_CreateRenderer(popup_, SDL_SOFTWARE_RENDERER);
    if (!popupRenderer_) {
        std::cerr << "Warning: Menus are drawn inside the window (no popup window: " << SDL_GetError() << ").\n";
        if (popup_) SDL_DestroyWindow(popup_);
        popup_ = nullptr;
        return;
    }
    SDL_SetRenderDrawBlendMode(popupRenderer_, SDL_BLENDMODE_BLEND);
    popupID_ = SDL_GetWindowID(popup_);
    detail::styleDropdownPopup(popup_);

    doc_.menu->dropdownInWindow = false;
    updateDropdownArea();
}

void App::updateDropdownArea() {
    if (!popup_) return;
    SDL_Rect usable;
    int x, y;
    const SDL_DisplayID display = SDL_GetDisplayForWindow(window_);
    if (display && SDL_GetDisplayUsableBounds(display, &usable) && SDL_GetWindowPosition(window_, &x, &y)) {
        doc_.menu->setDropdownArea({usable.x - x, usable.y - y, usable.w, usable.h});
        dirty_ = true;
    }
}

void App::syncDropdownPopup() {
    if (!popup_) return;
    if (layoutDirty_) layoutWindow(laidOutSize_.x, laidOutSize_.y); // Dropdown placement is part of layout

    const SDL_Rect* dropdown = doc_.menu->openDropdown();
    if (!dropdown) {
        if (popupShown_) {
            SDL_HideWindow(popup_);
            popupShown_ = false;
        }
        return;
    }
    if (!popupShown_ || !SDL_RectsEqual(dropdown, &popupRect_)) {
        popupRect_ = *dropdown;
        SDL_SetWindowPosition(popup_, popupRect_.x, popupRect_.y); // Relative to the main window
        SDL_SetWindowSize(popup_, popupRect_.w, popupRect_.h);
        dirty_ = true;
    }
    if (!popupShown_) {
        SDL_ShowWindow(popup_);
        popupShown_ = true;
    }
}

void App::layoutWindow(int w, int h) {
    int contentTop = 0;
    if (titleBar_) {
        titleBar_->layout({0, 0, w, TitleBar::kHeight});
        contentTop = TitleBar::kHeight;
    }
    if (doc_.menu) {
        layoutTree(*doc_.menu, {0, contentTop, w, MenuBar::kHeight}, layoutCtx_);
        contentTop += MenuBar::kHeight;
    }
    if (doc_.root) {
        layoutTree(*doc_.root, {0, contentTop, w, h - contentTop}, layoutCtx_);
    }
    laidOutSize_ = {w, h};
    layoutDirty_ = false;
}

void App::relayout() {
    int w, h;
    SDL_GetWindowSize(window_, &w, &h);
    if (layoutDirty_ || w != laidOutSize_.x || h != laidOutSize_.y) {
        layoutWindow(w, h);
    }
}

void App::renderFrame(RenderContext& ctx) {
    SDL_SetRenderDrawColor(ctx.renderer, doc_.bgColor.r, doc_.bgColor.g, doc_.bgColor.b, 255);
    SDL_RenderClear(ctx.renderer);
    if (doc_.root) {
        doc_.root->render(ctx);
    }
    if (titleBar_) {
        titleBar_->render(ctx); // Drawn after the content so it never overlaps the chrome
    }
    if (doc_.menu) {
        doc_.menu->render(ctx); // Last: an in-window dropdown covers the content
    }
    SDL_RenderPresent(ctx.renderer);

    if (popupShown_) {
        RenderContext popupCtx = ctx; // Same fonts and theme
        popupCtx.renderer      = popupRenderer_;
        SDL_SetRenderDrawColor(popupRenderer_, doc_.bgColor.r, doc_.bgColor.g, doc_.bgColor.b, 255);
        SDL_RenderClear(popupRenderer_);
        doc_.menu->renderDropdown(popupCtx, {popupRect_.x, popupRect_.y});
        SDL_RenderPresent(popupRenderer_);
    }
}

SDL_HitTestResult SDLCALL App::hitTest(SDL_Window* window, const SDL_Point* point, void* data) {
    auto* self = static_cast<App*>(data);
    // While a menu has the input, a click anywhere (even on the title bar or an
    // edge) must reach it so it can close
    if (self->doc_.menu && self->doc_.menu->capturesInput()) return SDL_HITTEST_NORMAL;
    int w, h;
    SDL_GetWindowSize(window, &w, &h);
    bool resizable = (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) == 0;
    return chromeHitTest(*self->titleBar_, point->x, point->y, w, h, resizable);
}

bool SDLCALL App::liveResizeWatch(void* data, SDL_Event* event) {
    auto* self = static_cast<App*>(data);
    if (event->type == SDL_EVENT_WINDOW_RESIZED && event->window.windowID == SDL_GetWindowID(self->window_) &&
        self->ctx_) {
        self->layoutWindow(event->window.data1, event->window.data2);
        self->renderFrame(*self->ctx_);
    }
    return true; // Event watches can't drop events; the value is ignored
}

} // namespace velo
