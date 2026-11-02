#pragma once

#include "velo/Widget.h"

#include <optional>
#include <utility>

namespace velo {

// --- ScrollViewer Widget ---
// Shows its content (its child) through a viewport and scrolls it with scroll
// bars, the mouse wheel and the keyboard. On an axis that scrolls, the content
// gets its desired size, or the viewport's if that is larger; on one that
// doesn't, it gets the viewport's size, as in any other container, and is
// measured with it: text wraps beside a vertical bar.
//
// A scroll viewer wants its content's size, so it only scrolls where its
// parent gives it less: give it a height, or put it in a "*" Grid row or as
// the window's content. In a vertical StackPanel it is as tall as its content.
//
// Input: the wheel scrolls the innermost scroll viewer under the pointer that
// can still move that way (Shift+wheel scrolls sideways). Keys that nothing
// else used go to the scroll viewers around the focused widget, innermost
// first (see Window): arrows scroll a step, PgUp/PgDn a page, Home/End to the
// top and bottom. Moving the focus with the keyboard scrolls the focused widget
// into view. Bars: drag the thumb, or press the track to page towards the
// pointer. Ctrl+wheel zooms instead, for a scroll viewer with onZoom.
class ScrollViewer : public Widget {
public:
    enum class ScrollBar {
        Auto,     // A bar while the content doesn't fit
        Visible,  // Always a bar, disabled while the content fits
        Hidden,   // Scrolls with the wheel and keys, without a bar
        Disabled, // Doesn't scroll: the content fits the viewport
    };

    static constexpr int kBarSize = 12; // Thickness of a scroll bar, in logical pixels
    static constexpr int kStep    = 48; // Logical pixels scrolled per wheel notch or arrow key

    // Called whenever offset() changes: by the wheel, the bars, keys,
    // scrollTo(), bringIntoView() and the like, and when a layout clamps the
    // offset (the content shrank or the viewport grew) or rescales it for
    // another scale. It can change widgets, such as a label's text: a change
    // made during layout is reported once the layout is done (see
    // Widget::notify()), and a callback raised then sees the new layout.
    std::function<void()> onScrolled;

    // Ctrl+wheel over the scroll viewer: zoom by notches, positive to zoom in
    // (the wheel turned away from you, as for scrolling up), centered on at,
    // the pointer in window coordinates. Then Ctrl+wheel doesn't scroll; it
    // goes to the innermost scroll viewer under the pointer that has onZoom.
    // Without one, Ctrl+wheel scrolls like the wheel.
    std::function<void(float notches, SDL_Point at)> onZoom;

    // What the vertical bar shows instead of the content's offset, in the app's
    // own units: a range that long, of which the thumb covers position to
    // position + page. For content that only lays out what is in view, such
    // as the rows of a very long list: the bar stands for all of them. Under
    // Auto the bar shows while page is less than range, whatever the content's
    // size; Visible always shows it, Hidden and Disabled never do. Moving the
    // bar only reports, to onVerticalBarMoved; the wheel and keys still scroll
    // the content, if it is taller than the viewport.
    struct BarRange {
        double position = 0; // Where the thumb starts, 0 to range - page
        double range    = 0; // The whole length the bar stands for
        double page     = 0; // How much of it is in view: the thumb's length
        bool operator==(const BarRange& o) const { return position == o.position && range == o.range && page == o.page; }
        bool operator!=(const BarRange& o) const { return !(*this == o); }
    };

    // nullopt: the bar shows the content's offset, as by default. Set it again
    // whenever position (or the rest) changes, e.g. from onVerticalBarMoved.
    void setVerticalBarRange(std::optional<BarRange> range);
    const std::optional<BarRange>& verticalBarRange() const { return barRange_; }

    // While a bar range is set: the position the user moved the bar to,
    // clamped to 0 to range - page. Dragging the thumb reports where it would
    // be; pressing the track reports a page (range.page) towards the pointer.
    // The bar shows the new position once setVerticalBarRange() sets it.
    std::function<void(double position)> onVerticalBarMoved;

    ScrollBar verticalScrollBar() const { return vertical_; }
    ScrollBar horizontalScrollBar() const { return horizontal_; }
    void setVerticalScrollBar(ScrollBar bar) { setField(vertical_, bar); }
    void setHorizontalScrollBar(ScrollBar bar) { setField(horizontal_, bar); }

