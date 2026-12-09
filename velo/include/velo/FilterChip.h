#pragma once

#include "velo/Image.h"
#include "velo/Widgets.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace velo {

// ============================================================================
// FILTER CHIP (Windows 11 Fluent Semantic Toggle Pill with Optional Badge)
// ============================================================================
// Compact pill-shaped toggle button for view filters and category selectors.
// Displays an optional leading icon (Image or custom vector callback), a text
// label, and an optional trailing badge pill (such as an item count).
//
// When checked, the chip tints softly with its accent color (or theme accent)
// and highlights non-muted badges in solid accent fill with auto-contrast text.
// When unchecked, it recesses into a quiet neutral pill with hover feedback.
class FilterChip : public ButtonBase {
public:
    static constexpr int kDefaultHeight   = 28;
    static constexpr int kDefaultIconSize = 12;

    std::function<void()> onClick;

    // Optional custom vector icon painter drawn inside the leading icon box in
    // the chip's computed icon color. Used when set; otherwise icon() is drawn.
    std::function<void(RenderContext& ctx, const SDL_Rect& rect, SDL_Color color)> iconRender;

    explicit FilterChip(std::string text = {});

    const std::string& getText() const { return text_; }
    void setText(std::string text);

    bool isChecked() const { return checked_; }
    void setChecked(bool checked);

    // Optional trailing badge pill (e.g. item count). Empty hides the badge.
    const std::string& badge() const { return badge_; }
    void setBadge(std::string text, bool muted = false);
    void clearBadge();

    // Convenience helper for numeric count badges: count == 0 is shown muted.
    void setCount(int count);
    bool isBadgeMuted() const { return badgeMuted_; }

    // Semantic accent color (defaults to the theme's accentNormal).
    // Optionally specify distinct light-mode and dark-mode colors.
    const std::optional<SDL_Color>& accentColor() const { return lightAccent_; }
    const std::optional<SDL_Color>& darkAccentColor() const { return darkAccent_; }
    void setAccentColor(std::optional<SDL_Color> color);
    void setAccentColors(SDL_Color light, SDL_Color dark);

    // Optional leading icon image (SVG or bitmap)
    const std::shared_ptr<const Image>& icon() const { return icon_; }
    void setIcon(std::shared_ptr<const Image> icon);
    int iconSize() const { return iconSize_; }
    void setIconSize(int size);
    bool isMonochromeIcon() const { return monochromeIcon_; }
    void setMonochromeIcon(bool monochrome);

    void click() override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    SDL_Color resolveAccent(const Theme& theme) const;
    bool hasLeadingIcon() const { return iconRender != nullptr || icon_ != nullptr; }

    std::string text_;
    std::string badge_;
    bool checked_        = false;
    bool badgeMuted_     = false;
    bool monochromeIcon_ = true;
    int iconSize_        = kDefaultIconSize;
    std::optional<SDL_Color> lightAccent_;
    std::optional<SDL_Color> darkAccent_;
    std::shared_ptr<const Image> icon_;
};

} // namespace velo
