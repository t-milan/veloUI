#pragma once

#include "velo/DragDrop.h"
#include "velo/Theme.h"

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <climits>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace velo {

// ============================================================================
// RETAINED WIDGET HIERARCHY & TEXTURE CACHING
// ============================================================================

// Sizes in markup, themes and widget properties (width, margin, padding,
// cornerRadius...) are logical pixels. Layout and drawing work in window
// pixels: on a display scaled to 150%, a logical pixel is 1.5 window pixels,
// so bounds, scroll offsets and mouse coordinates are all window pixels.
//
// A logical size in window pixels at scale, rounded to the nearest pixel; a
// positive size stays at least 1 pixel
inline int scaled(int logical, float scale) {
    if (logical == 0 || scale == 1.0f) return logical;
    const int pixels = static_cast<int>(SDL_lroundf(static_cast<float>(logical) * scale));
    return logical > 0 ? SDL_max(pixels, 1) : pixels;
}

// Named text styles, a type ramp after Windows 11's. In logical pixels:
//
//   Caption     13, regular        CaptionStrong  13, semibold
//   Body        16, regular        BodyStrong     16, semibold
//                                  Subtitle       20, semibold
//                                  Title          28, semibold
//
// With a variable font such as Segoe UI Variable, each style uses the font's
// own variant for its weight and optical size (Small for Caption and
// CaptionStrong, Display for Title, Text for the rest). With Segoe UI (Windows 10), the semibold styles
// use its semibold file; with other fonts, SDL_ttf's bold.
enum class TextStyle { Body, Caption, BodyStrong, Subtitle, Title, CaptionStrong };

// The font for a text style at the context's scale, opened on first use by
// the Application; null where there is none (no window, or no font)
using StyleFonts = std::function<TTF_Font*(TextStyle)>;

namespace detail {

// Per-renderer SDL3_ttf glyph atlas engine + shared scratch TTF_Text for fast
// dynamic/first-frame text rendering. Destroyed before its SDL_Renderer.
class RendererTextEngine {
public:
    RendererTextEngine() = default;
    explicit RendererTextEngine(SDL_Renderer* renderer);
    ~RendererTextEngine();
    RendererTextEngine(const RendererTextEngine&)            = delete;
    RendererTextEngine& operator=(const RendererTextEngine&) = delete;
    RendererTextEngine(RendererTextEngine&& other) noexcept;
    RendererTextEngine& operator=(RendererTextEngine&& other) noexcept;

    void reset(SDL_Renderer* renderer = nullptr);
    SDL_Renderer* renderer() const { return renderer_; }
    TTF_TextEngine* engine() const { return engine_; }
    bool prepareScratch(const void* owner, TTF_Font* font, std::string_view text, SDL_Color color, int& w, int& h);
    void drawScratch(const void* owner, TTF_Font* font, std::string_view text, SDL_Color color, int x, int y);

private:
    SDL_Renderer* renderer_ = nullptr;
    TTF_TextEngine* engine_ = nullptr;
    TTF_Text* scratch_      = nullptr;
    TTF_Font* scratchFont_  = nullptr;
    const void* lastOwner_  = nullptr;
};

} // namespace detail

namespace detail {

// A font as what was measured or drawn with it knows it: which one, and at
// what size, as the application resizes its fonts in place when the scale
// changes (Application::setZoom()). Another size of the same font is another
// key.
struct FontKey {
    FontKey(TTF_Font* f = nullptr) : font(f), generation(f ? TTF_GetFontGeneration(f) : 0) {}
    operator TTF_Font*() const { return font; }

    friend bool operator==(const FontKey& a, const FontKey& b) { return a.font == b.font && a.generation == b.generation; }
    friend bool operator!=(const FontKey& a, const FontKey& b) { return !(a == b); }
    friend bool operator==(const FontKey& a, TTF_Font* b) { return a == FontKey(b); }
    friend bool operator!=(const FontKey& a, TTF_Font* b) { return !(a == FontKey(b)); }
    friend bool operator==(TTF_Font* a, const FontKey& b) { return FontKey(a) == b; }
    friend bool operator!=(TTF_Font* a, const FontKey& b) { return !(FontKey(a) == b); }

    TTF_Font* font;
    Uint32 generation;
};

} // namespace detail

struct RenderContext {
    SDL_Renderer* renderer                 = nullptr;
    mutable SDL_PropertiesID rendererProps = 0; // Cached SDL_GetRendererProperties(renderer); 0 queries on demand
    TTF_Font* font                         = nullptr; // TextStyle::Body
    Theme theme;
    TTF_Font* captionFont                  = nullptr; // Smaller font for window chrome; falls back to font
    bool focusVisible                      = false;   // Draw focus rings: the keyboard was used to move focus
    bool windowActive                      = true;    // Its window is the active one (Window::isActive())
    float scale                            = 1.0f;    // Window pixels per logical pixel; the fonts are sized for it
    StyleFonts styleFonts;
    StyleFonts italicFonts; // The italics of the text styles, Body's included
    double zoom                            = 1.0;     // The part of scale that is Window::zoom()
    detail::RendererTextEngine* textEngine = nullptr; // Optional per-renderer glyph atlas engine
    mutable SDL_Renderer* cachedFor        = nullptr;
    mutable bool softwareRenderer          = false;

    detail::RendererTextEngine* activeTextEngine() const {
        return textEngine && textEngine->renderer() == renderer ? textEngine : nullptr;
    }

    SDL_PropertiesID rendererProperties() const {
        if (!renderer) return 0;
        if (cachedFor != renderer) {
            if (cachedFor || !rendererProps) rendererProps = SDL_GetRendererProperties(renderer);
            cachedFor        = renderer;
            const char* name = SDL_GetRendererName(renderer);
            softwareRenderer = name && SDL_strcmp(name, SDL_SOFTWARE_RENDERER) == 0;
        }
        return rendererProps;
    }
    bool isSoftwareRenderer() const {
        if (cachedFor != renderer) rendererProperties();
        return softwareRenderer;
    }
    TTF_Font* chromeFont() const { return captionFont ? captionFont : font; }

    // The font for style; falls back to font
    TTF_Font* fontFor(TextStyle style) const;

    // With italic, the style's italic font; falls back to the upright one
    TTF_Font* fontFor(TextStyle style, bool italic) const;
};

// SDL3 draws and reports the mouse in float coordinates; widgets lay out on
// whole pixels. These take integer coordinates.
void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect);
void drawRect(SDL_Renderer* renderer, const SDL_Rect& rect);
void drawLine(SDL_Renderer* renderer, int x1, int y1, int x2, int y2);
void drawTexture(SDL_Renderer* renderer, SDL_Texture* texture, const SDL_Rect& dst);

