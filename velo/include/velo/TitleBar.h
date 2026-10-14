#pragma once

#include "velo/Widgets.h"

#include <functional>
#include <string>

namespace velo {

// ============================================================================
// CUSTOM WINDOW CHROME
// ============================================================================

// --- CaptionButton: minimize / maximize-restore / close ---
class CaptionButton : public Button {
public:
    enum class Kind { Minimize, Maximize, Close };

    CaptionButton(Kind kind, int w, int h);

    Kind kind() const { return kind_; }
    void setMaximized(bool maximized) { maximized_ = maximized; } // Maximize shows the restore glyph
    void setActive(bool active) { active_ = active; }

    void render(RenderContext& ctx) override;

private:
    void drawGlyph(SDL_Renderer* renderer, int cx, int cy) const;

    Kind kind_;
    bool maximized_ = false;
    bool active_    = true;
};

// --- TitleBar: icon, title and caption buttons drawn in the client area ---
class TitleBar : public Widget {
public:
    static constexpr int kHeight      = 32;
    static constexpr int kButtonWidth = 46;
    static constexpr int kIconSize    = 16;

    std::function<void()> onMinimize;
    std::function<void()> onToggleMaximize;
    std::function<void()> onClose;

    explicit TitleBar(std::string title);
    ~TitleBar() override;

    void setTitle(const std::string& title) { title_ = title; }
    const std::string& getTitle() const { return title_; }

    // Takes ownership of the surface; it is drawn scaled to kIconSize
    void setIcon(SDL_Surface* icon);

    void setMaximized(bool maximized);
    bool isMaximized() const { return maximized_; }

    // Inactive windows draw a dimmed title and glyphs, like native windows
    void setActive(bool active);
    bool isActive() const { return active_; }

    // True inside the bar but not over a caption button: dragging here moves the window
    bool isDragArea(int x, int y) const;

    void layout(const SDL_Rect& available) override;
    void render(RenderContext& ctx) override;

private:
    std::string title_;
    CaptionButton* minimize_ = nullptr; // Owned by children
    CaptionButton* maximize_ = nullptr;
    CaptionButton* close_    = nullptr;
    SDL_Surface* iconSurface_ = nullptr;
    SDL_Texture* iconTexture_ = nullptr;
    CachedText titleCache_;
    bool maximized_ = false;
    bool active_    = true;
};

// Window hit test for custom chrome, in window client coordinates. Edges resize
// (unless resizable is false, e.g. while maximized), the title bar's drag area
// moves the window, and everything else is normal client area.
inline constexpr int kResizeBorder = 5;  // Edge thickness that resizes
inline constexpr int kResizeCorner = 12; // Corner grab length along each edge

SDL_HitTestResult chromeHitTest(const TitleBar& bar, int x, int y, int windowW, int windowH, bool resizable);

} // namespace velo
