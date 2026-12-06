#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace velo {

namespace detail {
struct SvgDocument; // The parsed SVG (nanosvg), kept to render it at any size
} // namespace detail

// Thrown by the Image loaders: the file can't be read or isn't an image they know
class ImageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// ============================================================================
// IMAGES (Icons from PNG, BMP and SVG)
// ============================================================================
// An image for widgets such as IconButton: a PNG, BMP or SVG file, SVG text, or
// pixels from code. Widgets share one with std::shared_ptr, so an icon used by
// several buttons is loaded once.
//
// An image is drawn at any size. An SVG is rendered for each size it is drawn
// at, so it stays sharp at every scale; a bitmap is scaled smoothly, so give
// it at the largest size it will show at (e.g. 32x32 for a 16 px icon that may
// show at 200%). Each size is rendered once per renderer and kept until the
// image is destroyed.
//
// Drawn as a mask, only its shape (alpha) counts and it takes the color it is
// given: monochrome icons then follow the theme, dark or light. SVG
// "currentColor" is black when the image is drawn in its own colors.
class Image {
public:
    // A PNG, BMP or SVG file, told apart by its contents. Throws ImageError.
    static std::shared_ptr<Image> load(const std::string& path);

    // SVG markup, such as an icon embedded in the program. Throws ImageError.
    static std::shared_ptr<Image> fromSvg(std::string_view svg);

    // A copy of surface's pixels, in any format. Throws ImageError.
    static std::shared_ptr<Image> fromSurface(SDL_Surface* surface);

    ~Image();
    Image(const Image&)            = delete;
    Image& operator=(const Image&) = delete;

    // Its own size: a bitmap's pixels, or an SVG's width and height (its
    // viewBox's without them), rounded up
    SDL_Point size() const { return size_; }
    bool isSvg() const { return svg_ != nullptr; }

    // Draws it scaled to rect, centered and keeping its aspect ratio, at
    // opacity alpha (255 is opaque)
    void draw(SDL_Renderer* renderer, const SDL_Rect& rect, Uint8 alpha = 255) const;

    // Draws its shape in color, like draw()
    void drawMask(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color color) const;

    // Its pixels at w x h (white where mask), as drawn; null if that fails.
    // The caller owns the surface.
    SDL_Surface* render(int w, int h, bool mask = false) const;

private:
    Image();

    // The texture of rect's size, made on first use
    SDL_Texture* texture(SDL_Renderer* renderer, int w, int h, bool mask) const;
    SDL_Texture* createTexture(SDL_Renderer* renderer, SDL_PropertiesID props, int w, int h, bool mask) const;
    SDL_Rect fitted(const SDL_Rect& rect) const; // Within rect, at its own aspect ratio

    struct CachedTexture {
        SDL_Renderer* sdlRenderer = nullptr;
        SDL_PropertiesID renderer = 0; // The renderer's properties, which hold the texture
        int w                     = 0;
        int h                     = 0;
        bool mask                 = false;
        std::string name;
        SDL_Texture* texture = nullptr;
    };

    SDL_Point size_ = {0, 0};
    SDL_Surface* bitmap_ = nullptr; // RGBA32; null for an SVG
    std::unique_ptr<detail::SvgDocument> svg_;
    Uint64 serial_ = 0; // Names its textures: unlike an address, never reused
    mutable std::vector<CachedTexture> textures_;
};

// The image at path, found and shared as markup's icon="..." is: a relative
// path is looked for in the current directory, then in the program's, and a
// file is loaded once while widgets use it. Throws ImageError.
std::shared_ptr<Image> loadIcon(const std::string& path);

} // namespace velo
