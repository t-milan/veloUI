#include "ToolTip.h"

#include <algorithm>

namespace velo::detail {

void ToolTip::show(const std::string& text, SDL_Point pointer, const SDL_Rect& area, const LayoutContext& ctx) {
    text_          = text;
    scale_         = ctx.scale;
    auto px        = [this](int logical) { return scaled(logical, scale_); };
    const int padX = px(kPaddingX) + px(1), padY = px(kPaddingY) + px(1); // Inside a 1 px border
    const SDL_Point size = wrapped_.measure(ctx, text_, std::max(px(kMaxWidth) - padX * 2, 1), ctx.chromeFont());
    rect_.w = size.x + padX * 2;
    rect_.h = size.y + padY * 2;

    // Below the pointer, else above it, within the area
    const int right = area.x + area.w, bottom = area.y + area.h;
    rect_.x = std::max(area.x, std::min(pointer.x, right - rect_.w));
    rect_.y = pointer.y + px(kBelowPointer);
    if (rect_.y + rect_.h > bottom) rect_.y = std::max(area.y, pointer.y - px(2) - rect_.h);
    shown_ = true;
}

void ToolTip::render(RenderContext& ctx, SDL_Point origin) const {
    if (!shown_) return;
    const Theme& theme = ctx.theme;
    const SDL_Rect box = {rect_.x - origin.x, rect_.y - origin.y, rect_.w, rect_.h};
    const int line     = scaled(1, scale_);
    SDL_SetRenderDrawColor(ctx.renderer, theme.toolTipBg.r, theme.toolTipBg.g, theme.toolTipBg.b, theme.toolTipBg.a);
    fillRect(ctx.renderer, box);
    strokeRoundedRect(ctx.renderer, box, 0, theme.toolTipBorder, line);

    TTF_Font* font = ctx.captionFont ? ctx.captionFont : ctx.font;
    cache_.update(ctx, wrapped_.lines(), theme.toolTipText, font);
    if (cache_.texture) {
        drawTexture(ctx.renderer, cache_.texture,
                    {box.x + scaled(kPaddingX, scale_) + line, box.y + scaled(kPaddingY, scale_) + line, cache_.width,
                     cache_.height});
    }
}

} // namespace velo::detail
