#include "velo/App.h"

#include "PlatformChrome.h"
#include "velo/Icon.h"

#include <iostream>

namespace velo {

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

// Event-driven SDL application loop
int App::run(const char* fontPath) {
    if (!fontPath) fontPath = defaultFontPath();

    if (SDL_Init(SDL_INIT_VIDEO) != 0 || TTF_Init() != 0) {
        std::cerr << "SDL/TTF Init Error: " << SDL_GetError() << "\n";
        return 1;
    }

    // Created hidden and shown just before the first paint: renderer creation
    // alone takes ~200 ms, which would otherwise show as an empty window
    const bool customChrome = doc_.customChrome;
    Uint32 windowFlags      = SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE;
    if (customChrome) {
        detail::prepareBorderlessWindow();
        windowFlags |= SDL_WINDOW_BORDERLESS;
    }

    // The document keeps its declared size; custom chrome adds the title bar above it
    window_ = SDL_CreateWindow(
        doc_.title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        doc_.width, doc_.height + (customChrome ? TitleBar::kHeight : 0), windowFlags
    );
    if (!window_) {
        std::cerr << "SDL_CreateWindow Error: " << SDL_GetError() << "\n";
        TTF_Quit();
        SDL_Quit();
        return 1;
    }

    // Hardware-accelerated with automatic fallback to software for very old PCs,
    // unless the markup asks for software. SDL_RENDER_DRIVER, if set, overrides both.
    SDL_Renderer* renderer = nullptr;
    if (doc_.renderer == RenderBackend::Hardware) {
        renderer = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    }
    if (!renderer) {
        renderer = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    TTF_Font* font = TTF_OpenFont(fontPath, 16);
    if (!font) {
        std::cerr << "Warning: Could not load font at '" << fontPath
                  << "'. Text will not render (" << TTF_GetError() << ").\n";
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
        SDL_SetWindowMinimumSize(window_, TitleBar::kButtonWidth * 3 + 120, TitleBar::kHeight + 60);
        detail::installBorderlessMaximizeFix(window_);
    } else if (icon) {
        SDL_FreeSurface(icon);
    }

    RenderContext ctx;
    ctx.renderer    = renderer;
    ctx.font        = font;
    ctx.theme       = theme_;
    ctx.captionFont = captionFont;
    ctx_            = &ctx;
    layoutCtx_.font = font;

    // Repaint while the user drags a window edge: Windows runs a modal loop during
    // resizing, so the main loop below doesn't get control back until release.
    SDL_AddEventWatch(&App::liveResizeWatch, this);

    bool running = true;

    // Initial paint
    relayout();
    SDL_ShowWindow(window_);
    renderFrame(ctx);
    dirty_ = false;

    // Demand-driven loop: sleeps at 0% CPU until an input or window event arrives
    SDL_Event event;
    while (running && SDL_WaitEvent(&event)) {
        do {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_WINDOWEVENT) {
                switch (event.window.event) {
                case SDL_WINDOWEVENT_SIZE_CHANGED:
                    relayout(); // No-op if the resize watch already laid out this size
                    dirty_ = true;
                    break;
                case SDL_WINDOWEVENT_EXPOSED:
                    dirty_ = true; // Repaint only: the size, and so the layout, is unchanged
                    break;
                case SDL_WINDOWEVENT_MAXIMIZED:
                case SDL_WINDOWEVENT_RESTORED:
                    if (titleBar_) {
                        titleBar_->setMaximized((SDL_GetWindowFlags(window_) & SDL_WINDOW_MAXIMIZED) != 0);
                        dirty_ = true;
                    }
                    break;
                case SDL_WINDOWEVENT_FOCUS_GAINED:
                case SDL_WINDOWEVENT_FOCUS_LOST:
                    if (titleBar_) {
                        titleBar_->setActive(event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED);
                        dirty_ = true;
                    }
                    break;
                case SDL_WINDOWEVENT_LEAVE: {
                    // SDL clamps the pointer's last position to the window edge when it
                    // leaves, which can leave an edge widget hovered (e.g. the close button
                    // after restoring from maximized). Tell widgets it is outside instead.
                    SDL_Event outside{};
                    outside.type            = SDL_MOUSEMOTION;
                    outside.motion.windowID = event.window.windowID;
                    outside.motion.x        = -1;
                    outside.motion.y        = -1;
                    dispatch(outside);
                    break;
                }
                default:
                    break;
                }
            } else {
                dispatch(event);
            }
        } while (SDL_PollEvent(&event)); // Drain queued events before rendering once

        if (dirty_ && running) {
            if (layoutDirty_) layoutWindow(laidOutSize_.x, laidOutSize_.y);
            renderFrame(ctx);
            dirty_ = false;
        }
    }

    SDL_DelEventWatch(&App::liveResizeWatch, this);
    ctx_ = nullptr;

    // Destroy widgets (and their cached SDL_Textures) BEFORE destroying the renderer
    titleBar_.reset();
    doc_.root.reset();
    doc_.idRegistry.clear();
    if (captionFont) TTF_CloseFont(captionFont);
    if (font) TTF_CloseFont(font);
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
    titleBar_->onClose = []() {
        SDL_Event quit{};
        quit.type = SDL_QUIT;
        SDL_PushEvent(&quit);
    };
}

void App::dispatch(const SDL_Event& event) {
    if (titleBar_) dirty_ |= titleBar_->handleEvent(event);
    if (doc_.root) dirty_ |= doc_.root->handleEvent(event);
}

void App::layoutWindow(int w, int h) {
    int contentTop = 0;
    if (titleBar_) {
        titleBar_->layout({0, 0, w, TitleBar::kHeight});
        contentTop = TitleBar::kHeight;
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
        titleBar_->render(ctx); // Drawn last so content never overlaps the chrome
    }
    SDL_RenderPresent(ctx.renderer);
}

SDL_HitTestResult SDLCALL App::hitTest(SDL_Window* window, const SDL_Point* point, void* data) {
    auto* self = static_cast<App*>(data);
    int w, h;
    SDL_GetWindowSize(window, &w, &h);
    bool resizable = (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) == 0;
    return chromeHitTest(*self->titleBar_, point->x, point->y, w, h, resizable);
}

int SDLCALL App::liveResizeWatch(void* data, SDL_Event* event) {
    auto* self = static_cast<App*>(data);
    if (event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_SIZE_CHANGED && self->ctx_) {
        self->layoutWindow(event->window.data1, event->window.data2);
        self->renderFrame(*self->ctx_);
    }
    return 0;
}

} // namespace velo
