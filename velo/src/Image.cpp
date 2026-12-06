#include "velo/Image.h"

#include "NoInline.h"
#include "Svg.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace velo {

namespace {

// Scales src (RGBA32) to w x h. Each pixel averages samples spread over the
// part of src it covers, so shrinking a lot still uses every source pixel;
// the samples are bilinear and weighted by alpha, so the color of transparent
// pixels doesn't bleed into the edges.
SDL_Surface* resample(const SDL_Surface* src, int w, int h) {
    SDL_Surface* dst = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!dst) return nullptr;
    const int sw = src->w, sh = src->h;
    const int nx = std::max(1, (sw + w - 1) / w), ny = std::max(1, (sh + h - 1) / h); // Samples per pixel
    const float fx = static_cast<float>(sw) / w, fy = static_cast<float>(sh) / h;
    auto pixel = [src](int x, int y) {
        return static_cast<const Uint8*>(src->pixels) + y * src->pitch + x * 4;
    };

    for (int y = 0; y < h; ++y) {
        Uint8* row = static_cast<Uint8*>(dst->pixels) + y * dst->pitch;
        for (int x = 0; x < w; ++x) {
            float sum[4] = {0, 0, 0, 0}; // Red, green and blue times alpha, and alpha
            for (int j = 0; j < ny; ++j) {
                const float v  = std::clamp((y + (j + 0.5f) / ny) * fy - 0.5f, 0.0f, sh - 1.0f);
                const int y0   = static_cast<int>(v);
                const int y1   = std::min(y0 + 1, sh - 1);
                const float ty = v - y0;
                for (int i = 0; i < nx; ++i) {
                    const float u  = std::clamp((x + (i + 0.5f) / nx) * fx - 0.5f, 0.0f, sw - 1.0f);
                    const int x0   = static_cast<int>(u);
                    const int x1   = std::min(x0 + 1, sw - 1);
                    const float tx = u - x0;
                    const Uint8* corners[4] = {pixel(x0, y0), pixel(x1, y0), pixel(x0, y1), pixel(x1, y1)};
                    const float weights[4]  = {(1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty};
                    for (int k = 0; k < 4; ++k) {
                        const float a = corners[k][3] * weights[k];
                        sum[0] += corners[k][0] * a;
                        sum[1] += corners[k][1] * a;
                        sum[2] += corners[k][2] * a;
                        sum[3] += a;
                    }
                }
            }
            Uint8* out = row + x * 4;
            for (int c = 0; c < 3; ++c) {
                out[c] = sum[3] > 0 ? static_cast<Uint8>(std::min(sum[c] / sum[3], 255.0f) + 0.5f) : 0;
            }
            out[3] = static_cast<Uint8>(std::min(sum[3] / (nx * ny), 255.0f) + 0.5f);
        }
    }
    return dst;
}

bool startsWith(const void* data, size_t size, const char* prefix, size_t length) {
    return size >= length && std::memcmp(data, prefix, length) == 0;
}

Uint64 nextSerial() {
    static Uint64 serial = 0;
    return ++serial;
}

} // namespace

Image::Image() : serial_(nextSerial()) {}

Image::~Image() {
    for (const CachedTexture& cached : textures_) {
        // Gone already if its renderer was destroyed
        if (SDL_GetPointerProperty(cached.renderer, cached.name.c_str(), nullptr) != cached.texture) continue;
        SDL_ClearProperty(cached.renderer, cached.name.c_str());
        SDL_DestroyTexture(cached.texture);
    }
    SDL_DestroySurface(bitmap_);
}

