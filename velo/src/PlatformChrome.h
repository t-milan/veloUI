#pragma once

#include <SDL.h>

namespace velo::detail {

// Hints that make SDL create borderless windows which Windows still treats as
// captioned, resizable windows (Aero Snap, double-click maximize, Win+arrows,
// system menu, minimize animation). Must be called before SDL_CreateWindow.
void prepareBorderlessWindow();

// Makes a borderless window maximize like a native one: SDL would size it to
// the full primary screen (covering the taskbar), and without a frame the
// maximized overhang would push the title bar off-screen. After this the client
// area of a maximized window is exactly its monitor's work area.
// No-op on platforms other than Windows.
void installBorderlessMaximizeFix(SDL_Window* window);

} // namespace velo::detail
