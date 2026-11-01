# Text styles

```xml
<StackPanel spacing="4">
    <Label text="Settings" style="title" />
    <Label text="Display and sound" style="subtitle" />
    <Label text="Brightness" style="bodystrong" />
    <Label text="Adjust the brightness of the built-in display" />
    <Label text="Changes apply at once" style="caption" color="secondary" />
</StackPanel>
```

A `Label`'s `style` sets its font size and weight from a type ramp after
Windows 11's. Sizes are logical pixels, so they scale with the window (see
[High DPI](high-dpi.md)):

| `style`         | Size  | Weight   | Segoe UI Variable variant |
| --------------- | ----- | -------- | ------------------------- |
| `caption`       | 13 px | regular  | Regular Small             |
| `captionstrong` | 13 px | semibold | Semibold Small            |
| `body`          | 16 px | regular  | the font itself (default) |
| `bodystrong`    | 16 px | semibold | Semibold Text             |
| `subtitle`      | 20 px | semibold | Semibold Text             |
| `title`         | 28 px | semibold | Semibold Display          |

Body text is the 16 px font every other widget uses. Windows 11's own ramp
has 14 px body text; VeloUI keeps its 16 px and the larger sizes of the
ramp, with a caption at the 13 px of the title bar and menus, and a semibold
caption for headings among caption text (a compact tree view's bold items). From code,
`label->setTextStyle(velo::TextStyle::Title)` lays the window out again.

## Where the weights come from

The fonts are real weights, not the regular font thickened, wherever the
font has them:

- **A variable font**, such as Segoe UI Variable, the default on Windows 11:
  each style uses the font's own variant (named instance) for its weight and
  optical size. Segoe UI Variable has Small, Text and Display designs of each
  weight: Small is more open for small text, Display tighter for large text.
  A font without optical sizes uses the variant with just the weight
  ("Semibold").
- **Segoe UI**, the default on Windows 10: the semibold styles open its
  semibold file, `seguisb.ttf`, from the same folder.
- **Any other font**: the semibold styles use SDL_ttf's bold, which thickens
  the regular glyphs. Caption is the font itself at 13 px.

A style whose font can't be opened uses the body font.

## Fonts and their cost

The Application opens a style's font the first time a window lays out a
label with it, and keeps it for every window at that scale until it ends:
each style in use costs one font per scale. The first label with a style
also lists the font's variants, once per application.

With Segoe UI Variable, a new font takes about 14 ms the first time it
measures text (FreeType sets up the variable font), and listing the variants
about 12 ms. The first window that uses all five styles beyond body opens
about 85 ms later than with body text only; later windows pay nothing. Static
fonts such as Segoe UI take under a millisecond each. Windows that use only
body text open no extra fonts.

## Custom widgets

`LayoutContext::fontFor()` and `RenderContext::fontFor()` return the font
for a style at the window's scale, falling back to the body font. Pass it to
`TextMeasureCache::measure()` and `CachedText::update()`, which re-measure
and re-render when the font changes, e.g. on a monitor with another scale:

```cpp
SDL_Point measureContent(const velo::LayoutContext& ctx, SDL_Point /*available*/) override {
    return measured_.measure(ctx, text_, ctx.fontFor(velo::TextStyle::Subtitle));
}

void render(velo::RenderContext& ctx) override {
    cache_.update(ctx, text_, ctx.theme.textPrimary, ctx.fontFor(velo::TextStyle::Subtitle));
    // ...draw cache_.texture
}
```

`fontFor(style, true)` returns the style's italic, opened on first use like
the others: the family's italic file where VeloUI knows one (Segoe UI's
`segoeuii.ttf`, `seguisbi.ttf` and `segoeuiz.ttf`, also for Segoe UI
Variable, which has no italics), an italic variant of a variable font, or
else the upright font slanted by SDL_ttf. Tree view items use it for
`italic="true"`.

`velo::ellipsize(font, text, width)` cuts a text short to fit a width,
ending in "…", for a widget that would otherwise clip it.

## Limitations

- Only `Label` has a `style`; buttons, check boxes and other widgets use body
  text.
- No sizes or weights outside the ramp. Italic is for custom widgets and
  tree view items only (see below).
- One font family, the one given to the Application.
