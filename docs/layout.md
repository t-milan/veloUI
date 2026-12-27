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
it covers. Cells outside the grid are clamped to the last row/column. A row
or column whose widgets are all hidden collapses, whatever its size (see
[Hidden widgets](hidden-widgets.md)).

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

## Overlapping widgets

Children placed in the same grid cell are drawn on top of each other, later
ones over earlier ones. A search bar over a document, for example:

```xml
<Grid>
    <ScrollViewer id="pages">...</ScrollViewer>
    <StackPanel orientation="horizontal" halign="right" valign="top">
        <TextBox id="search" width="200" />
        <Button text="Find" />
    </StackPanel>
</Grid>
```

The mouse follows what is drawn: where widgets overlap, only the one on top
takes a click, the wheel and hovering, a click focuses it, and its tooltip
and context menu show. The widgets under it see the pointer as being far
away. A `StackPanel` or `Grid` draws nothing of its own, so where it has no
child the pointer goes to the widgets under it: in the example, the pages
take clicks and the wheel everywhere but over the search box and the
button, around them too. Other widgets cover their whole bounds, even
disabled ones, which take no input themselves.

A press holds on to the widget it went to until the button is released, as
on Windows: dragging a text selection in the pages carries on under the
search bar, and dragging from the button over the pages doesn't hover or
click anything there.

## Borders

A `Border` draws a background, a border or both behind its content, with
optional rounded corners, and keeps the content inside a padding. A search
bar on a card, for example:

```xml
<Border background="card" borderbrush="card" cornerradius="8" padding="12,8">
    <Grid columns="*,auto" columnspacing="8">
        <TextBox id="search" placeholder="Search documents" />
        <Button column="1" text="Find" width="80" height="32" />
    </Grid>
</Border>
```

`card` is the theme's `cardBg` and `cardBorder`, which follow the theme: an
opaque panel a shade off the window background with a faint outline, like
the cards of Windows 11's Settings. A `#RRGGBB` color stays the same in
every theme, so text on it, which follows the theme, may need a fixed
`color` too. Leaving `background` or `borderbrush` out (or `none`) draws
none.

The border is drawn inside the bounds, `borderthickness` wide, and takes
that much room only while it has a color. A `Border` is as large as its
content plus the padding and the border on each side; stretched, it gives
its content the space inside them. Its children lie on top of each other
there, as in one grid cell: usually it has one, a panel. The content isn't
clipped to the rounded corners, so give it padding to keep it clear of
them.

