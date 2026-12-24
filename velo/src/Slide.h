#pragma once

#include "velo/Window.h"

#include <algorithm>
#include <cmath>

namespace velo::detail {

// Things sliding into place, such as a list view's columns and a tab
// control's tabs while one is dragged: a share of what is left each frame, so
// one can turn round at any time. As good as there after about four times
// this, in milliseconds.
constexpr float kSlideTime = 40.0f;

// Between two frames on the display host is on
inline Uint64 displayFrameMs(const Window* host) {
    SDL_Window* win             = host ? host->sdlWindow() : nullptr;
    const SDL_DisplayMode* mode = win ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win)) : nullptr;
    const float hz              = mode && mode->refresh_rate > 0.0f ? mode->refresh_rate : 60.0f;
    return static_cast<Uint64>(std::clamp(1000.0f / hz, 4.0f, 33.0f));
}

// Since the last frame at last (0: none yet), a late one counted as 100 ms at most
inline Uint64 slideElapsed(Uint64 now, Uint64 last, Uint64 frameMs) {
    return last && now > last ? std::min<Uint64>(now - last, 100) : frameMs;
}

// What is left of the way after that long
inline float slideKeep(Uint64 elapsed) { return std::exp(-static_cast<float>(elapsed) / kSlideTime); }

// Moves at towards to; true while it isn't there yet
inline bool slideTowards(float& at, float to, float keep) {
    at = to + (at - to) * keep;
    if (std::fabs(at - to) >= 0.5f) return true;
    at = to;
    return false;
}

} // namespace velo::detail
