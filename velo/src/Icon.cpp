#include "velo/Icon.h"

#include "PlatformChrome.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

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
    SDL_Surface* surface = SDL_CreateSurface(size, size, SDL_PIXELFORMAT_ARGB8888);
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

            row[x] = SDL_MapSurfaceRGBA(surface,
                                 mix(accent.r, 255, vCoverage),
                                 mix(accent.g, 255, vCoverage),
                                 mix(accent.b, 255, vCoverage),
                                 static_cast<Uint8>(bgCoverage * 255.0f + 0.5f));
        }
    }
    return surface;
}

WindowIcon::WindowIcon(std::shared_ptr<Image> image, std::shared_ptr<Image> small)
    : image_(std::move(image)), small_(image_ ? std::move(small) : nullptr) {}

WindowIcon WindowIcon::fromResource(int id) {
    WindowIcon icon;
#if defined(_WIN32)
    if (detail::iconResourceSizes(id).empty()) {
        throw ImageError("the program has no icon resource " + std::to_string(id));
    }
    icon.resource_ = id;
#else
    (void)id;
#endif
    return icon;
}

SDL_Surface* WindowIcon::render(int size) const {
    if (size <= 0) return nullptr;
    SDL_Surface* drawn = nullptr;
    if (resource_) {
        // Its image of this size, or else the smallest larger one (the largest
        // if none is), scaled to it
        const std::vector<int> sizes = detail::iconResourceSizes(resource_);
        int best = 0;
        for (int s : sizes) {
            if (s == size || (best < size ? s > best : s >= size && s < best)) best = s;
            if (best == size) break;
        }
        drawn = best ? detail::loadIconResource(resource_, best) : nullptr;
        if (!drawn || (drawn->w == size && drawn->h == size)) return drawn;
        try {
            const auto image = Image::fromSurface(drawn);
            SDL_DestroySurface(drawn);
            return image->render(size, size);
        } catch (const ImageError&) {
            SDL_DestroySurface(drawn);
            return nullptr;
        }
    }

    const Image* image = small_ && size <= kSmallSize ? small_.get() : image_.get();
    if (!image || image->size().x <= 0 || image->size().y <= 0) return nullptr;
    // Fitted into the square, centered
    const SDL_Point own = image->size();
    const float scale   = std::min(static_cast<float>(size) / own.x, static_cast<float>(size) / own.y);
    const int w         = std::clamp(static_cast<int>(std::lround(own.x * scale)), 1, size);
    const int h         = std::clamp(static_cast<int>(std::lround(own.y * scale)), 1, size);
    drawn               = image->render(w, h);
    if (!drawn || (w == size && h == size)) return drawn;
    SDL_Surface* square = SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32); // Transparent
    if (square) {
        SDL_SetSurfaceBlendMode(drawn, SDL_BLENDMODE_NONE);
        const SDL_Rect at = {(size - w) / 2, (size - h) / 2, w, h};
        SDL_BlitSurface(drawn, nullptr, square, &at);
    }
    SDL_DestroySurface(drawn);
    return square;
}

} // namespace velo
