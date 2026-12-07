# Custom widgets

Every widget is a subclass of `velo::Widget`, and an app's own widgets work
like the built-in ones. They take the common markup attributes (`margin`,
`halign`, `row`...), can be disabled and hidden, and show tooltips and
context menus, all without code of their own. This guide builds a small
one from start to finish. Read [Concepts](concepts.md) first.

## A rating widget

A row of dots, the first few filled, which the user sets with a click or
the arrow keys:

![The rating widget, at rest, focused and hovered, and disabled](images/rating.png)

```cpp
#pragma once

#include <velo/Widget.h>

#include <algorithm>
#include <functional>

// A rating from 0 to maximum(): a row of dots, the first value() of them filled.
// Click a dot, or use Left, Right, Home and End while it has the focus.
class Rating : public velo::Widget {
public:
    std::function<void()> onChanged; // The user changed the value

    // As wide as its dots, left-aligned unless the markup says otherwise
    // (halign="stretch"), as a check box is
    Rating() { setHAlign(velo::Align::Start); }

    int value() const { return value_; }
    int maximum() const { return maximum_; }

    // Only a repaint: the size stays the same. No onChanged, as for the
    // built-in widgets' setters.
    void setValue(int value) { setField(value_, std::clamp(value, 0, maximum_), false); }

    // More dots make the widget wider, so its window lays out again
    void setMaximum(int maximum) {
        setField(maximum_, std::max(maximum, 1));
        setValue(value_);
    }

    bool acceptsFocus() const override { return true; }

    bool handleEvent(const SDL_Event& e) override {
        switch (e.type) {
        case SDL_EVENT_MOUSE_MOTION: {
            const int dot = dotAt(velo::toPixel(e.motion.x), velo::toPixel(e.motion.y));
            if (dot == hovered_) return false;
            hovered_ = dot;
            return true; // Repaint
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            const int dot = dotAt(velo::toPixel(e.button.x), velo::toPixel(e.button.y));
            if (e.button.button != SDL_BUTTON_LEFT || dot < 0) return false;
            userValue(dot + 1);
            return true;
        }
        default:
            return false;
        }
    }

    bool handleKey(const SDL_KeyboardEvent& key) override {
        if (!key.down || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) return false;
        switch (key.key) {
        case SDLK_LEFT:  userValue(value_ - 1); return true;
        case SDLK_RIGHT: userValue(value_ + 1); return true;
        case SDLK_HOME:  userValue(0); return true;
        case SDLK_END:   userValue(maximum_); return true;
        default:         return false;
        }
    }

    void render(velo::RenderContext& ctx) override {
        const velo::Theme& theme = ctx.theme;
        const bool enabled       = isEnabled();
        const int shown          = enabled && hovered_ >= 0 ? hovered_ + 1 : value_; // Hovering previews
        for (int i = 0; i < maximum_; ++i) {
            const SDL_Rect dot = dotRect(i);
            if (i < shown) {
                const SDL_Color fill = !enabled ? theme.accentDisabled : hovered_ >= 0 ? theme.accentHover
                                                                                       : theme.accentNormal;
                velo::fillRoundedRect(ctx.renderer, dot, dot.w / 2, fill);
            } else {
                velo::fillRoundedRectWithBorder(ctx.renderer, dot, dot.w / 2,
                                                enabled ? theme.toggleBg : theme.controlDisabled,
                                                enabled ? theme.toggleBorder : theme.borderDisabled, px(1));
            }
        }
        if (isFocused() && ctx.focusVisible) {
            velo::strokeRoundedRect(ctx.renderer, bounds, px(4), theme.focusRing, px(1));
        }
    }

protected:
    SDL_Point measureContent(const velo::LayoutContext&, SDL_Point) override {
        return {px(kInset * 2 + kPitch * maximum_ - kGap), px(kInset * 2 + kDot)};
    }

private:
    // In logical pixels, turned into window pixels with px()
    static constexpr int kDot   = 16;
    static constexpr int kGap   = 6;
    static constexpr int kPitch = kDot + kGap;
    static constexpr int kInset = 3; // Room for the focus ring

    SDL_Rect dotRect(int i) const {
        const int size = px(kDot);
        return {bounds.x + px(kInset + kPitch * i), bounds.y + (bounds.h - size) / 2, size, size};
    }

    // The dot at x, y (window pixels, as bounds), or -1
    int dotAt(int x, int y) const {
        for (int i = 0; i < maximum_; ++i) {
            if (velo::contains(dotRect(i), x, y)) return i;
        }
        return -1;
    }

    void userValue(int value) {
        value = std::clamp(value, 0, maximum_);
        if (value == value_) return;
        value_ = value;
        invalidate(false); // Repaint only
        if (onChanged) onChanged();
    }

    int value_   = 0;
    int maximum_ = 5;
    int hovered_ = -1; // The dot under the pointer, or -1
};
```

