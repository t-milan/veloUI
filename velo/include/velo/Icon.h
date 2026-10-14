#pragma once

#include <SDL3/SDL.h>

namespace velo {

// Procedurally drawn app icon (anti-aliased rounded square with a "V"), so a
// window has an icon without shipping image files. Caller owns the surface.
SDL_Surface* createDefaultIcon(int size, SDL_Color accent);

} // namespace velo
