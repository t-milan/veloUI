#include "velo/Application.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

namespace velo {

Application::Application(const char* fontPath, std::optional<Theme> theme)
    : theme_(theme.value_or(Theme{})), followSystemTheme_(!theme), fontPath_(fontPath ? fontPath : defaultFontPath()) {
    // SDL3 makes Windows processes per-monitor DPI aware (permonitorv2), and
    // VeloUI scales every window for its monitor. SDL_WINDOWS_DPI_AWARENESS=unaware
    // in the environment opts out: Windows then scales the windows as bitmaps.

    // VeloUI decides when to quit: SDL would also quit when the user closes the
    // last window while its onCloseRequested wants to keep it open
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
    }
    if (!TTF_Init()) {
        std::string error = SDL_GetError();
        SDL_Quit();
        throw std::runtime_error("TTF_Init failed: " + error);
    }
    if (followSystemTheme_) theme_ = Theme::system(); // Needs SDL's video subsystem

    if (const char* factor = SDL_getenv("VELO_SCALE")) setScaleFactor(static_cast<float>(SDL_atof(factor)));
    fontsFor(1.0f); // Reports a font that can't be loaded now rather than with the first window

    // Repaint while the user drags a window edge: Windows runs a modal loop during
    // resizing, so the event loop doesn't get control back until release.
    SDL_AddEventWatch(&Application::liveResizeWatch, this);
}

Application::~Application() {
    SDL_RemoveEventWatch(&Application::liveResizeWatch, this);
    // Newest first: dialogs go before the windows they belong to
    while (!windows_.empty()) windows_.pop_back();
    for (const Fonts& fonts : fonts_) {
        if (fonts.captionFont) TTF_CloseFont(fonts.captionFont);
        if (fonts.font) TTF_CloseFont(fonts.font);
    }
    TTF_Quit();
    SDL_Quit();
}

const char* Application::defaultFontPath() {
#if defined(_WIN32)
    // Segoe UI Variable is Windows 11's UI font; Windows 10 has Segoe UI
    static const char* const kVariable = "C:/Windows/Fonts/SegUIVar.ttf";
    return SDL_GetPathInfo(kVariable, nullptr) ? kVariable : "C:/Windows/Fonts/segoeui.ttf";
#elif defined(__APPLE__)
    return "/System/Library/Fonts/Supplemental/Arial.ttf";
#else
    return "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
}

const Application::Fonts& Application::fontsFor(float scale) {
    for (const Fonts& fonts : fonts_) {
        if (fonts.scale == scale) return fonts;
    }
    // Text is 16 px and the chrome's 13 px in logical pixels; SDL_ttf takes
    // fractional sizes, so 150% gets a 24 px font rather than scaled-up text
    Fonts fonts;
    fonts.scale = scale;
    if (!fontFailed_) {
        fonts.font = TTF_OpenFont(fontPath_.c_str(), 16.0f * scale);
        if (!fonts.font) {
            fontFailed_ = true;
            std::cerr << "Warning: Could not load font at '" << fontPath_ << "'. Text will not render ("
                      << SDL_GetError() << ").\n";
        }
        fonts.captionFont = fonts.font ? TTF_OpenFont(fontPath_.c_str(), 13.0f * scale) : nullptr;
    }
    fonts_.push_back(fonts);
    return fonts_.back();
}

void Application::setScaleFactor(float factor) {
    if (!(factor > 0.0f)) factor = 1.0f; // Also NaN, e.g. an unparseable VELO_SCALE
    scaleFactor_ = SDL_clamp(factor, 0.5f, 4.0f);
    for (const auto& window : windows_) {
        if (window->open_) window->updateScale(true);
    }
}

SDL_Renderer* Application::createGpuRenderer(SDL_Window* window) {
    SDL_Renderer* renderer = nullptr;
#if defined(_WIN32)
    if (!SDL_GetHint(SDL_HINT_RENDER_DRIVER)) renderer = SDL_CreateRenderer(window, "direct3d");
#endif
    if (!renderer) renderer = SDL_CreateRenderer(window, nullptr); // SDL's choice, or SDL_RENDER_DRIVER
    return renderer;
}

Window& Application::createWindow(std::string_view markup) {
    return createWindow(UIFactory::loadFromMarkup(markup));
}

Window& Application::createWindow(UIDocument document) {
    return addWindow(std::move(document), nullptr);
}

Window& Application::addWindow(UIDocument document, Window* parent) {
    windows_.push_back(std::unique_ptr<Window>(new Window(*this, std::move(document), parent)));
    return *windows_.back();
}

