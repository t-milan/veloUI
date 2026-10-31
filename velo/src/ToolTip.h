#pragma once

#include "velo/Widget.h"

#include <string>

namespace velo::detail {

// A tooltip's popup: Window decides when it shows and for which widget; this
// measures its text, places it at the pointer and draws it. Lines break at
// '\n' and to fit kMaxWidth, in the caption font.
class ToolTip {
public:
    static constexpr int kMaxWidth     = 320; // Logical pixels, border included
    static constexpr int kPaddingX     = 8;
    static constexpr int kPaddingY     = 5;
    static constexpr int kBelowPointer = 20; // Gap from the pointer's hot spot: clears a standard arrow cursor

    // Measures text and places the tooltip below pointer within area, or above
    // the pointer when there's no room below, in window coordinates
    void show(const std::string& text, SDL_Point pointer, const SDL_Rect& area, const LayoutContext& ctx);
    void hide() { shown_ = false; }

    bool shown() const { return shown_; }
    const std::string& text() const { return text_; } // Of the last show()
    const SDL_Rect& rect() const { return rect_; }    // In window coordinates

    // Draws it with origin, in window coordinates, at the target's top-left
    void render(RenderContext& ctx, SDL_Point origin) const;

    // Its texture belongs to a renderer: before that renderer goes
    void releaseTextures() { cache_.destroy(); }

private:
    std::string text_;
    WrappedText wrapped_;
    mutable CachedText cache_;
    SDL_Rect rect_ = {0, 0, 0, 0};
    float scale_   = 1.0f;
    bool shown_    = false;
};

} // namespace velo::detail