// A rectangle with antialiased corners of radius (clamped to half its size)
void fillRoundedRect(SDL_Renderer* renderer, const SDL_Rect& rect, int radius, SDL_Color color);

// fillRoundedRect with a border of borderWidth. fill must be opaque; the border
// may be translucent over it.
void fillRoundedRectWithBorder(SDL_Renderer* renderer, const SDL_Rect& rect, int radius, SDL_Color fill,
                               SDL_Color border, int borderWidth = 1);

// The outline of a rounded rectangle, width pixels wide inside rect, with
// antialiased corners; the inside is left as it is
void strokeRoundedRect(SDL_Renderer* renderer, const SDL_Rect& rect, int radius, SDL_Color color, int width = 1);

// Antialiased line glyphs, scaled to rect and drawn in color
enum class Glyph {
    CheckMark,   // Check box mark
    ChevronDown, // Combo box arrow
    Cross,       // Close button, corner to corner
    ChevronRight, // Tree view's collapsed item
    ChevronUp,   // List view's ascending sort arrow
    ChevronLeft, // Breadcrumb bar's overflow button, drawn twice
};

void drawGlyph(SDL_Renderer* renderer, Glyph glyph, const SDL_Rect& rect, SDL_Color color);

// The pixel containing a float mouse coordinate (-0.5 is outside, not pixel 0)
inline int toPixel(float coordinate) { return static_cast<int>(SDL_floorf(coordinate)); }

inline bool contains(const SDL_Rect& rect, int x, int y) {
    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
}

// Narrows drawing to rect, within the clip already set (e.g. by a ScrollViewer),
// and restores the previous clip when it goes out of scope. Widgets clip this
// way rather than with SDL_SetRenderClipRect, which would undo the outer clip.
class ClipScope {
public:
    ClipScope(SDL_Renderer* renderer, const SDL_Rect& rect);
    ~ClipScope();
    ClipScope(const ClipScope&)            = delete;
    ClipScope& operator=(const ClipScope&) = delete;

    bool empty() const { return empty_; } // Nothing inside rect is visible

private:
    SDL_Renderer* renderer_;
    SDL_Rect previous_ = {0, 0, 0, 0};
    bool hadClip_      = false;
    bool empty_        = false;
};

// Text metrics for the measure pass. Uses TTF_GetStringSize with font, unless
// measureText is set (lets tests lay out deterministically without fonts).
struct LayoutContext {
    TTF_Font* font        = nullptr; // TextStyle::Body
    TTF_Font* captionFont = nullptr; // Smaller font for window chrome and menus; falls back to font
    std::function<SDL_Point(const std::string&)> measureText;
    float scale = 1.0f; // Window pixels per logical pixel; the fonts are sized for it
    StyleFonts styleFonts;
    StyleFonts italicFonts; // The italics of the text styles, Body's included
    double zoom = 1.0;      // The part of scale that is Window::zoom()

    // A null withFont uses font
    SDL_Point textSize(const std::string& text, TTF_Font* withFont = nullptr) const;
    TTF_Font* chromeFont() const { return captionFont ? captionFont : font; }

    // From one line of text to the next: the font's line skip, or with
    // measureText, the height of "Ag"
    int lineSkip(TTF_Font* withFont = nullptr) const;

    // The font for style; falls back to font
    TTF_Font* fontFor(TextStyle style) const;

