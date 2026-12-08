#pragma once

#include "velo/Widget.h"

#include <algorithm>
#include <optional>

namespace velo {

// ============================================================================
// PROGRESS BAR (Horizontal Determinate Progress Indicator)
// ============================================================================
// Rounded horizontal bar filled proportionally to value() in [0.0, 1.0].
// Uses the theme's accent color unless fillColor() overrides it.
class ProgressBar : public Widget {
public:
    static constexpr int kDefaultWidth  = 180;
    static constexpr int kDefaultHeight = 6;

    double value() const { return value_; }
    void setValue(double fraction);

    const std::optional<SDL_Color>& fillColor() const { return fillColor_; }
    void setFillColor(std::optional<SDL_Color> color);

    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    double value_ = 0.0;
    std::optional<SDL_Color> fillColor_;
};

} // namespace velo
