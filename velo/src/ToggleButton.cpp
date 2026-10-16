#include "velo/ToggleButton.h"

#include <algorithm>

namespace velo {

namespace {

constexpr int kFocusMargin = 4; // Of the focus ring around the mark and the text

void collectGroup(const Widget& widget, const std::string& group, bool recursive, std::vector<RadioButton*>& out) {
    for (const auto& child : widget.getChildren()) {
        if (auto* radio = dynamic_cast<RadioButton*>(child.get()); radio && radio->group == group) {
            out.push_back(radio);
        }
        if (recursive) collectGroup(*child, group, true, out);
    }
}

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
    return {px(kMarkSize) + (text.empty() ? 0 : px(kTextGap) + size.x), std::max(size.y, px(kMinHeight))};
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
    const int cy        = bounds.y + bounds.h / 2;
    const int size      = px(kMarkSize);
    const SDL_Rect mark = {bounds.x, cy - size / 2, size, size};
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
    checked = value;
    invalidate(false);
}

void CheckBox::click() {
    setChecked(!checked);
    if (onChanged) onChanged();
}

void CheckBox::renderMark(RenderContext& ctx, const SDL_Rect& rect) {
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
    const Widget* scope = parent();
    if (!group.empty()) {
        while (scope && scope->parent()) scope = scope->parent(); // A named group spans the whole tree
    }
    if (!scope) return {const_cast<RadioButton*>(this)};
    std::vector<RadioButton*> members;
    collectGroup(*scope, group, !group.empty(), members);
    return members;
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
    if (checked) return true;
    // The group's checked button, else its first; disabled buttons don't count
    const std::vector<RadioButton*> members = groupMembers();
    const auto checkedOne = [](const RadioButton* r) { return r->checked && r->isEnabled(); };
    if (std::any_of(members.begin(), members.end(), checkedOne)) return false;
    const auto stop  = [](const RadioButton* r) { return r->tabStop && r->isEnabled(); };
    const auto first = std::find_if(members.begin(), members.end(), stop);
    return first == members.end() || *first == this;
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

    // The next enabled button of the group that is on screen
    const std::vector<RadioButton*> members = groupMembers();
    const int count = static_cast<int>(members.size());
    const int index = static_cast<int>(std::find(members.begin(), members.end(), this) - members.begin());
    for (int i = 1; i < count; ++i) {
        RadioButton* next = members[((index + step * i) % count + count) % count];
        if (next->bounds.w <= 0 || next->bounds.h <= 0 || !next->isEnabled()) continue;
        next->click();
        passFocus(*next);
        return true;
    }
    return false;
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
