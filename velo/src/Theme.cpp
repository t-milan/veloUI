#include "velo/Theme.h"

namespace velo {

namespace {

// 0xRRGGBB with an optional alpha
constexpr SDL_Color rgb(Uint32 hex, Uint8 alpha = 255) {
    return {static_cast<Uint8>(hex >> 16), static_cast<Uint8>(hex >> 8), static_cast<Uint8>(hex), alpha};
}

} // namespace

Theme Theme::light() {
    return Theme{};
}

Theme Theme::dark() {
    Theme t;
    t.isDark        = true;
    t.windowBg      = rgb(0x202020);
    t.textPrimary   = rgb(0xFFFFFF);
    t.textSecondary = rgb(0xABABAB);
    t.btnNormal     = rgb(0x2D2D2D);
    t.btnHover      = rgb(0x323232);
    t.btnActive     = rgb(0x272727);
    t.btnBorder     = rgb(0xFFFFFF, 18);
    t.btnText       = rgb(0xFFFFFF);
    t.focusRing     = rgb(0xFFFFFF);

    // Windows 11's dark-mode accent is a light blue with black text
    t.accentNormal  = rgb(0x60CDFF);
    t.accentHover   = rgb(0x5AB9E7);
    t.accentActive  = rgb(0x56A3CB);
    t.accentText    = rgb(0x000000);
    t.defaultBorder = rgb(0xFFFFFF, 20);

    t.inputBg          = rgb(0x2D2D2D);
    t.inputBorder      = rgb(0xFFFFFF, 20);
    t.inputBorderFocus = rgb(0x60CDFF);
    t.inputPlaceholder = rgb(0x8A8A8A);
    t.selectionBg      = rgb(0x0078D4);
    t.caret            = rgb(0xFFFFFF);

    t.toggleBg        = rgb(0x1D1D1D);
    t.toggleBgHover   = rgb(0x292929);
    t.toggleBgPressed = rgb(0x272727);
    t.toggleBorder    = rgb(0xFFFFFF, 139);

    t.toolHover         = rgb(0xFFFFFF, 15);
    t.toolPressed       = rgb(0xFFFFFF, 10);
    t.toolChecked       = rgb(0x60CDFF, 40);
    t.toolCheckedBorder = rgb(0x60CDFF, 120);

    t.sliderTrack       = rgb(0xFFFFFF, 139);
    t.sliderThumb       = rgb(0x454545);
    t.sliderThumbBorder = rgb(0xFFFFFF, 24);
    t.sliderTick        = rgb(0xFFFFFF, 139);

    t.textDisabled       = rgb(0x787878);
    t.controlDisabled    = rgb(0x2A2A2A);
    t.borderDisabled     = rgb(0xFFFFFF, 32);
    t.accentDisabled     = rgb(0x434343);
    t.accentTextDisabled = rgb(0xA7A7A7);

    t.accentInactive    = rgb(0x8A8A8A);
    t.selectionInactive = rgb(0xFFFFFF, 36);

    t.titleText         = rgb(0xFFFFFF);
    t.titleTextInactive = rgb(0x8A8A8A);
    t.tabStripBg        = rgb(0x0C0C0C);
    t.captionHover      = rgb(0xFFFFFF, 15);
    t.captionPressed    = rgb(0xFFFFFF, 10);
    t.closePressed      = rgb(0xB3291C); // 90% over the dark background
    t.dialogBorder      = rgb(0x404040);

    t.menuText         = rgb(0xFFFFFF);
    t.menuTextDisabled = rgb(0x787878);
    t.menuShortcutText = rgb(0xC5C5C5);
    t.menuHighlight    = rgb(0xFFFFFF, 15);
    t.menuBg           = rgb(0x2C2C2C);
    t.menuBorder       = rgb(0x404040);
    t.menuSeparator    = rgb(0x404040);
    t.menuBarLine      = rgb(0x404040);
    t.divider          = rgb(0xFFFFFF, 24);

    t.toolTipBg     = t.menuBg;
    t.toolTipBorder = t.menuBorder;
    t.toolTipText   = t.menuText;

    t.cardBg     = rgb(0x2B2B2B);
    t.cardBorder = rgb(0x000000, 25);
    return t;
}

Theme Theme::classic() {
    Theme t;
    t.isDark        = true;
    t.windowBg      = rgb(0x18181B); // Zinc 900
    t.textPrimary   = rgb(0xF4F4F5); // Zinc 100
    t.textSecondary = rgb(0xA1A1AA); // Zinc 400
    t.btnNormal     = rgb(0x3B82F6); // Blue 500
    t.btnHover      = rgb(0x60A5FA); // Blue 400
    t.btnActive     = rgb(0x2563EB); // Blue 600
    t.btnBorder     = rgb(0x93C5FD, 100);
    t.btnText       = rgb(0xF4F4F5);
    t.focusRing     = rgb(0xF4F4F5);

    // The default button looks like the others, apart from a stronger border
    t.accentNormal  = t.btnNormal;
    t.accentHover   = t.btnHover;
    t.accentActive  = t.btnActive;
    t.accentText    = t.btnText;
    t.defaultBorder = rgb(0xBFDBFE); // Blue 200
    t.cornerRadius  = 0;

    t.inputBg          = rgb(0x27272A); // Zinc 800
    t.inputBorder      = rgb(0x3F3F46); // Zinc 700
    t.inputBorderFocus = rgb(0x3B82F6);
    t.inputPlaceholder = rgb(0x71717A); // Zinc 500
    t.selectionBg      = rgb(0x2563EB, 170);
    t.caret            = rgb(0xF4F4F5);

    t.toggleBg        = rgb(0x27272A); // Zinc 800
    t.toggleBgHover   = rgb(0x3F3F46); // Zinc 700
    t.toggleBgPressed = rgb(0x333338);
    t.toggleBorder    = rgb(0x71717A); // Zinc 500

    t.toolHover         = rgb(0xFFFFFF, 24);
    t.toolPressed       = rgb(0xFFFFFF, 14);
    t.toolChecked       = rgb(0x3B82F6, 70);
    t.toolCheckedBorder = rgb(0x60A5FA); // Blue 400

    t.sliderTrack       = rgb(0x52525B); // Zinc 600
    t.sliderThumb       = rgb(0x27272A); // Zinc 800
    t.sliderThumbBorder = rgb(0x71717A); // Zinc 500
    t.sliderTick        = rgb(0x71717A);

    t.textDisabled       = rgb(0x71717A); // Zinc 500
    t.controlDisabled    = rgb(0x27272A); // Zinc 800
    t.borderDisabled     = rgb(0x3F3F46); // Zinc 700
    t.accentDisabled     = rgb(0x3F3F46);
    t.accentTextDisabled = rgb(0xA1A1AA); // Zinc 400

    t.accentInactive    = rgb(0x71717A); // Zinc 500
    t.selectionInactive = rgb(0xFFFFFF, 44);

    t.titleText         = rgb(0xE4E4E7); // Zinc 200
    t.titleTextInactive = rgb(0x71717A);
    t.tabStripBg        = rgb(0x09090B); // Zinc 950
    t.captionHover      = rgb(0xFFFFFF, 24);
    t.captionPressed    = rgb(0xFFFFFF, 14);
    t.closePressed      = rgb(0xB3291C);
    t.dialogBorder      = rgb(0x3F3F46);

    t.menuText         = rgb(0xE4E4E7);
    t.menuTextDisabled = rgb(0x71717A);
    t.menuShortcutText = rgb(0xA1A1AA);
    t.menuHighlight    = rgb(0xFFFFFF, 24);
    t.menuBg           = rgb(0x27272A);
    t.menuBorder       = rgb(0x3F3F46);
    t.menuSeparator    = rgb(0x3F3F46);
    t.menuBarLine      = rgb(0x3F3F46);
    t.divider          = rgb(0x3F3F46);

    t.toolTipBg     = t.menuBg;
    t.toolTipBorder = t.menuBorder;
    t.toolTipText   = t.menuText;

    t.cardBg     = rgb(0x27272A); // Zinc 800
    t.cardBorder = rgb(0x3F3F46); // Zinc 700
    return t;
}

Theme Theme::nord() {
    Theme t;
    t.isDark        = true;
    t.windowBg      = rgb(0x2E3440); // Polar Night
    t.textPrimary   = rgb(0xECEFF4); // Snow Storm
    t.textSecondary = rgb(0xA7B1C2);
    t.btnNormal     = rgb(0x3B4252);
    t.btnHover      = rgb(0x434C5E);
    t.btnActive     = rgb(0x353B49);
    t.btnBorder     = rgb(0x4C566A);
    t.btnText       = rgb(0xECEFF4);
    t.focusRing     = rgb(0xECEFF4);

    t.accentNormal  = rgb(0x88C0D0); // Frost
    t.accentHover   = rgb(0x8FBCBB);
    t.accentActive  = rgb(0x81A1C1);
    t.accentText    = rgb(0x2E3440);
    t.defaultBorder = rgb(0xFFFFFF, 0);
    t.cornerRadius  = 6;

    t.inputBg          = rgb(0x3B4252);
    t.inputBorder      = rgb(0x4C566A);
    t.inputBorderFocus = rgb(0x88C0D0);
    t.inputPlaceholder = rgb(0x6C778A);
    t.selectionBg      = rgb(0x5E81AC, 200);
    t.caret            = rgb(0xECEFF4);

    t.toggleBg        = rgb(0x3B4252);
    t.toggleBgHover   = rgb(0x434C5E);
    t.toggleBgPressed = rgb(0x353B49);
    t.toggleBorder    = rgb(0x7B88A1);

    t.toolHover         = rgb(0xFFFFFF, 20);
    t.toolPressed       = rgb(0xFFFFFF, 12);
    t.toolChecked       = rgb(0x88C0D0, 45);
    t.toolCheckedBorder = rgb(0x88C0D0, 140);

    t.sliderTrack       = rgb(0x4C566A);
    t.sliderThumb       = rgb(0x3B4252);
    t.sliderThumbBorder = rgb(0x4C566A);
    t.sliderTick        = rgb(0x7B88A1);

    t.textDisabled       = rgb(0x616E88);
    t.controlDisabled    = rgb(0x333A47);
    t.borderDisabled     = rgb(0x434C5E);
    t.accentDisabled     = rgb(0x434C5E);
    t.accentTextDisabled = rgb(0x8F9AAE);

    t.accentInactive    = rgb(0x7B88A1);
    t.selectionInactive = rgb(0xFFFFFF, 40);

    t.titleText         = rgb(0xD8DEE9);
    t.titleTextInactive = rgb(0x616E88);
    t.tabStripBg        = rgb(0x242933);
    t.captionHover      = rgb(0xFFFFFF, 20);
    t.captionPressed    = rgb(0xFFFFFF, 12);
    t.closePressed      = rgb(0xB3291C);
    t.dialogBorder      = rgb(0x4C566A);

    t.menuText         = rgb(0xECEFF4);
    t.menuTextDisabled = rgb(0x616E88);
    t.menuShortcutText = rgb(0xA7B1C2);
    t.menuHighlight    = rgb(0xFFFFFF, 20);
    t.menuBg           = rgb(0x3B4252);
    t.menuBorder       = rgb(0x4C566A);
    t.menuSeparator    = rgb(0x4C566A);
    t.menuBarLine      = rgb(0x4C566A);
    t.divider          = rgb(0x4C566A);

    t.toolTipBg     = t.menuBg;
    t.toolTipBorder = t.menuBorder;
    t.toolTipText   = t.menuText;

    t.cardBg     = rgb(0x3B4252);
    t.cardBorder = rgb(0x4C566A);
    return t;
}

Theme Theme::system() {
    return SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK ? dark() : light();
}

} // namespace velo
