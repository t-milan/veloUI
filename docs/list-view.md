# List views

```xml
<ListView id="files" compact="true">
    <ListViewColumn header="Name" width="320" minwidth="80" />
    <ListViewColumn header="Date modified" width="150" />
    <ListViewColumn header="Type" width="140" />
    <ListViewColumn header="Size" width="90" align="right" />
    <ContextMenu>
        <MenuItem id="mnuOpen" header="_Open" />
    </ContextMenu>
</ListView>
```

```cpp
auto* files = window.getById<velo::ListView>("files");
files->cellText = [&](size_t row, int column) -> std::string_view { return model.text(row, column); };
files->rowIcon  = [&](size_t row, int pixels) { return model.icon(row, pixels); }; // std::shared_ptr<const velo::Image>
files->rowStyle = [&](size_t row) {
    velo::ListView::RowStyle style;
    style.dimmed = model[row].hidden; // Greyed out
    return style;
};
files->setItemCount(model.size());

files->onItemInvoked   = [&](size_t row) { open(model[row]); };                // Enter, double-click
files->onHeaderClicked = [&](int column) {
    model.sortBy(column);
    files->setSortIndicator(column, model.ascending());
    files->refresh(); // Everything shows something else now
};
files->onSelectionChanged = [&] { showCount(files->selectedCount()); }; // Also while a rectangle is dragged
files->onColumnResized    = [&](int column, int width) { settings.saveWidth(column, width); };
```

