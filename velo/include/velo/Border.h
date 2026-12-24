#pragma once

#include "velo/Widget.h"

namespace velo {

// --- Border Widget ---
// Draws a background, a border or both behind its content, with optional
// rounded corners, and keeps its content inside a padding: a card behind a
// search bar, a framed panel. Its children are its content, each arranged in
// the space inside the border and padding; several lie on top of each other,
// as in one grid cell. It is as large as its content plus the padding and the
// border on each side.
//
// Its background and border are each nothing, the theme's card colors
// (Theme::cardBg and Theme::cardBorder, which follow theme changes) or a fixed
// color. A border is drawn inside the bounds, borderThickness() wide, over
// the background; with no border color it takes no space. The content isn't
// clipped to the rounded corners: give it padding to keep it clear of them.
//
// Without a background it draws nothing under its children, so like a
// StackPanel it is see-through: where it has no child, the mouse goes to the
// widgets under it.
class Border : public Widget {
public:
    // What a border fills (background) or outlines with (border)
    struct Paint {
        enum class Kind { None, Card, Fixed };
        Kind kind       = Kind::None;
        SDL_Color color = {0, 0, 0, 0}; // Only for Kind::Fixed

        static Paint none() { return {}; }
        static Paint card() { return {Kind::Card, {0, 0, 0, 0}}; } // Theme::cardBg or Theme::cardBorder
        static Paint fixed(SDL_Color color) { return {Kind::Fixed, color}; }

        bool operator==(const Paint& o) const {
            return kind == o.kind && (kind != Kind::Fixed || (color.r == o.color.r && color.g == o.color.g &&
                                                              color.b == o.color.b && color.a == o.color.a));
        }
        bool operator!=(const Paint& o) const { return !(*this == o); }
    };

    const Paint& background() const { return background_; }
    const Paint& borderBrush() const { return borderBrush_; }
    int borderThickness() const { return borderThickness_; } // Logical pixels; 1 by default
    int cornerRadius() const { return cornerRadius_; }       // Logical pixels; 0: square corners
    const Thickness& padding() const { return padding_; }    // Between the border and the content

    void setBackground(const Paint& paint) { setField(background_, paint, false); }
    void setBackground(SDL_Color color) { setBackground(Paint::fixed(color)); }
    void setBorderBrush(const Paint& paint);
    void setBorderBrush(SDL_Color color) { setBorderBrush(Paint::fixed(color)); }
    void setBorderThickness(int thickness);
    void setCornerRadius(int radius) { setField(cornerRadius_, radius, false); }
    void setPadding(const Thickness& padding) { setField(padding_, padding); }

    // The colors it draws with in theme; alpha 0 where it draws nothing
    SDL_Color backgroundIn(const Theme& theme) const;
    SDL_Color borderBrushIn(const Theme& theme) const;

    void render(RenderContext& ctx) override;
    void layout(const SDL_Rect& rect) override;
    bool seeThrough() const override { return background_.kind == Paint::Kind::None; }
    bool dragsWindowAt(int, int) const override { return true; }

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    // Border and padding on each side, in window pixels
    Thickness inset() const;

    Paint background_;
    Paint borderBrush_;
    int borderThickness_ = 1;
    int cornerRadius_    = 0;
    Thickness padding_;
};

} // namespace velo
