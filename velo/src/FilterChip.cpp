#include "velo/FilterChip.h"

#include <algorithm>
#include <cmath>

namespace velo {

namespace {

SDL_Color blendOver(SDL_Color bg, SDL_Color fg, float alpha) {
    auto ch = [alpha](Uint8 b, Uint8 f) -> Uint8 {
        long v = std::lround(static_cast<double>(b) * (1.0 - alpha) + static_cast<double>(f) * alpha);
        return static_cast<Uint8>(std::clamp(v, 0L, 255L));
    };
    return {ch(bg.r, fg.r), ch(bg.g, fg.g), ch(bg.b, fg.b), 255};
}

void drawTextInRect(const RenderContext& ctx, TTF_Font* font, std::string_view text, SDL_Color color,
                    const SDL_Rect& rect, bool centerHoriz) {
    if (!font || text.empty() || rect.w <= 1 || rect.h <= 1) return;
    auto* eng = ctx.activeTextEngine();
    if (!eng) return;

    int tw = 0, th = 0;
    if (!eng->prepareScratch(font, font, text, color, tw, th)) return;

    ClipScope clip(ctx.renderer, rect);
    if (clip.empty()) return;

    const int tx = centerHoriz ? (rect.x + (rect.w - tw) / 2) : rect.x;
    const int ty = rect.y + (rect.h - th) / 2;
    eng->drawScratch(font, font, text, color, tx, ty);
}

} // namespace

FilterChip::FilterChip(std::string text) : text_(std::move(text)) {}

void FilterChip::setText(std::string text) { setField(text_, text); }

void FilterChip::setChecked(bool checked) { setField(checked_, checked, false); }

void FilterChip::setBadge(std::string text, bool muted) {
    bool layoutChanged = (badge_ != text);
    bool visualChanged = layoutChanged || (badgeMuted_ != muted);
    badge_             = std::move(text);
    badgeMuted_        = muted;
    if (visualChanged) invalidate(layoutChanged);
}

void FilterChip::clearBadge() { setBadge({}, false); }

void FilterChip::setCount(int count) { setBadge(std::to_string(count), count <= 0); }

void FilterChip::setAccentColor(std::optional<SDL_Color> color) {
    lightAccent_ = color;
    darkAccent_  = color;
    invalidate(false);
}

void FilterChip::setAccentColors(SDL_Color light, SDL_Color dark) {
    lightAccent_ = light;
    darkAccent_  = dark;
    invalidate(false);
}

void FilterChip::setIcon(std::shared_ptr<const Image> icon) {
    bool had = (icon_ != nullptr);
    icon_    = std::move(icon);
    invalidate(had != (icon_ != nullptr));
}

void FilterChip::setIconSize(int size) { setField(iconSize_, std::max(size, 1)); }

void FilterChip::setMonochromeIcon(bool monochrome) { setField(monochromeIcon_, monochrome, false); }

void FilterChip::click() {
    checked_ = !checked_;
    invalidate(false);
    if (onClick) onClick();
}

bool FilterChip::handleKey(const SDL_KeyboardEvent& key) {
    if (key.type == SDL_EVENT_KEY_DOWN && (key.key == SDLK_RETURN || key.key == SDLK_KP_ENTER)) {
        click();
        return true;
    }
    return ButtonBase::handleKey(key);
}

SDL_Color FilterChip::resolveAccent(const Theme& theme) const {
    if (theme.isDark) {
        if (darkAccent_) return *darkAccent_;
        if (lightAccent_) return *lightAccent_;
    } else {
        if (lightAccent_) return *lightAccent_;
        if (darkAccent_) return *darkAccent_;
    }
    return theme.accentNormal;
}

SDL_Point FilterChip::measureContent(const LayoutContext& ctx, SDL_Point) {
    const float sc        = ctx.scale;
    TTF_Font* regularFont = ctx.chromeFont();
    TTF_Font* strongFont  = (ctx.styleFonts && ctx.styleFonts(TextStyle::CaptionStrong))
                                ? ctx.styleFonts(TextStyle::CaptionStrong)
                                : regularFont;

    int lw = 0, lh = 0;
    if (!text_.empty() && strongFont) {
        TTF_GetStringSize(strongFont, text_.data(), text_.size(), &lw, &lh);
    }

    const int padL = scaled(10, sc);
    const int padR = badge_.empty() ? scaled(10, sc) : scaled(5, sc);
    int totalW     = padL + padR;

    if (hasLeadingIcon()) {
        totalW += scaled(iconSize_, sc);
        if (!text_.empty() || !badge_.empty()) totalW += scaled(6, sc);
    }
    totalW += lw;
    if (!badge_.empty()) {
        int bw = 0, bh = 0;
        if (strongFont) TTF_GetStringSize(strongFont, badge_.data(), badge_.size(), &bw, &bh);
        const int badgeW = std::max(scaled(20, sc), bw + scaled(10, sc));
        if (!text_.empty()) totalW += scaled(7, sc);
        totalW += badgeW;
    }
    return {totalW, scaled(kDefaultHeight, sc)};
}

void FilterChip::render(RenderContext& ctx) {
    if (bounds.w <= 0 || bounds.h <= 0) return;
    const float sc      = ctx.scale;
    const Theme& theme  = ctx.theme;
    const bool dark     = theme.isDark;
    const bool active   = isEnabled();
    const bool strong   = checked_ && !badgeMuted_;
    const SDL_Color acc = resolveAccent(theme);

    const SDL_Color cardBase = dark ? SDL_Color{44, 44, 44, 255} : SDL_Color{255, 255, 255, 255};
    const int radius         = bounds.h / 2;
    const int borderW        = std::max(1, scaled(1, sc));

    SDL_Color fill;
    SDL_Color border;
    if (!active) {
        fill   = theme.controlDisabled;
        border = theme.borderDisabled;
    } else if (checked_) {
        const float tintAlpha =
            isPressed() ? (dark ? 0.28f : 0.19f) : (isHovered() ? (dark ? 0.22f : 0.15f) : (dark ? 0.15f : 0.09f));
        fill   = blendOver(cardBase, acc, tintAlpha);
        border = {acc.r, acc.g, acc.b,
                  static_cast<Uint8>(isHovered() ? (dark ? 175 : 145) : (dark ? 120 : 95))};
    } else {
        fill   = isPressed() ? theme.btnActive : (isHovered() ? theme.btnHover : cardBase);
        border = isHovered() ? (dark ? SDL_Color{255, 255, 255, 58} : SDL_Color{0, 0, 0, 56})
                             : (dark ? SDL_Color{255, 255, 255, 32} : SDL_Color{0, 0, 0, 30});
    }

    fillRoundedRectWithBorder(ctx.renderer, bounds, radius, fill, border, borderW);

    if (ctx.focusVisible && isFocused()) {
        strokeRoundedRect(ctx.renderer, bounds, radius, theme.focusRing, std::max(1, scaled(2, sc)));
    }

    const int padL = scaled(10, sc);
    const int padR = badge_.empty() ? scaled(10, sc) : scaled(5, sc);
    const int cy   = bounds.y + bounds.h / 2;
    int cursorX    = bounds.x + padL;

    // 1. Optional leading icon
    if (hasLeadingIcon()) {
        const int sz = scaled(iconSize_, sc);
        const SDL_Rect iconRect{cursorX, cy - sz / 2, sz, sz};
        SDL_Color iconCol = !active ? theme.textDisabled : (checked_ ? acc : theme.textSecondary);
        if (active && !checked_) iconCol.a = 175;
        if (iconRender) {
            iconRender(ctx, iconRect, iconCol);
        } else if (icon_) {
            if (monochromeIcon_) icon_->drawMask(ctx.renderer, iconRect, iconCol);
            else icon_->draw(ctx.renderer, iconRect, active ? (checked_ ? 255 : 175) : 110);
        }
        cursorX += sz + scaled(6, sc);
    }

    TTF_Font* regularFont = ctx.captionFont ? ctx.captionFont : ctx.font;
    TTF_Font* strongFont  = (ctx.styleFonts && ctx.styleFonts(TextStyle::CaptionStrong))
                                ? ctx.styleFonts(TextStyle::CaptionStrong)
                                : regularFont;

    // 2. Optional trailing badge pill
    int textRight = bounds.x + bounds.w - padR;
    if (!badge_.empty()) {
        int bw = 0, bh = 0;
        if (strongFont) TTF_GetStringSize(strongFont, badge_.data(), badge_.size(), &bw, &bh);
        const int badgeH = scaled(18, sc);
        const int badgeW = std::max(scaled(20, sc), bw + scaled(10, sc));
        const SDL_Rect badgeRect{bounds.x + bounds.w - padR - badgeW, cy - badgeH / 2, badgeW, badgeH};

        SDL_Color badgeBg;
        SDL_Color badgeFg;
        if (!active) {
            badgeBg = blendOver(fill, theme.textDisabled, 0.14f);
            badgeFg = theme.textDisabled;
        } else if (strong) {
            badgeBg        = acc;
            const int luma = (static_cast<int>(acc.r) * 299 + static_cast<int>(acc.g) * 587 +
                              static_cast<int>(acc.b) * 114) /
                             1000;
            badgeFg = (luma > 155) ? SDL_Color{20, 20, 20, 255} : SDL_Color{255, 255, 255, 255};
        } else {
            badgeBg = blendOver(fill, dark ? SDL_Color{255, 255, 255, 255} : SDL_Color{0, 0, 0, 255},
                                dark ? 0.09f : 0.07f);
            badgeFg = theme.textSecondary;
        }
        fillRoundedRect(ctx.renderer, badgeRect, badgeH / 2, badgeBg);
        drawTextInRect(ctx, strong ? strongFont : regularFont, badge_, badgeFg, badgeRect, true);
        textRight = badgeRect.x - scaled(7, sc);
    }

    // 3. Label
    if (!text_.empty() && textRight > cursorX) {
        TTF_Font* labelFont = strong ? strongFont : regularFont;
        SDL_Color labelFg   = !active ? theme.textDisabled : (checked_ ? theme.textPrimary : theme.textSecondary);
        drawTextInRect(ctx, labelFont, text_, labelFg, {cursorX, bounds.y, textRight - cursorX, bounds.h}, false);
    }
}

} // namespace velo