    // With italic, the style's italic font; falls back to the upright one
    TTF_Font* fontFor(TextStyle style, bool italic) const;
};

// Remembers the size of the last measured string, so layout passes (e.g. on
// every window resize) don't re-measure unchanged text with the font. Results
// from a custom LayoutContext::measureText are not cached.
class TextMeasureCache {
public:
    // A null font uses ctx.font
    SDL_Point measure(const LayoutContext& ctx, std::string_view text, TTF_Font* font = nullptr);

private:
    std::string text_;
    detail::FontKey font_;
    SDL_Point size_ = {0, 0};
    bool valid_     = false;
};

// text cut short to fit maxWidth with font, ending in an ellipsis ("…")
// where it was cut, or text itself if it fits (also without a font). If not
// even the ellipsis fits, the ellipsis alone.
std::string ellipsize(TTF_Font* font, const std::string& text, int maxWidth);

// The same with the middle cut out, keeping more of the end, for a path
std::string ellipsizeMiddle(TTF_Font* font, const std::string& text, int maxWidth);

// An available length with no limit, such as a vertical StackPanel's height
// for its children
constexpr int kUnbounded = INT_MAX;

// What is left of an available length after used: never negative, and
// still unbounded if it was
inline int shrink(int available, int used) {
    if (available == kUnbounded) return kUnbounded;
    return available > used ? available - used : 0;
}

// Text broken into lines for the measure pass: at each '\n' and, given a
// width, before a word that would make the line wider than that. A word
// wider than a line of its own is broken between characters. The spaces
// where a line breaks are dropped. Like TextMeasureCache, it remembers the
// last result, unless LayoutContext::measureText is set.
class WrappedText {
public:
    // Breaks text into lines no wider than maxWidth (kUnbounded: only at
    // '\n') and returns the size of the lines as CachedText draws them. A null
    // font uses ctx.font.
    SDL_Point measure(const LayoutContext& ctx, const std::string& text, int maxWidth, TTF_Font* font = nullptr);

    // The lines from the last measure(), joined by '\n', for CachedText
    const std::string& lines() const { return lines_; }

private:
    // Breaks text into lines_ and sets size_ and broken_
    void wrap(const LayoutContext& ctx, const std::string& text, int maxWidth, TTF_Font* font);

    std::string text_;
    std::string lines_;
    detail::FontKey font_;
    int maxWidth_   = 0;
    SDL_Point size_ = {0, 0};
    bool broken_    = false; // Some line was broken to fit maxWidth_, not at '\n'
    bool valid_     = false;
};

// Placement inside a slot that is larger than the widget's desired size.
// Stretch fills the slot, unless the widget has an explicit size on that axis,
// in which case it behaves like Start.
enum class Align { Stretch, Start, Center, End };

// Space on each side of a widget, outside its bounds
struct Thickness {
    int left   = 0;
    int top    = 0;
    int right  = 0;
    int bottom = 0;

    bool operator==(const Thickness& o) const {
        return left == o.left && top == o.top && right == o.right && bottom == o.bottom;
    }
    bool operator!=(const Thickness& o) const { return !(*this == o); }
};

// Cell of a child inside a Grid parent (ignored by other containers)
struct GridCell {
    int row        = 0;
    int column     = 0;
    int rowSpan    = 1;
    int columnSpan = 1;

    bool operator==(const GridCell& o) const {
        return row == o.row && column == o.column && rowSpan == o.rowSpan && columnSpan == o.columnSpan;
    }
    bool operator!=(const GridCell& o) const { return !(*this == o); }
};

class Window;
class ContextMenu;
class Widget;

namespace detail {

// What a widget tree tells the window that shows it. Window sets itself as
// the host of its trees' roots; widgets reach it through their root.
class TreeHost {
public:
    virtual void invalidated(bool layout) = 0;
    virtual void notify(Widget& widget, std::function<void()> callback) = 0; // See Widget::notify()
    virtual void notifyLater(Widget& widget, std::function<void()> callback) = 0; // See Widget::notifyLater()
    virtual void removing(Widget& subtree) = 0; // Before it leaves the tree
    virtual Window* hostWindow() = 0;
    virtual void startTicking(Widget& widget) = 0; // See Widget::startTicking()
    virtual void stopTicking(Widget& widget)  = 0; // It is being destroyed

protected:
    ~TreeHost() = default;
};

// Pairs the left presses of a run into double-clicks as Windows does. SDL
// counts the presses of a run (SDL_MouseButtonEvent::clicks: 1, 2, 3...)
// for as long as each comes within the double-click time and radius of the
// one before. A press is the second of a double-click when the press right
// before it in that run was on the same target and was not a second itself:
// so 1 and 2, 3 and 4... are double-clicks, and a press on another target
// starts again. A press the widget doesn't see, elsewhere in the window,
// breaks the run too, as SDL's count then skips one.
template <class Target>
class PressPairs {
public:
    // A left press with SDL's count, on target: whether it is the second of a double-click
    bool press(Uint8 clicks, const Target& target) {
        const bool second = open_ && clicks >= 2 && clicks == clicks_ + 1 && target == target_;
        clicks_           = clicks;
        target_           = target;
        open_             = !second;
        return second;
    }
    // A press on nothing that pairs, or another button: the next press starts again
    void forget() { open_ = false; }
    // The target of a first press that the next one may pair with, or null
    const Target* waiting() const { return open_ ? &target_ : nullptr; }

private:
    Target target_{};
    Uint8 clicks_ = 0;
    bool open_    = false;
};

} // namespace detail