A `ListView` is a details view like Windows 11's Explorer: one row per item,
a cell under each column's header, a 16 px icon before the first cell's text,
and a header that stays in place while the rows scroll. Rows are 32 px tall,
or 20 px in a [compact](#compact) list view. Any number of rows can be
selected, also by [dragging a rectangle](#selecting-by-dragging-a-rectangle)
over them; a selected row is shaded in the theme's selection color and marked
with an accent bar (both grey while the window isn't active), and the row
under the pointer is shaded too. The app can also
[take a press on a cell](#taking-a-press-on-a-cell) for a command of its
own, and the list view then outlines the cell's text under the pointer.

The same items also show in Explorer's other [views](#views): icons of any
size up to 256 px (where a picture's icon is its thumbnail), a list of small
icons in columns, and tiles. Everything but the drawing stays the same.

## Rows come from the app

A list view holds no rows. The app says how many there are and the list view
asks for what the rows in view show, so a folder of a million files opens as
fast as one of forty: setting the count takes the same few dozen nanoseconds
either way, and a repaint draws, and asks for, only the rows in view.

| Callback       | Returns                                                     |
| -------------- | ----------------------------------------------------------- |
| `cellText(row, column)` | The cell's text, as a `std::string_view`            |
| `rowIcon(row, pixels)` | The row's icon, a `std::shared_ptr<const velo::Image>`, for a square of `pixels` window pixels; null for none |
| `rowStyle(row)` | A `RowStyle`: `dimmed` for greyed out text and a faded icon, as Explorer shows hidden files, `color` for a text color of the row's own, and `thumbnail` for an icon that is a picture's thumbnail |
| `rowToolTip(row)` | The row's tooltip; empty for none (see [Tooltips](#context-menus-and-tooltips)) |
| `cellToolTip(row, column)` | A cell's own tooltip in the details view, before the row's; empty for none |

All are optional and are only called with `row < itemCount()`; `column` is the
column's index, hidden columns included. Set them before the first
`setItemCount()`, and call `refresh()` after replacing one later.

- **`cellText` may point into the app's own data**, or into a buffer it
  formats into: the list view copies what it draws before it calls again, so
  the view only has to stay valid until the next call. No string is
  allocated per cell.
- **Icons are shared.** `rowIcon` returns a `std::shared_ptr`, so the list
  view keeps an image alive for as long as it draws it, and the app may drop
  its own reference whenever it likes. Rows can share one: return the same
  image for every text file. See [Icons at the size drawn](#icons-at-the-size-drawn)
  for the size and for when the list view lets go. Icons are drawn in their
  own colors; once `rowIcon` is set, every row keeps room for one so the
  texts line up.
- **A row's `color`** stays the same in every theme, so pick one that reads
  on light and dark backgrounds. A dimmed row is grey regardless.

The list view remembers what it was told for the rows in view (and about as
many again that scrolled out lately), with their rendered text, and nothing
for the rest: memory stays the same while scrolling through a huge list.
It keeps that until the app says the data changed:

| Call                       | Says                              | Selection |
| -------------------------- | --------------------------------- | --------- |
| `setItemCount(count)`      | Everything changed, the count too: another folder | Cleared |
| `refresh()`                | Everything changed, the count stayed: sorted | Cleared |
| `refreshRows(first, last)`, `refreshRow(row)` | These rows show something else: a file grew | Stays |

None of them calls back by itself: the rows in view are asked for again at
the next repaint, rows out of view never. The scroll position stays where it
was, as far as the rows still reach, so call `scrollTo(0, 0)` when the list
shows another folder. The focused row stays while there is a row with that
number. `setItemCount()` and `refresh()` clear the selection because rows are
known by number only: after a sort, row 5 is another file. To keep a
selection across a sort, note the selected items first and select their new
rows afterwards with `setSelection()`.

`setItemCount()` takes up to 10,000,000 rows (`kMaxItemCount`); see
[Limitations](#limitations).

## Columns and the header

Columns come from markup or from `addColumn(header, width)` and
`insertColumn(index, header, width)`, which return the `ListViewColumn`:

| Property                    | Markup               | Default |
| --------------------------- | -------------------- | ------- |
| `setHeader(text)`           | `header`             | empty   |
| `setWidth(px)`              | `width`              | 120     |
| `setMinWidth(px)`           | `minwidth`           | 32      |
| `setAlignment(Left / Center / Right)` | `align`    | `left`  |
| `setResizable(bool)`        | `resizable`          | `true`  |
| `setSecondary(bool)`        | `secondary`          | `false` |
| `setVisible(bool)`          | `visible`            | `true`  |

A `secondary` column's texts are in the theme's `textSecondary` color, a little
fainter than the rest, as Explorer shows all but the name. A color of the row's
or the cell's own (`rowStyle`, `cellStyle`) and dimming come first.

- The alignment is that of the cells' texts and of the header's: sizes read
  best right-aligned.
- A text that doesn't fit its cell, or its header, is cut short with an
  ellipsis ("…").
- **Resizing**: dragging the border at a column's right resizes it, down to
  its minimum width, and the columns after it move. Double-clicking the
  border fits the column to its header and the widest of its cells among the
  rows in view (not the whole list, which would mean asking for every row);
  `autoSizeColumn(column)` does the same from code; the presses pair up
  as on rows ([double-clicks](#double-clicks)). `onColumnResized(column,
  width)` runs once when a drag ends and after a double-click, with the new
  width in logical pixels, so the app can save it. `setWidth()` runs no
  callback.
- **Reordering** by dragging headers is an option, off by default: see
  [Reordering columns](#reordering-columns).
- **Clicking a header** calls `onHeaderClicked(column)`. The list view
  doesn't sort: sort the data, then say which header shows the arrow with
  `setSortIndicator(column, ascending)` (up for ascending, down for
  descending; `clearSortIndicator()` for none) and call `refresh()`.
- **Right-clicking the header** opens the header's own menu, if it has one,
  to pick the columns (see [The header's menu](#the-headers-menu)).
- **Hiding** a column (`setVisible(false)`) takes its room away and keeps
  its index, so `cellText` still gets the same column numbers.
  `removeColumn(index)` and `clearColumns()` take columns out for good; the
  indexes of the columns after a removed one move down. The icon goes before
  the text of the shown column with the lowest index.

### Reordering columns

```xml
<ListView id="files" reorderablecolumns="true">
```

```cpp
files->setReorderableColumns(true); // The same from code
files->onColumnMoved = [&](int, int) { settings.saveOrder(files->columnOrder()); };
files->setColumnOrder(settings.loadOrder()); // False, changing nothing, if it doesn't fit the columns
```

With `reorderablecolumns`, the user drags a column's header sideways to move
the column. The column follows the pointer, header and cells, and the others
slide aside to show where they would be; on release, or when the drag is
cancelled, all of them slide into place. Without animations
(`Application::setAnimations()`, or the system's setting) they jump there.
Held past the sides of the view, the columns scroll. The column moves on release, and
`onColumnMoved(column, position)` runs if that changed the order. A press that
moves no further than the system's drag distance is a click on the header, as
ever. Esc, another button, the focus leaving, a menu or dialog opening, or a
change of the columns from code cancels the drag.

- **Indexes stay.** Moving a column changes only `columnOrder()`, the indexes
  from left to right, hidden columns included. `cellText`, `onHeaderClicked`,
  the sort indicator and everything else keep using the same column numbers,
  so the app needs no changes to allow it.
- **The name stays the name.** "The first shown column" goes by index, not by
  place: it keeps the icon, type-ahead searches it, `beginEdit()` defaults to
  it and the other views show it, wherever it was dragged.
- **Sliding is only drawing.** Nothing is laid out for it, and `cellText`
  isn't asked again; frames are drawn only while something moves.
  `headerRect()`, `cellRect()` and `columnOrder()` tell the places as they
  are, and change on release. `cellRender` is told where the cell is drawn.
- **From code**, `setColumnOrder(order)` and `moveColumn(column, position)`
  work whether or not the user can reorder, without callbacks or sliding.
  `draggedColumn()` is the column being dragged, or -1.
- A column inserted at an index goes left of the one that had that index; one
  added at the end goes last.

## A tree with columns

```cpp
// Each folder followed by what is in it while it is expanded: only those rows
struct Row { const Folder* folder; int level; };
std::vector<Row> rows = flatten(root, expanded);

folders->rowNode = [&](size_t row) {
    velo::ListView::RowNode node;
    node.level      = rows[row].level; // 0 for the top level
    node.expandable = !rows[row].folder->folders.empty();
    node.expanded   = expanded.count(rows[row].folder) > 0;
    return node;
};
folders->onExpandRequested = [&](size_t row, bool expand) {
    const Folder* folder = rows[row].folder;
    if (expand) expanded.insert(folder); else expanded.erase(folder);
    rows = flatten(root, expanded);
    folders->setItemCount(rows.size()); // Nothing is selected now, and the scroll position stays
    folders->setSelection({{row, row}});
    folders->setFocusedRow(row);
};
```

A [`TreeView`](tree-view.md) has one text per item. For a hierarchy with
more to show, such as folders with their sizes, set `rowNode`: the details
view then indents the first shown column by each row's `level` and puts a
chevron before the icon and text of an `expandable` row, pointing down
while it is `expanded`. The other columns stay lined up under their
headers. Rows without a chevron keep its room.

The rows are still a flat list that the app holds, in the order they show,
and still cost nothing out of view. The list view doesn't know which rows are
under which beyond their levels, and expands nothing itself. It calls
`onExpandRequested(row, expand)` when the user asks:

- **Mouse**: pressing a chevron expands or collapses its row without
  selecting it. A double-click on an expandable row does too, and then calls
  `onItemInvoked`.
- **Right** expands the focused row, or if it is expanded goes to the first
  row under it. **Left** collapses it, or if it is collapsed goes to the row
  it is under. They don't scroll sideways then.
- **+** and **-** on the keypad expand and collapse the focused row. The
  other + and - are for [type-ahead](#type-ahead), which finds only rows
  that show.

The app then puts the rows in or takes them out and calls `setItemCount()`,
which [clears the selection](#selection). Set it again with
`setSelection()` and `setFocusedRow()`, which don't scroll, rather than
`selectRow()`, which does. When a collapse hides the selected row, select
the collapsed one, as `TreeView` and Windows do.

`chevronRect(row)` tells where a row's chevron is. A press there doesn't reach
[`onItemPressed`](#taking-a-press-on-a-cell). A `cellRender` callback
leaves `CellDraw::indent` pixels free at the left of its cell; the list view
draws the chevron there. `autoSizeColumn()` and the edit box allow for the
indent. After changing `rowNode` or what it answers without
`setItemCount()`, call `refresh()` or `refreshRow()`. The other
[views](#views) show the same rows without levels.

## Size and scrolling

A list view scrolls by itself: it is a `ScrollViewer` that draws its rows
instead of holding content, with the same bars, wheel step (`scrollstep`,
48 px a notch), touchpad behavior and
[smooth scrolling](scrolling.md#smooth-scrolling) (`smoothscroll`,
`smoothscrolltime`), and `offset()`, `scrollTo()`, `onScrolled` and the rest
of its interface. The header stays at the top while the rows scroll up and
down, and scrolls sideways with them; a horizontal bar shows while the
columns, and the [strip](#a-blank-strip-left-of-the-columns) left of them,
are wider than the view (`hscroll`, `auto` by default here).

It wants the width of its columns (and of the strip) and the height of its
header and ten rows.
Give it the room it should fill: a `height`, a `"*"` grid row, or the
window's content. Don't put it in a `ScrollViewer` to scroll it.

- `scrollToRow(row)` scrolls as little as it takes to show the row; before
  the first layout it waits for it. Pass `Scroll::Smooth` to glide there.
- `visibleRows()` gives the first and last row in view, also those partly in
  view, or `std::nullopt` while there are none. `onScrolled` runs when they
  change: as the list scrolls, and also when other rows come into view
  without scrolling (a taller view, another count, the items flowing anew in
  another view), so the app can fetch what shows first.
- `rowRect(row)`, `cellRect(row, column)`, `headerRect(column)` and
  `rowAt(x, y)` say where things are, in window coordinates.

### Rows and the background

A row is as wide as the shown columns, as in Explorer's details view: it
starts at the left edge of its first column and ends at the right edge of
its last, and so do its shading, its accent bar, its focus ring and its drop
highlight. Whatever the viewport shows right of the last column, below the
last row, and in the [strip](#a-blank-strip-left-of-the-columns) left of the
first column, if there is one, is the list view's **background**:

- `rowAt()` returns nothing there and `rowRect()` is as wide as the columns,
  so a drop there goes to the folder being shown rather than to a row;
- the pointer there shades no row and shows the list view's own tooltip;
- a press there selects nothing and drags no rows; dragged, it
  [draws a rectangle](#selecting-by-dragging-a-rectangle);
- a right press there opens the menu for the background (`contextRow()`
  is empty).

Once the rows fill the view from top to bottom, the room right of the
columns and the strip left of them are the only background left, so leave
some: a rectangle can't start from a row, unless
[`rectfromunselected`](#from-a-row-that-isnt-selected) lets the rows that
aren't selected start one. While the columns are wider than the view, the
rows reach across all of it but the strip, while it is scrolled into view.

#### A blank strip left of the columns

Explorer's details view leaves a narrow blank strip, about 14 px wide, left
of the first column, so that a rectangle can always start right next to the
names, even in a full folder. `detailsinset="14"`
(`setDetailsInset(14)`) leaves one, in logical pixels; 0, the default, leaves
none, and the first column starts at the viewport's left edge.

```xml
<ListView id="files" compact="true" detailsinset="14">
```

- **It is background**, as right of the last column, with everything above:
  no row there, no hover shading, the list view's own tooltip, a press that
  clears the selection and drags no rows, a rectangle when dragged (one that
  stays in the strip touches no rows; dragged into the names, it takes the
  rows it overlaps), the background's menu on a right press, and a drop that
  goes to the background.
- **Everything else moves over by its width**: `rowRect()`, `cellRect()` and
  `headerRect()` start after it, and so do the rows' shading, accent bar,
  focus ring and drop highlight, the outline of
  [`cellPressable`](#showing-which-cells-take-a-press) and the
  [edit box](#editing-a-cell-in-place). The strip itself is drawn as the
  list view's background.
- **The header** starts its first column after it too. Above the strip it is
  blank header, as right of the last column: no column, no border to
  resize, and a click there sorts nothing.
- **It scrolls with the columns**: it is part of the content's width, so the
  horizontal bar counts it, and it goes out of view on the left as the list
  scrolls right, as the first column does. An edit of the first column
  scrolls the strip into view with it. A strip that stayed put while the
  columns scroll would cut into the first column instead, which Explorer
  doesn't do either.
- **Column widths are unchanged**: the strip is added to no column, and
  resizing, `autoSizeColumn()` and `onColumnResized` work as ever.
- It is scaled with the window, as every size in the list view is, and is
  the same in regular and compact. At most 1000 px (`kMaxDetailsInset`).
- **Only the details view has it.** The other [views](#views) keep their own
  margin round the cells; set while one of them shows, the strip is kept for
  when the details view shows again.

## Compact

`compact="true"` (`setCompact(true)`) uses the 13 px caption font and
tighter sizes, as a compact [tree view](tree-view.md#compact) does:

|                                        | Regular | Compact |
| -------------------------------------- | ------- | ------- |
| Row height                             | 32      | 20      |
| Header height                          | 32      | 24      |
| Either side of a cell's text           | 12      | 8       |
| Between the icon and the text          | 8       | 4       |
| Selected row's accent bar              | 16      | 12      |
| Sort arrow                             | 10      | 8       |
| Indent per level of a [tree](#a-tree-with-columns) | 20 | 16   |
| Room for a tree's chevron              | 24      | 16      |
| Chevron                                | 12      | 8       |
| Either side of the [edit box](#editing-a-cell-in-place)'s text | 6 | 3 |

Icons stay 16 px in the details view, and the
[strip](#a-blank-strip-left-of-the-columns) left of the columns is as wide
in both. `ListView::kRegular` and `kCompact` hold the two sets of sizes; the other [views](#views) use the font and the
row height for their small icons.

## Zoom

```xml
<ListView id="files" compact="true" zoom="1.25">
```

```cpp
files->setZoom(1.25); // A quarter larger than usual, whatever the window's scale
slider->onValueChanged = [=] { files->setZoom(slider->value() / 100); };
```

`setZoom()` (`zoom`, 0.5 to 3, 1 by default) shows everything in the list
view larger or smaller together, on top of the window's scale: the rows and
the header, the space in them, the columns, the icons and the texts, and the
edit box. The scroll bars, and the thin lines between things, stay as they are. It
applies in every [view](#views), and to both the regular and the
[compact](#compact) sizes.

- **Any value goes**, not just a few steps, so that a slider can zoom
  smoothly. The texts are drawn with a font of that very size, not stretched.
  The first item in view stays at the top as the zoom changes, and coming back
  to a zoom comes back to the same place.
- **Icons are drawn scaled while the zoom changes.** Once it has stayed for
  150 ms (`kZoomSettle`), `rowIcon` is asked for them at their new size, and
  `onIconSizeChanged` runs, as [when the icon size changes](#icons-at-the-size-drawn).
- **Sizes set and read are those at 1**: a column's `width()` and
  `iconSize()` don't change with it, so an app that keeps them needs to know nothing of the
  zoom. A column dragged wider is kept the same way.
- **The window's own zoom** ([`Application::setZoom()`](high-dpi.md#zoom))
  comes on top, unless `ignorewindowzoom="true"` (`setIgnoresWindowZoom(true)`)
  leaves it out: then only the scroll bars and thin lines follow the window's,
  and the user can size the list and the rest of the window apart.
- **What the app draws** in a cell with `cellRender` should be scaled with it:
  `itemScale()` is the window's scale times the zoom.

## Views

```xml
<ListView id="files" view="icons" iconsize="96" tilecolumns="2,3">
```

```cpp
files->setViewMode(velo::ListViewMode::Icons); // Details, Icons, List or Tiles
files->setIconSize(256);                       // The Icons view's size: extra large
files->setTileColumns({2, 3});                 // Type and Size under a tile's name
```

`setViewMode()` shows the same items another way, as Explorer's View menu
does. Details is the default, and the view described above:

| View      | Items                                                               |
| --------- | ------------------------------------------------------------------- |
| `Details` | A row each, under the column headers                                |
| `Icons`   | A grid, left to right and then down, as many to a line as fit: square cells with the icon at `iconSize()` and the name under it, centered on up to two lines. Cells are the icon's size and 30 px wide (at least 76). Below 32 px (`kSmallIconsBelow`), small icons: the name beside the icon, in cells 200 px wide at 16 px |
| `List`    | 16 px icons with the name beside them, in columns that flow down and then across and scroll sideways only (the wheel scrolls sideways too). Each column is as wide as its longest name, up to 320 px; longer names are cut short with an ellipsis |
| `Tiles`   | A grid of cells 256 px wide: a 48 px icon, and beside it the name and a line for each of the first two `tileColumns()`, their texts from `cellText` in the theme's `textSecondary` color |

`setIconSize(px)` (`iconsize`, 16 to 256, 48 by default) sets the Icons
view's size, in logical pixels like all sizes: 16 small, 48 medium, 96
large, 256 extra large, and any size between. The other views keep their
own sizes. A tile column's index follows columns inserted and removed, as
the sort column's does.

**The name** is the first shown column's text, column 0's if no column
shows (the other views need no columns at all; `cellText` is then asked for
column 0). Under an icon it wraps onto two lines, before a word that doesn't
fit or inside a word too long for a line, and the second line is cut short
with an ellipsis. **The focused item shows its whole name** while the list
view has the focus, as Explorer does: its cell grows downwards over the
items below as far as the name needs, and the mouse finds that item there.
A name cut short shows whole as its tooltip, unless `rowToolTip` gives one,
as in details.

**What stays the same** in every view: the item count and the callbacks,
the selection, the focused item and the anchor, type-ahead (on the name),
[editing in place](#editing-a-cell-in-place), [drag and drop](#drag-and-drop),
the [context menu and tooltips](#context-menus-and-tooltips). Switching
views keeps all of these, and an edit going on, whose box moves to the
name; it ends a rectangle being drawn, and scrolls the focused item into
view. The header doesn't show in the other views, so the app sorts from
its own commands, as it does now (`setSortIndicator()` shows once back in
details).

The views other than details draw **cells** where details draws rows:

- **Selection and hover** shade the whole cell, the selected ones in the
  theme's selection color, or in grey while the window isn't active; the focus ring and the drop highlight go round
  it. The outline of [`cellPressable`](#showing-which-cells-take-a-press)
  goes round the name. Pictures (`RowStyle::thumbnail`) are centered in the icon's square at
  their aspect ratio, framed thinly in the theme's `divider` color; icons
  have no frame.
- **The background** is the room around and between the cells: a press there
  selects nothing and [draws a rectangle](#selecting-by-dragging-a-rectangle),
  which selects the cells it touches, a rectangular block of them (a range
  per line where it doesn't reach across whole lines). Its corner at the press
  stays with the content as it scrolls, as in details.
- **`rowRect(row)`** and `cellRect(row, column)` are the item's cell, in
  window coordinates, empty while it is out of view; **`rowAt(x, y)`** finds
  cells, so a drop target asking `onDragOver`'s row gets the folder under the
  pointer. `headerRect()` is empty. **`scrollToRow()`** and **`visibleRows()`**
  work on cells: the first and last item of the lines of cells in view (in
  the List view, the columns).
- **Keys move in two dimensions.** Left and Right go to the previous and next
  item; Up and Down a line up or down, at the same place in it (to the last
  item where the last line is shorter); in the List view Up and Down are the
  previous and next item, and Left and Right go a column across. PgUp and
  PgDn go as many lines as are wholly in view, Home and End to the first and
  last item. Shift selects from the anchor to the item, by index, and Ctrl
  moves the focus only, as in details.
- **Resizing** the view flows the items anew: the first item in view stays
  at the top, and the focused one stays in view if it was.
- **Renaming in place** (`beginEdit()`): under an icon, the box is as wide as
  the cell, its lines wrapped and centered as the name's are, and grows
  downwards over the items below as the text takes more lines (see
  [wrapping text boxes](text-boxes.md#wrapping)). In the List view, small
  icons and tiles, it edits one line beside the icon, as in details. Any
  column may be passed (the callbacks get it back); the box goes over the
  name.

### Icons at the size drawn

`rowIcon(row, pixels)` is told the size it is drawn at, in window pixels:
the view's icon size (16 in details and List, `iconSize()` in Icons, 48 in
Tiles) times the window's scale and the [zoom](#zoom), so 16 px at 150% asks for 24. `iconPixels()`
tells the size of now. The app may return an image of another size, such as
a 16 px icon while the 256 px thumbnail is still being made on a worker
thread; the list view scales it to fit, keeping its aspect ratio, as
`Image::draw()` does. When the thumbnail is there, `refreshRow(row)` shows
it.

```cpp
files->rowIcon = [&](size_t row, int pixels) -> std::shared_ptr<const velo::Image> {
    if (auto thumbnail = cache.find(row, pixels)) return thumbnail;
    if (model[row].isPicture()) fetcher.request(row, pixels); // Done on another thread, then refreshRow()
    return model.typeIcon(row);
};
files->onIconSizeChanged = [&](int pixels) { cache.dropAllBut(pixels); };
files->onScrolled        = [&] { fetcher.prefer(files->visibleRows()); }; // What shows first; drop the rest
```

The list view holds an image for as long as it keeps the row: while it is in
view, and while its slot isn't needed by another row (about as many again
that scrolled out lately). It lets go of a row's image when the slot takes
another row, and at once after `refresh()`, `setItemCount()` and
`refreshRows()` for those rows. So a folder of 5,000 thumbnails costs only
the ones in view and lately in view, as long as the app keeps nothing more
itself (a `std::weak_ptr` cache does that).

When the size changes, after `setIconSize()`, `setViewMode()` or a new scale
(the window moved to another monitor; see `Window::onScaleChanged`), the list
view lets go of every image, asks `rowIcon` and `rowStyle` again for the rows
in view as it repaints, and calls `onIconSizeChanged(pixels)` once laid out
for the new size, so the app can drop what it fetched for the old one.
Switching between details and List, both 16 px, changes nothing.

### Zooming with Ctrl+wheel

Ctrl+wheel over the list view calls its `onZoom(notches, at)` (from
[`ScrollViewer`](scrolling.md)), positive for larger icons, and doesn't
scroll. The list view changes nothing itself, so the app chooses the steps
and keeps the user's choice, as Explorer goes from details to list, tiles,
small icons and up through the icon sizes:

```cpp
files->onZoom = [&](float notches, SDL_Point) {
    view = notches > 0 ? view.larger() : view.smaller();
    files->setViewMode(view.mode);
    files->setIconSize(view.size);
    settings.saveView(view);
};
```

## Selection

Rows are selected as in Explorer. Besides the selected rows there is one
**focused row**, which the keys move from and which has the focus ring while
the list view has the focus and focus rings show, and an **anchor**, the row
Shift selects from: the row last pressed or moved to without Shift.

Mouse:

- A press selects only that row; **Ctrl**+press toggles it; **Shift**+press
  selects from the anchor to it; **Ctrl+Shift**+press adds those rows to the
  selection.
- A press on a row that is already selected keeps the selection until the
  release, which then selects only that row (unless the pointer left the
  row), so that a drag can take the whole selection.
- A press on the [background](#rows-and-the-background), below the last row,
  right of the last column or in the
  [strip](#a-blank-strip-left-of-the-columns) left of the first, selects
  nothing (with Ctrl or Shift held, the
  selection stays). Dragged from there, it
  [draws a rectangle](#selecting-by-dragging-a-rectangle).
- A [double-click](#double-clicks) on a row calls `onItemInvoked(row)`.
- Before any of this, `onItemPressed` may
  [take a left press on an item](#taking-a-press-on-a-cell): then none of it
  happens.

Keys, while the list view has the focus:

- **Up/Down**, **PgUp/PgDn** and **Home/End** move the focused row and
  select it. With **Shift** they select from the anchor to it; with **Ctrl**
  they move the focused row and leave the selection alone.
- **Space** selects the focused row, **Ctrl+Space** toggles it, and
  **Ctrl+A** selects every row.
- **Enter** calls `onItemInvoked` for the focused row, if it is set; without
  a handler, Enter is left for the dialog's default button.
- **Left/Right** scroll sideways, while the columns are wider than the view.
- With no focused row yet, Up and Down go to the first row. At either end
  the keys do nothing, so nothing around the list view scrolls instead.

All of them scroll the focused row into view.

The selected rows are kept as ranges, so Ctrl+A or Shift+End in a list of a
million rows is one range and takes no time:

```cpp
for (const velo::RowRange& range : files->selectedRanges()) {       // Ascending
    for (size_t row = range.first; row <= range.last; ++row) use(model[row]);
}
files->selectedCount();        // Rows, not ranges
files->isSelected(row);
files->focusedRow();           // std::optional<size_t>
```

From code: `selectRow(row)` selects only that row, makes it the focused row
and scrolls to it; `selectRange(first, last)` selects those rows, and with
`true` as its third argument adds them; `setSelection(ranges)`,
`selectAll()` and `clearSelection()` do what they say, and
`setFocusedRow(row)` moves the focused row without selecting. Rows past the
last are left out. `onSelectionChanged` runs after the user's changes only,
at each move of a rectangle that changes the selection too, and not after
these calls or after `refresh()` and `setItemCount()`.

While a cell is [being edited](#editing-a-cell-in-place), the keys are the
edit box's.

`singleselect="true"` (`setSingleSelect(true)`) keeps it to one row: Shift
and Ctrl+A no longer select more, Ctrl+press still deselects, and no
rectangle is drawn.

### Double-clicks

Presses pair up into double-clicks as in Windows, so that going down
through folders by double-clicking one after another works however fast
the user goes:

- A left press is the **second of a double-click** when the press right
  before it was on the same row (or the same column's border in the
  header), within the system's double-click time and distance, and was not
  itself the second of a double-click. SDL counts such a run of presses on
  in `SDL_MouseButtonEvent::clicks` (1, 2, 3, 4...); the list view pairs
  them: in one fast run on a row, presses 1 and 2, 3 and 4, 5 and 6 are
  three double-clicks.
- A press on **another row** starts again: it is a first press, and a
  second one on that row is a double-click on it, however SDL counted them.
- So does any press between the two that isn't on the same row: on the
  background, the header, a bar, the edit box, with another button, or
  elsewhere in the window.
- If the rows change between the two presses (`setItemCount()`,
  `refresh()`), the second still makes a double-click if it lands on the
  same row number: on the row that has that number now, which may be
  another item by then, as the item under the pointer can be in Explorer.
  If the rows went down past that number meanwhile, it starts again.

The second press of a double-click calls `onItemInvoked(row)` (not with Ctrl
held), after expanding or collapsing an expandable row of a
[tree](#a-tree-with-columns), starts no drag and draws no rectangle; `ItemPress::clicks` is 2 for
it, and 1 for every other press. The same goes for every view.

### Selecting by dragging a rectangle

A left press on the [background](#rows-and-the-background) that moves
further than the system's drag distance (4 px on Windows by default) draws a
rectangle from where the press went down to the pointer, as in Explorer. The
rows it touches are selected while it is drawn:

| Held at the press    | The selection is                                        |
| -------------------- | ------------------------------------------------------- |
| Nothing              | The rows in the rectangle (the press cleared the rest)  |
| **Ctrl**             | What it was, with the rows in the rectangle toggled: a selected row in it is unselected |
| **Shift**, **Ctrl+Shift** | What it was, and the rows in the rectangle         |

- **A row is in the rectangle** if the rectangle overlaps it, up and down
  and across: a rectangle that stays right of the last column, or in the
  strip left of the first, touches no row. Rows that leave it again go back to what they were. The keys count
  as they were at the press, as in Explorer.
- **It is anchored in the rows**: the corner at the press stays with its row
  and column while the list scrolls, out of view if need be; the other
  corner follows the pointer, no further than the viewport's edges.
- **Holding the pointer past an edge scrolls**: above the rows (over the
  header, or outside the window) up, below them down, and past the sides
  sideways while the columns are wider than the view; at 120 px a second
  just past the edge, up to 1800 px a second 64 px past it and beyond. The
  rows that scroll in are taken, also while the pointer stays still. The
  wheel scrolls as ever, and so do the scroll keys; the rectangle grows with
  them.
- **The focused row**, and the anchor that Shift selects from, go to the row
  under the pointer's end of the rectangle, or back to where they were while
  it touches no row.
- `onSelectionChanged` runs at every move or scroll that changes the
  selection, not only at the release, so a status bar can count the rows as
  they are taken in. The rectangle's rows are kept as one range: toggling or
  adding a million of them takes what Shift+End does.
- It is drawn over the rows, under the header and the scroll bars: the
  theme's selection color, translucent, outlined in the accent color.
- While it is drawn no row is shaded as under the pointer, no tooltip shows,
  and the list view's own keys (arrows, Space, Ctrl+A, type-ahead) wait.
- A press on a row never starts one (it selects, and may
  [drag the rows](#drag-and-drop)), unless
  [`rectfromunselected`](#from-a-row-that-isnt-selected) is on; nor does the
  right button.

It ends in one of these ways:

| What happens                                     | The selection |
| ------------------------------------------------ | ------------- |
| The left button is released, anywhere            | Stays as drawn |
| **Esc**                                          | Is what the rectangle started with again: what the press left, or what the app set since. The focused row and the anchor too |
| The window is deactivated, the focus leaves the list view, a menu or a dialog opens, the list view is disabled or hidden, another button is pressed (which then does what it does), `beginEdit()` | Stays as drawn |
| `setItemCount()`, `refresh()`                    | Is cleared, as those calls do |
| `setSingleSelect(true)`                          | Keeps its first row, as that call does |

After it has gone the button is free again: the moves until the release, and
the release, do nothing more. `refreshRows()` leaves the rectangle alone. So
do `setSelection()` and the other selection calls: the selection is what the
app set, and the rectangle goes on from that at its next move.

An app that reloads its rows from time to time (a folder that another
program writes to) would end the rectangle with every `setItemCount()`. It
can hold that back while one is drawn:

```cpp
void refreshIfStale() {
    if (!stale || files->isSelectingRect() || files->isEditing()) return; // Later
    reload();
}
files->onSelectionRectEnded = [&] { refreshIfStale(); };
```

- `isSelectingRect()` is true from the move that starts a rectangle until it
  has gone.
- `selectionRect()` is the rectangle in window coordinates, the part of it
  in the viewport; `std::nullopt` while none is drawn.
- `onSelectionRectEnded` runs once the rectangle has gone, however it ended,
  after the list view is done with it: `isSelectingRect()` is false, and the
  app may call `setItemCount()` and `setSelection()`. Where the rectangle
  ended in the middle of the window's own work (the focus moving, a menu
  opening), it runs as soon as the window has dealt with that input.

#### From a row that isn't selected

`rectfromunselected="true"` (`setRectFromUnselected(true)`; off by default,
as Explorer has no such thing) is "drag only what is already selected": a
slip of the mouse on a file no longer moves it, and a rectangle is easy to
start in a full folder, where little background is left. With it on, a
**left** press on an item, in every view:

| The item at the press | Moved past the drag distance | Released without moving |
| --------------------- | ---------------------------- | ----------------------- |
| Selected              | Drags the selection, as ever (`onDragStarting`) | As ever |
| Not selected          | Draws a rectangle; `onDragStarting` isn't asked | As ever: it is selected (Ctrl toggled it on, Shift selected the range) |

```xml
<ListView id="files" rectfromunselected="true" />
```

```cpp
files->setRectFromUnselected(settings.dragSelectedOnly); // As the user set it
```

- The press itself selects as ever, at once, with `onSelectionChanged`: the
  item shows selected before the pointer has moved.
- **The rectangle starts from what a press on the background with the same
  keys would have left**: nothing, or with Ctrl or Shift what was selected
  before the press. The pressed item is in it from its first move, as any
  other it touches: alone, with Ctrl toggled on against that selection (not
  back off), with Shift added to it. So at that first move a Shift+press
  gives back the range it had selected from the anchor, as a rectangle adds
  only what it touches. `onSelectionChanged` runs then only if the
  selection is another than the press left.
- **Esc** takes the selection, the focused row and the anchor back to that
  start: as they were before the press, with nothing selected unless Ctrl or
  Shift was held.
- Everything else is as for a rectangle from the background: anchored in the
  items, scrolling past the edges, how it ends, `isSelectingRect()`,
  `onSelectionRectEnded`.
- The right button is as ever: on an item that isn't selected it selects it,
  and may drag it. So is a double-click, a press that a callback answers by
  starting an edit or changing the rows (`setItemCount()`, `refresh()`), and
  a single-select list view, which draws no rectangles.
- If the app sets the selection between the press and the first move
  (`setSelection()`...), the rectangle starts from what it set.
- Changing it counts from the next press: a press that is held, a drag and a
  rectangle go on as they began.

### Taking a press on a cell

```cpp
// Ctrl+click on a file's Type selects, or deselects, every file of that type
auto byType = [](const velo::ListView::CellAt& cell) {
    const SDL_Keymod held = cell.mods & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI);
    return held && !(held & ~SDL_KMOD_CTRL) && cell.column == kTypeColumn; // Ctrl alone, either key
};
files->cellPressable = byType;
files->onItemPressed = [&](const velo::ListView::ItemPress& press) {
    if (!byType(press)) return false; // Everything else as ever
    const bool select = !files->isSelected(press.row);
    files->setSelection(model.withType(files->selectedRanges(), model[press.row].type, select));
    files->setFocusedRow(press.row);
    showCount(files->selectedCount()); // onSelectionChanged runs for the list view's own changes only
    return true;
};
```

`onItemPressed` is called for a **left** press on an item, a row in details
and an item in the other views, before the list view does anything with it.
It is told, in an `ItemPress`:

| Field    | Is                                                              |
| -------- | --------------------------------------------------------------- |
| `row`    | The item                                                        |
| `column` | In details, the index of the column whose cell the pointer is in, as `cellRect()` has it: the icon and the padding at the left of the first shown column are that column's, and hidden columns take no room but keep their indexes, as for `cellText`. -1 in the other views, where an item has no columns |
| `mods`   | The modifier keys, as `SDL_GetModState()` has them               |
| `clicks` | 1, or 2 for the second press of a [double-click](#double-clicks) on the same item: in a fast run of presses, 1, 2, 1, 2... |
| `at`     | Where, in window coordinates                                     |

**Returning true takes the press.** The selection, the focused row and the
anchor stay as they were, unless the callback changed them
(`setSelection()`, `setFocusedRow()`); no drag is armed and no rectangle
starts (also with [`rectfromunselected`](#from-a-row-that-isnt-selected)),
whatever the pointer does until the release, and the release does nothing
either, not even select only the row of a press on a selected one. A second
press of a double-click invokes nothing. The list view still takes the
focus, as from any press.

**Returning false**, or no callback, leaves the press to the list view,
exactly as without one. If the callback changed the rows meanwhile
(`setItemCount()`, `refresh()`), the press goes on as it does after any
callback that changed them: on the row that has that number now, if there is
one, without drawing a rectangle from it.

It isn't asked for a press on the background, the header, a scroll bar, a
[tree's chevron](#a-tree-with-columns) or the
[edit box](#editing-a-cell-in-place), nor for the right button: those
go on as ever.

#### Showing which cells take a press

People Ctrl+click anywhere on a row to pick files one by one, so a cell that
does something else should say so. `cellPressable` answers whether a press
on a cell, with the modifier keys of now, would be taken, from a `CellAt`
(`row`, `column` and `mods`, as above): true draws a **thin rounded outline
round the cell's text** while the pointer is over it, cut short or not, with
a little room, within the cell. In the other views it goes round the name.
It is drawn in the theme's accent color, which stands out on a selected row
and on one that isn't, in every theme. It is a hint only: the cursor, the
tooltip and the selection are as without it.

- **Asked** for the cell under the pointer only, when that cell or the
  modifier keys changed since it was last asked, at most once per repaint:
  as the pointer comes to another cell, as Ctrl (or any modifier) goes down
  or up while the pointer stays on a cell, also while another widget has the
  focus, and as the pointer comes onto the list view with the keys already
  held. Again after `refresh()`, `refreshRows()` over its row and
  `setItemCount()`, since the answer may go with the row's data. Answer
  only, and call `refresh()` after setting another callback.
- **Not shown** while a press, a drag, a rectangle, a column resize or an
  edit is going on, over the background, the header or the bars, while the
  pointer is outside the list view, while the list view is disabled, and
  while the window isn't active (it comes back with it).
- The same column rules as for the press: -1 in the other views, so an app
  that answers by column shows nothing there.
- `pressableCell()` tells which cell has the outline, its row and column as
  `cellPressable` was told them, or `std::nullopt`: for tests, which can't
  read it from the pixels.

### Type-ahead

Typing selects the next row whose first shown column starts with what was
typed, going on from the first row after the last. The list view takes the
text that was typed, as a text box does: the characters SDL's text input
brings, with Shift, AltGr, Num Lock, dead keys, the keyboard layout and input
methods applied, so `_`, `(`, `ö`, `é` and the keypad's digits find the rows
that start with them.

- Characters typed within a second (`kTypeAheadTime`) of each other add up
  ("re", "rep"...); after a pause the next one starts again from the row
  after the focused one.
- The same character typed again steps on to the next row that starts with
  it, whatever the character (`b`, `_`, `ö`).
- **Space** within a second of a typed character is part of the name;
  otherwise it selects the focused row (Ctrl+Space toggles it) and types
  nothing.
- Text of several characters at once, as an input method commits it, is
  added whole and searched for once.
- Keys with Ctrl, with Alt alone (menu access keys) or with the Windows key
  type nothing. AltGr, which Windows reports as Ctrl+Alt, types, and so do
  Alt codes (Alt held with the keypad's digits). The keypad's digits type
  only with Num Lock on.
- The keys that type are the list view's own: menu shortcuts and
  `Window::onKeyDown` don't see them. AltGr's keys go on to the window, as
  Ctrl+Alt may be a shortcut: if a menu or `onKeyDown` takes one (returns
  true), its text isn't typed.
- While a rectangle is drawn, typing waits; while a cell is
  [being edited](#editing-a-cell-in-place), the text is the edit box's.

The list view doesn't have the names, so for a long list give it
`onFindPrefix`:

```cpp
files->onFindPrefix = [&](std::string_view text, size_t startRow) -> std::optional<size_t> {
    return model.findPrefix(text, startRow); // The first match at or after startRow, wrapping; or nullopt
};
```

The text is UTF-8 as typed, with ASCII letters in lowercase, so an app that
compares in lowercase gets "readme" for "README"; other characters come as
typed (`Ö` stays `Ö`): compare them the way the app sorts. Without
`onFindPrefix` the list view asks `cellText` for row after row, up to all of
them for one character, and compares without regard to ASCII case. That is
fine for thousands of rows and slow for a million, and it is the one case
where `cellText` is asked for rows out of view.

#### Text input

While the list view has the focus, its window turns SDL text input on, as
for a text box, and off when the focus leaves it or the window is
deactivated. It does so without an on-screen keyboard: on a touch screen
with no keyboard attached SDL would otherwise show one, so VeloUI sets
`SDL_HINT_ENABLE_SCREEN_KEYBOARD` to `"0"` while it starts text input for
the list view, and resets it after. A hint the app set itself is left alone
and decides. Moving the focus between a text box and a list view starts text
input again, so a keyboard shown for the box goes away; while a cell is
edited, the edit box is a text box like any other.

The list view draws no input method composition: only the committed text is
searched for. An input method that shows its own window puts it at the
focused row, or at the top left of the rows while that row is out of view
(`textInputArea()`).

## Editing a cell in place

A cell is edited the way Explorer renames a file: a text box appears over
the cell's text, Enter keeps the new text and Esc gives up.

```cpp
window.onKeyDown = [&](const SDL_KeyboardEvent& key) {
    if (key.key == SDLK_F2 && files->focusedRow()) {
        const size_t row = *files->focusedRow();
        velo::ListView::EditOptions edit;
        edit.selection = {0, model.stemLength(row)};   // "report" of "report.txt"
        files->beginEdit(row, 0, edit);
        return true;
    }
    return false;
};
files->onEditCommitted = [&](size_t row, int column, std::string_view text) {
    if (!model.rename(row, text)) {
        velo::ListView::EditOptions again;             // Refused: the user goes on from what they typed
        again.text = std::string(text);
        files->beginEdit(row, column, again);
        return;
    }
    files->refreshRow(row);
};
```

### Starting

Only the app starts an edit, with `beginEdit(row, column)`: for F2 (which
reaches `Window::onKeyDown`, or is the shortcut of a Rename item in the list
view's menu), from a menu item, right after adding a row, or when the user
asks with a [slow second click](#a-slow-second-click). The column defaults to
the first shown one (`ListView::kFirstColumn`).

`beginEdit()` scrolls the row into view, takes the focus for the list view if
it didn't have it, and returns `true`. It returns `false`, and does nothing,
for a row or column that doesn't exist, a hidden column, and a list view that
can't take the focus (disabled, hidden, or not in a window). For the cell
that is being edited already it returns `true` and leaves the edit as it is;
an edit of another cell is committed first.

`EditOptions` says what the box starts with:

| Field       | Default            | Is                                             |
| ----------- | ------------------ | ---------------------------------------------- |
| `text`      | The cell's, from `cellText` | The text to edit, where that differs from what the cell shows: a name shown without its extension |
| `selection` | All of the text    | The part that starts selected, which typing replaces: bytes `{first, last}` of the text, with the caret at `last`. `{n, n}` only places the caret. Clamped to the text, and moved back to the start of a character |

The list view doesn't know where a file's extension starts; the app does,
and selects the name up to it.

### A slow second click

A click on the name of a file that is selected already renames it in
Explorer. The list view tells the app of such a click, on any cell's text,
and the app starts the edit, or not:

```cpp
files->onEditRequested = [&](size_t row, int column) {
    if (column == 0) beginRename(row);                 // As for F2
};
```

It is a click, with the left button and without Ctrl, Shift, Alt or the
Windows key, on the text of the only selected item, which is the focused one
too. In the details view the text counts with the whole height of its row,
and `column` is its cell's; in the other views only the name counts, and
`column` is the one it comes from.

`onEditRequested` runs the system's double-click time after the release
(500 ms by default), as the click may still be the first of a double-click. Until
then anything else the user does calls it off: another press, a key, the
wheel, a drag, a menu or dialog opening, the focus leaving. So do the rows
or columns changing and another view, and it isn't told if the app selected
something else meanwhile. Not a slow second click either:

- the click that gives the list view the focus, or activates its window;
- the third click of a fast run, after a double-click;
- a press the app took with [`onItemPressed`](#taking-a-press-on-a-cell).

Without the callback nothing waits.

### The box

The box is a [`TextBox`](text-boxes.md), with its caret, selection, mouse,
clipboard, undo and standard context menu, and the I-beam pointer over it,
also where it opens under a pointer that stays still. `editBox()` returns it: its
`getText()`, `select()` and `bounds` are there to read and to set.

- It covers the cell's text, not the row's icon, and its text starts exactly
  where the cell's was, in the same font (the caption font in a compact list
  view), so nothing moves when the edit starts. In a centered or
  right-aligned column the text is edited from the left.
- It fits its row in both row sizes, inside the row's shading where the font
  leaves room for that, with 6 px between its sides and its text, or 3 px
  in a compact list view (`Sizes::editPadding`).
- It is as wide as the cell, and grows with its text as Explorer's does, past
  the column's right edge over the next cells, as far as the viewport's
  right edge. Text longer than that scrolls inside the box.
- **It scrolls with its row.** The wheel and the scroll bars scroll the list
  as usual, and the box moves along, under the header and out of view if the
  row goes there; the edit stays open. The next key or typed character
  scrolls the row back into view, sideways too. A column resized, the window
  resized or the row size switched moves the box with its cell.

While editing, the keys are the box's and none are the list view's: letters
type rather than find a row, Home/End and Ctrl+A act on the text, Space and
Enter don't select or invoke, and Up/Down and PgUp/PgDn do nothing. Keys the
box uses (Del, Ctrl+C, Ctrl+V...) don't reach menu shortcuts, as for any text
box; keys it doesn't use (F5, Ctrl+S) work as usual and leave the edit open.

### Going on with Tab

Tab moves the focus out of the list view, which commits the edit. With
`onEditTabbed(row, column, step)`, Tab (`step` 1) and Shift+Tab (-1) are the
app's instead, to go on to another cell, as Explorer goes on to the next
file's name:

```cpp
files->onEditTabbed = [&](size_t row, int column, int step) {
    const std::optional<Key> next = model.keyAt(row, step); // The row after it, or before; none past the ends
    files->commitEdit();                               // onEditCommitted renames, and may sort the rows
    if (files->isEditing() || !next) return;           // Refused: onEditCommitted began it again
    const size_t to = model.rowOf(*next);
    files->selectRow(to);
    beginRename(to);
};
```

The edit still goes on when it runs, so find the next row first, by
something that stays its own when the rows are sorted by the new name, then
commit. If the app ends nothing, the edit stays open. A Tab held down is told
once.

### Ending

| What happens                                   | The edit       |
| ---------------------------------------------- | -------------- |
| **Enter**, `commitEdit()`                      | Is committed   |
| The focus leaves the list view: a click on another widget, Tab (without [`onEditTabbed`](#going-on-with-tab)), `setFocus()` | Is committed |
| A press outside the box: on another row, a header, the background, elsewhere in the window | Is committed, and the press does what it does anyway (selects that row, or may draw a rectangle) |
| A menu or a dialog opens (not the box's own menu); the window is deactivated | Is committed |
| **Esc**, `cancelEdit()`                        | Is cancelled   |
| `setItemCount()`, `refresh()`                  | Is cancelled: the row's number may mean another item now |
| The edited column is removed or hidden         | Is cancelled   |
| `refreshRows()`, also over the edited row; the wheel, a scroll bar; a press in the box | Goes on |

- **`onEditCommitted(row, column, text)`** runs for a committed edit whose
  text isn't what the box started with. An empty one is passed on like any
  other, for the app to judge. `text` is valid during the call.
- **`onEditUnchanged(row, column)`** runs instead for a committed edit whose
  text is what the box started with. There is nothing to store; it is for
  what waited until the edit was over, as reading the rows again.
- **`onEditCancelled(row, column)`** runs for a cancelled edit.

Each is optional, and every edit ends with one of them.

The edit is over before they run: the box is gone, `isEditing()` is false,
and after Enter or Esc the list view has the focus. So `onEditCommitted` may
open a message box, change the rows, or call `beginEdit()` again for the same
cell with the text it refused, as above. After Enter and `commitEdit()` it
runs at once. Where the edit ended in the middle of the window's own work
(the focus moving, a press, a menu opening), it runs as soon as the window
has dealt with that input, before the next one; if the rows changed in
between (`setItemCount()`, `refresh()`), the text is nobody's any more and
`onEditCancelled` runs instead.

`isEditing()`, `editingRow()` (a `std::optional<size_t>`) and
`editingColumn()` (-1 while not editing) tell what is being edited. Columns
inserted or removed before the edited one move its index, as they move the
others'.

## Drag and drop

With `onDragStarting`, a press on a row that moves further than the system's
drag distance drags the selected rows, with the left or the right button;
with `onDragOver` and `onDrop`, the list view takes drops, from the
application and from other programs. See [Drag and drop](drag-and-drop.md).

```cpp
list->onDragStarting = [&](bool rightButton) -> std::optional<velo::DragData> { ... };
list->onDragFinished = [&](const velo::DropResult& result) { ... };
list->onDragOver     = [&](const velo::DragOver& drag) -> velo::ListView::DropFeedback { ... };
list->onDragLeave    = [&] { ... };
list->onDrop         = [&](const velo::DragOver& drag, velo::DropEffect effect) -> velo::DropResult { ... };
```

- A press on an unselected row selects only it, then drags it; a press on a
  selected row drags the whole selection, and the release after a drag
  leaves the selection alone. While `onDragStarting` is set, Ctrl+press on a
  selected row unselects it on the release rather than on the press. A press
  on the background starts no drag of rows: it may
  [draw a rectangle](#selecting-by-dragging-a-rectangle). With
  [`rectfromunselected`](#from-a-row-that-isnt-selected), so does a left
  press on an unselected row, and only selected rows are dragged. A press
  that [`onItemPressed`](#taking-a-press-on-a-cell) takes drags nothing.
- `onDragOver` answers with the effect and, in `row`, the row that shows the
  drop highlight (an accent outline); `dropRow()` tells which has it.
  `setItemCount()` and `refresh()` clear it until the drag is asked again.
- A drag held near the top or bottom of the rows scrolls them.

## Context menus and tooltips

The list view's [context menu](context-menus.md) is for its rows and its
background alike. A right press selects first, as in Explorer: on a row that
isn't selected, only that row; on a selected row, the selection stays; on the
[background](#rows-and-the-background), nothing stays selected. The menu
opens on release, and `contextRow()` tells which case it is:

```cpp
files->contextMenu()->onOpening = [&](velo::Widget&) {
    const std::optional<size_t> row = files->contextRow(); // nullopt: the background
    openItem->setEnabled(row.has_value());
};
```

Shift+F10 and the Menu key open the menu below the focused row, where it is
in view, and `contextRow()` is then the focused row; so it is for the menu's
shortcuts. A command that acts on several files uses `selectedRanges()`. A
right-click focuses the list view, so the keys go on from there.

Since a shortcut's `contextRow()` is the focused row, a command that should
act on the row only when chosen from the menu asks the menu
[how it was invoked](context-menus.md#how-it-was-invoked). Paste goes into a
right-clicked folder, but Ctrl+V into the folder being shown:

```cpp
pasteItem->onClick = [&] {
    const auto row     = files->contextRow();
    const bool intoRow = files->contextMenu()->invocation() != velo::MenuInvocation::Shortcut &&
                         row && model[*row].isDirectory();
    paste(intoRow ? joinPath(current, model[*row].name) : current);
};
```

A cell whose text is cut short shows the whole text as its
[tooltip](tooltips.md), and so does a header. `rowToolTip` gives a row a
tooltip of its own instead, over any of its cells; rows it returns nothing
for go on showing cut texts. `cellToolTip` gives a single cell one, before
the row's, for what its text leaves out, such as a size to the byte; the
views without columns don't ask for it. Where none applies, the list view's own
`tooltip` shows, if it has one. Each cell (or row) is a tooltip target of its
own: moving on to the next one shows its tooltip after the usual delay.

Over the [edit box](#editing-a-cell-in-place), a right-click, Shift+F10 and
the Menu key open the box's Cut, Copy and Paste menu rather than the list
view's, and the cell under it shows no tooltip.

### The header's menu

The header can have a context menu of its own, as in Explorer, where it
picks the columns: "Size column to fit", "Size all columns to fit" and a
checked item for each column. Give it in markup with a `HeaderContextMenu`
beside the `ContextMenu`, or from code with
`setHeaderContextMenu(std::unique_ptr<ContextMenu>)`; `headerContextMenu()`
returns it, null by default. Its items' ids are found with `getById()`, as
a `ContextMenu`'s are.

```xml
<ListView id="files">
    <ListViewColumn header="Name" width="320" />
    <ListViewColumn header="Date taken" visible="false" />
    <ContextMenu>...</ContextMenu>
    <HeaderContextMenu>
        <MenuItem id="mnuFitColumn" header="Size column to _fit" />
        <MenuItem id="mnuFitAll" header="Size _all columns to fit" />
        <Separator />
        <MenuItem id="mnuColName" header="Name" checkable="true" checked="true" />
        <MenuItem id="mnuColDateTaken" header="Date taken" checkable="true" />
    </HeaderContextMenu>
</ListView>
```

Releasing the right button after a right press anywhere on the header opens
it at the pointer, in place of the list view's menu: over a column's header,
over the border between two, over the blank header right of the last column,
and over the [strip](#a-blank-strip-left-of-the-columns) left of the first.
The press decides, wherever the button is released. It opens like any
[context menu](context-menus.md#where-a-menu-opens), in a popup window, with
`ContextMenu::target()` the list view. `contextColumn()` says which column's
header it is for, before `onOpening` runs and afterwards, for the items'
`onClick`:

```cpp
files->headerContextMenu()->onOpening = [&](velo::Widget&) {
    fitColumn->setEnabled(files->contextColumn().has_value());
    for (int i = 0; i < files->columnCount(); ++i) columnItem[i]->setChecked(files->column(i)->isVisible());
};
fitColumn->onClick = [&] { files->autoSizeColumn(*files->contextColumn()); };
```

- `contextColumn()` counts the hidden columns, as `cellText` does: with
  column 1 hidden, the header shown after column 0's is column 2's. A press
  over the border at a column's right that a drag would resize counts as
  that column. Right of the last column and over the strip it is `nullopt`.
  It is kept until the next right press on the header; inserting and removing
  columns keep it on its column, or empty it with its column.
- The press leaves the rows alone: the selection, the focused row, the
  anchor and `contextRow()` stay as they were. It doesn't press the header,
  call `onHeaderClicked` or start a resize. It ends an
  [edit](#editing-a-cell-in-place) in progress, as any press outside the box does.
- Rows and the background keep the list view's menu. So does the keyboard:
  Shift+F10 and the Menu key open the list view's menu for the focused row,
  never the header's, as the header doesn't take the focus. The header
  menu's items' shortcuts don't work while it is closed.
- Without a header menu, a right-click on the header opens the list view's
  menu, with `contextRow()` empty, as on the background, and `contextColumn()`
  stays as it was.
- Only the details view has a header, so the other views never open it.

## Markup

| Element          | Attributes (default)                                     |
| ---------------- | -------------------------------------------------------- |
| `ListView`       | `compact` (`false`), `detailsinset` (0, from 0 to 1000), `singleselect` (`false`), `rectfromunselected` (`false`), `view` (`details`, `icons`, `list` or `tiles`), `iconsize` (48, from 16 to 256), `tilecolumns` (column indexes such as `2,3`), `vscroll` (`auto`), `hscroll` (`auto`), `scrollstep` (48), `smoothscroll` (`false`), `smoothscrolltime` (120), and the common attributes; contains `ListViewColumn`s, a `ContextMenu` and a `HeaderContextMenu` |
| `HeaderContextMenu` | `id`; contains `MenuItem`s and `Separator`s, as a `ContextMenu`: the [header's menu](#the-headers-menu). At most one |
| `ListViewColumn` | `header`, `width` (120), `minwidth` (32), `align` (`left`, `center` or `right`), `resizable` (`true`), `secondary` (`false`), `visible` (`true`) |

A `ListViewColumn` takes only the attributes in the table and has no `id`:
reach it with `ListView::column(index)`. A `ListViewColumn` outside a
`ListView`, or anything but `ListViewColumn`s, a `ContextMenu` and a
`HeaderContextMenu` inside one, is an error, as is a `HeaderContextMenu`
anywhere else. Rows can't be declared in markup: they come from the callbacks.

## Performance

Measured with `velo_bench` (see [Benchmarks](benchmarks.md)), 1,000,000 rows
of 4 columns in an 800x600 compact list view, about 28 rows in view:

| Operation                                     | Software | Direct3D |
| --------------------------------------------- | -------- | -------- |
| `setItemCount()`, 100 or 1,000,000 rows       | ~150 ns  | ~150 ns  |
| Repaint, nothing changed                      | ~30 µs   | ~35 µs   |
| Select all, repaint                           | ~95 µs   | ~125 µs  |
| Scroll a row, repaint                         | ~0.2 ms  | ~0.12 ms |
| Scroll a page, or jump anywhere, repaint      | ~1.5 ms  | ~2.2 ms  |

A page of new rows costs about 13 µs per cell, nearly all of it rendering
the text; rows that stay in view keep theirs. While nothing changes, the
window sleeps as any other.

The other views, with the same 1,000,000 items in 800x600 and a 256x192
picture as every item's thumbnail:

| Operation                                   | Software | Direct3D |
| ------------------------------------------- | -------- | -------- |
| `setItemCount()`, Icons or Tiles            | ~0.6 µs  | ~0.6 µs  |
| `setItemCount()`, List (measures the columns in view) | ~0.5 ms | ~0.5 ms |
| Repaint, nothing changed: Icons 48 px, 40 in view | ~75 µs | ~80 µs |
| Repaint, nothing changed: List, about 100 in view | ~130 µs | ~190 µs |
| Scroll a page, repaint: Icons 48 px         | ~1.2 ms  | ~1.2 ms  |
| Scroll a page, repaint: Icons 256 px        | ~0.2 ms  | ~0.2 ms  |
| Scroll a page, repaint: Tiles               | ~0.45 ms | ~0.5 ms  |
| Scroll a page, repaint: List                | ~2.9 ms  | ~4.3 ms  |

A page of icons costs about what a page of rows does, less for larger
icons, as fewer fit; most of it is rendering the names. Making the pictures
is the app's. Names are wrapped, and the List view's columns measured, for
the items in view only.

## Limitations

- At most 10,000,000 rows (`kMaxItemCount`; `setItemCount()` cuts off the
  rest), so that the rows' whole height fits 32-bit pixel coordinates at any
  scale up to 600%: 1,000,000 rows at 300% are 96,000,000 pixels tall.
- One row height for all rows (regular or compact), and one line of text in
  one font per cell: no bold or italic rows, no wrapping.
- A [tree](#a-tree-with-columns) has no key that expands everything under a
  row, and a drag held over a collapsed row doesn't expand it.
- An icon per row, before the first column; no icons in other cells, no
  check boxes, groups or custom-drawn cells.
- The other views: no content view, no groups, and no overlays (shortcut
  arrows, status badges) drawn by the list view: draw them into the image.
  The grid's cells are left-aligned, not spread across the width. Items
  can't be arranged by hand. Their names are one paragraph: a line break in
  a name doesn't break the line.
- The List view measures a column when it first comes into view: until then
  its width is a guess (160 px), so the horizontal bar's thumb can change
  size as columns are measured; the content in view never moves. It needs
  the horizontal bar (`hscroll` other than `disabled`) to scroll, and the
  grid views the vertical one.
- Icons over the whole height of the grid views fit 32-bit pixel
  coordinates: 10,000,000 items of 256 px icons in a narrow view at a high
  scale don't all show (as in details, the 1,000,000 of a large folder do).
- An edit starts from code only (`beginEdit()`), and the list view doesn't
  go on to the next row's by itself: it tells the app of a slow second click
  and of Tab. The text isn't checked while it is typed, and the box edits
  one line of plain text from the left, also in a right-aligned column.
- A rectangle is drawn with the left button only, from the background (and
  with `rectfromunselected` from rows that aren't selected, never from
  selected ones), and not in a single-select list view. Rows always end at their last
  column: there is no option for rows across the whole view.
- Columns are resized and reordered, and the header's menu opened, with the
  mouse only, not from the keyboard, as the header doesn't take the focus.
- A double-click on a column's border fits it to the rows in view, not to
  all rows.
- Type-ahead matches at the start of the first shown column (the name) only,
  and doesn't show what was typed. An input method's composition shows in
  the input method's own window, if it has one, not in the list view.
- Rows can't be disabled one by one; `dimmed` only changes how a row looks.
