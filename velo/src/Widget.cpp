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

ClipScope::ClipScope(SDL_Renderer* renderer, const SDL_Rect& rect) : renderer_(renderer) {
    hadClip_ = SDL_RenderClipEnabled(renderer) && SDL_GetRenderClipRect(renderer, &previous_);
    SDL_Rect clip = rect;
    if (hadClip_ && !SDL_GetRectIntersection(&previous_, &rect, &clip)) clip = {rect.x, rect.y, 0, 0};
    empty_ = clip.w <= 0 || clip.h <= 0;
    SDL_SetRenderClipRect(renderer, &clip);
}

ClipScope::~ClipScope() {
    SDL_SetRenderClipRect(renderer_, hadClip_ ? &previous_ : nullptr);
}

namespace {

// A white mask whose alpha is how much of each pixel (4x4 samples) covered(x, y)
// covers, made once per renderer and name. The texture lives in the renderer's
// properties, so it goes when the renderer does.
template <typename Covered>
SDL_Texture* maskTexture(SDL_Renderer* renderer, const char* name, int w, int h, Covered covered) {
    const SDL_PropertiesID props = SDL_GetRendererProperties(renderer);
    if (auto* texture = static_cast<SDL_Texture*>(SDL_GetPointerProperty(props, name, nullptr))) return texture;

    SDL_Surface* surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return nullptr;
    constexpr int kSamples = 4;
    for (int y = 0; y < h; ++y) {
        auto* row = reinterpret_cast<Uint8*>(surface->pixels) + y * surface->pitch;
        for (int x = 0; x < w; ++x) {
            int inside = 0;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    if (covered(x + (sx + 0.5f) / kSamples, y + (sy + 0.5f) / kSamples)) ++inside;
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

// A disc of the given radius, or with a width less than the radius, a ring of
// that width along its edge
SDL_Texture* discTexture(SDL_Renderer* renderer, int radius, int width = 0) {
    char name[40];
    if (width <= 0 || width >= radius) {
        SDL_snprintf(name, sizeof name, "velo.disc.%d", radius);
        width = radius;
    } else {
        SDL_snprintf(name, sizeof name, "velo.ring.%d.%d", radius, width);
    }
    const float outer = static_cast<float>(radius), inner = outer - width;
    return maskTexture(renderer, name, radius * 2, radius * 2, [=](float x, float y) {
        const float d = (x - outer) * (x - outer) + (y - outer) * (y - outer);
        return d <= outer * outer && d >= inner * inner;
    });
}

// Distance from (x, y) to the segment from a to b
float segmentDistance(float x, float y, SDL_FPoint a, SDL_FPoint b) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    float t        = ((x - a.x) * dx + (y - a.y) * dy) / (dx * dx + dy * dy);
    t              = SDL_clamp(t, 0.0f, 1.0f);
    const float px = a.x + t * dx - x, py = a.y + t * dy - y;
    return SDL_sqrtf(px * px + py * py);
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

void strokeRoundedRect(SDL_Renderer* renderer, const SDL_Rect& rect, int radius, SDL_Color color, int width) {
    if (rect.w <= 0 || rect.h <= 0 || width <= 0) return;
    radius = std::min({radius, rect.w / 2, rect.h / 2});
    width  = std::min({width, rect.w / 2, rect.h / 2});
    if (radius > 0) width = std::min(width, radius); // Edges and corners then never overlap
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_Texture* ring = radius > 0 ? discTexture(renderer, radius, width) : nullptr;

    // Four edges; with rounded corners, quarters of an antialiased ring join them
    const float x = static_cast<float>(rect.x), y = static_cast<float>(rect.y);
    const float w = static_cast<float>(rect.w), h = static_cast<float>(rect.h);
    const float r = ring ? static_cast<float>(radius) : 0.0f, s = static_cast<float>(width);
    const float side = ring ? r : s; // Where the left and right edges start and end
    const SDL_FRect edges[4] = {{x + r, y, w - r * 2, s}, {x + r, y + h - s, w - r * 2, s},
                                {x, y + side, s, h - side * 2}, {x + w - s, y + side, s, h - side * 2}};
    SDL_RenderFillRects(renderer, edges, 4);
    if (!ring) return;

    SDL_SetTextureColorMod(ring, color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(ring, color.a);
    const SDL_FRect corners[4][2] = {
        {{0, 0, r, r}, {x, y, r, r}},
        {{r, 0, r, r}, {x + w - r, y, r, r}},
        {{0, r, r, r}, {x, y + h - r, r, r}},
        {{r, r, r, r}, {x + w - r, y + h - r, r, r}},
    };
    for (const auto& corner : corners) SDL_RenderTexture(renderer, ring, &corner[0], &corner[1]);
}

void drawGlyph(SDL_Renderer* renderer, Glyph glyph, const SDL_Rect& rect, SDL_Color color) {
    if (rect.w <= 0 || rect.h <= 0) return;

    // Line segments (pairs of points) in units of the rect, and their stroke
    // width relative to its smaller side
    static constexpr SDL_FPoint kCheckMark[]   = {{0.12f, 0.54f}, {0.38f, 0.78f}, {0.38f, 0.78f}, {0.88f, 0.24f}};
    static constexpr SDL_FPoint kChevronDown[] = {{0.12f, 0.32f}, {0.5f, 0.7f}, {0.5f, 0.7f}, {0.88f, 0.32f}};
    static constexpr SDL_FPoint kCross[]       = {{0.05f, 0.05f}, {0.95f, 0.95f}, {0.95f, 0.05f}, {0.05f, 0.95f}};
    const SDL_FPoint* points = kCheckMark;
    int count                = SDL_arraysize(kCheckMark);
    float stroke             = 0.14f;
    if (glyph == Glyph::ChevronDown) {
        points = kChevronDown;
        count  = SDL_arraysize(kChevronDown);
        stroke = 0.11f;
    } else if (glyph == Glyph::Cross) {
        points = kCross;
        count  = SDL_arraysize(kCross);
        stroke = 0.1f;
    }
    const float halfStroke = std::max(std::min(rect.w, rect.h) * stroke, 1.0f) / 2;

    char name[48];
    SDL_snprintf(name, sizeof name, "velo.glyph.%d.%dx%d", static_cast<int>(glyph), rect.w, rect.h);
    const float w = static_cast<float>(rect.w), h = static_cast<float>(rect.h);
    SDL_Texture* texture = maskTexture(renderer, name, rect.w, rect.h, [&](float x, float y) {
        for (int i = 0; i + 1 < count; i += 2) {
            const SDL_FPoint a = {points[i].x * w, points[i].y * h}, b = {points[i + 1].x * w, points[i + 1].y * h};
            if (segmentDistance(x, y, a, b) <= halfStroke) return true;
        }
        return false;
    });
    if (!texture) return;
    SDL_SetTextureColorMod(texture, color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(texture, color.a);
    drawTexture(renderer, texture, rect);
}

namespace {

TTF_Font* styleFont(const StyleFonts& styleFonts, TextStyle style, TTF_Font* body) {
    if (style == TextStyle::Body || !styleFonts) return body;
    TTF_Font* font = styleFonts(style);
    return font ? font : body;
}

} // namespace

TTF_Font* RenderContext::fontFor(TextStyle style) const { return styleFont(styleFonts, style, font); }

TTF_Font* LayoutContext::fontFor(TextStyle style) const { return styleFont(styleFonts, style, font); }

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
        if (child->enabled_) dirty |= child->handleEvent(e); // Disabled ones take no input
    }
    return dirty;
}

void Widget::setEnabled(bool enabled) {
    if (enabled == enabled_) return;
    if (!enabled) {
        // It gets no mouse input from now on: release the button far away, then
        // move the pointer away, so nothing inside stays pressed, dragged or hovered
        constexpr float kFarAway = -1.0e9f;
        SDL_Event release{};
        release.type          = SDL_EVENT_MOUSE_BUTTON_UP;
        release.button.button = SDL_BUTTON_LEFT;
        release.button.x = release.button.y = kFarAway;
        handleEvent(release);
        SDL_Event away{};
        away.type     = SDL_EVENT_MOUSE_MOTION;
        away.motion.x = away.motion.y = kFarAway;
        handleEvent(away);
    }
    enabled_ = enabled;
    invalidate(false);
}

bool Widget::isEnabled() const {
    for (const Widget* widget = this; widget; widget = widget->parent_) {
        if (!widget->enabled_) return false;
    }
    return true;
}

SDL_Point Widget::measure(const LayoutContext& ctx) {
    scale_            = ctx.scale;
    SDL_Point content = measureContent(ctx);
    const int w       = std::max(width_ > 0 ? px(width_) : content.x, px(minWidth_));
    const int h       = std::max(height_ > 0 ? px(height_) : content.y, px(minHeight_));
    desired_          = {std::max(w + px(margin_.left) + px(margin_.right), 0),
                         std::max(h + px(margin_.top) + px(margin_.bottom), 0)};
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
    const int left = px(margin_.left), top = px(margin_.top);
    const int marginX = left + px(margin_.right), marginY = top + px(margin_.bottom);
    auto [x, w] = alignAxis(hAlign_, width_, desired_.x - marginX, slot.x + left, slot.w - marginX);
    auto [y, h] = alignAxis(vAlign_, height_, desired_.y - marginY, slot.y + top, slot.h - marginY);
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
    // Inside a ScrollViewer, children that are scrolled out of view are skipped.
    // Some widgets draw a little past their bounds (focus rings), hence the slack.
    const int overdraw = px(8);
    SDL_Rect clip;
    const bool clipped = SDL_RenderClipEnabled(ctx.renderer) && SDL_GetRenderClipRect(ctx.renderer, &clip);
    for (auto& child : children) {
        if (clipped) {
            const SDL_Rect& b    = child->bounds;
            const SDL_Rect area = {b.x - overdraw, b.y - overdraw, b.w + overdraw * 2, b.h + overdraw * 2};
            if (!SDL_HasRectIntersection(&area, &clip)) continue;
        }
        child->render(ctx);
    }
}

void Widget::addChild(std::unique_ptr<Widget> child) {
    child->parent_ = this;
    children.push_back(std::move(child));
    invalidate();
}

void Widget::invalidate(bool layout) {
    Widget* root = this;
    while (root->parent_) root = root->parent_;
    if (root->invalidated_) root->invalidated_(layout);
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
    if (texture && text == newText && font == newFont && renderer == ctx.renderer &&
        color.r == newColor.r && color.g == newColor.g && color.b == newColor.b) {
        return; // Cache hit! Zero work needed.
    }
    destroy();
    text     = newText;
    color    = newColor;
    font     = newFont;
    renderer = ctx.renderer;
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