std::shared_ptr<Image> Image::load(const std::string& path) {
    size_t size = 0;
    void* data  = SDL_LoadFile(path.c_str(), &size);
    if (!data) throw ImageError("couldn't read '" + path + "': " + SDL_GetError());

    std::shared_ptr<Image> image;
    std::string error;
    if (startsWith(data, size, "\x89PNG", 4) || startsWith(data, size, "BM", 2)) {
        const bool png       = static_cast<const char*>(data)[0] != 'B';
        SDL_IOStream* stream = SDL_IOFromConstMem(data, size);
        SDL_Surface* surface = !stream ? nullptr : png ? SDL_LoadPNG_IO(stream, true) : SDL_LoadBMP_IO(stream, true);
        if (surface) {
            try {
                image = fromSurface(surface);
            } catch (const ImageError& e) {
                error = e.what();
            }
            SDL_DestroySurface(surface);
        } else {
            error = SDL_GetError();
        }
    } else {
        try {
            image = fromSvg(std::string_view(static_cast<const char*>(data), size));
        } catch (const ImageError&) {
            error = "not a PNG, BMP or SVG image";
        }
    }
    SDL_free(data);
    if (!image) throw ImageError("couldn't load '" + path + "': " + error);
    return image;
}

std::shared_ptr<Image> Image::fromSvg(std::string_view svg) {
    std::unique_ptr<detail::SvgDocument> document;
    if (svg.find("<svg") != std::string_view::npos) document = detail::parseSvg(std::string(svg));
    if (!document) throw ImageError("not an SVG image with a size and something to draw");

    std::shared_ptr<Image> image(new Image);
    const SDL_FPoint size = detail::svgSize(*document);
    image->size_          = {static_cast<int>(std::ceil(size.x)), static_cast<int>(std::ceil(size.y))};
    image->svg_           = std::move(document);
    return image;
}

std::shared_ptr<Image> Image::fromSurface(SDL_Surface* surface) {
    if (!surface) throw ImageError("no surface");
    SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    if (!rgba) throw ImageError(std::string("couldn't convert the surface: ") + SDL_GetError());
    std::shared_ptr<Image> image(new Image);
    image->size_   = {rgba->w, rgba->h};
    image->bitmap_ = rgba;
    return image;
}

SDL_Surface* Image::render(int w, int h, bool mask) const {
    if (w <= 0 || h <= 0) return nullptr;
    SDL_Surface* surface = nullptr;
    if (svg_) {
        surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
        if (surface && !detail::rasterizeSvg(*svg_, static_cast<Uint8*>(surface->pixels), w, h, surface->pitch)) {
            SDL_DestroySurface(surface);
            surface = nullptr;
        }
    } else if (bitmap_) {
        surface = w == bitmap_->w && h == bitmap_->h ? SDL_DuplicateSurface(bitmap_) : resample(bitmap_, w, h);
    }
    if (!surface || !mask) return surface;
    for (int y = 0; y < h; ++y) {
        Uint8* row = static_cast<Uint8*>(surface->pixels) + y * surface->pitch;
        for (int x = 0; x < w; ++x) row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = 255;
    }
    return surface;
}

SDL_Texture* Image::texture(SDL_Renderer* renderer, int w, int h, bool mask) const {
    if (!renderer || w <= 0 || h <= 0) return nullptr;
    const SDL_PropertiesID props = SDL_GetRendererProperties(renderer);
    // Fast path: check cached entries by integer fields without snprintf or SJLJ locals
    for (const CachedTexture& cached : textures_) {
        if (cached.renderer == props && cached.w == w && cached.h == h && cached.mask == mask) {
            return cached.texture;
        }
    }
    return createTexture(renderer, props, w, h, mask);
}

