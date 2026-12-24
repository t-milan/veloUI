#pragma once

#include "velo/Widgets.h"

#include <functional>
#include <string>
#include <vector>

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
    void drawGlyph(SDL_Renderer* renderer, int cx, int cy, SDL_Color color) const;

    Kind kind_;
    bool maximized_ = false;
    bool active_    = true;
};

// --- TitleBar: icon, title and caption buttons drawn in the client area ---
// Sizes are logical pixels, scaled with the scale of the last measure().
//
// It can hold three widgets (Window::setTitleBarWidget(),
// setTitleBarAfterWidget() and setTitleBarEndWidget()): one after the icon, in
// the title's place, one right after that or the title, and one touching the
// leftmost caption button. Each gets the width it measures; the first is cut
// short so that kDragRoom before the last always stays empty, to drag the
// window by. The title shows while the first takes no room.
class TitleBar : public Widget {
public:
    static constexpr int kHeight      = 32;
    static constexpr int kButtonWidth = 46;
    static constexpr int kIconSize    = 16;
    static constexpr int kDragRoom    = 48; // Always empty, whatever the widgets want
    static constexpr int kTitleGap    = 8;  // After the title

    std::function<void()> onMinimize;
    std::function<void()> onToggleMaximize;
    std::function<void()> onClose;

    // Dialogs and fixed-size windows leave out the minimize and/or maximize button
    explicit TitleBar(std::string title, bool minimizeButton = true, bool maximizeButton = true);
    ~TitleBar() override;

    void setTitle(const std::string& title);
    const std::string& getTitle() const { return title_; }

    // Takes ownership of the surface; null for none. It is drawn at kIconSize
    // logical px, so give it at that size for the scale, as Window does, or
    // it is scaled to fit.
    void setIcon(SDL_Surface* icon);

    void setMaximized(bool maximized);
    bool isMaximized() const { return maximized_; }

    // Inactive windows draw a dimmed title and glyphs, like native windows
    void setActive(bool active);
    bool isActive() const { return active_; }

    // The widgets, null for none. Setting one hands back the one it replaces.
    std::unique_ptr<Widget> setWidget(std::unique_ptr<Widget> widget);
    std::unique_ptr<Widget> setAfterWidget(std::unique_ptr<Widget> widget);
    std::unique_ptr<Widget> setEndWidget(std::unique_ptr<Widget> widget);
    Widget* widget() const { return widget_; }
    Widget* afterWidget() const { return afterWidget_; }
    Widget* endWidget() const { return endWidget_; }

    // From the icon to the end widget, or the caption buttons without one: the
    // widget's place with the empty room beside it
    SDL_Rect widgetArea() const;

    // From the bar's left edge to the end of the widget there or else the
    // title, and of the widget after it
    SDL_Rect headArea() const;

    // True inside the bar but not over a caption button or a widget (but over
    // a widget's bare parts, see Widget::dragsWindowAt()): dragging here moves
    // the window
    bool isDragArea(int x, int y) const;

    // Width that shows the icon, the whole title (or the widget in its place),
    // the widget after it, the end widget and the caption buttons, in window pixels at ctx.scale
    int minimumWidth(const LayoutContext& ctx) const;

    // The least width a window should have: for the icon, kDragRoom, the after
    // and end widgets as last measured and the caption buttons, in window pixels
    int leastWidth() const;

    void layout(const SDL_Rect& available) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    std::string title_;
    std::unique_ptr<Widget> replace(Widget*& slot, std::unique_ptr<Widget> widget);
    int contentOffset() const; // From the bar's left edge to the title or the widget: past the icon
    int fixedWidth() const;    // The icon, the empty stretch and the caption buttons
    int buttonCount() const;   // Number of visible caption buttons (1-3)
    int buttonsLeft() const;   // Left edge of the leftmost caption button
    void releaseIconTexture(); // Unless its renderer took it already

    CaptionButton* minimize_ = nullptr; // Null if left out
    CaptionButton* maximize_ = nullptr; // Null if left out
    CaptionButton* close_    = nullptr;
    Widget* widget_          = nullptr; // Children too; null for none
    Widget* afterWidget_     = nullptr;
    Widget* endWidget_       = nullptr;
    SDL_Rect slot_           = {0, 0, 0, 0}; // Where they are; empty while they take no room
    SDL_Rect afterSlot_      = {0, 0, 0, 0};
    SDL_Rect endSlot_        = {0, 0, 0, 0};
    int titleWidth_          = 0; // As last measured
    SDL_Surface* iconSurface_ = nullptr;
    SDL_Texture* iconTexture_ = nullptr;
    SDL_PropertiesID iconRenderer_ = 0; // The properties of iconTexture_'s renderer, which are gone with it
    CachedText titleCache_;
    bool maximized_ = false;
    bool active_    = true;
};

// Window hit test for custom chrome, in window client coordinates. Edges resize
// (unless resizable is false, e.g. while maximized), the title bar's drag area
// moves the window, and everything else is normal client area. The edges are
// in logical pixels, scaled with the title bar's scale().
inline constexpr int kResizeBorder = 5;  // Edge thickness that resizes
inline constexpr int kResizeCorner = 12; // Corner grab length along each edge

SDL_HitTestResult chromeHitTest(const TitleBar& bar, int x, int y, int windowW, int windowH, bool resizable);

} // namespace velo
