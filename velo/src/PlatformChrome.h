#pragma once

#include <SDL3/SDL.h>

#include <vector>

namespace velo::detail {

// Hints for borderless windows with custom chrome. Must be called before
// SDL_CreateWindow. (SDL3 already gives borderless resizable windows the
// caption and frame styles that keep Aero Snap, double-click maximize,
// Win+arrows, the system menu and the minimize animation working.)
void prepareBorderlessWindow();

// Requests Windows 11's standard 8 px window corners, including for fixed-size
// dialogs. The OS removes rounding when maximized or snapped; rounded = false
// asks for square corners, as a fullscreen window has. No-op elsewhere.
void styleBorderlessWindow(SDL_Window* window, bool rounded = true);

// Makes a borderless window maximize like a native one: SDL would size it to
// the full primary screen, which is wrong on other monitors and covers the
// taskbar. With Windows' own maximized geometry, and SDL clipping the client
// area to the work area, the client area of a maximized window is exactly its
// monitor's work area. No-op on platforms other than Windows.
void installBorderlessMaximizeFix(SDL_Window* window);

// Asks Windows 10/11 for a dark or light window frame: the border and shadow
// of borderless windows, and the system title bar with chrome="system".
// No-op elsewhere.
void setDarkFrame(SDL_Window* window, bool dark);

// Gives a dropdown popup window the system's menu look where available: small
// rounded corners and a drop shadow on Windows 11. No-op elsewhere.
void styleDropdownPopup(SDL_Window* popup);

// Whether the window is the one Windows has in the foreground, e.g. after
// SDL_RaiseWindow(), which Windows may refuse. True elsewhere, and for
// windows without a Windows handle (SDL's dummy video driver).
bool isForegroundWindow(SDL_Window* window);

// Whether the system wants animations: Windows' "Animation effects" setting
// (Settings > Accessibility > Visual effects). True elsewhere.
bool systemAnimates();

// Waits for an OS/SDL event or up to timeoutNs nanoseconds using a high-resolution
// waitable timer on Windows (avoiding 15.6 ms timer granularity during active
// smooth scrolling/animations without raising the global system timer rate).
// Falls back to SDL_WaitEventTimeout elsewhere.
void waitEventHighRes(Uint64 timeoutNs);

// Sets the window's icons: on Windows small (the system title bar's, and
// wherever Windows shows a small icon) and big (Alt+Tab, the taskbar), each
// at the size Windows shows it at. Elsewhere, and for windows without a
// Windows handle, SDL_SetWindowIcon() with big. The surfaces are copied.
void setWindowIcon(SDL_Window* window, SDL_Surface* small, SDL_Surface* big);

// The sizes of the program's icon resource with this ID, in px (an .ico's
// images are square); empty if it has none, and on platforms other than Windows
std::vector<int> iconResourceSizes(int id);

// The image of that icon resource that is size px, in its own pixels; null if
// there is none, or it can't be read
SDL_Surface* loadIconResource(int id, int size);

} // namespace velo::detail
