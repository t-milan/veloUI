#pragma once

#include "velo/Theme.h"

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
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
    bool focusVisible      = false;   // Draw focus rings: the keyboard was used to move focus
};

// SDL3 draws and reports the mouse in float coordinates; widgets lay out on
// whole pixels. These take integer coordinates.
void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect);
void drawRect(SDL_Renderer* renderer, const SDL_Rect& rect);
void drawLine(SDL_Renderer* renderer, int x1, int y1, int x2, int y2);
void drawTexture(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Rect& dst);

// A rectangle with antialiased corners of radius (clamped to half its size)
void fillRoundedRect(SDL_Renderer* renderer, const SDL_Rect& rect, int radius, SDL_Color color);

// fillRoundedRect with a border of borderWidth. fill must be opaque; the border
// may be translucent over it.
void fillRoundedRectWithBorder(SDL_Renderer* renderer, const SDL_Rect& rect, int radius, SDL_Color fill,
                               SDL_Color border, int borderWidth = 1);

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

class Window;

// Layout runs in two passes, started by layoutTree():
//   1. measure(): bottom-up, every widget computes its desired size
//   2. arrange(): top-down, each parent gives every child a slot and the child
//      positions itself in it according to its alignment, then layout() runs
//      with the final rect so containers can arrange their own children
//
// Keyboard focus is kept by Window: a widget whose acceptsFocus() is true gets
// it when clicked or reached with Tab/Shift+Tab, and then receives key presses
// through handleKey() before anything else in the window.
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
    bool tabStop  = true; // false: Tab skips the widget, though a click still focuses it

    virtual ~Widget() = default;

    // Returns true if the event caused a visual state change requiring a redraw.
    // Mouse events only: keys go to the focused widget's handleKey().
    virtual bool handleEvent(const SDL_Event& e);
    virtual void render(RenderContext& ctx);

    virtual bool acceptsFocus() const { return false; }

    // True while the widget has the focus of its window and that window is active
    bool isFocused() const { return focused_; }

    // A key press or release while focused. Returns true if the widget used it;
    // the window then repaints and passes the key on to nobody else. Leave keys
    // with Left Alt held alone, so menu access keys keep working.
    virtual bool handleKey(const SDL_KeyboardEvent&) { return false; }

    // Text entry: while a widget that wants it is focused, the window turns on
    // SDL text input and passes typed text (UTF-8) to handleTextInput(), which
    // returns true if the widget used it
    virtual bool wantsTextInput() const { return false; }
    virtual bool handleTextInput(std::string_view) { return false; }

    // Timed state of the focused widget, such as a blinking caret. nextTick() is
    // when tick() should next run, in SDL_GetTicks() milliseconds, or 0 for
    // never; the event loop sleeps until then. tick() returns true to repaint.
    virtual Uint64 nextTick() const { return 0; }
    virtual bool tick(Uint64) { return false; }

    const std::vector<std::unique_ptr<Widget>>& getChildren() const { return children; }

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

    // Called when isFocused() changes, e.g. to cancel a key press in progress
    virtual void focusChanged(bool) {}

    std::vector<std::unique_ptr<Widget>> children;

private:
    friend class Window;

    void setFocused(bool focused);

    SDL_Point desired_ = {0, 0};
    bool focused_      = false;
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
