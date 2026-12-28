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
//
// Smooth scrolling, off by default: with setSmoothScrolling(true), wheel
// notches, scroll keys, presses on the track and the focus moving into view
// glide to their place over a few frames (about 120 ms for a notch; see
// setSmoothScrollTime()) rather than jump, unless the application's
// animations are off (Application::setAnimations(), which follows the system
// by default). Touchpads and dragging the thumb already move smoothly and
// follow at once.
class ScrollViewer : public Widget {
public:
    enum class ScrollBar {
        Auto,     // A bar while the content doesn't fit
        Visible,  // Always a bar, disabled while the content fits
        Hidden,   // Scrolls with the wheel and keys, without a bar
        Disabled, // Doesn't scroll: the content fits the viewport
    };

    static constexpr int kBarSize = 12; // Thickness of a scroll bar, in logical pixels

    // Logical pixels scrolled per wheel notch or arrow key (see setScrollStep())
    static constexpr int kDefaultStep = 48;
    static constexpr int kMinStep     = 1;
    static constexpr int kMaxStep     = 1000;

    // How long a wheel notch glides, in milliseconds (see setSmoothScrollTime())
    static constexpr int kDefaultSmoothScrollTime = 120;
    static constexpr int kMinSmoothScrollTime     = 20;
    static constexpr int kMaxSmoothScrollTime     = 1000;

    // How scrollTo(), scrollBy() and bringIntoView() move: at once, or gliding
    // there (if smoothScrolling() and the application's animations are on;
    // otherwise they jump)
    enum class Scroll { Jump, Smooth };

    // Called whenever offset() changes: by the wheel, the bars, keys,
    // scrollTo(), bringIntoView() and the like, at every frame of a glide,
    // and when a layout clamps the offset (the content shrank or the viewport
    // grew) or rescales it for another scale. It can change widgets, such as
    // a label's text: a change made during layout is reported once the layout
    // is done (see Widget::notify()), and a callback raised then sees the new
    // layout.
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
    // window pixels like all positions (it scales with the window's scale).
    // While it glides, where it is now.
    SDL_Point offset() const { return offset_; }

    // Where it is gliding to; offset() while it isn't
    SDL_Point targetOffset() const { return target_; }

    // Whether the wheel, keys, track and focus glide: false by default, true
    // with smoothscroll="true" in markup. Gliding also needs the
    // application's animations on. Turning it off during a glide jumps to
    // where it was going.
    bool smoothScrolling() const { return smooth_; }
    void setSmoothScrolling(bool on);

    // How smooth: about how long a wheel notch takes to glide, in
    // milliseconds, clamped to 20 to 1000 (smoothscrolltime in markup). Longer
    // distances take somewhat longer, a page about 1.7 times as long. Every
    // glide slows down as it arrives; a longer time feels softer, a shorter
    // one snappier.
    int smoothScrollTime() const { return smoothTime_; }
    void setSmoothScrollTime(int ms);

    // How far a wheel notch or arrow key scrolls, in logical pixels, clamped
    // to 1 to 1000 (scrollstep in markup); 48 by default. Touchpads scroll by
    // fractions of a notch, so they speed up by the same factor; PgUp/PgDn
    // keep a step of what was in view.
    int scrollStep() const { return step_; }
    void setScrollStep(int px);

    // The largest offset: how much of the content doesn't fit
    SDL_Point maxOffset() const;

    // The content's size (at least the viewport's) and the visible part of the
    // scroll viewer, without its bars, both from the last layout
    SDL_Point extent() const { return extent_; }
    const SDL_Rect& viewport() const { return viewport_; }

    // Scrolls to x, y, clamped to the content; scrollTo(0, INT_MAX) goes to the
    // bottom. Before the first layout the clamping waits for it, and nothing
    // glides. Returns true if the offset changed, or for Smooth, where it is
    // gliding to. A jump stops a glide.
    bool scrollTo(int x, int y, Scroll how = Scroll::Jump);

    // By dx, dy: a jump from offset(), a glide from targetOffset(), so wheel
    // notches in quick succession add up
    bool scrollBy(int dx, int dy, Scroll how = Scroll::Jump);

    // Scrolls as little as possible to show rect, in window coordinates; if it is
    // larger than the viewport, its top-left, unless it already fills the
    // viewport (each axis on its own). Smooth shows it where the glide ends.
    bool bringIntoView(const SDL_Rect& rect, Scroll how = Scroll::Jump);