    // Scroll position: how far the content is scrolled right and down, in
    // window pixels like all positions (it scales with the window's scale)
    SDL_Point offset() const { return offset_; }

    // The largest offset: how much of the content doesn't fit
    SDL_Point maxOffset() const;

    // The content's size (at least the viewport's) and the visible part of the
    // scroll viewer, without its bars, both from the last layout
    SDL_Point extent() const { return extent_; }
    const SDL_Rect& viewport() const { return viewport_; }

    // Scrolls to x, y, clamped to the content; scrollTo(0, INT_MAX) goes to the
    // bottom. Before the first layout the clamping waits for it. Returns true if
    // the offset changed.
    bool scrollTo(int x, int y);
    bool scrollBy(int dx, int dy) { return scrollTo(offset_.x + dx, offset_.y + dy); }

    // Scrolls as little as possible to show rect, in window coordinates; if it is
    // larger than the viewport, its top-left, unless it already fills the
    // viewport (each axis on its own)
    bool bringIntoView(const SDL_Rect& rect);

    // A scroll key (arrows, PgUp/PgDn, Home/End). Returns true if it scrolled.
    // The window calls it for the scroll viewers around the focus, innermost
    // first, for keys the focused widget doesn't handle; override it to scroll
    // differently or to leave some keys alone.
    virtual bool scrollByKey(const SDL_KeyboardEvent& key);

    // True if the content can move that way (dx right, dy down) from where it is
    bool canScroll(float dx, float dy) const;

    SDL_Rect childClip() const override { return viewport_; }
    bool handleEvent(const SDL_Event& e) override;
    void render(RenderContext& ctx) override;
    void layout(const SDL_Rect& rect) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    enum class Part { None, Vertical, Horizontal }; // A scroll bar

    bool scrolls(ScrollBar bar) const { return bar != ScrollBar::Disabled; }
    std::pair<bool, bool> barsFor(SDL_Point wants, SDL_Point area) const; // {vertical, horizontal} shown
    void arrangeContent();
    void scrolled(); // Calls onScrolled, now or after the layout
    int page(bool vertical) const; // Scrolled by PgUp/PgDn or a press on the track
    bool wheel(const SDL_Event& event);
    SDL_Rect barRect(Part part) const;     // Empty if that bar isn't shown
    SDL_Rect thumbRect(Part part) const;   // Empty if the content fits
    Part barAt(int x, int y) const;
    bool pressBar(Part part, int x, int y); // Starts a thumb drag or pages
    bool dragTo(int x, int y);
    void startDrag(int along);     // From the pointer's position along the dragged bar
    double clampToBar(double position) const; // To the bar range: 0 to range - page
    void moveBar(double position); // Reports a position on the bar range
    bool passToContent(const SDL_Event& e, int x, int y);

    ScrollBar vertical_   = ScrollBar::Auto;
    ScrollBar horizontal_ = ScrollBar::Disabled;

    SDL_Point offset_   = {0, 0};
    SDL_Point extent_   = {0, 0};
    SDL_Rect viewport_  = {0, 0, 0, 0};
    bool barV_          = false;
    bool barH_          = false;
    bool measuredBarV_  = false;  // The bars the last measure found, its guess for the next one
    bool measuredBarH_  = false;
    bool laidOut_       = false;
    float offsetScale_  = 1.0f;   // The scale offset_ is for
    SDL_FPoint wheelRest_ = {0, 0}; // Fractions of a pixel left from smooth (touchpad) scrolling
    std::optional<BarRange> barRange_; // What the vertical bar shows, if not the content's offset

    Part hot_            = Part::None; // The bar under the pointer
    Part dragging_       = Part::None; // The bar whose thumb is being dragged
    int dragStart_       = 0;          // Pointer position along the bar when the drag started
    int dragOffset_      = 0;          // Offset when the drag started
    bool dragsRange_     = false;      // The drag moves the bar range, not the content
    double dragPosition_ = 0;          // The bar range's position when the drag started
    double barMovedTo_   = 0;          // The position last reported during the drag
    bool contentPressed_ = false;      // A press began in the viewport: the content gets the mouse until release
};

// Scrolls the scroll viewers around widget, innermost first, as little as
// possible to show rect (window coordinates); each outer one shows the part
// an inner one shows. Returns true if any of them scrolled.
bool scrollIntoView(Widget& widget, SDL_Rect rect);

} // namespace velo
