# Layout

Layout runs in two passes over the widget tree. First every widget measures
its desired size (labels measure their text; panels add up their children),
given the space its parent has for it: the width of a vertical `StackPanel`,
of a `Grid` column, of a `ScrollViewer`'s viewport. Only text that wraps
uses it (see [Wrapping](#wrapping)). Then each parent gives every child a
slot, and the child places itself in that slot by its alignment:

- `stretch` fills the slot, unless the widget has an explicit size on that
  axis, in which case it sits at the start (left/top). That's why a `Button`
  with its default 150x38 size stays left-aligned in a vertical stack.
- `left`/`top`, `center`, `right`/`bottom` use the desired size and position
  it in the slot. A widget never grows beyond its slot.

**StackPanel** gives each child its desired size along the stacking direction
and the full content size across it. In a vertical stack, `halign` positions
children horizontally; in a horizontal stack, `valign` positions them
vertically.

**Grid** sizes each row and column from a comma-separated list:

| Track  | Size                                                              |
| ------ | ----------------------------------------------------------------- |
| `auto` | Fits the largest child placed only in that track                  |
| `120`  | Fixed, in pixels                                                  |
| `*`    | Shares the space left after fixed and auto tracks; `2*` gets twice the share of `*` |

A child spanning several tracks that doesn't fit grows the last `auto` track
it covers. Cells outside the grid are clamped to the last row/column.

A child in a `*` track is measured at that track's share, so what it gets
depends on the other tracks. As in WPF, the columns are shared out first,
then the children in `auto` and fixed rows are measured at those widths,
even in a `*` column, and only then are the rows shared out. With
`rows="*,auto"` and no columns, for example, the page in the `*` row is
measured at the height the bottom bar leaves.

Centering a row of buttons under a centered heading:

```xml
<Window title="Example" width="400" height="200">
    <Grid rows="auto,*,auto" padding="24" spacing="16">
        <Label text="Are you sure?" halign="center" />
        <StackPanel row="2" orientation="horizontal" padding="0" spacing="12" halign="center">
            <Button text="Yes" width="100" />
            <Button text="No" width="100" />
        </StackPanel>
    </Grid>
</Window>
```

Layout uses the font for text sizes, so it first runs when the window is
created. Setters that can change a widget's size or place (a new text, combo
box items, a tab header, `setWidth()`, `setMargin()`, `setHAlign()`, a
panel's `setPadding()`) re-run it before the next repaint. Repaints caused
by input (hover, press) and setters that can't change sizes (a check mark, a
scroll offset) skip layout, and so do setters given the value a widget
already has. `Window::updateLayout()` runs a pending layout at once, when code
needs the new bounds or a scroll viewer's new extent before the next repaint
(see [Scrolling](scrolling.md)).

Callbacks that report a change made during layout, such as
`ScrollViewer::onScrolled` for an offset that layout clamped, run once the
layout is done (`Widget::notify()`), so they can change widgets: the window
then lays out again before it repaints. `addChild()` and `removeChild()`
change the tree; removing a widget makes its window let go of it first (the
focus, a tooltip or context menu, its ids).

## Margins

A `margin` is space around a widget, kept free inside the slot its parent
gives it, as in WPF. Its desired size includes the margin, so panels and
`auto` grid tracks make room for it; `width`, `height` and the alignment
apply to the widget within it. Where a panel's `padding` and `spacing` are
the same for every child, a margin sets one child apart:

```xml
<StackPanel spacing="8">
    <Label text="Name" />
    <TextBox id="txtName" margin="0,0,0,8" />   <!-- More room below this one -->
    <CheckBox text="Remember me" margin="16,0" />
</StackPanel>
```

`margin="8"` is 8 px on every side, `margin="16,0"` is 16 px left and right,
and `margin="0,0,0,8"` gives left, top, right and bottom. From code, call
`setMargin()` with a `velo::Thickness`: `widget->setMargin({16, 0, 16, 0})`.

## Wrapping

A `Label` with `wrap="true"` breaks its text into lines that fit the width
its parent can give it, and grows taller to fit them:

```xml
<Window title="About" width="360" height="auto">
    <StackPanel padding="16" spacing="8">
        <Label text="About VeloUI" style="subtitle" />
        <Label wrap="true" text="A small retained-mode GUI library for C++17 on top of SDL3, built to feel instant while staying light enough for old hardware." />
    </StackPanel>
</Window>
```

Lines break between words, and the spaces at a break are dropped; a word
too long for a line of its own is broken between characters. Each `\n` in
the text starts a new line, wrapped or not; in markup, which takes values
as written, that is a line break inside the quotes. A wrapped label is as
wide as its longest line, so `halign` places the block of lines; the lines
themselves are left-aligned.

What a label wraps to is the space left inside its parent's padding and its
own margin, and no more than its own `width`:

| Parent | Width the label gets |
| ------ | -------------------- |
| Vertical `StackPanel` | The panel's, less its padding |
| Horizontal `StackPanel` | No limit: the text stays on one line |
| `Grid`, fixed column | The column's |
| `Grid`, `*` column | Its share of what the fixed and `auto` columns leave |
| `Grid`, `auto` column | No limit, as an `auto` column fits its content |
| `ScrollViewer` | The viewport's, beside the vertical bar if there is one; no limit with `hscroll` other than `disabled` |
| `TabControl` | The page's, beside the strip |
| `Window` | The window's; with `width` set and `height="auto"`, the window is as tall as the wrapped text needs |

A window whose width is `auto` sizes to its content, which then has no
limit: give it a `width` for text to wrap to.

Wrapping re-runs with the window's layout, so resizing the window wraps the
text again. Lines are measured once per width; while the window grows and
the lines still fit, nothing is measured again.

Custom widgets get the space in `measureContent(ctx, available)`, where
either length may be `velo::kUnbounded`. A container passes each child what
it may have with `child->measure(ctx, space)`, taking off its own padding
with `velo::shrink()`. For text of its own, `velo::WrappedText` breaks it
into lines and `CachedText` draws them.

## Limitations

- Only `Label` wraps; check boxes, radio buttons and buttons keep their text
  on one line, and so do message boxes.
- Wrapped lines are left-aligned (no centered or right-aligned lines), and
  break only at spaces, not after hyphens.
- `padding` is the same on every side (use a child's `margin` otherwise).