The rest of this guide goes through it part by part.

## Size: `measureContent()`

Layout asks every widget for the size it wants (see [Layout](layout.md)).
A widget answers in `measureContent(ctx, available)`, in window pixels:

- `px()` turns logical pixels into window pixels at the window's scale, so
  the widget is 1.5 times as large on a display at 150% and stays sharp.
  Keep sizes in logical pixels as constants, and `px()` them where they're
  used, in measuring, drawing and hit testing alike.
- `available` is the space the parent can give. Most widgets ignore it;
  text that wraps fits its width. Either length may be `velo::kUnbounded`.
- An explicit `width` or `height` in markup or from `setWidth()` wins over
  what `measureContent()` returns, and `minwidth` and `minheight` bound it.
  The margin is added outside.
- A widget fills the slot its parent gives it unless its alignment says
  otherwise. A small control sets its default alignment in its constructor,
  as `Rating` does with `setHAlign(velo::Align::Start)`, so the focus ring
  doesn't stretch across the window. Markup can still override it.

The final rectangle, in window pixels, is `bounds`, set before `render()`.

## Drawing: `render()`

`render(ctx)` draws inside `bounds` with `ctx.renderer`, an SDL renderer:

- Take colors from `ctx.theme` as you draw, never once in the constructor:
  the theme changes when the user switches Windows between light and dark.
  [Themes](themes.md) lists the colors and what each is for.
- `isEnabled()` is false for a widget that is disabled itself or inside a
  disabled one: draw with the theme's disabled colors then.
- Draw the focus ring only when `isFocused() && ctx.focusVisible`: as on
  Windows, it shows once the keyboard moved the focus, not after a click.
- `velo::fillRect()`, `drawRect()` and `drawLine()` take whole pixels.
  `fillRoundedRect()`, `fillRoundedRectWithBorder()` and
  `strokeRoundedRect()` draw antialiased corners, and `drawGlyph()` the
  check mark, chevrons and cross the built-in widgets use. `ClipScope`
  narrows drawing to a rectangle within the clip a scroll viewer set.
