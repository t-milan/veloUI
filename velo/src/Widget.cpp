#include "velo/Widget.h"

#include "velo/Menu.h"
#include "NoInline.h"
#include "TextWrap.h"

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

// Per-renderer cache of antialiased disc, ring and glyph mask textures. Stored
// once in the renderer's properties so it goes when the renderer does, and
// fronted by a tiny thread-local lookup so hot draw calls avoid SDL property
// locks and string formatting.
struct MaskCache {
    struct Disc {
        int radius;
        int width;
        SDL_Texture* texture;
    };
    struct GlyphEntry {
        int glyph;
        int w;
        int h;
        SDL_Texture* texture;
    };
    std::vector<Disc> discs;
    std::vector<GlyphEntry> glyphs;
};

struct MaskCacheSlot {
    SDL_Renderer* renderer = nullptr;
    MaskCache* cache       = nullptr;
};

constexpr int kMaskCacheSlots = 4;
thread_local MaskCacheSlot g_maskSlots[kMaskCacheSlots];
thread_local int g_maskNextSlot = 0;

void SDLCALL destroyMaskCache(void*, void* value) {
    auto* cache = static_cast<MaskCache*>(value);
    for (MaskCacheSlot& slot : g_maskSlots) {
        if (slot.cache == cache) {
            slot.renderer = nullptr;
            slot.cache    = nullptr;
        }
    }
    delete cache;
}

MaskCache& maskCacheFor(SDL_Renderer* renderer) {
    for (const MaskCacheSlot& slot : g_maskSlots) {
        if (slot.renderer == renderer && slot.cache) return *slot.cache;
    }
    const SDL_PropertiesID props = SDL_GetRendererProperties(renderer);
    static constexpr const char* kProp = "velo.maskCache";
    auto* cache = static_cast<MaskCache*>(SDL_GetPointerProperty(props, kProp, nullptr));
    if (!cache) {
        cache = new MaskCache();
        SDL_SetPointerPropertyWithCleanup(props, kProp, cache, &destroyMaskCache, nullptr);
    }
    g_maskSlots[g_maskNextSlot] = {renderer, cache};
    g_maskNextSlot              = (g_maskNextSlot + 1) % kMaskCacheSlots;
    return *cache;
}

// A white mask whose alpha is how much of each pixel (4x4 samples) covered(x, y)
// covers, made once per renderer and cached in MaskCache.
template <typename Covered>
SDL_Texture* makeMaskTexture(SDL_Renderer* renderer, int w, int h, Covered covered) {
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
    return texture;
}