// Layout runs in two passes, started by layoutTree():
//   1. measure(): every widget computes its desired size, given the space
//      available to it. Parents tell each child what it may have (a vertical
//      StackPanel its width, a Grid column its width...), measure their
//      children and size themselves from the results. Most widgets ignore
//      the available space; text that wraps fits its width.
//   2. arrange(): top-down, each parent gives every child a slot and the child
//      positions itself in it according to its alignment, then layout() runs
//      with the final rect so containers can arrange their own children
//
// A margin is space around the widget inside its slot: the desired size
// includes it, bounds don't.
//
// measure() takes the scale from the LayoutContext and keeps it for arrange(),
// layout() and render(): widgets turn their logical sizes into window pixels
// with px(). A scale change (another monitor) re-runs the whole layout.
//
// Keyboard focus is kept by Window: a widget whose acceptsFocus() is true gets
// it when clicked or reached with Tab/Shift+Tab, and then receives key presses
// through handleKey() before anything else in the window.
//
// A disabled widget (setEnabled(false)) and everything inside it take no mouse
// input and can't be focused, and draw greyed out: render() checks isEnabled().
// A hidden widget (setVisible(false)) and everything inside it take no space,
// aren't drawn and take no input: measure() gives it no size, arrange() no
// bounds, and containers skip it.
//
// Setters that change what a widget shows (setText(), setWidth(),
// setChecked(), addChild()...) call invalidate(), so its window lays out
// again or repaints on its own. The public fields (id, tabStop, callbacks...)
// don't change what a window shows.
//
// A widget can have a tooltip and a context menu. Over any point, the
// innermost widget under the pointer that has one shows it, so a panel's
// tooltip or menu covers the widgets inside it that have none of their own;
// a disabled widget, and everything inside it, shows none. Window looks for
// them from contextTargetAt() outwards (see there).
class Widget {
public:
    std::string id;
    SDL_Rect bounds = {0, 0, 0, 0}; // Final rect from the last layout, in window pixels
    bool tabStop    = true;         // false: Tab skips the widget, though a click still focuses it

    Widget();
    virtual ~Widget();

    // Size, margin, alignment and grid cell, in logical pixels like all sizes
    // set in markup. A width or height of 0 sizes the widget to its content;
    // the minimum size bounds the desired size, explicit or content.
    int width() const { return width_; }
    int height() const { return height_; }
    int minWidth() const { return minWidth_; }
    int minHeight() const { return minHeight_; }
    const Thickness& margin() const { return margin_; }
    Align hAlign() const { return hAlign_; }
    Align vAlign() const { return vAlign_; }
    const GridCell& cell() const { return cell_; }

    void setWidth(int width) { setField(width_, width); }
    void setHeight(int height) { setField(height_, height); }
    void setMinWidth(int minWidth) { setField(minWidth_, minWidth); }
    void setMinHeight(int minHeight) { setField(minHeight_, minHeight); }
    void setMargin(const Thickness& margin) { setField(margin_, margin); }
    void setHAlign(Align align) { setField(hAlign_, align); }
    void setVAlign(Align align) { setField(vAlign_, align); }
    void setCell(const GridCell& cell) { setField(cell_, cell); }

    // Returns true if the event caused a visual state change requiring a redraw.
    // Mouse events only: keys go to the focused widget's handleKey().
    //
    // The default passes the event to the children. Where children overlap,
    // as in one grid cell, only the one on top at the pointer (topChildAt())
    // takes a press, the wheel and hovering, and a press holds on to the child
    // it went to until it is released, so that a drag carries on under another
    // child. To the other children there, the pointer is far outside.
    virtual bool handleEvent(const SDL_Event& e);
    virtual void render(RenderContext& ctx);

    virtual bool acceptsFocus() const { return false; }

    // Whether a click at x, y (inside the bounds) focuses the widget, if it
    // accepts focus at all: a tab control only takes focus from its tabs
    virtual bool takesFocusAt(int /*x*/, int /*y*/) const { return true; }

    // False leaves the widget out of the Tab order for now, on top of tabStop:
    // a group of radio buttons is one tab stop, its checked button
    virtual bool inTabOrder() const { return true; }

    // True while the widget has the focus of its window and that window is active
    bool isFocused() const { return focused_; }

    // Disabling a widget disables everything inside it too. It lets go of what
    // it was pressing or dragging at once, and the window moves the focus off it
    // to the next tab stop. Enter and Esc skip a disabled default or cancel button.
    void setEnabled(bool enabled);

    // False if this widget or one around it is disabled
    bool isEnabled() const;

