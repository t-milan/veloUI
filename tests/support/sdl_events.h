#pragma once

// Helpers for tests that drive real windows with synthetic SDL events. The
// fixture selects SDL's offscreen "dummy" video driver, so real windows and the
// software renderer work without anything appearing on screen. Events are
// queued; Application::processEvents() delivers them.

#include <velo/Application.h>

namespace sdltest {

struct OffscreenVideo {
    OffscreenVideo() { SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy"); }
};

// Animations are off, whatever the system's setting, so scrolling jumps at
// once; a test of an animation turns them on and drives its ticks itself
struct AppFixture {
    AppFixture() { app.setAnimations(false); }
    OffscreenVideo video; // Before the Application initializes SDL
    velo::Application app;
};

inline SDL_WindowID idOf(velo::Window& window) { return SDL_GetWindowID(window.sdlWindow()); }

inline void push(SDL_Event e) { SDL_PushEvent(&e); }

inline void mouseButton(velo::Window& window, Uint32 type, int x, int y, Uint8 button = SDL_BUTTON_LEFT) {
    SDL_Event e{};
    e.type            = type;
    e.button.windowID = idOf(window);
    e.button.button   = button;
    e.button.down     = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.x        = static_cast<float>(x);
    e.button.y        = static_cast<float>(y);
    push(e);
}

inline void click(velo::Window& window, int x, int y) {
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, x, y);
}

inline void rightClick(velo::Window& window, int x, int y) {
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, x, y, SDL_BUTTON_RIGHT);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, x, y, SDL_BUTTON_RIGHT);
}

inline void mouseMove(velo::Window& window, int x, int y) {
    SDL_Event e{};
    e.type            = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = idOf(window);
    e.motion.x        = static_cast<float>(x);
    e.motion.y        = static_cast<float>(y);
    push(e);
}

// The wheel turned notches away from the user, with the pointer at x, y
inline void wheelAt(velo::Window& window, int notches, int x, int y,
                    SDL_MouseWheelDirection direction = SDL_MOUSEWHEEL_NORMAL) {
    SDL_Event e{};
    e.type            = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.windowID  = idOf(window);
    e.wheel.y         = static_cast<float>(notches);
    e.wheel.integer_y = notches;
    e.wheel.direction = direction;
    e.wheel.mouse_x   = static_cast<float>(x);
    e.wheel.mouse_y   = static_cast<float>(y);
    push(e);
}

inline void wheel(velo::Window& window, int notches) { wheelAt(window, notches, 0, 0); }



inline void clickCenter(velo::Window& window, const char* id) {
    if (auto* widget = window.getById<velo::Widget>(id)) {
        click(window, widget->bounds.x + widget->bounds.w / 2, widget->bounds.y + widget->bounds.h / 2);
    }
}

inline void key(velo::Window& window, SDL_Keycode code, bool down, SDL_Keymod mod = SDL_KMOD_NONE) {
    SDL_Event e{};
    e.type         = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.windowID = idOf(window);
    e.key.key      = code;
    e.key.mod      = mod;
    e.key.down     = down;
    push(e);
}

// Key down only
inline void press(velo::Window& window, SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
    key(window, code, true, mod);
}

// Key down and up
inline void tap(velo::Window& window, SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
    key(window, code, true, mod);
    key(window, code, false, mod);
}

// Text input as SDL sends it after a key press; utf8 must outlive the event (a literal)
inline void typeText(velo::Window& window, const char* utf8) {
    SDL_Event e{};
    e.type          = SDL_EVENT_TEXT_INPUT;
    e.text.windowID = idOf(window);
    e.text.text     = utf8;
    push(e);
}

inline void windowEvent(velo::Window& window, Uint32 type) {
    SDL_Event e{};
    e.type            = type;
    e.window.windowID = idOf(window);
    push(e);
}

inline void requestClose(velo::Window& window) { windowEvent(window, SDL_EVENT_WINDOW_CLOSE_REQUESTED); }

} // namespace sdltest
