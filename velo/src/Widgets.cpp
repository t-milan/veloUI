#include "velo/Widgets.h"

#include <algorithm>

namespace velo {

// --- StackPanel ---
SDL_Point StackPanel::measureContent(const LayoutContext& ctx, SDL_Point available) {
    const bool vertical = orientation_ == Orientation::Vertical;
    const int pad       = px(padding_);

    // Children may be as long as they like along the panel, and get its width
    // (its height, if horizontal) less the padding across it
    const SDL_Point space = vertical ? SDL_Point{shrink(available.x, pad * 2), kUnbounded}
                                     : SDL_Point{kUnbounded, shrink(available.y, pad * 2)};
    int along = 0, across = 0, shown = 0;
    for (auto& child : children) {
        SDL_Point size = child->measure(ctx, space);
        along += vertical ? size.y : size.x;
        across = std::max(across, vertical ? size.x : size.y);
        if (!hiddenItself(*child)) ++shown; // Hidden ones get no spacing either
    }
    if (shown > 1) along += px(spacing_) * (shown - 1);

    return vertical ? SDL_Point{across + pad * 2, along + pad * 2} : SDL_Point{along + pad * 2, across + pad * 2};
}

void StackPanel::layout(const SDL_Rect& rect) {
    bounds = rect;
    const int pad = px(padding_), gap = px(spacing_);
    const int contentW = std::max(rect.w - pad * 2, 0);
    const int contentH = std::max(rect.h - pad * 2, 0);
    int x = rect.x + pad;
    int y = rect.y + pad;

    for (auto& child : children) {
        const SDL_Point& size = child->desiredSize();
        if (hiddenItself(*child)) {
            child->arrange({x, y, 0, 0}); // Clears its bounds
        } else if (orientation_ == Orientation::Vertical) {
            child->arrange({rect.x + pad, y, contentW, size.y});
            y += size.y + gap;
        } else {
            child->arrange({x, rect.y + pad, size.x, contentH});
            x += size.x + gap;
        }
    }
}

// --- Label ---
Label::Label(std::string txt, Tone tone) : text(std::move(txt)), tone(tone) {}

Label::Label(std::string txt, SDL_Color fixedColor) : text(std::move(txt)), color(fixedColor), fixed(true) {}

void Label::setText(const std::string& newText) {
    if (newText == text) return;
    text = newText;
    invalidate(); // A new text can change the label's size
}

void Label::setTone(Tone newTone) {
    if (!fixed && newTone == tone) return;
    tone  = newTone;
    fixed = false;
    invalidate(false);
}

void Label::setColor(SDL_Color newColor) {
    if (fixed && newColor.r == color.r && newColor.g == color.g && newColor.b == color.b && newColor.a == color.a) {
        return;
    }
    color = newColor;
    fixed = true;
    invalidate(false);
}

void Label::setTextStyle(TextStyle newStyle) {
    if (newStyle == style) return;
    style = newStyle;
    invalidate(); // Another font size
}

SDL_Color Label::colorIn(const Theme& theme) const {
    if (!isEnabled()) return theme.textDisabled;
    if (fixed) return color;
    return tone == Tone::Secondary ? theme.textSecondary : theme.textPrimary;
}

SDL_Point Label::measureContent(const LayoutContext& ctx, SDL_Point available) {
    SDL_Point size = measured.measure(ctx, text, wrap_ ? available.x : kUnbounded, ctx.fontFor(style));
    if (trim_ != Trim::None && !wrap_) size.x = std::min(size.x, available.x);
    return {size.x, std::max(size.y, px(kMinHeight))};
}

void Label::render(RenderContext& ctx) {
    TTF_Font* font = ctx.fontFor(style);
    shown_         = trim_ == Trim::None || wrap_ ? measured.lines()
                     : trim_ == Trim::End         ? ellipsize(font, text, bounds.w)
                                                  : ellipsizeMiddle(font, text, bounds.w);
    cache.update(ctx, shown_, colorIn(ctx.theme), font);
    if (cache.texture) {
        SDL_Rect dst = {bounds.x, bounds.y + (bounds.h - cache.height) / 2, cache.width, cache.height};
        drawTexture(ctx.renderer, cache.texture, dst);
    }
}

// --- ButtonBase ---
bool ButtonBase::handleEvent(const SDL_Event& e) {
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        bool inside = isPointInside(toPixel(e.motion.x), toPixel(e.motion.y));
        if (inside != hovered) {
            hovered = inside;
            if (!hovered) pressed = false;
            return true; // State changed -> trigger dirty redraw
        }
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
        if (isPointInside(toPixel(e.button.x), toPixel(e.button.y))) {
            pressed = true;
            return true;
        }
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
        if (pressed) {
            pressed = false;
            if (isPointInside(toPixel(e.button.x), toPixel(e.button.y))) {
                click();
            }
            return true;
        }
    }
    return false;
}

