#pragma once

#include "velo/Widget.h"

#include <functional>
#include <string>

namespace velo {

// --- StackPanel Widget (Vertical or Horizontal Auto-Layout) ---
// Children are placed one after another, each getting its desired size along
// the stacking direction and the panel's full content size across it.
class StackPanel : public Widget {
public:
    enum class Orientation { Vertical, Horizontal };

    Orientation orientation = Orientation::Vertical;
    int padding             = 20;
    int spacing             = 12;

    void layout(const SDL_Rect& rect) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx) override;
};

// --- Label Widget ---
// Sizes to its text (at least kMinHeight tall); the text is vertically centered.
class Label : public Widget {
public:
    static constexpr int kMinHeight = 26;

    Label(std::string txt, SDL_Color col);

    // Call Window::markDirty() afterwards: a new text can change the label's size
    void setText(const std::string& newText) { text = newText; }
    const std::string& getText() const { return text; }

    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx) override;

private:
    std::string text;
    SDL_Color color;
    CachedText cache;
    TextMeasureCache measured;
};

// --- Button Widget ---
class Button : public Widget {
public:
    std::function<void()> onClick;

    Button(std::string txt, int w, int h);

    void setText(const std::string& newText) { text = newText; }
    const std::string& getText() const { return text; }
    bool isHovered() const { return hovered; }
    bool isPressed() const { return pressed; }

    bool handleEvent(const SDL_Event& e) override;
    void render(RenderContext& ctx) override;

protected:
    // Used when width/height are 0: the text plus kPaddingX on each side
    SDL_Point measureContent(const LayoutContext& ctx) override;

private:
    static constexpr int kPaddingX  = 16;
    static constexpr int kMinHeight = 38;

    bool isPointInside(int x, int y) const;

    std::string text;
    bool hovered = false;
    bool pressed = false;
    CachedText cache;
    TextMeasureCache measured;
};

} // namespace velo
