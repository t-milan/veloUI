#include "velo/Widgets.h"

namespace velo {

// --- StackPanel ---
void StackPanel::layout(const SDL_Rect& available) {
    bounds = available;
    int currentY = available.y + padding;
    int contentW = available.w - (padding * 2);

    for (auto& child : children) {
        int childW = child->bounds.w > 0 ? child->bounds.w : contentW;
        int childH = child->bounds.h > 0 ? child->bounds.h : 28;
        child->layout({available.x + padding, currentY, childW, childH});
        currentY += childH + spacing;
    }
}

// --- Label ---
Label::Label(std::string txt, SDL_Color col) : text(std::move(txt)), color(col) {
    bounds.h = 26;
}

void Label::render(RenderContext& ctx) {
    cache.update(ctx, text, color);
    if (cache.texture) {
        SDL_Rect dst = {bounds.x, bounds.y + (bounds.h - cache.height) / 2, cache.width, cache.height};
        SDL_RenderCopy(ctx.renderer, cache.texture, nullptr, &dst);
    }
}

// --- Button ---
Button::Button(std::string txt, int w, int h) : text(std::move(txt)) {
    bounds.w = w;
    bounds.h = h;
}

bool Button::handleEvent(const SDL_Event& e) {
    if (e.type == SDL_MOUSEMOTION) {
        bool inside = isPointInside(e.motion.x, e.motion.y);
        if (inside != hovered) {
            hovered = inside;
            if (!hovered) pressed = false;
            return true; // State changed -> trigger dirty redraw
        }
    } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        if (isPointInside(e.button.x, e.button.y)) {
            pressed = true;
            return true;
        }
    } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        if (pressed) {
            pressed = false;
            if (isPointInside(e.button.x, e.button.y) && onClick) {
                onClick();
            }
            return true;
        }
    }
    return false;
}

void Button::render(RenderContext& ctx) {
    SDL_Color bg = pressed ? ctx.theme.btnActive
                 : (hovered ? ctx.theme.btnHover : ctx.theme.btnNormal);

    // Subtle 1px press offset for snappy tactile feedback
    int yOffset = pressed ? 1 : 0;
    SDL_Rect drawRect = {bounds.x, bounds.y + yOffset, bounds.w, bounds.h};

    // Fill button body
    SDL_SetRenderDrawColor(ctx.renderer, bg.r, bg.g, bg.b, bg.a);
    SDL_RenderFillRect(ctx.renderer, &drawRect);

    // Crisp 1px border highlight
    SDL_SetRenderDrawColor(ctx.renderer, ctx.theme.btnBorder.r, ctx.theme.btnBorder.g,
                           ctx.theme.btnBorder.b, ctx.theme.btnBorder.a);
    SDL_RenderDrawRect(ctx.renderer, &drawRect);

    // Centered cached label
    cache.update(ctx, text, ctx.theme.textPrimary);
    if (cache.texture) {
        SDL_Rect txtRect = {
            drawRect.x + (drawRect.w - cache.width) / 2,
            drawRect.y + (drawRect.h - cache.height) / 2,
            cache.width,
            cache.height
        };
        SDL_RenderCopy(ctx.renderer, cache.texture, nullptr, &txtRect);
    }
}

bool Button::isPointInside(int x, int y) const {
    return x >= bounds.x && x < (bounds.x + bounds.w) &&
           y >= bounds.y && y < (bounds.y + bounds.h);
}

} // namespace velo