    // Hiding a widget hides everything inside it too: it takes no space (a
    // stack panel leaves out its spacing too, and a grid row or column whose
    // widgets are all hidden collapses), isn't drawn, takes no input and isn't
    // in the Tab order. Like disabling, it lets go of what it was pressing or
    // dragging at once, and the window moves the focus off it to the next tab
    // stop; its tooltip and context menu close. Not for the items of a tree
    // view or a tab control, which those draw themselves.
    void setVisible(bool visible);

    // False if this widget or one around it is hidden
    bool isVisible() const;

    // Shown in a small popup once the pointer has been over the widget for a
    // moment; empty for none. Lines break at '\n' and to fit a maximum width. A change shows
    // at once in a tooltip that is up. See Window for when tooltips show.
    const std::string& toolTip() const { return toolTip_; }
    void setToolTip(std::string text) { toolTip_ = std::move(text); }

    // For a widget whose parts have tooltips of their own, such as a list
    // view's cells, once it has called setPartToolTips(): the tooltip at x, y
    // (window coordinates, inside the widget), empty for none, and in part a
    // number that tells that part from the widget's others. The window treats
    // the parts like widgets: a tooltip goes when the pointer leaves its
    // part, and the next part's shows after the usual delay. The reference
    // must stay valid until the next call.
    virtual const std::string& toolTipAt(int /*x*/, int /*y*/, Uint64& part) {
        part = 0;
        return toolTip_;
    }

    // Opened by a right-click on the widget, or with Shift+F10 or the Menu key
    // while it has focus; null for none. Replaces (and destroys) the menu it
    // had. A text box has a standard menu (Cut, Copy, Paste...) until it is
    // given one; an empty menu turns that off.
    void setContextMenu(std::unique_ptr<ContextMenu> menu);
    ContextMenu* contextMenu() const { return contextMenu_.get(); }

    // A menu the widget drops down itself, such as an IconButton's dropdown
    // menu, which Window::showDropdownMenu() opens; null for none. The widget
    // keeps it, as its parent. Unlike its context menu, a right-click, Shift+F10
    // and its items' shortcuts don't reach it.
    virtual ContextMenu* dropdownMenu() const { return nullptr; }

    // A second context menu the widget keeps for a part of itself, as its
    // parent, such as a list view's header menu; null for none. A right-click
    // whose press was on that part (partMenuAt()) opens it in place of the
    // context menus, for the widget, when the release is over the widget.
    // Shift+F10, the Menu key and its items' shortcuts don't reach it.
    virtual ContextMenu* partContextMenu() const { return nullptr; }

    // Whether a right press at x, y (window coordinates) was on the part
    // partContextMenu() is for; asked when the button is released
    virtual bool partMenuAt(int /*x*/, int /*y*/) const { return false; }

    // Where tooltips and context menus are looked for at x, y, a point in the
    // widget's bounds that none of its children takes: the widget itself, or
    // a part of it that is a widget of its own, such as a tab control's
    // TabItem over its tab. From there the window walks outwards, skipping
    // widgets whose contextCoversChildren() is false.
    virtual Widget* contextTargetAt(int /*x*/, int /*y*/) { return this; }

    // For a widget in the title bar (Window::setTitleBarWidget()): whether
    // the point x, y in its bounds, which none of its children takes, is bare,
    // so that a press there drags the window rather than reaching the widget.
    // A widget with a tooltip or a context menu keeps all its presses. The
    // panels and labels are bare; a class derived from one that takes the
    // mouse itself overrides this.
    virtual bool dragsWindowAt(int /*x*/, int /*y*/) const { return false; }

    // False if the widget's tooltip and context menu don't cover its children,
    // as a TabItem's belong to its tab, not to its page
    virtual bool contextCoversChildren() const { return true; }

    // Where Shift+F10 and the Menu key open a context menu while the widget
    // has focus, in window coordinates: the menu opens below it. The bounds,
    // or a tab control's selected tab.
    virtual SDL_Rect contextAnchor() const { return bounds; }

    // The part of the widget that the window scrolls into view when the widget
    // gets the focus: the bounds, or a tree view's selected row
    virtual SDL_Rect focusRect() const { return bounds; }

    // Whether a right-click focuses the widget first, as a left click does (a
    // text box: its menu's commands act on its selection)
    virtual bool takesFocusOnRightClick() const { return false; }

    // Exclusive radio/icon-button group info so Window collects tab stops in O(W)
    // without O(R * W) dynamic_cast traversals.
    struct TabGroup {
        const void* scope       = nullptr; // Root (named group) or parent (unnamed); null = ungrouped
        const std::string* name = nullptr; // Group name
        int kind                = 0;       // Namespace (1 = RadioButton, 2 = IconButton)
        bool checked            = false;
    };
    virtual TabGroup tabGroup() const { return {}; }

    // A key press or release while focused. Returns true if the widget used it;
    // the window then repaints and passes the key on to nobody else. Leave keys
    // with Left Alt held alone, so menu access keys keep working.
    virtual bool handleKey(const SDL_KeyboardEvent&) { return false; }

