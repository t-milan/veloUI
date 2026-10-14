#include "velo/Widget.h"

namespace velo {

bool Widget::handleEvent(const SDL_Event& e) {
    bool dirty = false;
    for (auto& child : children) {
        dirty |= child->handleEvent(e);
    }
    return dirty;
}

void Widget::layout(const SDL_Rect& available) {
    bounds = available;
    for (auto& child : children) {
        child->layout(available);
    }
}

void Widget::render(RenderContext& ctx) {
    for (auto& child : children) {
        child->render(ctx);
    }
}

void Widget::addChild(std::unique_ptr<Widget> child) {
    children.push_back(std::move(child));
}

void CachedText::destroy() {
    if (texture) {
        SDL_DestroyTexture(texture);
        texture = nullptr;
    }
}

void CachedText::update(RenderContext& ctx, const std::string& newText, SDL_Color newColor, TTF_Font* newFont) {
    if (!newFont) newFont = ctx.font;
    if (texture && text == newText && font == newFont &&
        color.r == newColor.r && color.g == newColor.g && color.b == newColor.b) {
        return; // Cache hit! Zero work needed.
    }
    destroy();
    text  = newText;
    color = newColor;
    font  = newFont;
    if (text.empty() || !font) return;

    SDL_Surface* surf = TTF_RenderUTF8_Blended(font, text.c_str(), color);
    if (surf) {
        texture = SDL_CreateTextureFromSurface(ctx.renderer, surf);
        width   = surf->w;
        height  = surf->h;
        SDL_FreeSurface(surf);
    }
}

} // namespace velo
