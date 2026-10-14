#pragma once

#include <SDL.h>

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