// A disc of the given radius, or with a width less than the radius, a ring of
// that width along its edge
SDL_Texture* discTexture(SDL_Renderer* renderer, int radius, int width = 0) {
    if (width <= 0 || width >= radius) width = radius;
    MaskCache& cache = maskCacheFor(renderer);
    for (const MaskCache::Disc& entry : cache.discs) {
        if (entry.radius == radius && entry.width == width) return entry.texture;
    }
    const float outer = static_cast<float>(radius), inner = outer - width;
    SDL_Texture* texture = makeMaskTexture(renderer, radius * 2, radius * 2, [=](float x, float y) {
        const float d = (x - outer) * (x - outer) + (y - outer) * (y - outer);
        return d <= outer * outer && d >= inner * inner;
    });
    if (texture) cache.discs.push_back({radius, width, texture});
    return texture;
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
    if (rect.w <= 0 || rect.h <= 0) return;
    if (borderWidth <= 0) {
        fillRoundedRect(renderer, rect, radius, fill);
        return;
    }
    // The border over the fill, so the inner shape can cover the middle cleanly
    const float a = border.a / 255.0f;
    auto mix      = [a](Uint8 top, Uint8 bottom) { return static_cast<Uint8>(top * a + bottom * (1 - a) + 0.5f); };
    const SDL_Color outer = {mix(border.r, fill.r), mix(border.g, fill.g), mix(border.b, fill.b), fill.a};
    radius                = std::min({radius, rect.w / 2, rect.h / 2});
    const SDL_Rect inner  = {rect.x + borderWidth, rect.y + borderWidth, rect.w - borderWidth * 2,
                             rect.h - borderWidth * 2};
    if (inner.w <= 0 || inner.h <= 0) {
        fillRoundedRect(renderer, rect, radius, outer);
        return;
    }
    if (radius <= 0) {
        // Zero interior overdraw: 4 border edges + inner fill
        strokeRoundedRect(renderer, rect, 0, outer, borderWidth);
        SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, fill.a);
        fillRect(renderer, inner);
        return;
    }
    if (borderWidth <= radius) {
        // Draw only the 4 thin outer border strips and 4 r x r corner discs,
        // avoiding 100% interior overdraw on large cards/panels
        SDL_Texture* disc = discTexture(renderer, radius);
        if (disc) {
            const float x = static_cast<float>(rect.x), y = static_cast<float>(rect.y);
            const float w = static_cast<float>(rect.w), h = static_cast<float>(rect.h);
            const float r = static_cast<float>(radius), bw = static_cast<float>(borderWidth);
            SDL_SetRenderDrawColor(renderer, outer.r, outer.g, outer.b, outer.a);
            const SDL_FRect strips[4] = {
                {x + r, y, w - r * 2, bw},
                {x + r, y + h - bw, w - r * 2, bw},
                {x, y + r, bw, h - r * 2},
                {x + w - bw, y + r, bw, h - r * 2},
            };
            SDL_RenderFillRects(renderer, strips, 4);
            SDL_SetTextureColorMod(disc, outer.r, outer.g, outer.b);
            SDL_SetTextureAlphaMod(disc, outer.a);
            const SDL_FRect corners[4][2] = {
                {{0, 0, r, r}, {x, y, r, r}},
                {{r, 0, r, r}, {x + w - r, y, r, r}},
                {{0, r, r, r}, {x, y + h - r, r, r}},
                {{r, r, r, r}, {x + w - r, y + h - r, r, r}},
            };
            for (const auto& corner : corners) SDL_RenderTexture(renderer, disc, &corner[0], &corner[1]);
            fillRoundedRect(renderer, inner, radius - borderWidth, fill);
            return;
        }
    }
    fillRoundedRect(renderer, rect, radius, outer);
    fillRoundedRect(renderer, inner, std::max(radius - borderWidth, 0), fill);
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
    static constexpr SDL_FPoint kChevronRight[] = {{0.32f, 0.12f}, {0.7f, 0.5f}, {0.7f, 0.5f}, {0.32f, 0.88f}};
    static constexpr SDL_FPoint kChevronUp[]    = {{0.12f, 0.68f}, {0.5f, 0.3f}, {0.5f, 0.3f}, {0.88f, 0.68f}};
    static constexpr SDL_FPoint kChevronLeft[]  = {{0.68f, 0.12f}, {0.3f, 0.5f}, {0.3f, 0.5f}, {0.68f, 0.88f}};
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
    } else if (glyph == Glyph::ChevronRight) {
        points = kChevronRight;
        count  = SDL_arraysize(kChevronRight);
        stroke = 0.11f;
    } else if (glyph == Glyph::ChevronUp) {
        points = kChevronUp;
        count  = SDL_arraysize(kChevronUp);
        stroke = 0.11f;
    } else if (glyph == Glyph::ChevronLeft) {
        points = kChevronLeft;
        count  = SDL_arraysize(kChevronLeft);
        stroke = 0.11f;
    }

    const float halfStroke = std::max(std::min(rect.w, rect.h) * stroke, 1.0f) / 2;

    const int glyphId    = static_cast<int>(glyph);
    MaskCache& cache     = maskCacheFor(renderer);
    SDL_Texture* texture = nullptr;
    for (const MaskCache::GlyphEntry& entry : cache.glyphs) {
        if (entry.glyph == glyphId && entry.w == rect.w && entry.h == rect.h) {
            texture = entry.texture;
            break;
        }
    }
    if (!texture) {
        const float w = static_cast<float>(rect.w), h = static_cast<float>(rect.h);
        texture = makeMaskTexture(renderer, rect.w, rect.h, [&](float x, float y) {
            for (int i = 0; i + 1 < count; i += 2) {
                const SDL_FPoint a = {points[i].x * w, points[i].y * h}, b = {points[i + 1].x * w, points[i + 1].y * h};
                if (segmentDistance(x, y, a, b) <= halfStroke) return true;
            }
            return false;
        });
        if (texture) cache.glyphs.push_back({glyphId, rect.w, rect.h, texture});
    }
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

TTF_Font* italicFont(const StyleFonts& italicFonts, TextStyle style, TTF_Font* upright) {
    TTF_Font* font = italicFonts ? italicFonts(style) : nullptr;
    return font ? font : upright;
}

} // namespace

TTF_Font* RenderContext::fontFor(TextStyle style) const { return styleFont(styleFonts, style, font); }

TTF_Font* LayoutContext::fontFor(TextStyle style) const { return styleFont(styleFonts, style, font); }

TTF_Font* RenderContext::fontFor(TextStyle style, bool italic) const {
    return italic ? italicFont(italicFonts, style, fontFor(style)) : fontFor(style);
}

TTF_Font* LayoutContext::fontFor(TextStyle style, bool italic) const {
    return italic ? italicFont(italicFonts, style, fontFor(style)) : fontFor(style);
}

