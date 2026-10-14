#pragma once

#include "velo/Theme.h"

#include <SDL.h>
#include <SDL_ttf.h>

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

class Widget {
public:
    std::string id;
    SDL_Rect bounds = {0, 0, 0, 0};
    virtual ~Widget() = default;

    // Returns true if the event caused a visual state change requiring a redraw
    virtual bool handleEvent(const SDL_Event& e);
    virtual void layout(const SDL_Rect& available);
    virtual void render(RenderContext& ctx);

    void addChild(std::unique_ptr<Widget> child);

protected:
    std::vector<std::unique_ptr<Widget>> children;
};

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
