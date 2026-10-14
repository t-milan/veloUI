#pragma once

#include "velo/Theme.h"

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace velo {

// ============================================================================
// RETAINED WIDGET HIERARCHY & TEXTURE CACHING
// ============================================================================
struct RenderContext {
    SDL_Renderer* renderer = nullptr;
    TTF_Font* font         = nullptr;
    Theme theme;
    TTF_Font* captionFont  = nullptr; // Smaller font for window chrome; falls back to font
};

// SDL3 draws and reports the mouse in float coordinates; widgets lay out on
// whole pixels. These take integer coordinates.
void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect);
void drawRect(SDL_Renderer* renderer, const SDL_Rect& rect);
void drawLine(SDL_Renderer* renderer, int x1, int y1, int x2, int y2);
void drawTexture(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Rect& dst);

// The pixel containing a float mouse coordinate (-0.5 is outside, not pixel 0)
inline int toPixel(float coordinate) { return static_cast<int>(SDL_floorf(coordinate)); }

// Text metrics for the measure pass. Uses TTF_GetStringSize with font, unless
// measureText is set (lets tests lay out deterministically without fonts).
struct LayoutContext {
    TTF_Font* font        = nullptr;
    TTF_Font* captionFont = nullptr; // Smaller font for window chrome and menus; falls back to font
    std::function<SDL_Point(const std::string&)> measureText;

    // A null withFont uses font
    SDL_Point textSize(const std::string& text, TTF_Font* withFont = nullptr) const;
    TTF_Font* chromeFont() const { return captionFont ? captionFont : font; }
};

// Remembers the size of the last measured string, so layout passes (e.g. on
// every window resize) don't re-measure unchanged text with the font. Results
// from a custom LayoutContext::measureText are not cached.
class TextMeasureCache {
public:
    // A null font uses ctx.font
    SDL_Point measure(const LayoutContext& ctx, const std::string& text, TTF_Font* font = nullptr);

private:
    std::string text_;
    TTF_Font* font_ = nullptr;
    SDL_Point size_ = {0, 0};
    bool valid_     = false;
};

// Placement inside a slot that is larger than the widget's desired size.
// Stretch fills the slot, unless the widget has an explicit size on that axis,
// in which case it behaves like Start.
enum class Align { Stretch, Start, Center, End };

// Cell of a child inside a Grid parent (ignored by other containers)
struct GridCell {
    int row        = 0;
    int column     = 0;
    int rowSpan    = 1;
    int columnSpan = 1;
};

// Layout runs in two passes, started by layoutTree():
//   1. measure(): bottom-up, every widget computes its desired size
//   2. arrange(): top-down, each parent gives every child a slot and the child
//      positions itself in it according to its alignment, then layout() runs
//      with the final rect so containers can arrange their own children
class Widget {
public:
    std::string id;
    SDL_Rect bounds = {0, 0, 0, 0}; // Final rect from the last layout

    int width     = 0; // Explicit size; 0 sizes the widget to its content
    int height    = 0;
    int minWidth  = 0; // Lower bound for the desired size, explicit or content
    int minHeight = 0;
    Align hAlign  = Align::Stretch;
    Align vAlign  = Align::Stretch;
    GridCell cell;

    virtual ~Widget() = default;

    // Returns true if the event caused a visual state change requiring a redraw
    virtual bool handleEvent(const SDL_Event& e);
    virtual void render(RenderContext& ctx);

    // Pass 1: computes and caches the desired size (explicit size wins over content)
    SDL_Point measure(const LayoutContext& ctx);
    const SDL_Point& desiredSize() const { return desired_; }

    // Pass 2: sizes and positions the widget within slot according to its alignment
    void arrange(const SDL_Rect& slot);

    // Called by arrange() with the final rect. The default stacks children on
    // top of each other, each arranged in the full rect.
    virtual void layout(const SDL_Rect& rect);

    void addChild(std::unique_ptr<Widget> child);

protected:
    // Desired size of the content. Containers must measure all their children
    // here. The default is the largest child.
    virtual SDL_Point measureContent(const LayoutContext& ctx);

    std::vector<std::unique_ptr<Widget>> children;

private:
    SDL_Point desired_ = {0, 0};
};

// Runs both layout passes over a widget tree within area
void layoutTree(Widget& root, const SDL_Rect& area, const LayoutContext& ctx);

// Cached Text Helper (Prevents per-frame CPU surface allocations)
class CachedText {
public:
    CachedText() = default;
    CachedText(const CachedText&)            = delete;
    CachedText& operator=(const CachedText&) = delete;
    ~CachedText() { destroy(); }

    void destroy();
    // Re-renders only when text, color or font changed. A null font uses ctx.font.
    void update(RenderContext& ctx, const std::string& newText, SDL_Color newColor, TTF_Font* newFont = nullptr);

    SDL_Texture* texture = nullptr;
    int width            = 0;
    int height           = 0;

private:
    std::string text;
    SDL_Color color = {0, 0, 0, 0};
    TTF_Font* font  = nullptr;
};

} // namespace velo
