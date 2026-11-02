#include "velo/Border.h"

#include <algorithm>

namespace velo {

namespace {

SDL_Color resolve(const Border::Paint& paint, SDL_Color card) {
    switch (paint.kind) {
    case Border::Paint::Kind::Card:  return card;
    case Border::Paint::Kind::Fixed: return paint.color;
    default:                         return {0, 0, 0, 0};
    }
}

} // namespace

void Border::setBorderBrush(const Paint& paint) {
    // A border takes space only while it has a color
    const bool layout = (borderBrush_.kind == Paint::Kind::None) != (paint.kind == Paint::Kind::None);
    setField(borderBrush_, paint, layout);
}

void Border::setBorderThickness(int thickness) {
    setField(borderThickness_, thickness, borderBrush_.kind != Paint::Kind::None);
}

SDL_Color Border::backgroundIn(const Theme& theme) const { return resolve(background_, theme.cardBg); }

SDL_Color Border::borderBrushIn(const Theme& theme) const { return resolve(borderBrush_, theme.cardBorder); }

Thickness Border::inset() const {
    const int line = borderBrush_.kind == Paint::Kind::None ? 0 : px(borderThickness_);
    return {px(padding_.left) + line, px(padding_.top) + line, px(padding_.right) + line, px(padding_.bottom) + line};
}

SDL_Point Border::measureContent(const LayoutContext& ctx, SDL_Point available) {
    const Thickness in  = inset();
    const int insetX    = in.left + in.right;
    const int insetY    = in.top + in.bottom;
    const SDL_Point content =
        Widget::measureContent(ctx, {shrink(available.x, insetX), shrink(available.y, insetY)});
    return {content.x + insetX, content.y + insetY};
}

void Border::layout(const SDL_Rect& rect) {
    bounds              = rect;
    const Thickness in  = inset();
    const SDL_Rect slot = {rect.x + in.left, rect.y + in.top, std::max(rect.w - in.left - in.right, 0),
                           std::max(rect.h - in.top - in.bottom, 0)};
    for (auto& child : children) child->arrange(slot);
}

void Border::render(RenderContext& ctx) {
    const SDL_Color fill = backgroundIn(ctx.theme);
    const SDL_Color line = borderBrushIn(ctx.theme);
    const int width      = line.a ? px(borderThickness_) : 0;
    const int radius     = px(cornerRadius_);
    if (fill.a == 255 && width > 0) {
        fillRoundedRectWithBorder(ctx.renderer, bounds, radius, fill, line, width);
    } else {
        // A translucent background shows through a translucent border, as it does over an opaque one
        if (fill.a) fillRoundedRect(ctx.renderer, bounds, radius, fill);
        if (width > 0) strokeRoundedRect(ctx.renderer, bounds, radius, line, width);
    }
    Widget::render(ctx);
}

} // namespace velo