std::string ellipsize(TTF_Font* font, const std::string& text, int maxWidth) {
    static const std::string kEllipsis = "\xE2\x80\xA6"; // U+2026
    int width = 0;
    if (!font || text.empty() || (TTF_GetStringSize(font, text.c_str(), text.size(), &width, nullptr) && width <= maxWidth)) {
        return text;
    }
    int ellipsisWidth = 0;
    TTF_GetStringSize(font, kEllipsis.c_str(), kEllipsis.size(), &ellipsisWidth, nullptr);
    size_t length = 0;
    if (maxWidth > ellipsisWidth) TTF_MeasureString(font, text.c_str(), text.size(), maxWidth - ellipsisWidth, nullptr, &length);
    while (length > 0 && (text[length - 1] == ' ' ||
                          (length < text.size() && (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80))) {
        --length; // Not after a space, nor inside a character
    }
    return text.substr(0, length) + kEllipsis;
}

std::string ellipsizeMiddle(TTF_Font* font, const std::string& text, int maxWidth) {
    static const std::string kEllipsis = "\xE2\x80\xA6"; // U+2026
    const auto width = [font](const std::string& s) {
        int w = 0;
        TTF_GetStringSize(font, s.c_str(), s.size(), &w, nullptr);
        return w;
    };
    if (!font || text.empty() || width(text) <= maxWidth) return text;
    // A cut never falls inside a character
    const auto whole = [&](size_t at) {
        while (at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) ++at;
        return at;
    };
    const auto cut = [&](size_t keep) {
        const size_t head = whole(keep / 3), tail = whole(text.size() - (keep - keep / 3));
        return text.substr(0, head) + kEllipsis + text.substr(tail);
    };
    size_t low = 0, high = text.size() - 1; // Bytes kept
    while (low < high) {
        const size_t middle = (low + high + 1) / 2;
        if (width(cut(middle)) <= maxWidth) low = middle;
        else high = middle - 1;
    }
    return cut(low);
}

SDL_Point LayoutContext::textSize(const std::string& text, TTF_Font* withFont) const {
    if (measureText) return measureText(text);
    if (!withFont) withFont = font;
    SDL_Point size = {0, 0};
    if (withFont && !text.empty()) TTF_GetStringSize(withFont, text.c_str(), 0, &size.x, &size.y);
    return size;
}

int LayoutContext::lineSkip(TTF_Font* withFont) const {
    if (measureText) return measureText("Ag").y;
    if (!withFont) withFont = font;
    return withFont ? TTF_GetFontLineSkip(withFont) : 0;
}

namespace {

VELO_NOINLINE SDL_Point measureWithCallback(const LayoutContext& ctx, std::string_view text) {
    return ctx.measureText(std::string(text));
}

} // namespace

SDL_Point TextMeasureCache::measure(const LayoutContext& ctx, std::string_view text, TTF_Font* font) {
    if (ctx.measureText) return measureWithCallback(ctx, text);
    if (!font) font = ctx.font;
    if (!valid_ || font_ != font || text_ != text) {
        SDL_Point size = {0, 0};
        if (font && !text.empty()) TTF_GetStringSize(font, text.data(), text.size(), &size.x, &size.y);
        size_  = size;
        text_.assign(text.data(), text.size());
        font_  = font;
        valid_ = true;
    }
    return size_;
}

// WrappedText::wrap() stays out of WrappedText::measure() (VELO_NOINLINE), so
// a measure that changes nothing stays cheap

SDL_Point WrappedText::measure(const LayoutContext& ctx, const std::string& text, int maxWidth, TTF_Font* font) {
    if (!font) font = ctx.font;

    // The last lines still fit and wrapping again would give the same ones:
    // nothing was broken, or the width shrank (no further than the lines)
    if (!ctx.measureText && valid_ && font_ == font && text_ == text && size_.x <= maxWidth &&
        (maxWidth <= maxWidth_ || !broken_)) {
        return size_;
    }
    valid_ = !ctx.measureText; // Like TextMeasureCache, remembers only what a font measured
    if (valid_) {
        text_     = text;
        font_     = font;
        maxWidth_ = maxWidth;
    }
    broken_ = false;

    // Most text is a single line that fits, measured as a single line always was
    if (text.find('\n') == std::string::npos) {
        size_ = ctx.textSize(text, font);
        if (maxWidth == kUnbounded || size_.x <= maxWidth) {
            lines_ = text;
            return size_;
        }
    }
    wrap(ctx, text, maxWidth, font);
    return size_;
}

VELO_NOINLINE void WrappedText::wrap(const LayoutContext& ctx, const std::string& text, int maxWidth,
                                     TTF_Font* font) {
    auto width = [&](std::string_view line) {
        if (ctx.measureText) return ctx.measureText(std::string(line)).x;
        int w = 0;
        if (font && !line.empty()) TTF_GetStringSize(font, line.data(), line.size(), &w, nullptr);
        return w;
    };
    std::vector<std::string_view> lines;
    const std::string_view all(text);
    for (size_t start = 0;;) {
        const size_t end           = all.find('\n', start);
        std::string_view paragraph = all.substr(start, end == std::string_view::npos ? end : end - start);
        if (!paragraph.empty() && paragraph.back() == '\r') paragraph.remove_suffix(1);
        broken_ |= detail::wrapParagraph(paragraph, maxWidth, width, lines);
        if (end == std::string_view::npos) break;
        start = end + 1;
    }

    if (lines.size() == 1) {
        lines_.assign(lines[0].data(), lines[0].size());
        size_ = ctx.textSize(lines_, font); // As a label has always measured a line
        return;
    }
    lines_.clear();
    int widest = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) lines_ += '\n';
        lines_ += lines[i];
        widest = std::max(widest, width(lines[i]));
    }
    size_ = {widest, ctx.textSize("Ag", font).y + ctx.lineSkip(font) * static_cast<int>(lines.size() - 1)};
}