- For text, a `velo::TextMeasureCache` measures it in `measureContent()`
  and a `velo::CachedText` renders it to a texture once and draws that
  until the text, color or font change. `ctx.fontFor(style)` gives the font
  of a [text style](text-styles.md#custom-widgets); `WrappedText` breaks
  text into lines (see [Wrapping](layout.md#wrapping)).
- A texture the widget makes itself belongs to the renderer that made it.
  A window replaces its renderer if the GPU device is reset or lost (see
  [Markup](markup.md), `renderer`): keep `SDL_GetRendererProperties()` of
  the renderer with the texture, and make the texture again when
  `ctx.renderer`'s differs. `CachedText` does this for you.

## The mouse: `handleEvent()`

`handleEvent(e)` gets the window's mouse events as SDL events: motion,
buttons and the wheel. It returns true if the widget's look changed, and
the window repaints.

- Positions are window pixels, as floats: `velo::toPixel()` turns one into
  the pixel it falls in, to compare with `bounds` (`velo::contains()`).
- A widget gets mouse events from anywhere in its window, not only inside
  its bounds, so it can follow a drag that leaves it. Check where the
  pointer is before acting on a press.
- Hover state clears by itself: when the pointer leaves the window, the
  widget gets a move far outside its bounds. When it is disabled or hidden,
  it also gets a release for a press in progress.
- A disabled or hidden widget gets no mouse events. Where widgets overlap,
  only the one on top sees the pointer; to the ones under it, the pointer
  is far away.
- A click on a widget whose `acceptsFocus()` is true focuses it before
  `handleEvent()` runs.

## The keyboard: `acceptsFocus()` and `handleKey()`

A widget that returns true from `acceptsFocus()` is focused by a click and
by Tab, and gets key presses through `handleKey()` before anything else in
the window. `handleKey()` returns true if it used the key; the window then
repaints and passes the key to nobody else. Unused keys go on to the menu
bar, Tab, the default and cancel buttons and scrolling.

Leave keys with Ctrl, Alt or the Windows key held alone, as `Rating` does,
unless they mean something to the widget: menu shortcuts and access keys
need them.

[Keyboard focus](keyboard-focus.md) covers the rest: text
input, timers such as a blinking caret, popups like a combo box's list,
and moving the focus from `handleKey()`.

## Setters and callbacks

A setter tells the window what changed with `invalidate(layout)`:
`invalidate(true)` lays the window out again and repaints, for a change
that can affect the widget's size; `invalidate(false)` only repaints.
`setField(field, value, layout)` sets a member and invalidates only if the
value changed:

```cpp
void setValue(int value) { setField(value_, std::clamp(value, 0, maximum_), false); }
```

Callbacks are `std::function` members. Like the built-in widgets, call
them for what the user did, not from setters, so that code which sets a
value in response to a callback doesn't call itself again.

A callback raised during layout, such as a widget reporting a size it was
given, goes through `notify(callback)`: it runs once the layout is done,
and may change widgets. One raised while the window moves the focus
(`focusChanged()`, `focusLeft()`) goes through `notifyLater()`.

## In markup

Register the widget as an element once, before loading markup that uses
it. List its own attributes and read them from `velo::ElementAttributes`,
which checks them as built-in attributes are checked; `invalid()` reports a
check of your own:

```cpp
velo::UIFactory::registerElement("Rating", {"value", "maximum"},
    [](const velo::ElementAttributes& attrs) {
        const int maximum = attrs.number("maximum", 5, 1, 10);
        const int value   = attrs.number("value", 0, 0);
        if (value > maximum) attrs.invalid("value", "a number from 0 to maximum");
        auto rating = std::make_unique<Rating>();
        rating->setMaximum(maximum);
        rating->setValue(value);
        return rating;
    },
    velo::ElementContent::None); // No child elements, only a ContextMenu
```

```xml
<StackPanel>
    <Rating id="stars" value="3" tooltip="How good was it?" />
    <Label id="said" text="3 of 5" />
</StackPanel>
```

```cpp
auto* stars = window.getById<Rating>("stars");
auto* said  = window.getById<velo::Label>("said");
stars->onChanged = [stars, said] {
    said->setText(std::to_string(stars->value()) + " of " + std::to_string(stars->maximum()));
};
```

`<Rating value="7" />` is then a markup error like any other:
`line 1, column 9: invalid value="7" on <Rating>: expected a number from 0 to maximum`.
See [Custom elements](markup.md#custom-elements) for the details.

## Containers

A widget that holds other widgets adds them with `addChild()`, measures
them in `measureContent()` with `child->measure(ctx, space)` and places
them in `layout(rect)` with `child->arrange(slot)`. A container registered
as an element gets its child elements as children. See
[Custom containers](layout.md#custom-containers).

## More

Widgets can also take part in everything else the built-in ones do. Each
is described with the feature:

| To | Override or call | See |
| -- | ---------------- | --- |
| Animate | `startTicking()`, `nextTick()`, `tick()` | [Scrolling](scrolling.md) |
| Show tooltips for parts of the widget | `setPartToolTips()`, `toolTipAt()` | [Tooltips](tooltips.md) |
| Open context menus for parts of it | `contextTargetAt()`, `contextAnchor()`, `partContextMenu()`, `partMenuAt()` | [Context menus](context-menus.md) |
| Drop down a menu | `dropdownMenu()`, `Window::showDropdownMenu()` | [Icon buttons](toolbars.md#dropdown-menus) |
| Take drops | `acceptsDrops()`, `dragOver()`, `drop()` | [Drag and drop](drag-and-drop.md) |
| Show a popup | `popup()`, `renderPopup()` | [Keyboard focus](keyboard-focus.md) |

## Testing

A widget can be tested without showing anything. Run SDL's offscreen video
driver (`SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy")` before creating the
`Application`), push SDL events at the window, and call
`Application::processEvents()` to handle them. `SDL_RenderReadPixels()` on
the window's renderer reads back what it drew. VeloUI's own tests work this
way; `tests/support/sdl_events.h` has helpers to copy, such as `click()`,
`mouseMove()` and `tap()` (see [Testing](testing.md)).

## Limitations

- Widgets can't draw outside their window, except through a popup.
- VeloUI has no screen reader support yet, for built-in or custom widgets.