int Application::run() {
    // Demand-driven loop: sleeps at 0% CPU until an input or window event arrives,
    // or a widget's timed state (a caret blink) is due
    while (processEvents()) {
        const Uint64 due = nextTick();
        const Uint64 now = SDL_GetTicks();
        if (!due) {
            SDL_WaitEvent(nullptr);
        } else if (due > now) {
            SDL_WaitEventTimeout(nullptr, static_cast<Sint32>(std::min<Uint64>(due - now, SDL_MAX_SINT32)));
        }
    }

    // After quit(), close what is still open, so every onClosed runs
    for (size_t i = windows_.size(); i-- > 0;) {
        if (i < windows_.size() && windows_[i]->open_) windows_[i]->close();
    }
    destroyClosedWindows();
    return 0;
}

bool Application::processEvents() {
    // Nothing to run (e.g. run() without a window)
    if (std::none_of(windows_.begin(), windows_.end(), [](const auto& w) { return w->open_ && !w->parent_; })) {
        quitting_ = true;
    }

    SDL_Event event;
    while (!quitting_ && SDL_PollEvent(&event)) {
        handleEvent(event);
    }

    // Indexed loops: windows may open (dialogs) while these run
    const Uint64 now = SDL_GetTicks();
    for (size_t i = 0; i < windows_.size() && !quitting_; ++i) {
        Window& window = *windows_[i];
        if (!window.open_) continue;
        window.tick(now);
        window.syncPopup();
        window.paint();
    }

    // Menu commands run once the closed menu is on screen, so a command that
    // blocks (e.g. a native message box) doesn't leave a stale dropdown behind it
    for (size_t i = 0; i < windows_.size() && !quitting_; ++i) {
        Window& window = *windows_[i];
        if (window.open_ && window.runPendingCommands()) {
            for (size_t j = 0; j < windows_.size(); ++j) {
                if (windows_[j]->open_) windows_[j]->paint();
            }
        }
    }

    destroyClosedWindows();
    return !quitting_;
}

void Application::quit() {
    quitting_ = true;
}

void Application::setTheme(const Theme& theme) {
    followSystemTheme_ = false;
    applyTheme(theme);
}

void Application::followSystemTheme() {
    followSystemTheme_ = true;
    applyTheme(Theme::system());
}

void Application::applyTheme(const Theme& theme) {
    theme_ = theme;
    for (const auto& window : windows_) {
        if (window->open_) window->applyTheme(theme_);
    }
}

Uint64 Application::nextTick() const {
    Uint64 due = 0;
    for (const auto& window : windows_) {
        const Uint64 next = window->nextTick();
        if (next && (!due || next < due)) due = next;
    }
    return due;
}

Window* Application::findWindow(SDL_WindowID id) const {
    if (!id) return nullptr;
    for (const auto& window : windows_) {
        if (!window->open_) continue;
        if (SDL_GetWindowID(window->window_) == id || (window->popup_ && window->popupID_ == id)) {
            return window.get();
        }
    }
    return nullptr;
}

void Application::handleEvent(const SDL_Event& event) {
    SDL_WindowID id = 0;
    if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST) {
        id = event.window.windowID;
    } else {
        switch (event.type) {
        case SDL_EVENT_QUIT: // E.g. the user logs off
            quit();
            return;
        case SDL_EVENT_SYSTEM_THEME_CHANGED: // The user switched between dark and light mode
            if (followSystemTheme_) applyTheme(Theme::system());
            return;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:            id = event.key.windowID; break;
        case SDL_EVENT_MOUSE_MOTION:      id = event.motion.windowID; break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:   id = event.button.windowID; break;
        case SDL_EVENT_MOUSE_WHEEL:       id = event.wheel.windowID; break;
        case SDL_EVENT_TEXT_INPUT:        id = event.text.windowID; break;
        default:                          return;
        }
    }
    if (Window* window = findWindow(id)) window->handleEvent(event);
}

void Application::windowClosed(Window& window) {
    if (window.parent_) return;
    const bool topLevelOpen = std::any_of(windows_.begin(), windows_.end(), [](const auto& w) {
        return w->open_ && !w->parent_;
    });
    if (!topLevelOpen) quit();
}

void Application::destroyClosedWindows() {
    // Dialogs before the windows they belong to: SDL destroys a window's child
    // windows along with it
    for (bool removed = true; removed;) {
        removed = false;
        for (auto it = windows_.begin(); it != windows_.end(); ++it) {
            Window* window = it->get();
            const bool hasChildren = std::any_of(windows_.begin(), windows_.end(), [window](const auto& w) {
                return w->parent_ == window;
            });
            if (!window->open_ && !hasChildren) {
                windows_.erase(it);
                removed = true;
                break;
            }
        }
    }
}

bool SDLCALL Application::liveResizeWatch(void* data, SDL_Event* event) {
    if (event->type == SDL_EVENT_WINDOW_RESIZED) {
        auto* self     = static_cast<Application*>(data);
        Window* window = self->findWindow(event->window.windowID);
        // Not for the dropdown popup, which has its own size
        if (window && SDL_GetWindowID(window->window_) == event->window.windowID) {
            window->layoutWindow(event->window.data1, event->window.data2);
            window->renderFrame();
        }
    }
    return true; // Event watches can't drop events; the value is ignored
}

} // namespace velo
