# Scrolling

A `ScrollViewer` shows its content through a viewport and scrolls it:

```xml
<Window title="Settings" width="360" height="300">
    <ScrollViewer>
        <StackPanel>
            <CheckBox text="Option 1" />
            ...
            <CheckBox text="Option 40" />
        </StackPanel>
    </ScrollViewer>
</Window>
```

It wants its content's size, so it only scrolls where its parent gives it
less, as in WPF: as the window's content, in a `*` grid row, or with a
`height`. In a vertical `StackPanel` it would be as tall as its content and
never scroll.

`vscroll` and `hscroll` choose, for each direction, whether it scrolls and
shows a bar. By default it scrolls vertically and not sideways, so the content
is as wide as the viewport and stretches like in any other container.

| Value      | Behavior                                                       |
| ---------- | -------------------------------------------------------------- |
| `auto`     | A bar while the content doesn't fit (the default for `vscroll`) |
| `visible`  | Always a bar, without a thumb while the content fits           |
| `hidden`   | Scrolls with the wheel and keys, without a bar                 |
| `disabled` | Doesn't scroll: the content gets the viewport's size (the default for `hscroll`) |

Scroll bars are 12 px wide and take room from the viewport. Like Windows
11's, they show a thin thumb that thickens over a shaded track while the
pointer is over the bar. Drag the thumb, or press the track to move a page
towards the pointer.

