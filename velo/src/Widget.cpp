#include "velo/Widget.h"

#include "velo/Menu.h"
#include "NoInline.h"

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

namespace {

bool isContinuationByte(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

// How many of candidates[first...] (ascending) fits() is true for, counting
// from first: a binary search, as text gets no narrower when it gets longer
template <typename Fits>
size_t countFitting(const std::vector<size_t>& candidates, size_t first, Fits fits) {
    size_t lo = first, hi = candidates.size(); // Fits before lo, doesn't from hi
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (fits(candidates[mid])) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo - first;
}

// Appends the lines of paragraph, which has no '\n', broken to fit maxWidth.
// Returns true if it had to break it.
template <typename Width>
bool wrapParagraph(std::string_view paragraph, int maxWidth, Width width, std::vector<std::string_view>& lines) {
    if (maxWidth == kUnbounded || width(paragraph) <= maxWidth) {
        lines.push_back(paragraph);
        return false;
    }

    // Where the words end: before each run of spaces, and at the end
    std::vector<size_t> wordEnds;
    for (size_t i = 1; i <= paragraph.size(); ++i) {
        if (i == paragraph.size() || (paragraph[i] == ' ' && paragraph[i - 1] != ' ')) wordEnds.push_back(i);
    }

    size_t start = 0, word = 0; // The line's start, and the first word that ends after it
    while (start < paragraph.size()) {
        while (wordEnds[word] <= start) ++word;
        auto fits = [&](size_t end) { return width(paragraph.substr(start, end - start)) <= maxWidth; };

        // As many words as fit or, if even the first is too wide, as many of its
        // characters, at least one
        size_t end       = 0;
        const size_t fit = countFitting(wordEnds, word, fits);
        if (fit > 0) {
            end = wordEnds[word + fit - 1];
        } else {
            std::vector<size_t> chars;
            for (size_t i = start + 1; i <= wordEnds[word]; ++i) {
                if (i == wordEnds[word] || !isContinuationByte(paragraph[i])) chars.push_back(i);
            }
            end = chars[std::max<size_t>(countFitting(chars, 0, fits), 1) - 1];
        }
        lines.push_back(paragraph.substr(start, end - start));

        const bool wordEnded = fit > 0 || end == wordEnds[word];
        start                = end;
        if (wordEnded) {
            while (start < paragraph.size() && paragraph[start] == ' ') ++start; // Spaces at the break
        }
    }
    return true;
}

} // namespace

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
    auto width = [&](std::string_view line) { return ctx.textSize(std::string(line), font).x; };
    std::vector<std::string_view> lines;
    const std::string_view all(text);
    for (size_t start = 0;;) {
        const size_t end           = all.find('\n', start);
        std::string_view paragraph = all.substr(start, end == std::string_view::npos ? end : end - start);
        if (!paragraph.empty() && paragraph.back() == '\r') paragraph.remove_suffix(1);
        broken_ |= wrapParagraph(paragraph, maxWidth, width, lines);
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
    const bool press = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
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
        pressing_     = true;
    } else if (e.type == SDL_EVENT_MOUSE_MOTION && e.motion.state == 0) {
        pressing_     = false; // The release went elsewhere, e.g. to another window
        pressedChild_ = nullptr;
    }

    bool dirty = false;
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
    if (menu) adopt(*menu);
    contextMenu_ = std::move(menu);
}

void Widget::addChild(std::unique_ptr<Widget> child) {
    child->parent_ = this;
    children.push_back(std::move(child));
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
    removed->parent_ = nullptr;
    invalidate();
    return removed;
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

// text in color, its lines one under the other, a line skip apart. SDL_ttf
// draws the same with TTF_RenderText_Blended_Wrapped, but leaves out an empty
// last line, which WrappedText counts.
SDL_Surface* renderLines(TTF_Font* font, const std::string& text, SDL_Color color) {
    if (text.find('\n') == std::string::npos) return TTF_RenderText_Blended(font, text.c_str(), 0, color);

    std::vector<SDL_Surface*> lines; // Null for an empty line
    int width = 0;
    for (size_t start = 0;;) {
        const size_t end    = text.find('\n', start);
        const size_t length = (end == std::string::npos ? text.size() : end) - start;
        SDL_Surface* line   = length > 0 ? TTF_RenderText_Blended(font, text.c_str() + start, length, color) : nullptr;
        if (line) width = std::max(width, line->w);
        lines.push_back(line);
        if (end == std::string::npos) break;
        start = end + 1;
    }

    // Lines blended over the color at no opacity keep their color and alpha,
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

void CachedText::destroy() {
    // A widget that moved to another window can outlive its old renderer,
    // which took the texture with it. Every renderer has a name property;
    // properties IDs, unlike addresses, aren't reused.
    if (texture && SDL_HasProperty(rendererProps, SDL_PROP_RENDERER_NAME_STRING)) SDL_DestroyTexture(texture);
    texture = nullptr;
}

void CachedText::update(RenderContext& ctx, const std::string& newText, SDL_Color newColor, TTF_Font* newFont) {
    if (!newFont) newFont = ctx.font;
    // The properties tell a new renderer from a destroyed one at the same address
    if (texture && text == newText && font == newFont && renderer == ctx.renderer &&
        color.r == newColor.r && color.g == newColor.g && color.b == newColor.b &&
        SDL_GetRendererProperties(ctx.renderer) == rendererProps) {
        return; // Cache hit! Zero work needed.
    }
    destroy();
    text          = newText;
    color         = newColor;
    font          = newFont;
    renderer      = ctx.renderer;
    rendererProps = SDL_GetRendererProperties(ctx.renderer);
    if (text.empty() || !font) return;

    SDL_Surface* surf = renderLines(font, text, color);
    if (surf) {
        texture = SDL_CreateTextureFromSurface(ctx.renderer, surf);
        width   = surf->w;
        height  = surf->h;
        SDL_DestroySurface(surf);
    }
}

} // namespace velo
