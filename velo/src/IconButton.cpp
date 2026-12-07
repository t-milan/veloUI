#include "velo/IconButton.h"
#include "RadioGroup.h"
#include "velo/Image.h"
#include "velo/Menu.h"
#include "velo/Window.h"

#include <algorithm>

namespace velo {

namespace {

constexpr Uint8 kDisabledAlpha = 100; // Of an icon in its own colors, while disabled

} // namespace

IconButton::IconButton(std::shared_ptr<Image> icon) : icon_(std::move(icon)) {
    setHAlign(Align::Start);
    setVAlign(Align::Center);
}

IconButton::~IconButton() = default;

void IconButton::setIcon(std::shared_ptr<Image> icon) {
    if (icon == icon_) return;
    icon_ = std::move(icon);
    invalidate(false); // The icon size, not the image, sizes the button
}

std::vector<IconButton*> IconButton::groupMembers() const {
    return detail::groupMembersOf(*this, false);
}

void IconButton::setChecked(bool checked) {
    bool changed = checked != checked_;
    if (checked && !group.empty()) {
        for (IconButton* other : groupMembers()) {
            if (other == this || !other->checked_) continue;
            other->checked_ = false;
            changed         = true;
        }
    }
    checked_ = checked;
    if (changed) invalidate(false);
}

void IconButton::setDropdownMenu(std::unique_ptr<ContextMenu> menu) {
    if (dropdown_) disown(*dropdown_);
    if (menu) adopt(*menu);
    dropdown_ = std::move(menu); // The window finds the menu through the button: an open one it had is gone
    invalidate();                // The chevron comes or goes
}

bool IconButton::isDropdownOpen() const {
    return dropdown_ && dropdown_->isOpen();
}

void IconButton::openDropdown() {
    if (Window* host = window()) host->showDropdownMenu(*this, bounds);
}

void IconButton::click() {
    if (dropdown_) {
        openDropdown();
        return;
    }
    if (!group.empty()) {
        if (checked_) return;
        setChecked(true);
    } else if (checkable) {
        setChecked(!checked_);
    }
    if (onClick) onClick();
}

bool IconButton::inTabOrder() const {
    return detail::radioInTabOrder(*this, checked_, false);
}

Widget::TabGroup IconButton::tabGroup() const {
    return {detail::groupScope(*this, false), &group, 2, checked_};
}

bool IconButton::handleEvent(const SDL_Event& e) {
    // A dropdown menu opens on the press, so that releasing over an item picks it
    if (dropdown_ && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT &&
        isPointInside(toPixel(e.button.x), toPixel(e.button.y)) && isEnabled()) {
        openDropdown();
        return true;
    }
    return ButtonBase::handleEvent(e);
}

bool IconButton::handleKey(const SDL_KeyboardEvent& key) {
    if (dropdown_ && key.down && !(key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
        const bool alt = (key.mod & SDL_KMOD_ALT) != 0;
        if ((key.key == SDLK_F4 && !alt) || (key.key == SDLK_DOWN && alt)) { // As a combo box opens its list
            if (!key.repeat) openDropdown();
            return true;
        }
    }
    if (ButtonBase::handleKey(key)) return true; // Space
    if (!key.down || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) return false;
    int step = 0;
    switch (key.key) {
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (!key.repeat) click();
        return true;
    case SDLK_UP:
    case SDLK_LEFT:  step = -1; break;
    case SDLK_DOWN:
    case SDLK_RIGHT: step = 1; break;
    default:         return false;
    }
    return detail::radioMoveByStep(*this, step, false, [this](IconButton& next) { passFocus(next); });
}

SDL_Point IconButton::measureContent(const LayoutContext&, SDL_Point) {
    const int side = px(iconSize_) + px(kPadding) * 2;
    return {dropdown_ ? side + px(kChevronGap) + px(kChevronSize) : side, side};
}

void IconButton::render(RenderContext& ctx) {
    const Theme& theme = ctx.theme;
    const bool enabled = isEnabled();
    const int radius   = px(theme.cornerRadius);

    if (checked_) {
        fillRoundedRect(ctx.renderer, bounds, radius, enabled ? theme.toolChecked : theme.controlDisabled);
        strokeRoundedRect(ctx.renderer, bounds, radius, enabled ? theme.toolCheckedBorder : theme.borderDisabled, px(1));
    }
    const bool down = isPressed() || isDropdownOpen();
    if (enabled && (down || isHovered())) {
        fillRoundedRect(ctx.renderer, bounds, radius, down ? theme.toolPressed : theme.toolHover);
    }

    // The icon is centered in the bounds, or in what a dropdown menu's chevron leaves
    const int chevronWidth = dropdown_ ? px(kChevronGap) + px(kChevronSize) : 0;
    if (dropdown_) {
        const int size = px(kChevronSize);
        drawGlyph(ctx.renderer, Glyph::ChevronDown,
                  {bounds.x + bounds.w - px(kPadding) - size, bounds.y + (bounds.h - size) / 2, size, size},
                  enabled ? theme.textSecondary : theme.textDisabled);
    }
    if (icon_) {
        const int size     = px(iconSize_);
        const SDL_Rect dst = {bounds.x + (bounds.w - chevronWidth - size) / 2, bounds.y + (bounds.h - size) / 2, size,
                              size};
        if (monochrome_) {
            icon_->drawMask(ctx.renderer, dst, enabled ? theme.textPrimary : theme.textDisabled);
        } else {
            icon_->draw(ctx.renderer, dst, enabled ? 255 : kDisabledAlpha);
        }
    }

    if (isFocused() && ctx.focusVisible) strokeRoundedRect(ctx.renderer, bounds, radius, theme.focusRing, px(1));
}

} // namespace velo
