#include "velo/Widget.h"

#include <algorithm>
#include <utility>

namespace velo {

void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect) {
    SDL_FRect f;
    SDL_RectToFRect(&rect, &f);
    SDL_RenderFillRect(renderer, &f);
}

void drawRect(SDL_Renderer* renderer, const SDL_Rect& rect) {
    SDL_FRect f;
    SDL_RectToFRect(&rect, &f);
    SDL_RenderRect(renderer, &f);
}

void drawLine(SDL_Renderer* renderer, int x1, int y1, int x2, int y2) {
    SDL_RenderLine(renderer, static_cast<float>(x1), static_cast<float>(y1), static_cast<float>(x2), static_cast<float>(y2));
}

void drawTexture(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Rect& dst) {
    SDL_FRect f;
    SDL_RectToFRect(&dst, &f);
    SDL_RenderTexture(renderer, texture, nullptr, &f);
}

namespace {

// A white disc of the given radius whose alpha is its coverage of each pixel
// (4x4 samples), drawn once per renderer and radius. The texture lives in the
// renderer's properties, so it goes when the renderer does.
SDL_Texture* discTexture(SDL_Renderer* renderer, int radius) {
    char name[32];
    SDL_snprintf(name, sizeof name, "velo.disc.%d", radius);
    const SDL_PropertiesID props = SDL_GetRendererProperties(renderer);
    if (auto* texture = static_cast<SDL_Texture*>(SDL_GetPointerProperty(props, name, nullptr))) return texture;

    const int size       = radius * 2;
    SDL_Surface* surface = SDL_CreateSurface(size, size, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return nullptr;
    constexpr int kSamples = 4;
    const float r          = static_cast<float>(radius);
    for (int y = 0; y < size; ++y) {
        auto* row = reinterpret_cast<Uint8*>(surface->pixels) + y * surface->pitch;
        for (int x = 0; x < size; ++x) {
            int inside = 0;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const float dx = x + (sx + 0.5f) / kSamples - r, dy = y + (sy + 0.5f) / kSamples - r;
                    if (dx * dx + dy * dy <= r * r) ++inside;
                }
            }
            Uint8* pixel = row + x * 4;
            pixel[0] = pixel[1] = pixel[2] = 255;
            pixel[3] = static_cast<Uint8>(255 * inside / (kSamples * kSamples));
        }
    }
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    if (!texture) return nullptr;
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    SDL_SetPointerProperty(props, name, texture);
    return texture;
}

} // namespace