    // Text entry: while a widget that wants it is focused, the window turns on
    // SDL text input and passes typed text (UTF-8) to handleTextInput(), which
    // returns true if the widget used it
    virtual bool wantsTextInput() const { return false; }
    virtual bool handleTextInput(std::string_view) { return false; }

    // Whether its text input may bring up an on-screen keyboard (on a touch
    // screen without a keyboard), as a text box's does. A widget that takes
    // text only to find things by it, as a list view's type-ahead, says
    // false: then the window asks SDL not to show one, unless the app set
    // SDL_HINT_ENABLE_SCREEN_KEYBOARD itself.
    virtual bool textInputShowsKeyboard() const { return true; }

    // Drop target (see docs/drag-and-drop.md): while a drag is over a point
    // of the window, the innermost widget there that accepts drops is asked
    // dragOver() on each move and each change of the modifier keys, and
    // answers what a drop would do; the cursor shows it. dragLeave() follows
    // when the drag moves off it or is cancelled, or drop() when it is
    // dropped: with the effect last answered (never none) and where it was
    // dropped, returning what was done. A ListView and a TreeView pass these
    // on to their callbacks.
    virtual bool acceptsDrops() const { return false; }
    virtual DropFeedback dragOver(const DragOver&) { return {}; }
    virtual void dragLeave() {}
    virtual DropResult drop(const DragOver&, DropEffect) { return {}; }

    // For a part that reacts to a drag held over it, as a collapsed tree item
    // expands: dragHoldPart() is a number for the part at x, y (window
    // coordinates), 0 for none; once the drag has been over the same part
    // for Application::DragTimes::expandDelay, dragHeld() runs with it, and
    // dragOver() again.
    virtual Uint64 dragHoldPart(int /*x*/, int /*y*/) { return 0; }
    virtual void dragHeld(Uint64 /*part*/) {}

    // A drag that began in this widget ended: what the target did, none
    // after a cancel
    virtual void dragFinished(const DropResult&) {}

    // Where input method windows should appear while it wants text input, in
    // window coordinates. The window re-reads it whenever it repaints.
    virtual SDL_Rect textInputArea() const { return bounds; }

    // Timed state, such as a blinking caret or an animation. nextTick() is when
    // tick() should next run, in SDL_GetTicks() milliseconds, or 0 for never;
    // the event loop sleeps until then. tick() returns true to repaint. The
    // window ticks its focused widget while the window is active, and any
    // widget that called startTicking(), until its nextTick() is 0.
    virtual Uint64 nextTick() const { return 0; }
    virtual bool tick(Uint64) { return false; }

    // A popup is drawn above everything else, past the window's edges if need
    // be, like a combo box's dropdown list. Only the focused widget can have one
    // open; while it is open, the widget gets all mouse input (including the
    // click outside that should close it) and nothing else does. Window shows it
    // in a popup window, or inside the window if it can't create one.
    //
    // popup() is the open popup in window coordinates, null if none.
    // setPopupArea() says where popups may appear, in window coordinates (the
    // monitor's work area, which can extend past the window); the window calls
    // it when the widget gets focus and when the window moves. renderPopup()
    // draws the popup with origin, in window coordinates, at the target's
    // top-left. closePopup() closes it, e.g. when a menu or a dialog opens.
    virtual const SDL_Rect* popup() const { return nullptr; }
    virtual void setPopupArea(const SDL_Rect&) {}
    virtual void renderPopup(RenderContext&, SDL_Point /*origin*/) {}
    virtual void closePopup() {}

    // What a press outside the open popup does: by default it only closes it,
    // as a combo box's list. True: the window closes it with closePopup() and
    // then deals with the press as if no popup had been open, as with a text
    // box's suggestions.
    virtual bool popupPassesPresses() const { return false; }

    // Null for the root of a tree. Parts kept outside the children (a menu's
    // items, a tab control's rename box) have their owner as parent.
    Widget* parent() const { return parent_; }

    // The window that shows the widget, found through the root of its tree;
    // null outside a window (being built, or taken out with removeChild() or
    // TabControl::removeTab()). Follows the widget into another window.
    Window* window() const;
    const std::vector<std::unique_ptr<Widget>>& getChildren() const { return children; }

    // Where children are visible and take the mouse: the bounds, or a
    // ScrollViewer's viewport
    virtual SDL_Rect childClip() const { return bounds; }

    // False for a child that is hidden, like a tab control's pages other than
    // the selected one. The window moves the focus off hidden widgets.
    virtual bool showsChild(const Widget& /*child*/) const { return true; }

    // True for a panel that draws nothing of its own, such as a StackPanel or
    // a Grid: where none of its children is, the mouse goes to the widgets
    // under it, so a panel stretched over a cell doesn't cover the rest of it
    virtual bool seeThrough() const { return false; }

    // The child on top at x, y, which takes the mouse there, shows its tooltip
    // and is focused by a click: the last shown child with something at x, y,
    // that is, a child that isn't see-through or a child of one. Null if x, y
    // is outside childClip() or no child is there.
    Widget* topChildAt(int x, int y) const;