    // A scroll key (arrows, PgUp/PgDn, Home/End). Returns true if it scrolled.
    // The window calls it for the scroll viewers around the focus, innermost
    // first, for keys the focused widget doesn't handle; override it to scroll
    // differently or to leave some keys alone.
    virtual bool scrollByKey(const SDL_KeyboardEvent& key);

    // True if the content can move that way (dx right, dy down) from where it
    // is, or is gliding to
    bool canScroll(float dx, float dy) const;

    SDL_Rect childClip() const override { return viewport_; }
    bool handleEvent(const SDL_Event& e) override;
    void render(RenderContext& ctx) override;
    void layout(const SDL_Rect& rect) override;
    void offsetBounds(int dx, int dy) override;
    Uint64 nextTick() const override; // The next frame while it glides
    bool tick(Uint64 now) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

    // For a scroll viewer that draws what it scrolls itself rather than
    // holding it as a child, as ListView draws its rows:
    //
    // The size of what it scrolls, in window pixels, asked for at every
    // layout. The default is its content's desired size.
    virtual SDL_Point contentSize() const;

    // Window pixels at its top that don't scroll, such as a list view's
    // header: the viewport and the vertical bar start below them
    virtual int topInset() const { return 0; }

    // Window pixels per logical pixel in the content, by which offset() keeps
    // its place when that changes
    virtual float contentScale() const { return scale(); }

    // offset() changed, however it did; called before onScrolled
    virtual void offsetChanged() {}

    // For content that moved under the viewport, such as a list view's
    // columns measured as they come into view: moves the offset by dx, dy
    // so that what shows stays where it is, with a glide on its way and a
    // thumb being dragged. Clamped at the next layout, as ever; calls
    // offsetChanged() and onScrolled.
    void shiftOffset(int dx, int dy);

    // Draws the scroll bars, the last part of render()
    void renderBars(RenderContext& ctx);

    // Whether x, y is on a scroll bar, and whether a bar's thumb is being
    // dragged: mouse input a subclass leaves to ScrollViewer::handleEvent()
    bool overBar(int x, int y) const { return barAt(x, y) != Part::None; }
    bool draggingBar() const { return dragging_ != Part::None; }

private:
    enum class Part { None, Vertical, Horizontal }; // A scroll bar
    struct Position { double x, y; };               // Exact also millions of pixels along

    bool scrolls(ScrollBar bar) const { return bar != ScrollBar::Disabled; }
    SDL_Point clamped(int x, int y) const; // To the content, once laid out
    bool glides() const;                   // Whether Smooth glides now
    bool glideTo(SDL_Point to);
    void stopGliding();                    // Where it is now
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
    float offsetScale_  = 1.0f;   // The contentScale() offset_ is for
    SDL_FPoint wheelRest_ = {0, 0}; // Fractions of a pixel left from smooth (touchpad) scrolling
    int step_           = kDefaultStep; // Logical pixels per notch or arrow key

    bool smooth_        = false;
    int smoothTime_     = kDefaultSmoothScrollTime; // Milliseconds a notch glides
    SDL_Point target_   = {0, 0};  // Where it glides to; offset_ while it doesn't
    Position glide_     = {0, 0};  // Where the glide is, in fractions of a pixel
    bool gliding_       = false;
    bool firstFrame_    = false;   // The glide's first frame is still to come: it is due at once
    Uint64 lastFrameNs_ = 0;       // When the glide started or last moved (nanoseconds)
    Uint64 frameNs_     = 16'666'667; // Nanoseconds between frames: display refresh cadence
    std::optional<BarRange> barRange_; // What the vertical bar shows, if not the content's offset

    Part hot_            = Part::None; // The bar under the pointer
    Part dragging_       = Part::None; // The bar whose thumb is being dragged
    int dragStart_       = 0;          // Pointer position along the bar when the drag started
    int dragOffset_      = 0;          // Offset when the drag started
    bool dragsRange_     = false;      // The drag moves the bar range, not the content
    double dragPosition_ = 0;          // The bar range's position when the drag started
    double barMovedTo_   = 0;          // The position last reported during the drag
    bool contentPressed_ = false;      // A press began in the viewport: the content gets the mouse until release
    bool pointerInside_  = false;      // Last mouse motion was inside the viewport (avoids redundant kFarAway broadcasts)
};

// Scrolls the scroll viewers around widget, innermost first, as little as
// possible to show rect (window coordinates); each outer one shows the part
// an inner one shows. Returns true if any of them scrolled, or for Smooth,
// glides somewhere else.
bool scrollIntoView(Widget& widget, SDL_Rect rect, ScrollViewer::Scroll how = ScrollViewer::Scroll::Jump);

} // namespace velo