- **Wheel**: 48 px per notch (see [Step](#step)), gliding there if turned on (see
  [Smooth scrolling](#smooth-scrolling)), and smooth scrolling from touchpads.
  Shift+wheel scrolls sideways. The direction is the system's, natural
  scrolling included. The wheel scrolls the innermost scroll viewer
  under the pointer that can still move that way, so a list inside a
  scrolling page scrolls first and the page takes over at its end. A widget
  drawn over a scroll viewer, such as a search bar in the same grid cell,
  keeps the wheel from it (see
  [Overlapping widgets](layout.md#overlapping-widgets)).
- **Ctrl+wheel** zooms a scroll viewer that has `onZoom` instead of
  scrolling it (see below); the innermost one under the pointer with
  `onZoom` gets it. Without one, Ctrl+wheel scrolls like the wheel.
- **Keys**: Up/Down and Left/Right scroll a step (48 px), PgUp/PgDn a page
  (less a step, so a little stays in view), Home/End to the top and bottom. They go to
  the scroll viewers around the focused widget, innermost first, once the
  widget, menu shortcuts, Tab and the default and cancel buttons have passed
  on them, and before `Window::onKeyDown`. A focused text box keeps
  Left/Right and Home/End; a combo box keeps the arrows. With nothing
  focused, the window's first scroll viewer gets them. A focused scroll
  viewer gets them first. `ScrollViewer::scrollByKey()` is virtual: override
  it to scroll by other steps, such as a page of a document, or return false
  to leave a key alone. Menu shortcuts have already had the key by then, so
  an override doesn't need to skip Ctrl.
- **Focus**: moving the focus with the keyboard (Tab, arrows between radio
  buttons) or `Window::setFocus()` scrolls the focused widget into view, in
  every scroll viewer around it (for a tree view, its selected row). A widget
  larger than the view goes to its top-left, unless it already fills the
  view, such as a document's pages scrolled to the middle: then nothing
  moves. `velo::scrollIntoView(widget, rect)` does the same for any rect, as a
  tree view does for its selected row. Clicking a partly hidden widget focuses it
  without scrolling, so the click lands where it was aimed.
- Content scrolled out of view takes no clicks and isn't hovered; content
  that a press started on keeps the mouse until the release, so dragging a
  text box selection past the edge works.

```cpp
auto* list = window.getById<velo::ScrollViewer>("list");
list->scrollTo(0, INT_MAX);                       // To the bottom; clamped to the content
list->bringIntoView(window.getById<velo::Widget>("txtNotes")->bounds);
SDL_Point at = list->offset(), most = list->maxOffset();
```

`onScrolled` runs whenever `offset()` changes, however it changed: the
wheel, the bars, keys, `scrollTo()`, `bringIntoView()`, the focus moving into
view, and a layout that clamps the offset (the content shrank or the
viewport grew) or rescales it at another scale. It can change widgets, such
as a "Page 3 / 12" label, or free what is far out of view. A change made
outside layout reports at once; one made during layout reports once the
layout is done, so the callback sees the new layout and its own changes get
laid out before the window repaints (see `Widget::notify()`).

`onZoom(notches, at)` receives Ctrl+wheel: `notches` is positive for zooming
in (the wheel turned away from you), fractional from touchpads, and `at` is
the pointer in window coordinates, to zoom around it.

Zooming changes the content's size, but a scroll viewer clamps to the extent
of the last layout, which runs before the next repaint. To scroll past the old
end right away, e.g. to keep your place after zooming in near the end, or to
go to a page by its new bounds, lay out first with `Window::updateLayout()`:

```cpp
viewer->onScrolled = [&] { pageLabel->setText("Page " + std::to_string(pageAt(viewer->offset().y))); };
viewer->onZoom = [&](float notches, SDL_Point at) {
    const float before = zoom;
    zoom = std::clamp(zoom * std::pow(1.1f, notches), 0.25f, 8.0f);
    const SDL_Rect& view = viewer->viewport();
    const float y = viewer->offset().y + (at.y - view.y);  // Content under the pointer
    resizePages(zoom);
    window.updateLayout();                                  // The new extent and page bounds
    viewer->scrollTo(viewer->offset().x, static_cast<int>(y * zoom / before) - (at.y - view.y));
};
```

Scrolling only moves the content, without measuring it again, and repaints
skip widgets that are scrolled out of view. Widgets draw in window
coordinates and a scroll viewer clips them to its viewport; a custom widget
that clips its own drawing must use `velo::ClipScope`, which narrows the clip
already set, rather than `SDL_SetRenderClipRect`, which would replace it.
A custom container that clips its children overrides `childClip()`, so
clicks outside it don't reach them.

## Step

A wheel notch or an arrow key scrolls 48 logical pixels, about two lines of
text. `scrollstep` sets it for a scroll viewer, from 1 to 1000; content with
taller rows, such as a gallery of thumbnails, may want a larger one:

```xml
<ScrollViewer scrollstep="120">
```

```cpp
viewer->setScrollStep(120);
int step = viewer->scrollStep();
```

Touchpads count in fractions of a notch, so they speed up by the same
factor. PgUp/PgDn keep a step of what was in view: they scroll a page less
the step, but at least half a page. The step scales with the window, like
other sizes; a change applies from the next notch or key.

## Smooth scrolling

Scroll viewers jump by default. Turn on smooth scrolling for those that
should glide:

```xml
<ScrollViewer smoothscroll="true">                          <!-- About 120 ms a notch -->
<ScrollViewer smoothscroll="true" smoothscrolltime="250">   <!-- Softer -->
```

```cpp
viewer->setSmoothScrolling(true);
viewer->setSmoothScrollTime(80);  // Snappier
```

Then wheel notches, the scroll keys, presses on the track and the focus
moving into view glide to their place rather than jump: the first frame
shows at once, and the rest follow at the display's refresh rate, slowing
down as they arrive. Notches and key repeats that come in while it glides
add up, from where it is going, so spinning the wheel or holding a key
keeps it moving. Touchpads and free-spinning wheels already scroll
smoothly, so they follow at once, as does dragging the thumb, which also
stops a glide.

`smoothscrolltime` is about how long a wheel notch takes, in milliseconds:
120 by default, 20 to 1000. Longer distances take somewhat longer, a page
about 1.7 times as long, since every glide slows down as it arrives. A
shorter time feels snappier, a longer one softer.

From code, `Scroll::Smooth` glides on a scroll viewer with smooth scrolling
on, and jumps on one without:

```cpp
viewer->scrollTo(0, INT_MAX, ScrollViewer::Scroll::Smooth);  // Glide to the bottom
viewer->scrollBy(0, 200, ScrollViewer::Scroll::Smooth);      // From where it is going
viewer->bringIntoView(rect, ScrollViewer::Scroll::Smooth);   // Shown where the glide ends
velo::scrollIntoView(widget, rect, ScrollViewer::Scroll::Smooth);
SDL_Point now = viewer->offset(), heading = viewer->targetOffset();
```

- `scrollTo()`, `scrollBy()`, `bringIntoView()` and `scrollIntoView()` jump
  unless asked to glide, as before; a jump stops a glide. A glide from code
  returns true if it now goes somewhere else.
- `offset()` is where the content is now, `targetOffset()` where it is
  going (`offset()` while it is still). `onScrolled` runs at every frame of
  a glide, so content that lays out only what is in view keeps up; the
  window hovers whatever comes under the pointer as the content moves.
- The wheel goes to an inner scroll viewer while it can still move from
  where it is *going*, so a notch past its end goes to the outer one at once,
  even while the inner one is still on its way.
- Glides need the application's animations: by default they follow the
  system's setting (on Windows, Settings > Accessibility > Visual effects >
  Animation effects), so people who turn animations off get jumps.
  `Application::setAnimations(true or false)` overrides it,
  `setAnimations(std::nullopt)` follows the system again, and
  `animations()` tells whether they run.
- Turning smooth scrolling off during a glide jumps to where it was going.

A frame of a glide moves the content and repaints the window. With the
default software renderer that's a few milliseconds even for a large window
(see [Benchmarks](benchmarks.md#smooth-scrolling)), well within a 60 Hz
frame. On slow machines with large or maximized windows, or on high refresh
rate displays, `renderer="hardware"` keeps glides at the full frame rate.

Custom widgets can animate the same way: `Widget::startTicking()` asks the
window to call the widget's `tick()` whenever its `nextTick()` is due,
whether or not it has the focus, until `nextTick()` returns 0.

## A bar of the app's own

Content that only lays out what is in view, such as a log of a million lines
showing the thirty on screen, can't be scrolled by its offset: there is
nothing below to scroll to. `setVerticalBarRange()` makes the vertical bar
show a range of the app's choosing instead, in its own units: a `range` that
long, of which the thumb covers `position` to `position + page`.

```cpp
using velo::ScrollViewer;
auto show = [&](double first) {
    top = static_cast<size_t>(first);  // Whole lines
    rows->showFrom(top);               // The app's widget: the lines in view
    viewer->setVerticalBarRange(ScrollViewer::BarRange{double(top), double(lineCount), double(rows->linesInView())});
};
viewer->onVerticalBarMoved = show;     // Dragging the thumb or pressing the track
show(0);
```

- Under `auto`, the bar shows while `page` is less than `range`, whatever
  the content's size; `visible` always shows it, without a thumb while the
  range fits, and `hidden` and `disabled` never do.
- `onVerticalBarMoved(position)` reports where the user moved the bar,
  clamped to 0 to `range - page`: where the dragged thumb now is, or a
  `page` up or down for a press on the track. The bar doesn't move by
  itself: it shows the new position once the app sets it, so an app that
  snaps to whole lines shows the thumb where the lines are. A drag reports
  each new place once, whether or not the app followed it.
- Only the bar changes: `offset()`, `onScrolled`, the wheel and the keys
  still scroll the content, if it is taller than the viewport. To move the
  range with the keys, override `scrollByKey()`; for the wheel, a subclass
  can take `SDL_EVENT_MOUSE_WHEEL` in `handleEvent()`.
- `setVerticalBarRange(std::nullopt)` gives the bar back to the content's
  offset. Setting a new position only repaints; a range that starts or stops
  fitting lays out again, as the bar comes or goes.

## Limitations

- Scroll bars have no arrow buttons; holding a press on the track pages
  once, not repeatedly.
- Dragging a selection or a pressed button past the edge doesn't scroll.
- A scroll viewer doesn't take focus itself.
- The content is measured whole, so very long lists cost layout time for
  every item (repaints only draw what is in view). For rows of text, a
  [`ListView`](list-view.md) scrolls any number of them by itself; other
  content that lays out only what is in view can drive the bar with
  [a range of its own](#a-bar-of-the-apps-own).
- Only the vertical bar can show a range of the app's own, and the wheel and
  keys don't move it without a subclass.
