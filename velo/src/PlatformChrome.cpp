#include "PlatformChrome.h"

#include <algorithm>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>

#include <memory>
#include <utility>
#endif

namespace velo::detail {

void prepareBorderlessWindow() {
    // Native windows act on the click that activates them (e.g. closing an inactive window)
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
}

#if defined(_WIN32)

namespace {

constexpr UINT_PTR kChromeSubclassId = 0x56454C4F; // 'VELO'

LRESULT CALLBACK chromeSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass,
                                    DWORD_PTR) {
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, &chromeSubclassProc, uIdSubclass);
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    if (msg == WM_GETMINMAXINFO) {
        // Windows pre-fills the maximized geometry with its defaults (work area plus
        // the frame overhang); SDL overwrites it with the full primary screen. Let SDL
        // apply min/max size limits, then put Windows' maximized geometry back.
        auto* info          = reinterpret_cast<MINMAXINFO*>(lParam);
        POINT maxSize       = info->ptMaxSize;
        POINT maxPosition   = info->ptMaxPosition;
        LRESULT result      = DefSubclassProc(hwnd, msg, wParam, lParam);
        info->ptMaxSize     = maxSize;
        info->ptMaxPosition = maxPosition;
        return result;
    }

    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

struct HighResTimer {
    HANDLE handle = nullptr;
    bool tried    = false;

    HANDLE get() {
        if (!tried) {
            tried  = true;
            handle = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        }
        return handle;
    }
    ~HighResTimer() {
        if (handle) CloseHandle(handle);
    }
};

} // namespace

void installBorderlessMaximizeFix(SDL_Window* window) {
    auto hwnd = static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd) return;
    // SetWindowSubclass is idempotent for the same (proc, id) and safely composable
    // with IMEs, overlays, and other window subclasses.
    SetWindowSubclass(hwnd, &chromeSubclassProc, kChromeSubclassId, 0);
}

