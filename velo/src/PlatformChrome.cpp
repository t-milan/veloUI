#include "PlatformChrome.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace velo::detail {

void prepareBorderlessWindow() {
    // Native windows act on the click that activates them (e.g. closing an inactive window)
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
}

#if defined(_WIN32)

namespace {

const wchar_t* const kPrevWndProcProp = L"velo.prevWndProc";

LRESULT CALLBACK chromeWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto prev = reinterpret_cast<WNDPROC>(GetPropW(hwnd, kPrevWndProcProp));

    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(prev));
        RemovePropW(hwnd, kPrevWndProcProp);
        return CallWindowProcW(prev, hwnd, msg, wParam, lParam);
    }

    if (msg == WM_GETMINMAXINFO) {
        // Windows pre-fills the maximized geometry with its defaults (work area plus
        // the frame overhang); SDL overwrites it with the full primary screen. Let SDL
        // apply min/max size limits, then put Windows' maximized geometry back.
        auto* info         = reinterpret_cast<MINMAXINFO*>(lParam);
        POINT maxSize      = info->ptMaxSize;
        POINT maxPosition  = info->ptMaxPosition;
        LRESULT result     = CallWindowProcW(prev, hwnd, msg, wParam, lParam);
        info->ptMaxSize     = maxSize;
        info->ptMaxPosition = maxPosition;
        return result;
    }

    return CallWindowProcW(prev, hwnd, msg, wParam, lParam);
}

} // namespace

void installBorderlessMaximizeFix(SDL_Window* window) {
    auto hwnd = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd) return;

    SetPropW(hwnd, kPrevWndProcProp, reinterpret_cast<HANDLE>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC)));
    SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&chromeWndProc));
}

void styleBorderlessWindow(SDL_Window* window, bool rounded) {
    auto hwnd = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd) return;
    // DWMWA_WINDOW_CORNER_PREFERENCE = DWMWCP_ROUND (the standard 8 px radius),
    // or DWMWCP_DONOTROUND. DWM clips all content, including the title bar, and
    // handles maximize/restore. Older Windows rejects the attribute and keeps
    // square corners.
    const DWORD kCornerPreference = 33;
    const int corners             = rounded ? 2 : 1;
    DwmSetWindowAttribute(hwnd, kCornerPreference, &corners, sizeof(corners));
}

void setDarkFrame(SDL_Window* window, bool dark) {
    auto hwnd = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd) return;
    // DWMWA_USE_IMMERSIVE_DARK_MODE; Windows before 10 20H1 rejects it
    const DWORD kImmersiveDarkMode = 20;
    const BOOL value               = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, kImmersiveDarkMode, &value, sizeof(value));
}

void styleDropdownPopup(SDL_Window* popup) {
    auto hwnd = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(popup), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd) return;
    // DWMWA_WINDOW_CORNER_PREFERENCE = DWMWCP_ROUNDSMALL, as Windows 11 menus use.
    // Older Windows rejects the attribute and keeps square corners.
    const DWORD kCornerPreference = 33;
    const int kRoundSmall         = 3;
    DwmSetWindowAttribute(hwnd, kCornerPreference, &kRoundSmall, sizeof(kRoundSmall));
}

bool isForegroundWindow(SDL_Window* window) {
    auto hwnd = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    return !hwnd || GetForegroundWindow() == hwnd;
}

#else

bool isForegroundWindow(SDL_Window*) { return true; }
void installBorderlessMaximizeFix(SDL_Window*) {}
void styleBorderlessWindow(SDL_Window*, bool) {}
void setDarkFrame(SDL_Window*, bool) {}
void styleDropdownPopup(SDL_Window*) {}

#endif

} // namespace velo::detail
