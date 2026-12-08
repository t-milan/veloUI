#include "velo/ProgressBar.h"

namespace velo {

void ProgressBar::setValue(double fraction) {
    const double clamped = std::clamp(fraction, 0.0, 1.0);
    if (clamped == value_) return;
    value_ = clamped;
    invalidate(false);
}

void ProgressBar::setFillColor(std::optional<SDL_Color> color) {
    const bool same = (!color && !fillColor_) ||
                      (color && fillColor_ && color->r == fillColor_->r && color->g == fillColor_->g &&
                       color->b == fillColor_->b && color->a == fillColor_->a);
    if (same) return;
    fillColor_ = color;
    invalidate(false);
}

SDL_Point ProgressBar::measureContent(const LayoutContext& ctx, SDL_Point) {
    return {scaled(kDefaultWidth, ctx.scale), scaled(kDefaultHeight, ctx.scale)};
}

void ProgressBar::render(RenderContext& ctx) {
    if (bounds.w <= 0 || bounds.h <= 0) return;
    const int radius = bounds.h / 2;
    fillRoundedRect(ctx.renderer, bounds, radius, ctx.theme.divider);
    if (value_ > 0.0) {
        int fillW = static_cast<int>(SDL_lround(static_cast<double>(bounds.w) * value_));
        if (fillW > 0) {
            fillW = std::min(bounds.w, std::max(fillW, std::min(bounds.w, bounds.h)));
            const SDL_Color fill =
                isEnabled() ? fillColor_.value_or(ctx.theme.accentNormal) : ctx.theme.accentDisabled;
            fillRoundedRect(ctx.renderer, {bounds.x, bounds.y, fillW, bounds.h}, radius, fill);
        }
    }
}

} // namespace velo