    // Pass 1: computes and caches the desired size (explicit size wins over
    // content), including the margin, in window pixels. available is the
    // space the parent can give it, margin included; either length may be
    // kUnbounded. The desired size can be larger, then the widget is clipped
    // or overflows.
    SDL_Point measure(const LayoutContext& ctx, SDL_Point available = {kUnbounded, kUnbounded});
    const SDL_Point& desiredSize() const { return desired_; }

    // Window pixels per logical pixel, from the last measure()
    float scale() const { return scale_; }

    // Pass 2: sizes and positions the widget within slot, less its margin,
    // according to its alignment
    void arrange(const SDL_Rect& slot);

    // Called by arrange() with the final rect. The default stacks children on
    // top of each other, each arranged in the full rect.
    virtual void layout(const SDL_Rect& rect);

    // Translates bounds (and any cached window-space sub-rects) by (dx, dy)
    // without re-running layout, used by ScrollViewer when scrolling moves
    // content without changing its size.
    virtual void offsetBounds(int dx, int dy);

    void addChild(std::unique_ptr<Widget> child);
    void clearChildren(); // Bulk O(N) removal of all children (notifies host once per child, invalidates once)

    // Takes child out of the tree and returns it; null if it isn't a child.
    // Its window lets go of it first: nothing inside it stays pressed,
    // dragged or hovered, the focus moves from a widget inside it to the
    // nearest widget around it that accepts focus, its tooltip and context
    // menu close, and getById() no longer finds its widgets. It can then go
    // into another tree, also in another window, with addChild(); widgets
    // added from code, like those, aren't found by getById(). Use
    // TabControl::removeTab() and insertTab() for tabs.
    std::unique_ptr<Widget> removeChild(Widget& child);

protected:
    // Desired size of the content, within available: the space for it, less
    // the margin and within an explicit width or height (either length may be
    // kUnbounded). Containers must measure all their children here, passing
    // on what each may have. The default is the largest child, each measured
    // with all of available.
    virtual SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available);

    // A logical size in window pixels at the widget's scale()
    int px(int logical) const { return scaled(logical, scale_); }

    // For a widget's callbacks, such as ScrollViewer::onScrolled: calls
    // callback now, or while its window is laying out, once that layout is
    // done, so the callback can change widgets (set a label's text, add or
    // remove widgets) and see the new layout. Changes that need layout then
    // get it before the window repaints. Outside a window, calls it now.
    void notify(std::function<void()> callback);

    // For a callback raised from inside the window's own work, such as a
    // focus change (focusChanged()), where the app's code can't safely move
    // the focus or open a dialog: calls callback once the window has dealt
    // with the input at hand, before the next input and before it repaints.
    // Dropped if the widget leaves the tree first. Outside a window, calls
    // it now.
    void notifyLater(std::function<void()> callback);

    // Asks the window to tick() this widget whenever its nextTick() is due,
    // focused or not, as for an animation, until nextTick() returns 0. Call it
    // again to start again. Returns false outside a window, where nothing
    // ticks. Leaving the tree stops it.
    bool startTicking();

    // Called when isFocused() changes, e.g. to cancel a key press in progress
    virtual void focusChanged(bool) {}

    // Called when the widget stops being its window's focused widget
    // (Window::focusedWidget()): the focus moved to another widget or to
    // none, by a click, Tab or code, also while the window isn't active.
    // Unlike focusChanged(false), not when the window is only deactivated,
    // which keeps its focused widget for when it is active again. The window
    // is in the middle of moving the focus: leave it where it is, and raise
    // callbacks with notifyLater().
    virtual void focusLeft() {}

    // The context menu the widget has while none was set with
    // setContextMenu(), such as a text box's Cut, Copy and Paste; null for none
    virtual ContextMenu* standardContextMenu() { return nullptr; }

    // Makes the window ask toolTipAt() rather than toolTip()
    void setPartToolTips(bool on) { partToolTips_ = on; }

    // From handleKey(): asks the window to focus another of its widgets, as the
    // arrow keys move between radio buttons. Focus rings then show.
    void passFocus(Widget& to) { focusRequest_ = &to; }

    // For a widget built from a widget that isn't in the tree (a tab control's
    // rename box): gives part the focus state, so it draws and acts focused
    static void setFocusOf(Widget& part, bool focused) { part.setFocused(focused); }

    // The widget changed: its window repaints before the next frame and, with
    // layout, first lays out again (for a change that can affect sizes, such as
    // a new text). Does nothing while the widget isn't in a window, e.g. while
    // the factory builds the tree. Setters skip it when nothing changed.
    void invalidate(bool layout = true);

    // For setters: sets field to value and, if that changed it, invalidates
    template <typename T>
    void setField(T& field, const T& value, bool layout = true) {
        if (field == value) return;
        field = value;
        invalidate(layout);
    }

    // For containers laying out their children: whether child is hidden
    // itself (setVisible(false)), without asking the widgets around it, as
    // isVisible() does. A container being laid out is shown.
    static bool hiddenItself(const Widget& child) { return !child.visible_; }

    // For containers that don't show a child, as a tab control doesn't show
    // its pages other than the selected one: gives widget and everything
    // inside it empty bounds, so none of it takes the mouse or shows a
    // tooltip. Call it from layout() in place of arranging the child. Also
    // override showsChild(), so the window keeps the focus off it. Hidden
    // widgets (setVisible(false)) get empty bounds from arrange().
    static void clearBounds(Widget& widget);

    // For a widget kept outside children (a menu's items, a tab control's
    // rename box): makes this its parent, so its invalidate() reaches the window
    void adopt(Widget& part) { part.parent_ = this; }
    // Undoes adopt() for a part leaving the widget: its window lets go of it
    // as for removeChild(), then it has no parent
    void disown(Widget& part);

    // Hover-tracking helpers for layout containers with O(log N) spatial hit-testing
    bool canFastHover() const { return !pressing_ && !lastPressed_ && hoverTracked_; }
    Widget* hoveredChild() const { return hoveredChild_; }
    void setHoveredChild(Widget* child) { hoveredChild_ = child; }

    std::vector<std::unique_ptr<Widget>> children;

