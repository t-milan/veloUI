#include "velo/TitleBar.h"

namespace velo {

// --- CaptionButton ---
CaptionButton::CaptionButton(Kind kind, int w, int h) : Button("", w, h), kind_(kind) {}

void CaptionButton::render(RenderContext& ctx) {
    const Theme& theme = ctx.theme;
    SDL_Color bg       = {0, 0, 0, 0};
    SDL_Color glyph    = (active_ || isHovered()) ? theme.titleText : theme.titleTextInactive;

    if (kind_ == Kind::Close && (isHovered() || isPressed())) {
        bg    = isPressed() ? theme.closePressed : theme.closeHover;
        glyph = {255, 255, 255, 255};
    } else if (isPressed()) {
        bg = theme.captionPressed;
    } else if (isHovered()) {
        bg = theme.captionHover;
    }

    if (bg.a > 0) {
        SDL_SetRenderDrawColor(ctx.renderer, bg.r, bg.g, bg.b, bg.a);
        fillRect(ctx.renderer, bounds);
    }

    drawGlyph(ctx.renderer, bounds.x + bounds.w / 2, bounds.y + bounds.h / 2, glyph);
}

// 10x10 px glyphs matching the Windows caption buttons, drawn with crisp 1px
// lines, scaled up with the lines thickening
void CaptionButton::drawGlyph(SDL_Renderer* renderer, int cx, int cy, SDL_Color color) const {
    const int n = px(10), line = px(1);
    const int l = cx - n / 2, t = cy - n / 2, r = l + n - 1, b = t + n - 1;
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    switch (kind_) {
    case Kind::Minimize:
        fillRect(renderer, {l, cy, n, line});
        break;
    case Kind::Maximize:
        if (maximized_) {
            // Restore: front square plus the visible top/right edges of the one behind it
            const int d = px(2);
            strokeRoundedRect(renderer, {l, t + d, n - d, n - d}, 0, color, line);
            fillRect(renderer, {l + d, t, n - d, line});
            fillRect(renderer, {r - line + 1, t, line, n - d});
        } else {
            strokeRoundedRect(renderer, {l, t, n, n}, 0, color, line);
        }
        break;
    case Kind::Close:
        if (line == 1) {
            drawLine(renderer, l, t, r, b);
            drawLine(renderer, r, t, l, b);
        } else {
            velo::drawGlyph(renderer, Glyph::Cross, {l, t, n, n}, color); // Thicker lines need antialiasing
        }
        break;
    }
}

// --- TitleBar ---
TitleBar::TitleBar(std::string title, bool minimizeButton, bool maximizeButton) : title_(std::move(title)) {
    auto makeButton = [this](CaptionButton::Kind kind, std::function<void()> TitleBar::*action) {
        auto button     = std::make_unique<CaptionButton>(kind, kButtonWidth, kHeight);
        button->onClick = [this, action]() {
            if (this->*action) (this->*action)();
        };
        CaptionButton* raw = button.get();
        addChild(std::move(button));
        return raw;
    };
    if (minimizeButton) minimize_ = makeButton(CaptionButton::Kind::Minimize, &TitleBar::onMinimize);
    if (maximizeButton) maximize_ = makeButton(CaptionButton::Kind::Maximize, &TitleBar::onToggleMaximize);
    close_ = makeButton(CaptionButton::Kind::Close, &TitleBar::onClose);
    bounds.h  = kHeight;
}

TitleBar::~TitleBar() {
    releaseIconTexture();
    if (iconSurface_) SDL_DestroySurface(iconSurface_);
}

void TitleBar::setIcon(SDL_Surface* icon) {
    releaseIconTexture();
    if (iconSurface_) SDL_DestroySurface(iconSurface_);
    iconSurface_ = icon;
}

void TitleBar::releaseIconTexture() {
    // The window replaces its renderer when the GPU device is reset or lost,
    // which takes the texture with the old one. Every renderer has a name property.
    if (iconTexture_ && SDL_HasProperty(iconRenderer_, SDL_PROP_RENDERER_NAME_STRING)) SDL_DestroyTexture(iconTexture_);
    iconTexture_  = nullptr;
    iconRenderer_ = 0;
}

int TitleBar::buttonCount() const {
    return (close_ != nullptr) + (maximize_ != nullptr) + (minimize_ != nullptr);
}

int TitleBar::buttonsLeft() const {
    return bounds.x + bounds.w - buttonCount() * px(kButtonWidth);
}

void TitleBar::setMaximized(bool maximized) {
    maximized_ = maximized;
    if (maximize_) maximize_->setMaximized(maximized);
}

void TitleBar::setActive(bool active) {
    active_ = active;
    for (CaptionButton* button : {close_, maximize_, minimize_}) {
        if (button) button->setActive(active);
    }
}

bool TitleBar::isDragArea(int x, int y) const {
    return x >= bounds.x && x < buttonsLeft() &&
           y >= bounds.y && y < bounds.y + bounds.h;
}

int TitleBar::minimumWidth(const LayoutContext& ctx) const {
    const int icon  = iconSurface_ ? kIconSize + 10 : 0;
    const int title = ctx.textSize(title_, ctx.chromeFont()).x;
    return title + scaled(12 + icon + 8 + buttonCount() * kButtonWidth, ctx.scale);
}

void TitleBar::layout(const SDL_Rect& available) {
    bounds = {available.x, available.y, available.w, px(kHeight)};

    // Caption buttons are right-aligned: [minimize][maximize][close]
    const int buttonWidth = px(kButtonWidth);
    int x                 = bounds.x + bounds.w;
    for (CaptionButton* button : {close_, maximize_, minimize_}) {
        if (!button) continue;
        x -= buttonWidth;
        button->layout({x, bounds.y, buttonWidth, bounds.h});
    }
}

void TitleBar::render(RenderContext& ctx) {
    if (ctx.theme.titleBarBg.a > 0) {
        const SDL_Color& bg = ctx.theme.titleBarBg;
        SDL_SetRenderDrawColor(ctx.renderer, bg.r, bg.g, bg.b, bg.a);
        fillRect(ctx.renderer, bounds);
    }

    int x = bounds.x + px(12);

    const SDL_PropertiesID renderer = ctx.rendererProperties();
    if (iconTexture_ && iconRenderer_ != renderer) releaseIconTexture(); // Made for another renderer
    if (iconSurface_ && !iconTexture_) {
        iconTexture_  = SDL_CreateTextureFromSurface(ctx.renderer, iconSurface_);
        iconRenderer_ = renderer;
        if (iconTexture_) SDL_SetTextureScaleMode(iconTexture_, SDL_SCALEMODE_LINEAR);
    }
    if (iconTexture_) {
        const int size = px(kIconSize);
        drawTexture(ctx.renderer, iconTexture_, {x, bounds.y + (bounds.h - size) / 2, size, size});
        x += size + px(10);
    }

    // Title, clipped only when it would run under the caption buttons
    SDL_Color color = active_ ? ctx.theme.titleText : ctx.theme.titleTextInactive;
    titleCache_.update(ctx, title_, color, ctx.captionFont);
    SDL_Rect clip = {x, bounds.y, buttonsLeft() - px(8) - x, bounds.h};
    if (titleCache_.texture && clip.w > 0) {
        SDL_Rect dst = {x, bounds.y + (bounds.h - titleCache_.height) / 2, titleCache_.width, titleCache_.height};
        if (titleCache_.width > clip.w || titleCache_.height > clip.h) {
            ClipScope scope(ctx.renderer, clip);
            drawTexture(ctx.renderer, titleCache_.texture, dst);
        } else {
            drawTexture(ctx.renderer, titleCache_.texture, dst);
        }
    }

    Widget::render(ctx); // Caption buttons
}

// --- Window hit test ---
SDL_HitTestResult chromeHitTest(const TitleBar& bar, int x, int y, int windowW, int windowH, bool resizable) {
    if (resizable) {
        const int border = scaled(kResizeBorder, bar.scale()), corner = scaled(kResizeCorner, bar.scale());
        const bool nearL = x < border, nearR = x >= windowW - border;
        const bool nearT = y < border, nearB = y >= windowH - border;
        if (nearL || nearR || nearT || nearB) {
            const bool cornerL = x < corner, cornerR = x >= windowW - corner;
            const bool cornerT = y < corner, cornerB = y >= windowH - corner;
            if ((nearT && cornerL) || (nearL && cornerT)) return SDL_HITTEST_RESIZE_TOPLEFT;
            if ((nearT && cornerR) || (nearR && cornerT)) return SDL_HITTEST_RESIZE_TOPRIGHT;
            if ((nearB && cornerL) || (nearL && cornerB)) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
            if ((nearB && cornerR) || (nearR && cornerB)) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
            if (nearT) return SDL_HITTEST_RESIZE_TOP;
            if (nearB) return SDL_HITTEST_RESIZE_BOTTOM;
            if (nearL) return SDL_HITTEST_RESIZE_LEFT;
            return SDL_HITTEST_RESIZE_RIGHT;
        }
    }
    return bar.isDragArea(x, y) ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
}

} // namespace velo
