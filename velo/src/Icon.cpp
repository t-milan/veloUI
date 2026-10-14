#include "velo/Icon.h"

#include <algorithm>
#include <cmath>

namespace velo {

namespace {

float clamp01(float v) { return std::min(std::max(v, 0.0f), 1.0f); }

// Distance from point p to segment ab
float segmentDistance(float px, float py, float ax, float ay, float bx, float by) {
    float abx = bx - ax, aby = by - ay;
    float t   = clamp01(((px - ax) * abx + (py - ay) * aby) / (abx * abx + aby * aby));
    return std::hypot(px - (ax + t * abx), py - (ay + t * aby));
}

Uint8 mix(Uint8 a, Uint8 b, float t) { return static_cast<Uint8>(a + (b - a) * t + 0.5f); }

} // namespace

SDL_Surface* createDefaultIcon(int size, SDL_Color accent) {
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, size, size, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return nullptr;

    const float n      = static_cast<float>(size);
    const float radius = 0.22f;  // Corner radius, in icon units (0..1)
    const float stroke = 0.065f; // Half the "V" stroke width

    for (int y = 0; y < size; ++y) {
        auto* row = reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + y * surface->pitch);
        for (int x = 0; x < size; ++x) {
            float px = (x + 0.5f) / n;
            float py = (y + 0.5f) / n;

            // Signed distance to the rounded square; coverage gives a 1px anti-aliased edge
            float qx      = std::fabs(px - 0.5f) - (0.5f - radius);
            float qy      = std::fabs(py - 0.5f) - (0.5f - radius);
            float outside = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) +
                            std::min(std::max(qx, qy), 0.0f) - radius;
            float bgCoverage = clamp01(0.5f - outside * n);

            float vDistance = std::min(segmentDistance(px, py, 0.28f, 0.30f, 0.50f, 0.72f),
                                       segmentDistance(px, py, 0.50f, 0.72f, 0.72f, 0.30f)) - stroke;
            float vCoverage = clamp01(0.5f - vDistance * n);

            row[x] = SDL_MapRGBA(surface->format,
                                 mix(accent.r, 255, vCoverage),
                                 mix(accent.g, 255, vCoverage),
                                 mix(accent.b, 255, vCoverage),
                                 static_cast<Uint8>(bgCoverage * 255.0f + 0.5f));
        }
    }
    return surface;
}

} // namespace velo
