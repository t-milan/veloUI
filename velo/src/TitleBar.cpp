#include "velo/TitleBar.h"

#include "velo/TabControl.h"

#include <algorithm>
#include <utility>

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

void TitleBar::setTitle(const std::string& title) {
    if (title_ == title) return;
    title_ = title;
    if (afterWidget_) invalidate(); // It moves with the title's end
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

std::unique_ptr<Widget> TitleBar::replace(Widget*& slot, std::unique_ptr<Widget> widget) {
    std::unique_ptr<Widget> old = slot ? removeChild(*slot) : nullptr;
    slot                        = widget.get();
    if (widget) addChild(std::move(widget));
    return old;
}

std::unique_ptr<Widget> TitleBar::setWidget(std::unique_ptr<Widget> widget) {
    slot_ = {0, 0, 0, 0};
    return replace(widget_, std::move(widget));
}

std::unique_ptr<Widget> TitleBar::setAfterWidget(std::unique_ptr<Widget> widget) {
    afterSlot_ = {0, 0, 0, 0};
    return replace(afterWidget_, std::move(widget));
}

std::unique_ptr<Widget> TitleBar::setEndWidget(std::unique_ptr<Widget> widget) {
    endSlot_ = {0, 0, 0, 0};
    return replace(endWidget_, std::move(widget));
}

namespace {

// Whether a press at x, y is for widget or one inside it, rather than on a bare part
bool takesPress(const Widget& widget, int x, int y) {
    if (!contains(widget.bounds, x, y) || !widget.isVisible()) return false;
    if (const Widget* top = widget.topChildAt(x, y); top && takesPress(*top, x, y)) return true;
    return !widget.dragsWindowAt(x, y) || widget.contextMenu() || !widget.toolTip().empty();
}

} // namespace

bool TitleBar::isDragArea(int x, int y) const {
    if (x < bounds.x || x >= buttonsLeft() || y < bounds.y || y >= bounds.y + bounds.h) return false;
    // Content cut off at the slot's end is not there
    if (widget_ && contains(slot_, x, y) && takesPress(*widget_, x, y)) return false;
    if (afterWidget_ && contains(afterSlot_, x, y) && takesPress(*afterWidget_, x, y)) return false;
    return !(endWidget_ && contains(endSlot_, x, y) && takesPress(*endWidget_, x, y));
}

int TitleBar::contentOffset() const { return px(12) + (iconSurface_ ? px(kIconSize) + px(10) : 0); }

SDL_Rect TitleBar::widgetArea() const {
    const int left = bounds.x + contentOffset(), right = endSlot_.w > 0 ? endSlot_.x : buttonsLeft();
    return {left, bounds.y, std::max(right - left, 0), bounds.h};
}

SDL_Rect TitleBar::headArea() const {
    const SDL_Rect area = widgetArea();
    int end             = area.x + (slot_.w > 0 ? slot_.w : std::min(titleWidth_, area.w));
    if (afterSlot_.w > 0) end = afterSlot_.x + afterSlot_.w;
    return {bounds.x, bounds.y, end - bounds.x, bounds.h};
}

int TitleBar::fixedWidth() const { return contentOffset() + px(kDragRoom) + buttonCount() * px(kButtonWidth); }

int TitleBar::leastWidth() const {
    return fixedWidth() + (afterWidget_ ? afterWidget_->desiredSize().x : 0) + (endWidget_ ? endWidget_->desiredSize().x : 0);
}

int TitleBar::minimumWidth(const LayoutContext& ctx) const {
    const int icon   = iconSurface_ ? kIconSize + 10 : 0;
    const int height = scaled(kHeight, ctx.scale);
    const int widget = widget_ ? widget_->measure(ctx, {kUnbounded, height}).x : 0;
    const int after  = afterWidget_ ? afterWidget_->measure(ctx, {kUnbounded, height}).x : 0;
    const int end    = endWidget_ ? endWidget_->measure(ctx, {kUnbounded, height}).x : 0;
    const int middle = widget > 0 ? widget : ctx.textSize(title_, ctx.chromeFont()).x;
    const int empty  = (widget > 0 || after > 0 ? kDragRoom : 0) + (widget > 0 ? 0 : kTitleGap);
    return middle + after + end + scaled(12 + icon + empty + buttonCount() * kButtonWidth, ctx.scale);
}

SDL_Point TitleBar::measureContent(const LayoutContext& ctx, SDL_Point available) {
    const int height = px(kHeight);
    for (CaptionButton* button : {close_, maximize_, minimize_}) {
        if (button) button->measure(ctx);
    }
    titleWidth_ = ctx.textSize(title_, ctx.chromeFont()).x;
    // The main widget last: it gets what the others and the empty stretch leave
    int room = shrink(available.x, fixedWidth());
    if (endWidget_) room = shrink(room, endWidget_->measure(ctx, {room, height}).x);
    if (afterWidget_) room = shrink(room, afterWidget_->measure(ctx, {room, height}).x);
    if (widget_) widget_->measure(ctx, {room, height});
    return {0, height}; // As wide as its window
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

    int room         = std::max(bounds.w - fixedWidth(), 0);
    const int height = bounds.h, top = bounds.y;
    const auto take  = [&room](const Widget* widget) { // Null or hidden: nothing
        const int w = widget ? std::clamp(widget->desiredSize().x, 0, room) : 0;
        room -= w;
        return w;
    };
    const int end = take(endWidget_);
    endSlot_      = {buttonsLeft() - end, top, end, height};
    const int after = take(afterWidget_);
    slot_           = {bounds.x + contentOffset(), top, take(widget_), height};
    const int before = slot_.w > 0 ? slot_.w : std::min(titleWidth_ + px(kTitleGap), room);
    afterSlot_       = {slot_.x + before, top, after, height};
    if (endWidget_) endWidget_->arrange(endSlot_);
    if (afterWidget_) afterWidget_->arrange(afterSlot_);
    if (widget_) widget_->arrange(slot_);
}

namespace {

bool showsJoinedTabs(const Widget& widget) {
    if (!widget.isVisible()) return false;
    if (const auto* strip = dynamic_cast<const TabStrip*>(&widget)) return strip->showsJoinedTabs();
    const auto& children = widget.getChildren();
    return std::any_of(children.begin(), children.end(), [](const auto& child) { return showsJoinedTabs(*child); });
}

} // namespace

void TitleBar::render(RenderContext& ctx) {
    // Joined tabs stand out against a darker bar, which their strip leaves to it
    const bool tabs    = ctx.theme.titleBarBg.a == 0 && widget_ && showsJoinedTabs(*widget_);
    const SDL_Color bg = tabs ? ctx.theme.tabStripBg : ctx.theme.titleBarBg;
    if (bg.a > 0) {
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

    // Title, clipped only when it would run under the next widget or the caption
    // buttons; not while a widget is in its place
    const SDL_Color color = active_ ? ctx.theme.titleText : ctx.theme.titleTextInactive;
    const bool titled     = slot_.w <= 0;
    if (titled) titleCache_.update(ctx, title_, color, ctx.captionFont);
    const int next        = afterSlot_.w > 0 ? afterSlot_.x : endSlot_.w > 0 ? endSlot_.x : buttonsLeft();
    const SDL_Rect clip   = {x, bounds.y, next - px(kTitleGap) - x, bounds.h};
    if (titled && titleCache_.texture && clip.w > 0) {
        SDL_Rect dst = {x, bounds.y + (bounds.h - titleCache_.height) / 2, titleCache_.width, titleCache_.height};
        if (titleCache_.width > clip.w || titleCache_.height > clip.h) {
            ClipScope scope(ctx.renderer, clip);
            drawTexture(ctx.renderer, titleCache_.texture, dst);
        } else {
            drawTexture(ctx.renderer, titleCache_.texture, dst);
        }
    }

    for (CaptionButton* button : {minimize_, maximize_, close_}) {
        if (button) button->render(ctx);
    }

    // The widgets' texts and monochrome icons have the title's color, and dim
    // with it while the window is inactive
    const SDL_Color primary = ctx.theme.textPrimary, secondary = ctx.theme.textSecondary;
    ctx.theme.textPrimary = color;
    if (!active_) ctx.theme.textSecondary = color;
    const auto draw = [&ctx](Widget* widget, const SDL_Rect& slot) {
        if (!widget || !widget->isVisible() || slot.w <= 0) return;
        ClipScope scope(ctx.renderer, slot);
        if (!scope.empty()) widget->render(ctx);
    };
    draw(widget_, slot_);
    draw(afterWidget_, afterSlot_);
    draw(endWidget_, endSlot_);
    ctx.theme.textPrimary   = primary;
    ctx.theme.textSecondary = secondary;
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