namespace {

constexpr UINT_PTR kMoveSubclassId = 0x56454C4D; // 'VELM'
constexpr UINT_PTR kMoveTimerId    = 0x56454C4D;
constexpr UINT kMoveTimerMs        = 15;

struct MoveWatch {
    void (*moved)(void* data, WindowMove what, SDL_Point screen);
    void* data;
    bool moving = false; // By the mouse, since the loop began; not a resize
};

bool leftButtonDown() { return (GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0; }

LRESULT CALLBACK moveSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data) {
    auto* watch = reinterpret_cast<MoveWatch*>(data);
    const auto tell = [watch](WindowMove what) {
        POINT at{};
        GetCursorPos(&at);
        watch->moved(watch->data, what, {static_cast<int>(at.x), static_cast<int>(at.y)});
    };
    switch (msg) {
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, &moveSubclassProc, id);
        delete watch;
        break;
    case WM_MOVING:
        if (!watch->moving && leftButtonDown()) {
            watch->moving = true;
            SetTimer(hwnd, kMoveTimerId, kMoveTimerMs, nullptr);
        }
        if (watch->moving) tell(WindowMove::Moving);
        break;
    case WM_TIMER:
        if (wParam != kMoveTimerId) break;
        if (watch->moving) tell(WindowMove::Tick);
        return 0;
    case WM_EXITSIZEMOVE:
        if (!std::exchange(watch->moving, false)) break;
        KillTimer(hwnd, kMoveTimerId);
        // Still held: Esc ended it, or the loss of the mouse
        tell(leftButtonDown() ? WindowMove::Cancelled : WindowMove::Released);
        break;
    default: break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

HWND handleOf(SDL_Window* window) {
    return static_cast<HWND>(
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
}

constexpr UINT_PTR kOrderSubclassId = 0x56454C48; // 'VELH'

LRESULT CALLBACK orderSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(hwnd, &orderSubclassProc, id);
    if (msg == WM_WINDOWPOSCHANGING && (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
        // As the pointer enters, SDL puts it at the position it has, in front.
        // SDL_RaiseWindow() says not to move it, and a click activates it.
        auto* change     = reinterpret_cast<WINDOWPOS*>(lParam);
        const UINT flags = change->flags & (SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOMOVE | SWP_SHOWWINDOW);
        if (flags == (SWP_NOACTIVATE | SWP_NOSIZE)) change->flags |= SWP_NOZORDER;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

// Whether a window can be seen at a point, and takes the mouse there
bool showsAt(HWND window, POINT at) {
    if (!IsWindowVisible(window) || IsIconic(window)) return false;
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (style & WS_EX_TRANSPARENT) return false; // An overlay that clicks go through
    DWORD cloaked = 0; // On another virtual desktop, or a suspended app's
    const DWORD kCloaked = 14, kFrameBounds = 9; // DWMWA_CLOAKED, DWMWA_EXTENDED_FRAME_BOUNDS
    if (SUCCEEDED(DwmGetWindowAttribute(window, kCloaked, &cloaked, sizeof(cloaked))) && cloaked) return false;
    if (style & WS_EX_TOPMOST) {
        // The shell's own, such as the snap layouts it offers during the move
        DWORD shell = 0, owner = 0;
        GetWindowThreadProcessId(GetShellWindow(), &shell);
        GetWindowThreadProcessId(window, &owner);
        if (shell && shell == owner) return false;
    }
    RECT rect{}; // Without the invisible borders it is resized by
    if (FAILED(DwmGetWindowAttribute(window, kFrameBounds, &rect, sizeof(rect)))) GetWindowRect(window, &rect);
    return PtInRect(&rect, at) != FALSE;
}

} // namespace

void keepOrderOnHover(SDL_Window* window) {
    if (HWND hwnd = handleOf(window)) SetWindowSubclass(hwnd, &orderSubclassProc, kOrderSubclassId, 0);
}

void watchWindowMoves(SDL_Window* window, void (*moved)(void* data, WindowMove what, SDL_Point screen), void* data) {
    HWND hwnd = handleOf(window);
    if (!hwnd) return;
    auto watch = std::make_unique<MoveWatch>(MoveWatch{moved, data});
    if (SetWindowSubclass(hwnd, &moveSubclassProc, kMoveSubclassId, reinterpret_cast<DWORD_PTR>(watch.get()))) {
        watch.release(); // Goes with the window
    }
}

bool isCoveredAt(SDL_Window* target, SDL_Point screen, SDL_Window* ignored) {
    HWND hwnd = handleOf(target), skipped = ignored ? handleOf(ignored) : nullptr;
    if (!hwnd) return false;
    for (HWND above = GetWindow(hwnd, GW_HWNDPREV); above; above = GetWindow(above, GW_HWNDPREV)) {
        if (above == skipped) continue;
        const HWND owner = GetAncestor(above, GA_ROOTOWNER);
        if (owner == hwnd || (skipped && owner == skipped)) continue;
        if (showsAt(above, {screen.x, screen.y})) return true;
    }
    return false;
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

bool systemAnimates() {
    BOOL animates = TRUE;
    if (!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animates, 0)) return true;
    return animates != FALSE;
}

void waitEventHighRes(Uint64 timeoutNs) {
    SDL_PumpEvents();
    if (SDL_PeepEvents(nullptr, 0, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) > 0) return;
    thread_local HighResTimer timer;
    HANDLE h = timer.get();
    if (h) {
        LARGE_INTEGER due{};
        due.QuadPart = -static_cast<LONGLONG>(std::max<Uint64>(timeoutNs / 100, 1));
        if (SetWaitableTimer(h, &due, 0, nullptr, nullptr, FALSE)) {
            MsgWaitForMultipleObjectsEx(1, &h, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            return;
        }
    }
    const Sint32 ms = static_cast<Sint32>(std::clamp<Uint64>((timeoutNs + 500'000) / 1'000'000, 1, SDL_MAX_SINT32));
    SDL_WaitEventTimeout(nullptr, ms);
}

namespace {

// An icon made from the pixels of surface, in any format; null if that fails
HICON createIcon(SDL_Surface* surface) {
    SDL_Surface* bgra = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_ARGB8888); // B, G, R, A in memory, as a DIB
    if (!bgra) return nullptr;
    const int w = bgra->w, h = bgra->h;
    BITMAPINFO info{};
    info.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth       = w;
    info.bmiHeader.biHeight      = -h; // Top-down
    info.bmiHeader.biPlanes      = 1;
    info.bmiHeader.biBitCount    = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits                   = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HICON icon    = nullptr;
    if (color && bits) {
        for (int y = 0; y < h; ++y) {
            SDL_memcpy(static_cast<Uint8*>(bits) + y * w * 4, static_cast<const Uint8*>(bgra->pixels) + y * bgra->pitch,
                       static_cast<size_t>(w) * 4);
        }
        // An all-zero mask: the alpha channel says what is transparent
        std::vector<BYTE> zeros(static_cast<size_t>((w + 15) / 16) * 2 * h);
        HBITMAP mask = CreateBitmap(w, h, 1, 1, zeros.data());
        if (mask) {
            ICONINFO iconInfo{TRUE, 0, 0, mask, color};
            icon = CreateIconIndirect(&iconInfo); // Copies the bitmaps
            DeleteObject(mask);
        }
    }
    if (color) DeleteObject(color);
    SDL_DestroySurface(bgra);
    return icon;
}

void SDLCALL destroyIcon(void*, void* icon) { DestroyIcon(static_cast<HICON>(icon)); }

// The pixels of a color icon; null for a monochrome one or if they can't be
// read. Icons without an alpha channel take it from their mask.
SDL_Surface* iconPixels(HICON icon) {
    ICONINFO info{};
    if (!GetIconInfo(icon, &info)) return nullptr;
    SDL_Surface* surface = nullptr;
    BITMAP bitmap{};
    if (info.hbmColor && GetObjectW(info.hbmColor, sizeof bitmap, &bitmap) && bitmap.bmWidth > 0 &&
        bitmap.bmHeight > 0) {
        const int w = bitmap.bmWidth, h = bitmap.bmHeight;
        BITMAPINFO header{};
        header.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
        header.bmiHeader.biWidth       = w;
        header.bmiHeader.biHeight      = -h; // Top-down
        header.bmiHeader.biPlanes      = 1;
        header.bmiHeader.biBitCount    = 32;
        header.bmiHeader.biCompression = BI_RGB;
        std::vector<Uint32> pixels(static_cast<size_t>(w) * h), mask(pixels.size());
        HDC dc = GetDC(nullptr);
        if (GetDIBits(dc, info.hbmColor, 0, h, pixels.data(), &header, DIB_RGB_COLORS) == h) {
            bool alpha = false;
            for (Uint32 pixel : pixels) alpha = alpha || (pixel >> 24) != 0;
            // The mask is black where the icon shows
            if (!alpha && info.hbmMask && GetDIBits(dc, info.hbmMask, 0, h, mask.data(), &header, DIB_RGB_COLORS) == h) {
                for (size_t i = 0; i < pixels.size(); ++i) {
                    pixels[i] = (pixels[i] & 0xFFFFFF) | ((mask[i] & 0xFFFFFF) ? 0u : 0xFF000000u);
                }
            }
            surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ARGB8888);
            for (int y = 0; surface && y < h; ++y) {
                SDL_memcpy(static_cast<Uint8*>(surface->pixels) + y * surface->pitch, &pixels[static_cast<size_t>(y) * w],
                           static_cast<size_t>(w) * 4);
            }
        }
        ReleaseDC(nullptr, dc);
    }
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    return surface;
}

} // namespace

void setWindowIcon(SDL_Window* window, SDL_Surface* small, SDL_Surface* big) {
    const SDL_PropertiesID props = SDL_GetWindowProperties(window);
    auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd) {
        if (big) SDL_SetWindowIcon(window, big); // Copies it
        return;
    }
    // SDL_SetWindowIcon() would give Windows one icon for both. The window
    // keeps its icons, destroying them when they are replaced and with it.
    const std::pair<WPARAM, SDL_Surface*> icons[] = {{ICON_SMALL, small}, {ICON_BIG, big}};
    for (const auto& [kind, surface] : icons) {
        HICON icon = surface ? createIcon(surface) : nullptr;
        if (!icon) continue;
        SendMessageW(hwnd, WM_SETICON, kind, reinterpret_cast<LPARAM>(icon));
        SDL_SetPointerPropertyWithCleanup(props, kind == ICON_SMALL ? "velo.icon.small" : "velo.icon.big", icon,
                                          &destroyIcon, nullptr);
    }
}

std::vector<int> iconResourceSizes(int id) {
    std::vector<int> sizes;
    if (id <= 0 || id > 0xFFFF) return sizes;
    HMODULE module = GetModuleHandleW(nullptr);
    HRSRC found    = FindResourceW(module, MAKEINTRESOURCEW(id), reinterpret_cast<LPCWSTR>(RT_GROUP_ICON));
    HGLOBAL loaded = found ? LoadResource(module, found) : nullptr;
    const auto* data = loaded ? static_cast<const BYTE*>(LockResource(loaded)) : nullptr;
    const DWORD size = found ? SizeofResource(module, found) : 0;
    if (!data || size < 6) return sizes;
    // A GRPICONDIR: reserved, type and count (16 bits each), then 14-byte
    // entries that start with the width and height (0 for 256)
    const int count = data[4] | (data[5] << 8);
    for (int i = 0; i < count && 6 + (i + 1) * 14 <= static_cast<int>(size); ++i) {
        const int width = data[6 + i * 14];
        sizes.push_back(width ? width : 256);
    }
    return sizes;
}

SDL_Surface* loadIconResource(int id, int size) {
    if (id <= 0 || id > 0xFFFF || size <= 0) return nullptr;
    // At the size of one of its images, LoadImage() takes that image as it is
    auto icon = static_cast<HICON>(
        LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(id), IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
    if (!icon) return nullptr;
    SDL_Surface* surface = iconPixels(icon);
    DestroyIcon(icon);
    return surface;
}

#else

bool isForegroundWindow(SDL_Window*) { return true; }
bool systemAnimates() { return true; }
void waitEventHighRes(Uint64 timeoutNs) {
    const Sint32 ms = static_cast<Sint32>(std::clamp<Uint64>((timeoutNs + 500'000) / 1'000'000, 1, SDL_MAX_SINT32));
    SDL_WaitEventTimeout(nullptr, ms);
}
void installBorderlessMaximizeFix(SDL_Window*) {}
void keepOrderOnHover(SDL_Window*) {}
void watchWindowMoves(SDL_Window*, void (*)(void*, WindowMove, SDL_Point), void*) {}
bool isCoveredAt(SDL_Window*, SDL_Point, SDL_Window*) { return false; }
void styleBorderlessWindow(SDL_Window*, bool) {}
void setDarkFrame(SDL_Window*, bool) {}
void styleDropdownPopup(SDL_Window*) {}

void setWindowIcon(SDL_Window* window, SDL_Surface*, SDL_Surface* big) {
    if (big) SDL_SetWindowIcon(window, big); // Copies it
}

std::vector<int> iconResourceSizes(int) { return {}; }
SDL_Surface* loadIconResource(int, int) { return nullptr; }

#endif

} // namespace velo::detail
