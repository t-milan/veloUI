#pragma once

#include <SDL3/SDL.h>

#include <charconv>
#include <string_view>

namespace velo {

// ============================================================================
// THEME & STYLING UTILITIES
// ============================================================================
struct Theme {
    SDL_Color windowBg      = {24, 24, 27, 255};    // #18181B (Zinc 900)
    SDL_Color textPrimary   = {244, 244, 245, 255}; // #F4F4F5 (Zinc 100)
    SDL_Color textSecondary = {161, 161, 170, 255}; // #A1A1AA (Zinc 400)
    SDL_Color btnNormal     = {59, 130, 246, 255};  // #3B82F6 (Blue 500)
    SDL_Color btnHover      = {96, 165, 250, 255};  // #60A5FA (Blue 400)
    SDL_Color btnActive     = {37, 99, 235, 255};   // #2563EB (Blue 600)
    SDL_Color btnBorder     = {147, 197, 253, 100}; // Subtle inner highlight
    SDL_Color defaultBorder = {191, 219, 254, 255}; // #BFDBFE (Blue 200): the default button
    SDL_Color focusRing     = {244, 244, 245, 255}; // #F4F4F5 (Zinc 100): keyboard focus

    // Text boxes
    SDL_Color inputBg           = {39, 39, 42, 255};    // #27272A (Zinc 800)
    SDL_Color inputBorder       = {63, 63, 70, 255};    // #3F3F46 (Zinc 700)
    SDL_Color inputBorderFocus  = {59, 130, 246, 255};  // #3B82F6 (Blue 500)
    SDL_Color inputPlaceholder  = {113, 113, 122, 255}; // #71717A (Zinc 500)
    SDL_Color selectionBg       = {37, 99, 235, 170};   // #2563EB (Blue 600), translucent
    SDL_Color caret             = {244, 244, 245, 255}; // #F4F4F5 (Zinc 100)

    // Custom window chrome (title bar)
    SDL_Color titleBarBg        = {0, 0, 0, 0};         // Transparent: inherits the window background
    SDL_Color titleText         = {228, 228, 231, 255}; // #E4E4E7 (Zinc 200)
    SDL_Color titleTextInactive = {113, 113, 122, 255}; // #71717A (Zinc 500)
    SDL_Color captionHover      = {255, 255, 255, 24};  // White overlay on hover
    SDL_Color captionPressed    = {255, 255, 255, 14};  // Fainter overlay while pressed
    SDL_Color closeHover        = {196, 43, 28, 255};   // #C42B1C (Windows 11 close button)
    SDL_Color closePressed      = {179, 41, 28, 255};   // Close button at 90% over the dark background
    SDL_Color dialogBorder      = {63, 63, 70, 255};    // #3F3F46 (Zinc 700): sets dialogs apart from their parent

    // Menu bar and dropdown menus
    SDL_Color menuBarBg        = {0, 0, 0, 0};         // Transparent: inherits the window background
    SDL_Color menuText         = {228, 228, 231, 255}; // #E4E4E7 (Zinc 200)
    SDL_Color menuTextDisabled = {113, 113, 122, 255}; // #71717A (Zinc 500)
    SDL_Color menuShortcutText = {161, 161, 170, 255}; // #A1A1AA (Zinc 400)
    SDL_Color menuHighlight    = {255, 255, 255, 24};  // White overlay on the hot header or item
    SDL_Color menuBg           = {39, 39, 42, 255};    // #27272A (Zinc 800)
    SDL_Color menuBorder       = {63, 63, 70, 255};    // #3F3F46 (Zinc 700)
    SDL_Color menuSeparator    = {63, 63, 70, 255};    // #3F3F46 (Zinc 700)
};

inline SDL_Color parseHexColor(std::string_view hex, SDL_Color fallback) {
    if (hex.size() != 7 || hex[0] != '#') return fallback;
    auto hexByte = [](std::string_view s) -> Uint8 {
        unsigned int val = 0;
        std::from_chars(s.data(), s.data() + s.size(), val, 16);
        return static_cast<Uint8>(val);
    };
    return {hexByte(hex.substr(1, 2)), hexByte(hex.substr(3, 2)), hexByte(hex.substr(5, 2)), 255};
}

inline int parseInt(std::string_view s, int fallback = 0) {
    int val = fallback;
    if (!s.empty()) std::from_chars(s.data(), s.data() + s.size(), val);
    return val;
}

} // namespace velo
