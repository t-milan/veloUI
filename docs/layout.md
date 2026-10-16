# Layout

Layout runs in two passes over the widget tree. First every widget measures
its desired size (labels measure their text; panels add up their children).
Then each parent gives every child a slot, and the child places itself in
that slot by its alignment:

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
already has.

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

## Limitations

- No text wrapping yet.
- `padding` is the same on every side (use a child's `margin` otherwise).