namespace {

// Far outside any widget, however far it is scrolled
constexpr float kFarAway = -1.0e9f;

// Where a mouse event happened, in window pixels; false for other events
bool pointerOf(const SDL_Event& e, int& x, int& y) {
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION:
        x = toPixel(e.motion.x);
        y = toPixel(e.motion.y);
        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        x = toPixel(e.button.x);
        y = toPixel(e.button.y);
        return true;
    case SDL_EVENT_MOUSE_WHEEL:
        x = toPixel(e.wheel.mouse_x);
        y = toPixel(e.wheel.mouse_y);
        return true;
    default:
        return false;
    }
}

// e with the pointer far outside every widget
SDL_Event farAway(const SDL_Event& e) {
    SDL_Event away = e;
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: away.motion.x = away.motion.y = kFarAway; break;
    case SDL_EVENT_MOUSE_WHEEL:  away.wheel.mouse_x = away.wheel.mouse_y = kFarAway; break;
    default:                     away.button.x = away.button.y = kFarAway; break;
    }
    return away;
}

} // namespace

bool Widget::hasSomethingAt(const Widget& child, int x, int y) {
    if (!child.visible_ || !contains(child.bounds, x, y)) return false;
    return !child.seeThrough() || child.topChildAt(x, y);
}

Widget* Widget::topChildAt(int x, int y) const {
    if (children.empty() || !contains(childClip(), x, y)) return nullptr;
    for (auto it = children.rbegin(); it != children.rend(); ++it) { // Later children are drawn on top
        if (hasSomethingAt(**it, x, y)) return it->get();
    }
    return nullptr;
}

bool Widget::handleEvent(const SDL_Event& e) {
    if (children.empty()) return false; // Most widgets: kept quick, as every mouse move reaches them

    // Every child gets the event and checks for itself whether the pointer is
    // over it, unless children overlap at the pointer: then only one of them
    // gets it as it is, the one on top or the one holding a press
    const bool press  = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    const bool motion = e.type == SDL_EVENT_MOUSE_MOTION;
    int x = 0, y = 0;
    int under    = 0; // Children whose bounds the pointer is in
    Widget* last = nullptr;
    if ((press || children.size() > 1) && pointerOf(e, x, y)) {
        for (const auto& child : children) {
            if (child->visible_ && contains(child->bounds, x, y)) {
                ++under;
                last = child.get();
            }
        }
    }

    if (press) {
        pressedChild_ = under > 1 ? topChildAt(x, y) : last;
        lastPressed_  = pressedChild_;
        pressing_     = true;
    } else if (motion && e.motion.state == 0) {
        pressing_     = false; // The release went elsewhere, e.g. to another window
        pressedChild_ = nullptr;
    }

    // Fast path for unpressed mouse motion over multi-child containers: only
    // notify the previously hovered child (to leave) and the new target child
    // (to enter/move), avoiding O(N) virtual dispatch across all non-hovered subtrees.
    if (motion && e.motion.state == 0 && !pressing_ && !lastPressed_ && children.size() > 1) {
        Widget* target = under > 1 ? topChildAt(x, y) : last;
        if (hoverTracked_) {
            bool dirty = false;
            if (hoveredChild_ && hoveredChild_ != target) {
                if (hoveredChild_->enabled_ && hoveredChild_->visible_) {
                    dirty |= hoveredChild_->handleEvent(under > 1 ? farAway(e) : e);
                }
            }
            hoveredChild_ = target;
            if (target && target->enabled_ && target->visible_) {
                dirty |= target->handleEvent(e);
            }
            return dirty;
        }
        bool dirty = false;
        if (under > 1) {
            dirty = passToOverlapping(e, x, y);
        } else {
            for (auto& child : children) {
                if (child->enabled_ && child->visible_) dirty |= child->handleEvent(e);
            }
        }
        hoveredChild_ = target;
        hoverTracked_ = true;
        return dirty;
    }

    hoverTracked_ = false;
    hoveredChild_ = nullptr;
    bool dirty    = false;
    if (under > 1) {
        dirty = passToOverlapping(e, x, y);
    } else {
        for (auto& child : children) {
            if (child->enabled_ && child->visible_) dirty |= child->handleEvent(e); // Disabled and hidden ones take no input
        }
    }

    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        pressing_     = false;
        pressedChild_ = nullptr;
        lastPressed_  = nullptr;
    }
    return dirty;
}