private:
    friend class Window;

    void setFocused(bool focused);
    void letGo(); // Of a press, drag or hover: a release and a move far outside

    // Whether child, one of the children, has something at x, y (topChildAt())
    static bool hasSomethingAt(const Widget& child, int x, int y);

    // handleEvent() where children overlap at x, y, the pointer
    bool passToOverlapping(const SDL_Event& e, int x, int y);

    // Set by Window on the roots of its trees; invalidate(), notify() and
    // removeChild() call the root's
    detail::TreeHost* host_ = nullptr;
    detail::TreeHost* host() const;

    int width_     = 0;
    int height_    = 0;
    int minWidth_  = 0;
    int minHeight_ = 0;
    Thickness margin_;
    Align hAlign_  = Align::Stretch;
    Align vAlign_  = Align::Stretch;
    GridCell cell_;

    SDL_Point desired_    = {0, 0};
    float scale_          = 1.0f;
    bool focused_         = false;
    bool enabled_         = true;  // Its own setting; isEnabled() also asks the widgets around it
    bool visible_         = true;  // Its own setting; isVisible() also asks the widgets around it
    bool ticking_         = false; // In its window's list of widgets to tick (startTicking())
    bool partToolTips_    = false; // Its tooltips come from toolTipAt()
    Widget* parent_       = nullptr;
    Widget* focusRequest_ = nullptr; // Set by passFocus(), taken by the window
    Widget* pressedChild_ = nullptr; // The child a held press went to; null for none
    Widget* lastPressed_  = nullptr; // Pressed child until MOUSE_BUTTON_UP (also if motion.state == 0 in tests)
    Widget* hoveredChild_ = nullptr; // Last child under the pointer during unpressed motion
    bool pressing_        = false;   // A press went to the children and isn't released yet
    bool hoverTracked_    = true;    // hoveredChild_ is in sync with all non-hovered children
    std::string toolTip_;
    std::unique_ptr<ContextMenu> contextMenu_;
};

// Runs both layout passes over a widget tree within area
void layoutTree(Widget& root, const SDL_Rect& area, const LayoutContext& ctx);

// Cached Text Helper (Prevents per-frame CPU surface allocations)
class CachedText {
public:
    CachedText() = default;
    CachedText(const CachedText&)            = delete;
    CachedText& operator=(const CachedText&) = delete;
    CachedText(CachedText&& other) noexcept;
    CachedText& operator=(CachedText&& other) noexcept;
    ~CachedText() { destroy(); }

    void destroy();
    // Re-renders only when text, font or renderer changed, also for a
    // widget that moved to another window, whose renderer may be gone; a color
    // change only tints the cached texture. A null font uses ctx.font. Lines
    // separated by '\n' are drawn one under the other, a line skip apart, as
    // WrappedText measures them.
    void update(RenderContext& ctx, std::string_view newText, SDL_Color newColor, TTF_Font* newFont = nullptr);

    // Two-tier fast path for single-line text: draws the first frame of a new
    // string via the renderer's shared TTF_TextEngine glyph atlas (no surface
    // or texture allocation), and promotes to a baked SDL_Texture on a second
    // consecutive frame with the same text (fast single-blit steady state).
    // Falls back to update() when no textEngine is set or for multi-line text.
    void prepare(RenderContext& ctx, std::string_view newText, SDL_Color newColor, TTF_Font* newFont = nullptr);
    bool ready() const { return texture != nullptr || atlasReady_; }
    void draw(RenderContext& ctx, int x, int y) const;

    SDL_Texture* texture = nullptr;
    int width            = 0;
    int height           = 0;

private:
    void bake(RenderContext& ctx);

    std::string text;
    SDL_Color color        = {0, 0, 0, 0};
    detail::FontKey font;
    SDL_Renderer* renderer = nullptr;
    SDL_PropertiesID rendererProps = 0; // Unique to the renderer, unlike its address; gone with it
    bool atlasReady_       = false;
};

} // namespace velo