void fillRoundedRect(SDL_Renderer* renderer, const SDL_Rect& rect, int radius, SDL_Color color) {
    if (rect.w <= 0 || rect.h <= 0) return;
    radius = std::min({radius, rect.w / 2, rect.h / 2});
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_Texture* disc = radius > 0 ? discTexture(renderer, radius) : nullptr;
    if (!disc) {
        fillRect(renderer, rect);
        return;
    }

    // The straight parts as three rectangles, the corners as quarters of the
    // antialiased disc: a handful of cheap draw calls on any renderer
    const float x = static_cast<float>(rect.x), y = static_cast<float>(rect.y);
    const float w = static_cast<float>(rect.w), h = static_cast<float>(rect.h), r = static_cast<float>(radius);
    const SDL_FRect parts[3] = {{x, y + r, w, h - r * 2}, {x + r, y, w - r * 2, r}, {x + r, y + h - r, w - r * 2, r}};
    SDL_RenderFillRects(renderer, parts, 3);

    SDL_SetTextureColorMod(disc, color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(disc, color.a);
    const SDL_FRect corners[4][2] = {
        {{0, 0, r, r}, {x, y, r, r}},
        {{r, 0, r, r}, {x + w - r, y, r, r}},
        {{0, r, r, r}, {x, y + h - r, r, r}},
        {{r, r, r, r}, {x + w - r, y + h - r, r, r}},
    };
    for (const auto& corner : corners) SDL_RenderTexture(renderer, disc, &corner[0], &corner[1]);
}

void fillRoundedRectWithBorder(SDL_Renderer* renderer, const SDL_Rect& rect, int radius, SDL_Color fill,
                               SDL_Color border, int borderWidth) {
    // The border over the fill, so the inner shape can simply cover the middle
    const float a = border.a / 255.0f;
    auto mix      = [a](Uint8 top, Uint8 bottom) { return static_cast<Uint8>(top * a + bottom * (1 - a) + 0.5f); };
    const SDL_Color outer = {mix(border.r, fill.r), mix(border.g, fill.g), mix(border.b, fill.b), fill.a};
    fillRoundedRect(renderer, rect, radius, outer);
    fillRoundedRect(renderer,
                    {rect.x + borderWidth, rect.y + borderWidth, rect.w - borderWidth * 2, rect.h - borderWidth * 2},
                    std::max(radius - borderWidth, 0), fill);
}

SDL_Point LayoutContext::textSize(const std::string& text, TTF_Font* withFont) const {
    if (measureText) return measureText(text);
    if (!withFont) withFont = font;
    SDL_Point size = {0, 0};
    if (withFont && !text.empty()) TTF_GetStringSize(withFont, text.c_str(), 0, &size.x, &size.y);
    return size;
}

SDL_Point TextMeasureCache::measure(const LayoutContext& ctx, const std::string& text, TTF_Font* font) {
    if (ctx.measureText) return ctx.measureText(text);
    if (!font) font = ctx.font;
    if (!valid_ || font_ != font || text_ != text) {
        size_  = ctx.textSize(text, font);
        text_  = text;
        font_  = font;
        valid_ = true;
    }
    return size_;
}

bool Widget::handleEvent(const SDL_Event& e) {
    bool dirty = false;
    for (auto& child : children) {
        dirty |= child->handleEvent(e);
    }
    return dirty;
}

SDL_Point Widget::measure(const LayoutContext& ctx) {
    SDL_Point content = measureContent(ctx);
    desired_          = {std::max(width > 0 ? width : content.x, minWidth),
                         std::max(height > 0 ? height : content.y, minHeight)};
    return desired_;
}

SDL_Point Widget::measureContent(const LayoutContext& ctx) {
    SDL_Point size = {0, 0};
    for (auto& child : children) {
        SDL_Point childSize = child->measure(ctx);
        size.x              = std::max(size.x, childSize.x);
        size.y              = std::max(size.y, childSize.y);
    }
    return size;
}

namespace {

// Resolves one axis of arrange(): returns {position, size} within [start, start + available)
std::pair<int, int> alignAxis(Align align, int explicitSize, int desired, int start, int available) {
    available = std::max(available, 0);
    if (align == Align::Stretch && explicitSize <= 0) return {start, available};

    int size = std::min(desired, available);
    switch (align) {
    case Align::Center: return {start + (available - size) / 2, size};
    case Align::End:    return {start + available - size, size};
    default:            return {start, size};
    }
}

} // namespace

void Widget::arrange(const SDL_Rect& slot) {
    auto [x, w] = alignAxis(hAlign, width, desired_.x, slot.x, slot.w);
    auto [y, h] = alignAxis(vAlign, height, desired_.y, slot.y, slot.h);
    layout({x, y, w, h});
}

void Widget::layout(const SDL_Rect& rect) {
    bounds = rect;
    for (auto& child : children) {
        child->arrange(rect);
    }
}

void layoutTree(Widget& root, const SDL_Rect& area, const LayoutContext& ctx) {
    root.measure(ctx);
    root.arrange(area);
}

void Widget::render(RenderContext& ctx) {
    for (auto& child : children) {
        child->render(ctx);
    }
}

void Widget::addChild(std::unique_ptr<Widget> child) {
    children.push_back(std::move(child));
}

void Widget::setFocused(bool focused) {
    if (focused == focused_) return;
    focused_ = focused;
    focusChanged(focused);
}

void CachedText::destroy() {
    if (texture) {
        SDL_DestroyTexture(texture);
        texture = nullptr;
    }
}

void CachedText::update(RenderContext& ctx, const std::string& newText, SDL_Color newColor, TTF_Font* newFont) {
    if (!newFont) newFont = ctx.font;
    if (texture && text == newText && font == newFont &&
        color.r == newColor.r && color.g == newColor.g && color.b == newColor.b) {
        return; // Cache hit! Zero work needed.
    }
    destroy();
    text  = newText;
    color = newColor;
    font  = newFont;
    if (text.empty() || !font) return;

    SDL_Surface* surf = TTF_RenderText_Blended(font, text.c_str(), 0, color);
    if (surf) {
        texture = SDL_CreateTextureFromSurface(ctx.renderer, surf);
        width   = surf->w;
        height  = surf->h;
        SDL_DestroySurface(surf);
    }
}

} // namespace velo