VELO_NOINLINE bool Widget::passToOverlapping(const SDL_Event& e, int x, int y) {
    const Widget* target = pressing_ && e.type != SDL_EVENT_MOUSE_WHEEL ? pressedChild_ : topChildAt(x, y);
    const SDL_Event away = farAway(e); // For those under the target, or not holding the press
    bool dirty           = false;
    for (auto& child : children) {
        if (!child->enabled_ || !child->visible_) continue;
        const bool covered = child.get() != target && contains(child->bounds, x, y);
        dirty |= child->handleEvent(covered ? away : e);
    }
    return dirty;
}

void Widget::letGo() {
    // It gets no mouse input from now on: release the button far away, then
    // move the pointer away, so nothing inside stays pressed, dragged or hovered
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

void Widget::setEnabled(bool enabled) {
    if (enabled == enabled_) return;
    if (!enabled && visible_) letGo();
    enabled_ = enabled;
    invalidate(false);
}

bool Widget::isEnabled() const {
    for (const Widget* widget = this; widget; widget = widget->parent_) {
        if (!widget->enabled_) return false;
    }
    return true;
}

void Widget::setVisible(bool visible) {
    if (visible == visible_) return;
    if (!visible && enabled_) letGo();
    visible_ = visible;
    invalidate();
}

bool Widget::isVisible() const {
    for (const Widget* widget = this; widget; widget = widget->parent_) {
        if (!widget->visible_) return false;
    }
    return true;
}

SDL_Point Widget::measure(const LayoutContext& ctx, SDL_Point available) {
    scale_ = ctx.scale;
    if (!visible_) {
        desired_ = {0, 0}; // Its content isn't measured: nothing of it shows
        return desired_;
    }
    const int marginX = px(margin_.left) + px(margin_.right);
    const int marginY = px(margin_.top) + px(margin_.bottom);

    // The content gets the space inside the margin, no more than an explicit size
    SDL_Point space = {shrink(available.x, marginX), shrink(available.y, marginY)};
    if (width_ > 0) space.x = std::min(space.x, px(width_));
    if (height_ > 0) space.y = std::min(space.y, px(height_));

    SDL_Point content = measureContent(ctx, space);
    const int w       = std::max(width_ > 0 ? px(width_) : content.x, px(minWidth_));
    const int h       = std::max(height_ > 0 ? px(height_) : content.y, px(minHeight_));
    desired_          = {std::max(w + marginX, 0), std::max(h + marginY, 0)};
    return desired_;
}

SDL_Point Widget::measureContent(const LayoutContext& ctx, SDL_Point available) {
    SDL_Point size = {0, 0};
    for (auto& child : children) {
        SDL_Point childSize = child->measure(ctx, available);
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

void Widget::clearBounds(Widget& widget) {
    widget.bounds = {0, 0, 0, 0};
    for (const auto& child : widget.children) clearBounds(*child);
}

void Widget::arrange(const SDL_Rect& slot) {
    if (!visible_) {
        clearBounds(*this);
        return;
    }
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

void Widget::offsetBounds(int dx, int dy) {
    if (bounds.w > 0 || bounds.h > 0) {
        bounds.x += dx;
        bounds.y += dy;
    }
    for (auto& child : children) {
        child->offsetBounds(dx, dy);
    }
}

void layoutTree(Widget& root, const SDL_Rect& area, const LayoutContext& ctx) {
    root.measure(ctx, {area.w, area.h});
    root.arrange(area);
}

void Widget::render(RenderContext& ctx) {
    // Inside a ScrollViewer, children that are scrolled out of view are skipped.
    // Some widgets draw a little past their bounds (focus rings), hence the slack.
    const int overdraw = px(8);
    SDL_Rect clip;
    const bool clipped = SDL_RenderClipEnabled(ctx.renderer) && SDL_GetRenderClipRect(ctx.renderer, &clip);
    for (auto& child : children) {
        if (!child->visible_) continue;
        if (clipped) {
            const SDL_Rect& b    = child->bounds;
            const SDL_Rect area = {b.x - overdraw, b.y - overdraw, b.w + overdraw * 2, b.h + overdraw * 2};
            if (!SDL_HasRectIntersection(&area, &clip)) continue;
        }
        child->render(ctx);
    }
}

Widget::Widget()  = default; // Here, where ContextMenu is complete
Widget::~Widget() {
    // A widget destroyed in its tree, such as a part its owner replaced: the
    // window forgets it. Leaving the tree, or the window going, clears ticking_.
    if (ticking_) {
        if (detail::TreeHost* window = host()) window->stopTicking(*this);
    }
}

bool Widget::startTicking() {
    detail::TreeHost* window = host();
    if (!window) return false;
    window->startTicking(*this);
    return true;
}

void Widget::setContextMenu(std::unique_ptr<ContextMenu> menu) {
    if (contextMenu_) disown(*contextMenu_);
    if (menu) adopt(*menu);
    contextMenu_ = std::move(menu);
}

void Widget::addChild(std::unique_ptr<Widget> child) {
    child->parent_ = this;
    children.push_back(std::move(child));
    hoverTracked_ = false;
    invalidate();
}

std::unique_ptr<Widget> Widget::removeChild(Widget& child) {
    const auto find = [&] {
        return std::find_if(children.begin(), children.end(), [&](const auto& c) { return c.get() == &child; });
    };
    if (find() == children.end()) return nullptr;
    if (detail::TreeHost* window = host()) window->removing(child); // While it is still in the tree
    const auto it = find(); // Again: letting go of a press can run callbacks
    if (it == children.end()) return nullptr;
    std::unique_ptr<Widget> removed = std::move(*it);
    children.erase(it);
    if (pressedChild_ == &child) pressedChild_ = nullptr; // The rest of the press goes nowhere
    if (lastPressed_ == &child) lastPressed_ = nullptr;
    if (hoveredChild_ == &child) hoveredChild_ = nullptr;
    removed->parent_ = nullptr;
    invalidate();
    return removed;
}

void Widget::clearChildren() {
    if (children.empty()) return;
    if (detail::TreeHost* window = host()) {
        for (size_t i = children.size(); i-- > 0;) {
            if (i < children.size()) window->removing(*children[i]);
        }
    }
    for (auto& child : children) child->parent_ = nullptr;
    children.clear();
    pressedChild_ = nullptr;
    lastPressed_  = nullptr;
    hoveredChild_ = nullptr;
    hoverTracked_ = false;
    invalidate();
}

void Widget::disown(Widget& part) {
    if (part.parent_ != this) return;
    if (detail::TreeHost* window = host()) window->removing(part); // While it is still in the tree
    part.parent_ = nullptr;
}

detail::TreeHost* Widget::host() const {
    const Widget* root = this;
    while (root->parent_) root = root->parent_;
    return root->host_;
}

Window* Widget::window() const {
    detail::TreeHost* window = host();
    return window ? window->hostWindow() : nullptr;
}

void Widget::invalidate(bool layout) {
    if (detail::TreeHost* window = host()) window->invalidated(layout);
}

void Widget::notify(std::function<void()> callback) {
    if (detail::TreeHost* window = host()) {
        window->notify(*this, std::move(callback));
    } else if (callback) {
        callback();
    }
}

void Widget::notifyLater(std::function<void()> callback) {
    if (detail::TreeHost* window = host()) {
        window->notifyLater(*this, std::move(callback));
    } else if (callback) {
        callback();
    }
}

void Widget::setFocused(bool focused) {
    if (focused == focused_) return;
    focused_ = focused;
    focusChanged(focused);
}

namespace {

// text in color, its lines one under the other, a line skip apart. GPU renderers
// rasterize white and tint via SDL_SetTextureColorMod (zero FreeType re-rasterization
// on color changes), while the software renderer bakes color directly to stay on
// SDL's fast unmodulated alpha blitter.
VELO_NOINLINE SDL_Surface* renderLines(TTF_Font* font, std::string_view text, SDL_Color color) {
    if (text.find('\n') == std::string_view::npos) {
        return TTF_RenderText_Blended(font, text.data(), text.size(), color);
    }

    std::vector<SDL_Surface*> lines; // Null for an empty line
    int width = 0;
    for (size_t start = 0;;) {
        const size_t end    = text.find('\n', start);
        const size_t length = (end == std::string_view::npos ? text.size() : end) - start;
        SDL_Surface* line   = length > 0 ? TTF_RenderText_Blended(font, text.data() + start, length, color) : nullptr;
        if (line) width = std::max(width, line->w);
        lines.push_back(line);
        if (end == std::string_view::npos) break;
        start = end + 1;
    }

    // Lines blended over their own color at no opacity keep their color and alpha,
    // also where a line's descenders reach into the next
    const int skip     = TTF_GetFontLineSkip(font);
    const int height   = TTF_GetFontHeight(font) + skip * static_cast<int>(lines.size() - 1);
    SDL_Surface* block = width > 0 ? SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888) : nullptr;
    if (block) SDL_FillSurfaceRect(block, nullptr, SDL_MapSurfaceRGBA(block, color.r, color.g, color.b, 0));
    for (size_t i = 0; i < lines.size(); ++i) {
        if (!lines[i]) continue;
        if (block) {
            SDL_Rect at = {0, skip * static_cast<int>(i), lines[i]->w, lines[i]->h};
            SDL_SetSurfaceBlendMode(lines[i], SDL_BLENDMODE_BLEND);
            SDL_BlitSurface(lines[i], nullptr, block, &at);
        }
        SDL_DestroySurface(lines[i]);
    }
    return block;
}

} // namespace

namespace detail {

RendererTextEngine::RendererTextEngine(SDL_Renderer* renderer) { reset(renderer); }

RendererTextEngine::~RendererTextEngine() { reset(nullptr); }

RendererTextEngine::RendererTextEngine(RendererTextEngine&& other) noexcept
    : renderer_(std::exchange(other.renderer_, nullptr)),
      engine_(std::exchange(other.engine_, nullptr)),
      scratch_(std::exchange(other.scratch_, nullptr)),
      scratchFont_(std::exchange(other.scratchFont_, nullptr)),
      lastOwner_(std::exchange(other.lastOwner_, nullptr)) {}

RendererTextEngine& RendererTextEngine::operator=(RendererTextEngine&& other) noexcept {
    if (this != &other) {
        reset(nullptr);
        renderer_    = std::exchange(other.renderer_, nullptr);
        engine_      = std::exchange(other.engine_, nullptr);
        scratch_     = std::exchange(other.scratch_, nullptr);
        scratchFont_ = std::exchange(other.scratchFont_, nullptr);
        lastOwner_   = std::exchange(other.lastOwner_, nullptr);
    }
    return *this;
}

void RendererTextEngine::reset(SDL_Renderer* renderer) {
    if (scratch_) {
        TTF_DestroyText(scratch_);
        scratch_ = nullptr;
    }
    if (engine_) {
        TTF_DestroyRendererTextEngine(engine_);
        engine_ = nullptr;
    }
    scratchFont_ = nullptr;
    lastOwner_   = nullptr;
    renderer_    = renderer;
    if (renderer_) {
        engine_ = TTF_CreateRendererTextEngine(renderer_);
        if (!engine_) renderer_ = nullptr;
    }
}

bool RendererTextEngine::prepareScratch(const void* owner, TTF_Font* font, std::string_view text, SDL_Color color,
                                        int& w, int& h) {
    if (!engine_ || !font) return false;
    if (!scratch_) {
        scratch_ = TTF_CreateText(engine_, font, text.data(), text.size());
        if (!scratch_) return false;
        scratchFont_ = font;
    } else {
        if (scratchFont_ != font) {
            if (!TTF_SetTextFont(scratch_, font)) return false;
            scratchFont_ = font;
        }
        if (!TTF_SetTextString(scratch_, text.data(), text.size())) return false;
    }
    TTF_SetTextColor(scratch_, color.r, color.g, color.b, color.a);
    lastOwner_ = owner;
    w = h = 0;
    return TTF_GetTextSize(scratch_, &w, &h);
}

void RendererTextEngine::drawScratch(const void* owner, TTF_Font* font, std::string_view text, SDL_Color color, int x,
                                     int y) {
    if (!engine_ || !font) return;
    if (lastOwner_ != owner || !scratch_) {
        int w = 0, h = 0;
        if (!prepareScratch(owner, font, text, color, w, h)) return;
    }
    TTF_DrawRendererText(scratch_, static_cast<float>(x), static_cast<float>(y));
}

} // namespace detail

CachedText::CachedText(CachedText&& other) noexcept
    : texture(std::exchange(other.texture, nullptr)),
      width(std::exchange(other.width, 0)),
      height(std::exchange(other.height, 0)),
      text(std::move(other.text)),
      color(other.color),
      font(std::exchange(other.font, nullptr)),
      renderer(std::exchange(other.renderer, nullptr)),
      rendererProps(std::exchange(other.rendererProps, 0)),
      atlasReady_(std::exchange(other.atlasReady_, false)) {}

CachedText& CachedText::operator=(CachedText&& other) noexcept {
    if (this != &other) {
        destroy();
        texture       = std::exchange(other.texture, nullptr);
        width         = std::exchange(other.width, 0);
        height        = std::exchange(other.height, 0);
        text          = std::move(other.text);
        color         = other.color;
        font          = std::exchange(other.font, nullptr);
        renderer      = std::exchange(other.renderer, nullptr);
        rendererProps = std::exchange(other.rendererProps, 0);
        atlasReady_   = std::exchange(other.atlasReady_, false);
    }
    return *this;
}

void CachedText::destroy() {
    // A widget that moved to another window can outlive its old renderer,
    // which took the texture with it. Every renderer has a name property;
    // properties IDs, unlike addresses, aren't reused.
    if (texture && SDL_HasProperty(rendererProps, SDL_PROP_RENDERER_NAME_STRING)) SDL_DestroyTexture(texture);
    texture     = nullptr;
    atlasReady_ = false;
}

VELO_NOINLINE void CachedText::bake(RenderContext& ctx) {
    const bool software  = ctx.isSoftwareRenderer();
    const SDL_Color fill = software ? color : SDL_Color{255, 255, 255, 255};
    SDL_Surface* surf    = renderLines(font, text, fill);
    if (surf) {
        texture = SDL_CreateTextureFromSurface(ctx.renderer, surf);
        width   = surf->w;
        height  = surf->h;
        SDL_DestroySurface(surf);
        if (texture && !software) {
            SDL_SetTextureColorMod(texture, color.r, color.g, color.b);
            SDL_SetTextureAlphaMod(texture, color.a);
        }
    }
}

void CachedText::update(RenderContext& ctx, std::string_view newText, SDL_Color newColor, TTF_Font* newFont) {
    if (!newFont) newFont = ctx.font;
    const SDL_PropertiesID props = ctx.rendererProperties();
    const bool software          = ctx.isSoftwareRenderer();
    const bool sameColor =
        color.r == newColor.r && color.g == newColor.g && color.b == newColor.b && color.a == newColor.a;
    // The properties tell a new renderer from a destroyed one at the same address
    if (texture && font == newFont && renderer == ctx.renderer && props == rendererProps && text == newText &&
        (!software || sameColor)) {
        if (!sameColor) {
            color = newColor;
            SDL_SetTextureColorMod(texture, color.r, color.g, color.b);
            SDL_SetTextureAlphaMod(texture, color.a);
        }
        return; // Cache hit!
    }
    destroy();
    text.assign(newText.data(), newText.size());
    color         = newColor;
    font          = newFont;
    renderer      = ctx.renderer;
    rendererProps = props;
    if (text.empty() || !font) {
        width = height = 0;
        return;
    }
    bake(ctx);
}

void CachedText::prepare(RenderContext& ctx, std::string_view newText, SDL_Color newColor, TTF_Font* newFont) {
    if (!newFont) newFont = ctx.font;
    const SDL_PropertiesID props = ctx.rendererProperties();
    const bool software          = ctx.isSoftwareRenderer();
    const bool sameColor =
        color.r == newColor.r && color.g == newColor.g && color.b == newColor.b && color.a == newColor.a;
    if (texture && font == newFont && renderer == ctx.renderer && props == rendererProps && text == newText &&
        (!software || sameColor)) {
        if (!sameColor) {
            color = newColor;
            SDL_SetTextureColorMod(texture, color.r, color.g, color.b);
            SDL_SetTextureAlphaMod(texture, color.a);
        }
        return; // Baked texture cache hit
    }
    if (texture && font == newFont && text == newText) {
        // Already promoted to a baked texture; re-bake on renderer replacement
        // so pixels stay consistent across GPU device resets.
        destroy();
        color         = newColor;
        renderer      = ctx.renderer;
        rendererProps = props;
        bake(ctx);
        return;
    }
    if (atlasReady_ && font == newFont && renderer == ctx.renderer && props == rendererProps && text == newText) {
        // Second consecutive draw of the same text: promote to a baked texture
        // for fast single-blit steady-state repaints
        atlasReady_ = false;
        color       = newColor;
        bake(ctx);
        return;
    }
    detail::RendererTextEngine* eng = ctx.activeTextEngine();
    if (!eng || newText.empty() || !newFont || newText.find('\n') != std::string_view::npos) {
        update(ctx, newText, newColor, newFont);
        return;
    }
    destroy();
    text.assign(newText.data(), newText.size());
    color         = newColor;
    font          = newFont;
    renderer      = ctx.renderer;
    rendererProps = props;
    if (eng->prepareScratch(this, font, text, color, width, height)) {
        atlasReady_ = true;
        return;
    }
    bake(ctx);
}

void CachedText::draw(RenderContext& ctx, int x, int y) const {
    if (texture) {
        drawTexture(ctx.renderer, texture, {x, y, width, height});
    } else if (atlasReady_) {
        if (detail::RendererTextEngine* eng = ctx.activeTextEngine()) {
            eng->drawScratch(this, font, text, color, x, y);
        }
    }
}

} // namespace velo