Without a background, a `Border` is see-through like a `StackPanel` (see
[Overlapping widgets](#overlapping-widgets)); with one, it covers the
widgets under it, also where it has no child.

From code:

```cpp
auto card = std::make_unique<velo::Border>();
card->setBackground(velo::Border::Paint::card());
card->setBorderBrush(SDL_Color{0xC1, 0x9C, 0x00, 255}); // Fixed
card->setCornerRadius(8);
card->setPadding({12, 8, 12, 8});
card->addChild(std::move(content));
```

`backgroundIn(theme)` and `borderBrushIn(theme)` give the colors it draws
with.

## Grid splitters

A `GridSplitter` lets the user resize a column of its grid by dragging, such
as a side pane against the page:

```xml
<Grid columns="240,auto,*">
    <ScrollViewer id="outline" column="0">
        <TreeView id="bookmarks" />
    </ScrollViewer>
    <GridSplitter id="outlineSplitter" column="1" minsize="120" maxsize="480" />
    <ScrollViewer id="pages" column="2" />
</Grid>
```

```cpp
// Every document tab gets the width last dragged to
splitter->onResized = [&](int width) { settings.outlineWidth = width; };
for (velo::Grid* grid : documentGrids) {
    auto columns = grid->columns();
    columns[0]   = velo::GridLength::pixels(settings.outlineWidth);
    grid->setColumns(columns);
}
```

Give the splitter a column of its own, `auto` sized: it is 5 px wide (set a
`width` for more) and draws a 1 px line down its middle in the theme's
`divider` color, which is the edge between the panes. It resizes the
fixed-size column next to it: the one before it if that has a pixel size,
otherwise the one after. `*` columns take up the difference, and the column
never grows past what they have. With neither neighbour a pixel column, the
splitter does nothing.

- **Dragging** resizes the column; the pointer is the left-right resize
  cursor over the splitter and while dragging, and a grip shows in its
  middle. **Esc** while dragging puts the column back.
- **Left/Right** move a focused splitter 10 px. Clicking it focuses it, and
  it is a tab stop; `tabstop="false"` leaves it out of the Tab order.
- `minsize` and `maxsize` (logical pixels; `maxsize="0"`, the default, for no
  limit) keep the column's size in a range.
- `onResized` gets the column's new size in logical pixels after each change
  by the user. The splitter changes the grid's columns
  (`Grid::setColumns()`), so `grid->columns()` has the new size too.

`resizedirection="rows"` makes it resize rows instead: give it a row of its
own, and it resizes the pixel row above or below it, with the up-down cursor
and Up/Down. Hiding a pane with its splitter collapses both their columns
(see [Hidden widgets](hidden-widgets.md)).

### Folding a pane away

With `collapsible="true"`, dragging does that too: the column stops at
`minsize`, and once the pointer is past half of that the pane folds away.
Dragged back before the button is released, it unfolds, and Esc puts
everything back. The splitter hides with the pane as the drag ends, so give
the user a way to bring them back, such as a button:

```xml
<GridSplitter id="outlineSplitter" column="1" minsize="120" collapsible="true" />
```

```cpp
toggle->onClick       = [=] { splitter->setCollapsed(!splitter->isCollapsed()); };
splitter->onCollapsed = [&](bool collapsed) { settings.outlineOpen = !collapsed; };
```

- The pane is every widget in the column being resized and in no other;
  those the app had hidden stay hidden as it unfolds.
- The column keeps its size, so the pane comes back as wide as it was, or
  as it was before the drag that folded it.
- `onCollapsed` is for the user's dragging, not for `setCollapsed()`, which
  also works on a splitter that isn't `collapsible`.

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

### Trimming

A `Label` that doesn't wrap draws a line too long for it past its edge.
`trim="end"` cuts the line short with an ellipsis instead, and `trim="middle"`
takes the cut out of the middle, which keeps the file name of a path readable.
Such a label asks for no more than the width it can get from the table above, so
put it in a `*` column or a vertical `StackPanel`. `getText()` still returns the
whole text; set it as the tooltip too if it matters. Only for single lines.

Custom widgets get the space in `measureContent(ctx, available)`, where
either length may be `velo::kUnbounded`. A container passes each child what
it may have with `child->measure(ctx, space)`, taking off its own padding
with `velo::shrink()`. For text of its own, `velo::WrappedText` breaks it
into lines and `CachedText` draws them.

## Custom containers

A container overrides `layout(rect)`: it sets `bounds = rect` and calls
`child->arrange(slot)` for each child it shows. To build one from markup,
register it as an element (see [Custom elements](markup.md#custom-elements)).

A container that doesn't show some children (one page at a time, or a
toolbar dropping buttons that don't fit) calls `clearBounds(*child)` for each
of those instead of arranging it. That gives the child and everything inside
it empty bounds, so none of it takes the mouse or shows a tooltip. It also
overrides `showsChild()`, so the window keeps the focus and Tab off them, and
`render()`, so it doesn't draw them:

```cpp
void layout(const SDL_Rect& rect) override {
    bounds = rect;
    for (auto& child : children) {
        if (showsChild(*child)) child->arrange(rect);
        else clearBounds(*child);
    }
}
```

Children hidden with `setVisible(false)` need none of this: `arrange()`
gives them empty bounds itself.

A container that draws nothing of its own, like a `StackPanel`, overrides
`seeThrough()` to return true, so the mouse reaches the widgets under it
where it has no child (see [Overlapping widgets](#overlapping-widgets)). One
that overrides `handleEvent()` to pass events on to its children itself
should do so through `Widget::handleEvent()`, which gives them to the child on
top where children overlap (`topChildAt()`).

## Limitations

- Only `Label` wraps; check boxes, radio buttons and buttons keep their text
  on one line, and so do message boxes.
- Wrapped lines are left-aligned (no centered or right-aligned lines), and
  break only at spaces, not after hyphens.
- A `StackPanel`'s or `Grid`'s `padding` is the same on every side (use a
  child's `margin`, or a `Border`, otherwise).
- A `Border`'s border is equally wide on every side. Without an opaque
  background, a border wider than the corner radius is drawn only as wide
  as the radius.
