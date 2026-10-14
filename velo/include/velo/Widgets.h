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
// Its color is a theme color (the theme's textPrimary or textSecondary, so it
// follows theme changes) or a fixed one.
class Label : public Widget {
public:
    static constexpr int kMinHeight = 26;

    enum class Tone { Primary, Secondary };

    explicit Label(std::string txt, Tone tone = Tone::Primary);
    Label(std::string txt, SDL_Color fixedColor);

    // Call Window::markDirty() afterwards: a new text can change the label's size
    void setText(const std::string& newText) { text = newText; }
    const std::string& getText() const { return text; }

    void setTone(Tone newTone) { tone = newTone; fixed = false; }
    void setColor(SDL_Color newColor) { color = newColor; fixed = true; }
    SDL_Color colorIn(const Theme& theme) const; // The color it draws with

    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx) override;

private:
    std::string text;
    Tone tone       = Tone::Primary;
    SDL_Color color = {0, 0, 0, 255}; // Only if fixed
    bool fixed      = false;
    CachedText cache;
    TextMeasureCache measured;
};

// --- ButtonBase: pressing and clicking, shared by buttons, check boxes and radio buttons ---
// A left-button press inside and release inside clicks. While focused, Space
// presses it and clicks on release; moving the focus away first cancels.
class ButtonBase : public Widget {
public:
    bool isHovered() const { return hovered; }
    bool isPressed() const { return pressed || spaceDown; }

    // What a click or key press does
    virtual void click() = 0;

    bool acceptsFocus() const override { return true; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;

protected:
    void focusChanged(bool focused) override;

    bool isPointInside(int x, int y) const;

private:
    bool hovered   = false;
    bool pressed   = false; // By the mouse
    bool spaceDown = false; // By the Space key, until it is released
};

// --- Button Widget ---
// Clicked with the mouse, or while focused like a native button: Space presses
// it and clicks on release, Enter clicks at once.
class Button : public ButtonBase {
public:
    std::function<void()> onClick;
    bool isDefault = false; // Enter clicks it unless the focused widget uses Enter; drawn with a stronger border
    bool isCancel  = false; // Esc clicks it unless something else uses Esc

    Button(std::string txt, int w, int h);

    void setText(const std::string& newText) { text = newText; }
    const std::string& getText() const { return text; }

    // Calls onClick, as a click or key press does
    void click() override;

    bool handleKey(const SDL_KeyboardEvent& key) override;
    void render(RenderContext& ctx) override;

protected:
    // Used when width/height are 0: the text plus kPaddingX on each side
    SDL_Point measureContent(const LayoutContext& ctx) override;

private:
    static constexpr int kPaddingX  = 16;
    static constexpr int kMinHeight = 38;

    std::string text;
    CachedText cache;
    TextMeasureCache measured;
};

} // namespace velo
