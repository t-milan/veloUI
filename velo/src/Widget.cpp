#include "velo/Widget.h"

#include <algorithm>
#include <utility>

namespace velo {

void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect) {
    SDL_FRect f;
    SDL_RectToFRect(&rect, &f);
    SDL_RenderFillRect(renderer, &f);
}

void drawRect(SDL_Renderer* renderer, const SDL_Rect& rect) {
    SDL_FRect f;
    SDL_RectToFRect(&rect, &f);
    SDL_RenderRect(renderer, &f);
}

void drawLine(SDL_Renderer* renderer, int x1, int y1, int x2, int y2) {
    SDL_RenderLine(renderer, static_cast<float>(x1), static_cast<float>(y1), static_cast<float>(x2), static_cast<float>(y2));
}

void drawTexture(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Rect& dst) {
    SDL_FRect f;
    SDL_RectToFRect(&dst, &f);
    SDL_RenderTexture(renderer, texture, nullptr, &f);
}

SDL_Point LayoutContext::textSize(const std::string& text, TTF_Font* withFont) const {
    if (measureText) return measureText(text);
    if (!withFont) withFont = font;
    SDL_Point size = {0, 0};
    if (withFont && !text.empty()) TTF_GetStringSize(withFont, text.c_str(), 0, &size.x, &size.y);
    return size;
}

SDL_Point TextMeasureCache::measure(const LayoutContext& ctx, const std::string& text, TTF_Font* font) {
    if (ctx.measureText) return ctx.measureText(text);
    if (!font) font = ctx.font;
    if (!valid_ || font_ != font || text_ != text) {
        size_  = ctx.textSize(text, font);
        text_  = text;
        font_  = font;
        valid_ = true;
    }
    return size_;
}

bool Widget::handleEvent(const SDL_Event& e) {
    bool dirty = false;
    for (auto& child : children) {
        dirty |= child->handleEvent(e);
    }
    return dirty;
}

SDL_Point Widget::measure(const LayoutContext& ctx) {
    SDL_Point content = measureContent(ctx);
    desired_          = {std::max(width > 0 ? width : content.x, minWidth),
                         std::max(height > 0 ? height : content.y, minHeight)};
    return desired_;
}

SDL_Point Widget::measureContent(const LayoutContext& ctx) {
    SDL_Point size = {0, 0};
    for (auto& child : children) {
        SDL_Point childSize = child->measure(ctx);
        size.x              = std::max(size.x, childSize.x);
        size.y              = std::max(size.y, childSize.y);
    }
    return size;
}

namespace {

// Resolves one axis of arrange(): returns {position, size} within [start, start + available)
std::pair<int, int> alignAxis(Align align, int explicitSize, int desired, int start, int available) {
    available = std::max(available, 0);
    if (align == Align::Stretch && explicitSize <= 0) return {start, available};

    int size = std::min(desired, available);
    switch (align) {
    case Align::Center: return {start + (available - size) / 2, size};
    case Align::End:    return {start + available - size, size};
    default:            return {start, size};
    }
}

} // namespace

void Widget::arrange(const SDL_Rect& slot) {
    auto [x, w] = alignAxis(hAlign, width, desired_.x, slot.x, slot.w);
    auto [y, h] = alignAxis(vAlign, height, desired_.y, slot.y, slot.h);
    layout({x, y, w, h});
}

void Widget::layout(const SDL_Rect& rect) {
    bounds = rect;
    for (auto& child : children) {
        child->arrange(rect);
    }
}

void layoutTree(Widget& root, const SDL_Rect& area, const LayoutContext& ctx) {
    root.measure(ctx);
    root.arrange(area);
}

void Widget::render(RenderContext& ctx) {
    for (auto& child : children) {
        child->render(ctx);
    }
}

void Widget::addChild(std::unique_ptr<Widget> child) {
    children.push_back(std::move(child));
}

void Widget::setFocused(bool focused) {
    if (focused == focused_) return;
    focused_ = focused;
    focusChanged(focused);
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

    SDL_Surface* surf = TTF_RenderText_Blended(font, text.c_str(), 0, color);
    if (surf) {
        texture = SDL_CreateTextureFromSurface(ctx.renderer, surf);
        width   = surf->w;
        height  = surf->h;
        SDL_DestroySurface(surf);
    }
}

} // namespace velo
