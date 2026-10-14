#include "PlatformChrome.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <SDL_syswm.h>
#endif

namespace velo::detail {

void prepareBorderlessWindow() {
    SDL_SetHint("SDL_BORDERLESS_WINDOWED_STYLE", "1");
    SDL_SetHint("SDL_BORDERLESS_RESIZABLE_STYLE", "1");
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

    if (msg == WM_NCCALCSIZE && wParam == TRUE && IsZoomed(hwnd)) {
        // A maximized window overhangs its monitor by the (normally invisible) frame
        // thickness. Without a frame that overhang would be client area, pushing the
        // title bar's top and the close button off-screen, so clip the client area
        // to the monitor's work area.
        auto* params        = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
        MONITORINFO monitor = {};
        monitor.cbSize      = sizeof(monitor);
        RECT client;
        if (GetMonitorInfoW(MonitorFromRect(&params->rgrc[0], MONITOR_DEFAULTTONEAREST), &monitor) &&
            IntersectRect(&client, &params->rgrc[0], &monitor.rcWork)) {
            params->rgrc[0] = client;
        }
        return 0;
    }

    return CallWindowProcW(prev, hwnd, msg, wParam, lParam);
}

} // namespace

void installBorderlessMaximizeFix(SDL_Window* window) {
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_WINDOWS) return;

    HWND hwnd = info.info.win.window;
    SetPropW(hwnd, kPrevWndProcProp, reinterpret_cast<HANDLE>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC)));
    SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&chromeWndProc));
}

#else

void installBorderlessMaximizeFix(SDL_Window*) {}

#endif

} // namespace velo::detail
