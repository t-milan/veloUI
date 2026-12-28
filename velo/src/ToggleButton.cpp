#include "velo/ToggleButton.h"
#include "RadioGroup.h"
#include "Slide.h"
#include "velo/Application.h"

#include <algorithm>
#include <cmath>

namespace velo {

namespace {

constexpr int kFocusMargin = 4; // Of the focus ring around the mark and the text

} // namespace

// --- ToggleButton ---
ToggleButton::ToggleButton(std::string txt) : text(std::move(txt)) {
    setHAlign(Align::Start);
}

void ToggleButton::setText(const std::string& newText) {
    if (newText == text) return;
    text = newText;
    invalidate(); // A new text can change the size
}

SDL_Point ToggleButton::measureContent(const LayoutContext& ctx, SDL_Point) {
    const SDL_Point size = text.empty() ? SDL_Point{0, 0} : measured.measure(ctx, text);
    return {px(markSize().x) + (text.empty() ? 0 : px(kTextGap) + size.x), std::max(size.y, px(kMinHeight))};
}

SDL_Color ToggleButton::markFill(const Theme& theme) const {
    if (!isEnabled()) return checked ? theme.accentDisabled : theme.controlDisabled;
    if (checked) return isPressed() ? theme.accentActive : (isHovered() ? theme.accentHover : theme.accentNormal);
    return isPressed() ? theme.toggleBgPressed : (isHovered() ? theme.toggleBgHover : theme.toggleBg);
}

SDL_Color ToggleButton::markBorder(const Theme& theme) const {
    return isEnabled() ? theme.toggleBorder : theme.borderDisabled;
}

SDL_Color ToggleButton::markColor(const Theme& theme) const {
    return isEnabled() ? theme.accentText : theme.accentTextDisabled;
}

void ToggleButton::render(RenderContext& ctx) {
    const int cy         = bounds.y + bounds.h / 2;
    const SDL_Point size = {px(markSize().x), px(markSize().y)};
    const SDL_Rect mark  = {bounds.x, cy - size.y / 2, size.x, size.y};
    renderMark(ctx, mark);

    int right = mark.x + mark.w;
    int top = mark.y, bottom = mark.y + mark.h;
    cache.update(ctx, text, isEnabled() ? ctx.theme.textPrimary : ctx.theme.textDisabled);
    if (cache.texture) {
        const SDL_Rect dst = {mark.x + mark.w + px(kTextGap), cy - cache.height / 2, cache.width, cache.height};
        drawTexture(ctx.renderer, cache.texture, dst);
        right  = dst.x + dst.w;
        top    = std::min(top, dst.y);
        bottom = std::max(bottom, dst.y + dst.h);
    }

    // Around the mark and the text, like Windows 11's focus visuals, even if
    // that reaches a little past the bounds
    if (isFocused() && ctx.focusVisible) {
        const int margin    = px(kFocusMargin);
        const SDL_Rect ring = {bounds.x - margin, top - margin / 2, right - bounds.x + margin * 2, bottom - top + margin};
        strokeRoundedRect(ctx.renderer, ring, px(ctx.theme.cornerRadius), ctx.theme.focusRing, px(1));
    }
}

// --- CheckBox ---
CheckBox::CheckBox(std::string txt) : ToggleButton(std::move(txt)) {}

void CheckBox::setChecked(bool value) {
    if (value == checked) return;
    checked   = value;
    slide_    = 0.0f; // There at once
    slideDue_ = 0;
    invalidate(false);
}

void CheckBox::click() {
    const float from = slide_;
    setChecked(!checked);
    if (Window* host = window(); switch_ && host && host->application().animations()) {
        const float across = static_cast<float>(px(kSwitchWidth - kMarkSize));
        slide_             = from + (checked ? -across : across); // From where it is, also halfway
        slideDue_          = std::max<Uint64>(SDL_GetTicks(), 1);
        slideLast_         = 0;
        startTicking();
    }
    if (onChanged) onChanged();
}

bool CheckBox::tick(Uint64 now) {
    if (!slideDue_ || now < slideDue_) return false;
    const Uint64 frameMs = detail::displayFrameMs(window());
    const bool moving    = detail::slideTowards(slide_, 0.0f, detail::slideKeep(detail::slideElapsed(now, slideLast_, frameMs)));
    slideLast_           = now;
    slideDue_            = moving ? now + frameMs : 0;
    return true;
}

void CheckBox::renderSwitch(RenderContext& ctx, const SDL_Rect& rect) {
    const Theme& theme   = ctx.theme;
    const SDL_Color fill = markFill(theme);
    const int radius     = rect.h / 2;
    if (checked) fillRoundedRect(ctx.renderer, rect, radius, fill);
    else fillRoundedRectWithBorder(ctx.renderer, rect, radius, fill, markBorder(theme), px(1));

    // The knob grows under the pointer, and stretches towards the middle while
    // pressed, as on Windows 11
    const int knobH = px(isEnabled() && (isPressed() || isHovered()) ? 14 : 12);
    const int knobW = px(isEnabled() && isPressed() ? 17 : isEnabled() && isHovered() ? 14 : 12);
    const int inset = (rect.h - knobH) / 2;
    const int place = checked ? rect.x + rect.w - inset - knobW : rect.x + inset;
    const int x     = std::clamp(place + static_cast<int>(std::lround(slide_)), rect.x + inset, rect.x + rect.w - inset - knobW);
    const SDL_Color knob = checked ? markColor(theme) : isEnabled() ? theme.textSecondary : theme.textDisabled;
    fillRoundedRect(ctx.renderer, {x, rect.y + inset, knobW, knobH}, knobH / 2, knob);
}

void CheckBox::renderMark(RenderContext& ctx, const SDL_Rect& rect) {
    if (switch_) {
        renderSwitch(ctx, rect);
        return;
    }
    const Theme& theme   = ctx.theme;
    const int radius     = std::min(px(theme.cornerRadius), rect.w / 4);
    const SDL_Color fill = markFill(theme);
    if (!checked) {
        fillRoundedRectWithBorder(ctx.renderer, rect, radius, fill, markBorder(theme), px(1));
        return;
    }
    fillRoundedRect(ctx.renderer, rect, radius, fill);
    const int inset = rect.w / 5;
    drawGlyph(ctx.renderer, Glyph::CheckMark, {rect.x + inset, rect.y + inset, rect.w - inset * 2, rect.h - inset * 2},
              markColor(theme));
}

// --- RadioButton ---
RadioButton::RadioButton(std::string txt, std::string groupName)
    : ToggleButton(std::move(txt)), group(std::move(groupName)) {}

std::vector<RadioButton*> RadioButton::groupMembers() const {
    return detail::groupMembersOf(*this, true);
}

void RadioButton::setChecked(bool value) {
    bool changed = value != checked;
    if (value) {
        for (RadioButton* other : groupMembers()) {
            if (other == this || !other->checked) continue;
            other->checked = false;
            changed        = true;
        }
    }
    checked = value;
    if (changed) invalidate(false);
}

void RadioButton::click() {
    if (checked) return;
    setChecked(true);
    if (onChecked) onChecked();
}

bool RadioButton::inTabOrder() const {
    return detail::radioInTabOrder(*this, checked, true);
}

Widget::TabGroup RadioButton::tabGroup() const {
    return {detail::groupScope(*this, true), &group, 1, checked};
}

bool RadioButton::handleKey(const SDL_KeyboardEvent& key) {
    if (ToggleButton::handleKey(key)) return true; // Space
    if (!key.down || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) return false;
    int step = 0;
    switch (key.key) {
    case SDLK_UP:
    case SDLK_LEFT:  step = -1; break;
    case SDLK_DOWN:
    case SDLK_RIGHT: step = 1; break;
    default:         return false;
    }

    return detail::radioMoveByStep(*this, step, true, [this](RadioButton& next) { passFocus(next); });
}

void RadioButton::renderMark(RenderContext& ctx, const SDL_Rect& rect) {
    const Theme& theme   = ctx.theme;
    const SDL_Color fill = markFill(theme);
    if (!checked) {
        fillRoundedRectWithBorder(ctx.renderer, rect, rect.w / 2, fill, markBorder(theme), px(1));
        return;
    }
    // The dot grows under the pointer and shrinks while pressed, as on Windows 11
    fillRoundedRect(ctx.renderer, rect, rect.w / 2, fill);
    const int dot = px(isPressed() ? 8 : (isHovered() ? 12 : 10));
    fillRoundedRect(ctx.renderer, {rect.x + (rect.w - dot) / 2, rect.y + (rect.h - dot) / 2, dot, dot}, dot / 2,
                    markColor(theme));
}

} // namespace velo
