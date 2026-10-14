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

    SDL_SetRenderDrawColor(ctx.renderer, glyph.r, glyph.g, glyph.b, glyph.a);
    drawGlyph(ctx.renderer, bounds.x + bounds.w / 2, bounds.y + bounds.h / 2);
}

// 10x10 px glyphs matching the Windows caption buttons, drawn with crisp 1px lines
void CaptionButton::drawGlyph(SDL_Renderer* renderer, int cx, int cy) const {
    const int l = cx - 5, t = cy - 5, r = cx + 4, b = cy + 4;
    switch (kind_) {
    case Kind::Minimize:
        drawLine(renderer, l, cy, r, cy);
        break;
    case Kind::Maximize:
        if (maximized_) {
            // Restore: front square plus the visible top/right edges of the one behind it
            drawRect(renderer, {l, t + 2, 8, 8});
            drawLine(renderer, l + 2, t, r, t);
            drawLine(renderer, r, t, r, b - 2);
        } else {
            drawRect(renderer, {l, t, 10, 10});
        }
        break;
    case Kind::Close:
        drawLine(renderer, l, t, r, b);
        drawLine(renderer, r, t, l, b);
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
    if (iconTexture_) SDL_DestroyTexture(iconTexture_);
    if (iconSurface_) SDL_DestroySurface(iconSurface_);
}

void TitleBar::setIcon(SDL_Surface* icon) {
    if (iconTexture_) SDL_DestroyTexture(iconTexture_);
    if (iconSurface_) SDL_DestroySurface(iconSurface_);
    iconTexture_ = nullptr;
    iconSurface_ = icon;
}

std::vector<CaptionButton*> TitleBar::buttons() const {
    std::vector<CaptionButton*> result;
    for (CaptionButton* button : {close_, maximize_, minimize_}) {
        if (button) result.push_back(button);
    }
    return result;
}

int TitleBar::buttonsLeft() const {
    return bounds.x + bounds.w - static_cast<int>(buttons().size()) * kButtonWidth;
}

void TitleBar::setMaximized(bool maximized) {
    maximized_ = maximized;
    if (maximize_) maximize_->setMaximized(maximized);
}

void TitleBar::setActive(bool active) {
    active_ = active;
    for (CaptionButton* button : buttons()) {
        button->setActive(active);
    }
}

bool TitleBar::isDragArea(int x, int y) const {
    return x >= bounds.x && x < buttonsLeft() &&
           y >= bounds.y && y < bounds.y + bounds.h;
}

int TitleBar::minimumWidth(const LayoutContext& ctx) const {
    const int icon  = iconSurface_ ? kIconSize + 10 : 0;
    const int title = ctx.textSize(title_, ctx.chromeFont()).x;
    return 12 + icon + title + 8 + static_cast<int>(buttons().size()) * kButtonWidth;
}

void TitleBar::layout(const SDL_Rect& available) {
    bounds = {available.x, available.y, available.w, kHeight};

    // Caption buttons are right-aligned: [minimize][maximize][close]
    int x = bounds.x + bounds.w;
    for (CaptionButton* button : buttons()) {
        x -= kButtonWidth;
        button->layout({x, bounds.y, kButtonWidth, kHeight});
    }
}

void TitleBar::render(RenderContext& ctx) {
    if (ctx.theme.titleBarBg.a > 0) {
        const SDL_Color& bg = ctx.theme.titleBarBg;
        SDL_SetRenderDrawColor(ctx.renderer, bg.r, bg.g, bg.b, bg.a);
        fillRect(ctx.renderer, bounds);
    }

    int x = bounds.x + 12;

    if (iconSurface_ && !iconTexture_) {
        iconTexture_ = SDL_CreateTextureFromSurface(ctx.renderer, iconSurface_);
        if (iconTexture_) SDL_SetTextureScaleMode(iconTexture_, SDL_SCALEMODE_LINEAR);
    }
    if (iconTexture_) {
        drawTexture(ctx.renderer, iconTexture_, {x, bounds.y + (kHeight - kIconSize) / 2, kIconSize, kIconSize});
        x += kIconSize + 10;
    }

    // Title, clipped so it never runs under the caption buttons
    SDL_Color color = active_ ? ctx.theme.titleText : ctx.theme.titleTextInactive;
    titleCache_.update(ctx, title_, color, ctx.captionFont);
    SDL_Rect clip = {x, bounds.y, buttonsLeft() - 8 - x, kHeight};
    if (titleCache_.texture && clip.w > 0) {
        SDL_Rect dst = {x, bounds.y + (kHeight - titleCache_.height) / 2, titleCache_.width, titleCache_.height};
        SDL_SetRenderClipRect(ctx.renderer, &clip);
        drawTexture(ctx.renderer, titleCache_.texture, dst);
        SDL_SetRenderClipRect(ctx.renderer, nullptr);
    }

    Widget::render(ctx); // Caption buttons
}

// --- Window hit test ---
SDL_HitTestResult chromeHitTest(const TitleBar& bar, int x, int y, int windowW, int windowH, bool resizable) {
    if (resizable) {
        const bool nearL = x < kResizeBorder, nearR = x >= windowW - kResizeBorder;
        const bool nearT = y < kResizeBorder, nearB = y >= windowH - kResizeBorder;
        if (nearL || nearR || nearT || nearB) {
            const bool cornerL = x < kResizeCorner, cornerR = x >= windowW - kResizeCorner;
            const bool cornerT = y < kResizeCorner, cornerB = y >= windowH - kResizeCorner;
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
