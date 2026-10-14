#pragma once

#include "velo/Widget.h"

#include <functional>
#include <string>

namespace velo {

// --- StackPanel Widget (Vertical Auto-Layout) ---
class StackPanel : public Widget {
public:
    int padding = 20;
    int spacing = 12;

    void layout(const SDL_Rect& available) override;
};

// --- Label Widget ---
class Label : public Widget {
public:
    Label(std::string txt, SDL_Color col);

    void setText(const std::string& newText) { text = newText; }
    const std::string& getText() const { return text; }

    void render(RenderContext& ctx) override;

private:
    std::string text;
    SDL_Color color;
    CachedText cache;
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

private:
    bool isPointInside(int x, int y) const;

    std::string text;
    bool hovered = false;
    bool pressed = false;
    CachedText cache;
};

} // namespace velo
