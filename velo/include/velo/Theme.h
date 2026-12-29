#pragma once

#include <SDL3/SDL.h>

#include <charconv>
#include <string_view>

namespace velo {

// ============================================================================
// THEME & STYLING UTILITIES
// ============================================================================
// Colors and shapes of every widget. The defaults are the Windows 11 light
// theme (Theme::light()); the other built-in themes start from them. By
// default Application picks Theme::system(), which follows the OS's dark mode.
struct Theme {
    bool isDark = false; // Asks the OS for a dark window frame (border, system title bar)

    SDL_Color windowBg      = {243, 243, 243, 255}; // #F3F3F3
    SDL_Color textPrimary   = {26, 26, 26, 255};    // #1A1A1A
    SDL_Color textSecondary = {93, 93, 93, 255};    // #5D5D5D: secondary labels
    SDL_Color btnNormal     = {251, 251, 251, 255}; // #FBFBFB
    SDL_Color btnHover      = {246, 246, 246, 255}; // #F6F6F6
    SDL_Color btnActive     = {240, 240, 240, 255}; // #F0F0F0
    SDL_Color btnBorder     = {0, 0, 0, 25};        // Faint outline, translucent over the button
    SDL_Color btnText       = {26, 26, 26, 255};    // #1A1A1A
    SDL_Color focusRing     = {26, 26, 26, 255};    // #1A1A1A: keyboard focus

    // The default button (default="true"): filled with the accent color
    SDL_Color accentNormal  = {0, 95, 184, 255};    // #005FB8 (Windows 11 accent blue)
    SDL_Color accentHover   = {25, 110, 191, 255};  // #196EBF
    SDL_Color accentActive  = {49, 131, 202, 255};  // #3183CA
    SDL_Color accentText    = {255, 255, 255, 255}; // #FFFFFF
    SDL_Color defaultBorder = {255, 255, 255, 20};  // 2 px, translucent over the accent

    int cornerRadius = 4; // Buttons, text boxes, combo boxes and check boxes; more than half their height makes pills

    // Text boxes, also the closed combo box
    SDL_Color inputBg          = {255, 255, 255, 255}; // #FFFFFF
    SDL_Color inputBorder      = {0, 0, 0, 30};        // Translucent over inputBg
    SDL_Color inputBorderFocus = {0, 95, 184, 255};    // #005FB8
    SDL_Color inputPlaceholder = {138, 138, 138, 255}; // #8A8A8A
    SDL_Color selectionBg      = {0, 95, 184, 60};     // Translucent: the text stays readable
    SDL_Color caret            = {26, 26, 26, 255};    // #1A1A1A

    // Check boxes and radio buttons while unchecked. Checked, they are filled
    // with the accent color (accentNormal, accentHover, accentActive) and
    // marked in accentText.
    SDL_Color toggleBg        = {237, 237, 237, 255}; // #EDEDED
    SDL_Color toggleBgHover   = {229, 229, 229, 255}; // #E5E5E5
    SDL_Color toggleBgPressed = {226, 226, 226, 255}; // #E2E2E2
    SDL_Color toggleBorder    = {0, 0, 0, 114};       // Translucent over the fill

    // Icon buttons: no background until the pointer is over them. While
    // checked, a translucent accent fill and border. Monochrome icons are
    // drawn in textPrimary (textDisabled while disabled).
    SDL_Color toolHover         = {0, 0, 0, 15};     // Overlay under the pointer
    SDL_Color toolPressed       = {0, 0, 0, 10};     // Fainter overlay while pressed
    SDL_Color toolChecked       = {0, 95, 184, 36};  // Accent, translucent over the background
    SDL_Color toolCheckedBorder = {0, 95, 184, 110};

    // Sliders: the track up to the thumb, and the thumb's middle, are drawn in
    // the accent colors (accentDisabled while disabled)
    SDL_Color sliderTrack       = {0, 0, 0, 114};       // The rest of the track, translucent
    SDL_Color sliderThumb       = {255, 255, 255, 255}; // #FFFFFF: the thumb's outer disc
    SDL_Color sliderThumbBorder = {0, 0, 0, 30};        // Translucent over sliderThumb
    SDL_Color sliderTick        = {0, 0, 0, 114};

    // Disabled widgets (Widget::setEnabled): their text, and the fill and border
    // of buttons, text boxes, combo boxes and unchecked marks. The default button
    // and checked marks are filled with accentDisabled, marked in accentTextDisabled.
    SDL_Color textDisabled       = {160, 160, 160, 255}; // #A0A0A0
    SDL_Color controlDisabled    = {245, 245, 245, 255}; // #F5F5F5
    SDL_Color borderDisabled     = {0, 0, 0, 40};        // Translucent over the fill
    SDL_Color accentDisabled     = {190, 190, 190, 255}; // #BEBEBE
    SDL_Color accentTextDisabled = {255, 255, 255, 255}; // #FFFFFF