bool ButtonBase::handleKey(const SDL_KeyboardEvent& key) {
    if (key.key != SDLK_SPACE) return false;
    if (key.down) {
        if (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) return false;
        if (!key.repeat) spaceDown = true;
        return true;
    }
    if (!spaceDown) return false;
    spaceDown = false;
    click();
    return true;
}

void ButtonBase::focusChanged(bool focused) {
    if (!focused) spaceDown = false; // Releasing Space elsewhere must not click
}

bool ButtonBase::isPointInside(int x, int y) const {
    return x >= bounds.x && x < (bounds.x + bounds.w) &&
           y >= bounds.y && y < (bounds.y + bounds.h);
}

// --- Button ---
Button::Button(std::string txt, int w, int h) : text(std::move(txt)) {
    setWidth(w);
    setHeight(h);
}

void Button::setText(const std::string& newText) {
    if (newText == text) return;
    text = newText;
    invalidate(); // Sizes the button without an explicit size
}

void Button::setIcon(std::shared_ptr<const Image> icon) {
    if (icon == icon_) return;
    icon_ = std::move(icon);
    invalidate();
}

SDL_Point Button::measureContent(const LayoutContext& ctx, SDL_Point) {
    SDL_Point size = text.empty() ? SDL_Point{0, 0} : measured.measure(ctx, text);
    const int ic   = icon_ ? px(iconSize_) : 0;
    const int gap  = (icon_ && !text.empty()) ? px(kIconGap) : 0;
    return {ic + gap + size.x + px(kPaddingX) * 2, std::max({size.y, ic, px(kMinHeight)})};
}

void Button::click() {
    if (checkable_) setChecked(!checked_);
    if (onClick) onClick();
}

bool Button::handleKey(const SDL_KeyboardEvent& key) {
    if (ButtonBase::handleKey(key)) return true;
    const bool modified = (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) != 0;
    if ((key.key == SDLK_RETURN || key.key == SDLK_KP_ENTER) && key.down && !modified) {
        if (!key.repeat) click();
        return true;
    }
    return false;
}

void Button::render(RenderContext& ctx) {
    const Theme& theme = ctx.theme;
    const bool down    = isPressed();
    const bool enabled = isEnabled();
    SDL_Color bg;
    if (!enabled) {
        bg = default_ ? theme.accentDisabled : theme.controlDisabled;
    } else if (default_) {
        bg = down ? theme.accentActive : (isHovered() ? theme.accentHover : theme.accentNormal);
    } else {
        bg = down ? theme.btnActive : (isHovered() ? theme.btnHover : theme.btnNormal);
    }

    // Subtle 1px press offset for snappy tactile feedback
    int yOffset = down ? px(1) : 0;
    SDL_Rect body = {bounds.x, bounds.y + yOffset, bounds.w, bounds.h};
    const int radius = px(theme.cornerRadius);

    // Body with a crisp 1px border highlight; 2px and stronger on the default button
    const bool strong       = default_ && enabled;
    const SDL_Color& border = !enabled
                                  ? theme.borderDisabled
                                  : (default_ ? theme.defaultBorder
                                              : (checked_ ? theme.toolCheckedBorder : theme.btnBorder));
    fillRoundedRectWithBorder(ctx.renderer, body, radius, bg, border, px(strong ? 2 : 1));
    if (checked_ && !default_ && enabled) {
        fillRoundedRect(ctx.renderer, body, radius, theme.toolChecked);
        strokeRoundedRect(ctx.renderer, body, radius, theme.toolCheckedBorder, px(1));
    }

    // Focus ring inside the body, clear of the default border and of neighbouring widgets
    if (isFocused() && ctx.focusVisible) {
        const int inset = px(3);
        strokeRoundedRect(ctx.renderer, {body.x + inset, body.y + inset, body.w - inset * 2, body.h - inset * 2},
                          std::max(radius - inset, 0), theme.focusRing, px(1));
    }

    // Centered optional icon + cached label
    const SDL_Color label = default_ ? (enabled ? theme.accentText : theme.accentTextDisabled)
                                      : (enabled ? theme.btnText : theme.textDisabled);
    const int ic          = icon_ ? px(iconSize_) : 0;
    cache.update(ctx, text, label);
    const bool hasText = !text.empty() && cache.texture != nullptr;
    const int gap      = (icon_ && hasText) ? px(kIconGap) : 0;
    const int totalW   = ic + gap + (hasText ? cache.width : 0);
    int x              = body.x + (body.w - totalW) / 2;
    if (icon_) {
        const SDL_Rect dst = {x, body.y + (body.h - ic) / 2, ic, ic};
        if (monochromeIcon_) {
            icon_->drawMask(ctx.renderer, dst, label);
        } else {
            icon_->draw(ctx.renderer, dst, enabled ? 255 : 100);
        }
        x += ic + gap;
    }
    if (hasText) {
        SDL_Rect txtRect = {x, body.y + (body.h - cache.height) / 2, cache.width, cache.height};
        drawTexture(ctx.renderer, cache.texture, txtRect);
    }
}

} // namespace velo
