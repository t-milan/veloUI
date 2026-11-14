# High DPI

Sizes in markup, themes and widget properties are logical pixels, as are the
sizes in these docs. Each window has a scale, `Window::scale()`: the scale of
its monitor (the "Scale" setting in Windows' display settings, 1.5 for 150%).
At 150%, a `width="100"` button is 150 pixels wide, text uses a 24 px font
instead of 16 px, and a 1 px border is 2 px. Text is rendered at its scaled
size, never stretched, and rounded corners, check marks and caption glyphs
are drawn for the new size, so the UI stays sharp. At 100% nothing changes:
VeloUI draws exactly what it drew before it scaled.

When a window moves to a monitor with another scale, or the user changes the
setting, it lays out at the new scale and resizes to keep its logical size
(unless it is maximized). SDL counts a window as being on the other monitor
once most of it (80%) is there; while the window is being dragged, it switches
when the drag ends. Dialogs open at their parent's scale.

`Window::onScaleChanged` runs then, once the window has laid out for the
new scale (not when it opens). An app that draws bitmaps it made at a size
in window pixels, such as 16 px icons fetched from the system at 24 px for
150%, fetches them again there; until then VeloUI scales them to fit, a
little blurry. A list view asks for its icons again at the new size itself
(see [Icons at the size drawn](list-view.md#icons-at-the-size-drawn)).

Positions are window pixels: `bounds`, mouse coordinates in SDL events,
`ScrollViewer::offset()` and SDL window sizes. A custom widget converts its
logical sizes with `px()`, which uses the scale its last `measure()` got;
`velo::scaled(size, scale)` does the same anywhere.

`Application::setScaleFactor()` multiplies every window's scale, e.g. for a
zoom setting; the `VELO_SCALE` environment variable sets it at startup. With
`VELO_SCALE=2` a 100% monitor previews the UI at 200%:

```
VELO_SCALE=1.5 build/bin/layout_demo
```

`SDL_WINDOWS_DPI_AWARENESS=unaware` in the environment opts out: VeloUI then
draws at 100% and Windows stretches the window as a bitmap, blurry but at the
right size.

## Limitations

- High DPI has only been tested on Windows.