    // What is selected in a list or tree view while its window isn't active:
    // the accent bar, and the shade of a list view's rows and cells, which are
    // shaded in selectionBg otherwise, translucent over the background
    SDL_Color accentInactive    = {138, 138, 138, 255}; // #8A8A8A
    SDL_Color selectionInactive = {0, 0, 0, 28};

    // Custom window chrome (title bar)
    SDL_Color titleBarBg        = {0, 0, 0, 0};         // Transparent: inherits the window background
    SDL_Color titleText         = {26, 26, 26, 255};    // #1A1A1A
    SDL_Color titleTextInactive = {138, 138, 138, 255}; // #8A8A8A
    // Behind joined tabs (TabControl::TabStyle::Joined), and the title bar they
    // are in while titleBarBg is transparent: darker than windowBg, which the
    // selected tab has
    SDL_Color tabStripBg        = {222, 224, 228, 255}; // #DEE0E4
    SDL_Color captionHover      = {0, 0, 0, 15};        // Dark overlay on hover
    SDL_Color captionPressed    = {0, 0, 0, 10};        // Fainter overlay while pressed
    SDL_Color closeHover        = {196, 43, 28, 255};   // #C42B1C (Windows 11 close button)
    SDL_Color closePressed      = {200, 64, 49, 255};   // Close button at 90% over the light background
    SDL_Color dialogBorder      = {208, 208, 208, 255}; // #D0D0D0: sets dialogs apart from their parent

    // Menu bar and dropdown menus, also combo box lists
    SDL_Color menuBarBg        = {0, 0, 0, 0};         // Transparent: inherits the window background
    SDL_Color menuText         = {26, 26, 26, 255};    // #1A1A1A
    SDL_Color menuTextDisabled = {160, 160, 160, 255}; // #A0A0A0
    SDL_Color menuShortcutText = {93, 93, 93, 255};    // #5D5D5D
    SDL_Color menuHighlight    = {0, 0, 0, 12};        // Dark overlay on the hot header or item
    SDL_Color menuBg           = {249, 249, 249, 255}; // #F9F9F9
    SDL_Color menuBorder       = {224, 224, 224, 255}; // #E0E0E0
    SDL_Color menuSeparator    = {224, 224, 224, 255}; // #E0E0E0
    SDL_Color menuBarLine      = {208, 208, 208, 255}; // #D0D0D0: MenuBar::setBottomLine(), like the folder tabs' borders (dialogBorder)

    // Grid splitters: a line between the panes. While hovered, a grip in
    // textSecondary, and while dragged in accentNormal.
    SDL_Color divider = {0, 0, 0, 25}; // Translucent over whatever is behind it

    // Tooltips: like the menus in the built-in themes
    SDL_Color toolTipBg     = {249, 249, 249, 255}; // #F9F9F9
    SDL_Color toolTipBorder = {224, 224, 224, 255}; // #E0E0E0
    SDL_Color toolTipText   = {26, 26, 26, 255};    // #1A1A1A

    // Border's background="card" and borderbrush="card": a panel set apart
    // from the window background, like the cards of Windows 11's Settings
    SDL_Color cardBg     = {251, 251, 251, 255}; // #FBFBFB
    SDL_Color cardBorder = {0, 0, 0, 15};        // Faint outline, translucent over cardBg

    static Theme light();   // Windows 11 light: the defaults above
    static Theme dark();    // Windows 11 dark
    static Theme classic(); // VeloUI's original look: zinc greys, blue buttons, square corners
    static Theme nord();    // Cool slate greys with a frost-blue accent (nordtheme.com)

    // dark() if the OS is in dark mode, otherwise light() (also when it can't
    // tell). Needs SDL's video subsystem, which Application initializes.
    static Theme system();
};

// "#RRGGBB" (hex digits in either case); anything else returns fallback
inline SDL_Color parseHexColor(std::string_view hex, SDL_Color fallback) {
    if (hex.size() != 7 || hex[0] != '#') return fallback;
    Uint8 bytes[3];
    for (int i = 0; i < 3; ++i) {
        const char* first = hex.data() + 1 + 2 * i;
        unsigned int val  = 0;
        const auto [end, error] = std::from_chars(first, first + 2, val, 16);
        if (error != std::errc() || end != first + 2) return fallback;
        bytes[i] = static_cast<Uint8>(val);
    }
    return {bytes[0], bytes[1], bytes[2], 255};
}

// A whole number such as "-12"; anything else, "12px" included, returns fallback
inline int parseInt(std::string_view s, int fallback = 0) {
    int val = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), val);
    return s.empty() || error != std::errc() || end != s.data() + s.size() ? fallback : val;
}

} // namespace velo