VELO_NOINLINE SDL_Texture* Image::createTexture(SDL_Renderer* renderer, SDL_PropertiesID props, int w, int h,
                                                bool mask) const {
    char name[64];
    SDL_snprintf(name, sizeof name, "velo.image.%llu.%s.%dx%d", static_cast<unsigned long long>(serial_),
                 mask ? "mask" : "rgba", w, h);

    SDL_Texture* texture = nullptr;
    if (!svg_ && bitmap_ && !mask && w == bitmap_->w && h == bitmap_->h) {
        // Upload native-size bitmap directly without duplicating the surface
        texture = SDL_CreateTextureFromSurface(renderer, bitmap_);
    } else {
        SDL_Surface* surface = render(w, h, mask);
        if (!surface) return nullptr;
        texture = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_DestroySurface(surface);
    }
    if (!texture) return nullptr;
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    SDL_SetPointerProperty(props, name, texture);

    // Forget textures that went with their renderers
    textures_.erase(std::remove_if(textures_.begin(), textures_.end(),
                                   [](const CachedTexture& cached) {
                                       return SDL_GetPointerProperty(cached.renderer, cached.name.c_str(), nullptr) !=
                                              cached.texture;
                                   }),
                    textures_.end());
    // Bound cached sizes per image so smooth zooming doesn't retain unbounded textures
    constexpr size_t kMaxCachedTextures = 16;
    if (textures_.size() >= kMaxCachedTextures) {
        const CachedTexture& oldest = textures_.front();
        if (SDL_GetPointerProperty(oldest.renderer, oldest.name.c_str(), nullptr) == oldest.texture) {
            SDL_ClearProperty(oldest.renderer, oldest.name.c_str());
            SDL_DestroyTexture(oldest.texture);
        }
        textures_.erase(textures_.begin());
    }
    textures_.push_back({renderer, props, w, h, mask, name, texture});
    return texture;
}

SDL_Rect Image::fitted(const SDL_Rect& rect) const {
    if (size_.x <= 0 || size_.y <= 0 || rect.w <= 0 || rect.h <= 0) return {rect.x, rect.y, 0, 0};
    const float scale = std::min(static_cast<float>(rect.w) / size_.x, static_cast<float>(rect.h) / size_.y);
    const int w       = std::clamp(static_cast<int>(std::lround(size_.x * scale)), 1, rect.w);
    const int h       = std::clamp(static_cast<int>(std::lround(size_.y * scale)), 1, rect.h);
    return {rect.x + (rect.w - w) / 2, rect.y + (rect.h - h) / 2, w, h};
}

void Image::draw(SDL_Renderer* renderer, const SDL_Rect& rect, Uint8 alpha) const {
    const SDL_Rect dst = fitted(rect);
    SDL_Texture* tex   = texture(renderer, dst.w, dst.h, false);
    if (!tex) return;
    SDL_SetTextureColorMod(tex, 255, 255, 255);
    SDL_SetTextureAlphaMod(tex, alpha);
    SDL_FRect f;
    SDL_RectToFRect(&dst, &f);
    SDL_RenderTexture(renderer, tex, nullptr, &f);
}

void Image::drawMask(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color color) const {
    const SDL_Rect dst = fitted(rect);
    SDL_Texture* tex   = texture(renderer, dst.w, dst.h, true);
    if (!tex) return;
    SDL_SetTextureColorMod(tex, color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(tex, color.a);
    SDL_FRect f;
    SDL_RectToFRect(&dst, &f);
    SDL_RenderTexture(renderer, tex, nullptr, &f);
}

std::shared_ptr<Image> loadIcon(const std::string& path) {
    static std::map<std::string, std::weak_ptr<Image>> loaded;
    if (const auto it = loaded.find(path); it != loaded.end()) {
        if (auto image = it->second.lock()) return image;
    }
    std::string found   = path;
    const bool relative = !path.empty() && path[0] != '/' && path[0] != '\\' && path.find(':') == std::string::npos;
    if (relative && !SDL_GetPathInfo(path.c_str(), nullptr)) {
        if (const char* base = SDL_GetBasePath()) {
            const std::string beside = base + path;
            if (SDL_GetPathInfo(beside.c_str(), nullptr)) found = beside;
        }
    }
    if (found != path) {
        if (const auto it = loaded.find(found); it != loaded.end()) {
            if (auto image = it->second.lock()) return image;
        }
    }
    auto image    = Image::load(found);
    loaded[found] = image;
    if (found != path) loaded[path] = image;
    return image;
}

} // namespace velo
