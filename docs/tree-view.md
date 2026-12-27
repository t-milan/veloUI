# Tree views

```xml
<ScrollViewer>
    <TreeView id="tree">
        <TreeViewItem text="Documents" icon="folder.svg" expanded="true">
            <TreeViewItem id="itemLetters" text="Letters" selected="true" tooltip="Sent and received" />
            <TreeViewItem text="Reports" enabled="false" />
        </TreeViewItem>
        <TreeViewItem id="itemNetwork" text="Network" hasunrealizedchildren="true">
            <ContextMenu>
                <MenuItem id="mnuRefresh" header="_Refresh" />
            </ContextMenu>
        </TreeViewItem>
    </TreeView>
</ScrollViewer>
```

```cpp
auto* tree = window.getById<velo::TreeView>("tree");
tree->onSelectionChanged = [&] { std::cout << tree->selectedItem()->text() << "\n"; };
tree->onItemClicked      = [&](velo::TreeViewItem& item) { show(item); };     // Every press on a row
tree->onItemInvoked      = [&](velo::TreeViewItem& item) { open(item); };     // Enter, double-click
tree->onExpandedChanged  = [&](velo::TreeViewItem& item) { remember(item); }; // By the user
tree->onExpanding        = [&](velo::TreeViewItem& item) {                    // Before the user expands it
    if (item.id == "itemNetwork" && item.itemCount() == 0) {
        for (const auto& host : findHosts()) item.addItem(host);
    }
};

velo::TreeViewItem& music = tree->addItem("Music");
music.addItem("Jazz").setIcon(velo::loadIcon("note.svg"));
tree->setSelectedItem(&music.addItem("Blues")); // From code: expands Music, scrolls to it, no callbacks
music.setExpanded(false);                        // Selects Music: Blues is hidden now
std::unique_ptr<velo::TreeViewItem> jazz = music.removeItem(0);
tree->expandAll();
```

A `TreeView` shows a hierarchy of `TreeViewItem`s, one row each, like
Windows 11's tree view. An item's items show below it, indented 20 px per
level, while it is expanded; a chevron before its text points right while it
is collapsed and down while it is expanded. Items without items have no
chevron but keep its room, so the texts of an item's items line up. Each row
is 32 px tall (20 px in a [compact](#compact) tree view) and holds the
chevron, an optional 16 px icon and the text.

An item has one text. For a tree with more columns, such as folders with
their sizes, use a [list view with levels](list-view.md#a-tree-with-columns).

One item at a time is selected: its row is shaded and marked with an accent
bar (grey while the window isn't active), and the row under the pointer is shaded too. While the tree view has the
focus and focus rings show, the selected row has one.

## Compact

```xml
<TreeView id="outline" compact="true"> ... </TreeView>
```

`compact="true"` (`setCompact(true)`) packs more rows into the same height,
for a long tree in a narrow pane such as a document outline: the texts are
in the 13 px caption font (bold ones in its semibold, `CaptionStrong`)
rather than the 16 px body font, rows are 20 px tall rather than 32, and
everything across is tighter:

|                                          | Regular | Compact |
| ---------------------------------------- | ------- | ------- |
| Row height                               | 32      | 20      |
| Indent per level                         | 20      | 16      |
| Room for the chevron                     | 24      | 16      |
| Chevron                                  | 12      | 8       |
| Between the icon and the text            | 8       | 4       |
| Before the first chevron, after the text | 8       | 4       |
| Selected row's accent bar                | 16      | 12      |
| Close button                             | 20      | 16      |

Icons stay 16 px. `TreeView::kRegular` and `kCompact` hold the two sets of
sizes.

## Size and scrolling

A tree view is as tall as its shown rows and as wide as its widest, so put it
in a `ScrollViewer` to scroll a long tree. It only draws the rows in view,
so a tree with thousands of items costs no more to repaint than a short one.
Moving the selection with the keyboard, `setSelectedItem()` and
`bringIntoView()` scroll the scroll viewers around the tree view to the
selected row; when expanding items has to make room first, the scrolling
waits for the next layout, so the new rows are in place. Tabbing into a tree
view scrolls to its selected row, not to its top. With `hscroll="auto"` on the
scroll viewer, rows wider than the view scroll sideways too; otherwise a text
too long for its row is cut short with an ellipsis ("…"), as in a narrow side
pane. To show the whole text, give the item a tooltip with it.

## Mouse and keys

- **Mouse**: pressing a row selects it, focuses the tree view and calls
  `onItemClicked`, also when the row was selected already. Pressing a
  chevron expands or collapses its item without selecting it. Double-clicking
  a row expands or collapses it and calls `onItemInvoked`. A right-click
  doesn't select: it opens the context menu of the item under it.
- **Double-clicks** pair up as in Windows: a left press is the second of a
  double-click when the press right before it was on the same item, within
  the system's double-click time and distance, and was not itself the
  second of a double-click. In one fast run of presses on an item (SDL
  counts on in `SDL_MouseButtonEvent::clicks`: 1, 2, 3, 4...), presses 1
  and 2, 3 and 4 are two double-clicks. A press on another item, a chevron,
  below the rows, with another button or elsewhere in the window starts
  again, and so does removing the item pressed: the next press is a first
  one, even if another item has its place.
- **Up/Down** select the previous or next row, **Home/End** the first or last,
  and **PgUp/PgDn** a page of rows up or down (as many as the scroll viewer
  shows). At either end they do nothing, so the scroll viewer doesn't scroll
  instead; Ctrl with an arrow key is left to it.
- **Right** expands the selected item, or if it is expanded selects its
  first item. **Left** collapses it, or if it is collapsed selects its parent.
- **+** and **-** (on the keypad or the main keyboard) expand and collapse the selected item;
  **\*** on the keypad expands it and every item under it.
- A **letter or digit** selects the next row whose text starts with it,
  wrapping around.
- **Enter** calls `onItemInvoked` for the selected item, if it is set;
  without a handler, Enter is left for the dialog's default button.
- With nothing selected, the first key selects the first row. The keys skip
  disabled rows.

Collapsing an item that holds the selected item, by the user or from code,
selects the collapsed item, as in Windows.

## Drag and drop

With `onDragStarting`, a press on a row that moves further than the system's
drag distance drags that item, with the left or the right button; with
`onDragOver` and `onDrop`, the tree view takes drops. See
[Drag and drop](drag-and-drop.md).

```cpp
tree->onDragStarting = [&](velo::TreeViewItem& item, bool rightButton) -> std::optional<velo::DragData> { ... };
tree->onDragFinished = [&](const velo::DropResult& result) { ... };
tree->onDragOver     = [&](const velo::DragOver& drag) -> velo::TreeView::DropFeedback { ... };
tree->onDragLeave    = [&] { ... };
tree->onDrop         = [&](const velo::DragOver& drag, velo::DropEffect effect) -> velo::DropResult { ... };
```

- While `onDragStarting` is set, a left press on a row doesn't select the
  item or call `onItemClicked`: the release does, over the same row, if no
  drag began. Dragging a folder so doesn't navigate to it. The chevron and
  the second press of a double-click act on the press, as ever.
- `onDragOver` finds the item with `itemAt(drag.at.x, drag.at.y)` and
  answers with the effect and, in `item`, the item that shows the drop
  highlight (an accent outline); `dropItem()` tells which has it. An effect
  of none shows no highlight.
- To drop between items, as when the user reorders them, it answers
  `place = Before` or `After` the item: an insertion line in the accent color
  then shows in the gap above or below its row instead of the highlight,
  from the start of the item's icon (its level's indent) to the row's right
  edge. `dropPlace()` tells which it is, and `dropLineRect()` where the line
  is. Before an item and after the one above it are the same gap.
- A drag held over a collapsed item with a chevron for about a second
  expands it, with `onExpanding` and `onExpandedChanged`, but not while the
  answer is `Before` or `After` it; held near the top or bottom of the
  scroll viewer around the tree, it scrolls.

A pane of pinned folders the user reorders answers by the half of the row
the pointer is in:

```cpp
using Place = velo::TreeView::DropPlace;

pins->onDragOver = [&](const velo::DragOver& drag) {
    velo::TreeView::DropFeedback feedback;
    feedback.item = pins->itemAt(drag.at.x, drag.at.y);
    if (!feedback.item || drag.source != pins) return feedback;
    const SDL_Rect row = pins->rowRect(*feedback.item);
    feedback.place     = drag.at.y < row.y + row.h / 2 ? Place::Before : Place::After;
    feedback.effect    = velo::DropEffect::Move;
    return feedback;
};
pins->onDrop = [&](const velo::DragOver&, velo::DropEffect) {
    movePin(draggedPin, *pins->dropItem(), pins->dropPlace()); // Still set during onDrop
    return velo::DropResult{velo::DropEffect::Move, true};
};
```

[Drag and drop](drag-and-drop.md#between-tree-items) has more, with files
dragged in from elsewhere dropped either between the pins or into one.

## Callbacks

`onSelectionChanged`, `onExpandedChanged` and `onItemInvoked` run after the
user's changes, not after changes from code (`setSelectedItem()`,
`setExpanded()`, `removeItem()`...). A collapse by the user that moves the
selection calls `onExpandedChanged` and then `onSelectionChanged`.

`onSelectionChanged` runs for every arrow key, so it suits a preview that
follows the keys. To act only on a deliberate choice, such as jumping to a
bookmark in a document outline, use `onItemClicked`, which runs for each
left press on a row (after `onSelectionChanged`, if the press selected it),
together with `onItemInvoked` for Enter:

```cpp
tree->onItemClicked = [&](velo::TreeViewItem& item) { goTo(item); };
tree->onItemInvoked = [&](velo::TreeViewItem& item) { goTo(item); };
```

A double-click calls `onItemClicked` for both presses, then toggles the item
and calls `onItemInvoked`; if `onItemClicked` selects another item or removes
this one, the double-click does nothing more.

`onExpanding` runs before the user expands an item, so a tree can fill
itself as it is opened, such as a folder's contents. Give such an item
`hasunrealizedchildren="true"` (`setHasUnrealizedChildren(true)`) so it shows
a chevron before it has any items. Expanding it by the user clears the flag;
if `onExpanding` added no items, the item stays collapsed and its chevron
goes. `onExpanding` may add, change and remove other items, but must not
remove the item it was called for. `*` on the keypad calls it for every item
it expands, as Windows does, so it can load a whole subtree.

## Items

Items are widgets, which gives them what widgets share:

- an `id`, for `getById<velo::TreeViewItem>()`;
- a **tooltip** and a **context menu** that show over the item's row, not
  over the rows of its items. Over a row whose item has none, the tree view's
  apply. Shift+F10 and the Menu key open the selected item's menu (or the
  tree view's, for that item) below its row; `ContextMenu::target()` is the
  item either way;
- `enabled="false"` (`setEnabled(false)`): the item and the items under it
  are greyed out and can't be selected, expanded or collapsed by the user.
  From code they still can.
- `closable="false"` (`setClosable(false)`): omits the close button from the
  item's row when the tree view has `closebuttons="true"` (`setCloseButtons(true)`).

With `setCloseButtons(true)`, each closable row gets a close button at its
right end (text is ellipsized before it). Clicking a close button, or
middle-clicking a closable row, calls `onItemCloseRequested(item)` without
selecting the item, expanding or collapsing it, or taking focus. The app decides
what closing does (for example removing the item or closing a window it
represents). `closeButtonRect(item)` and `closeButtonAt(x, y)` report the close
button's bounds in window coordinates.

Add items with `addItem()` and `insertItem()`, on the tree view for top-level
items or on an item for the items under it, and remove them with
`removeItem()` and `clearItems()`, not with `addChild()` and `removeChild()`.
Removing an item lets the window go of it as `Widget::removeChild()` does
(its tooltip, context menu, id...). If the selected item was in it, the next
item at its level is selected, or else the one before, or else its parent.
An item that was taken out can be added again, to this tree view or another.

An item's text can be **bold** (`bold="true"`, `setBold(true)`, in the
BodyStrong text style's font, or CaptionStrong's in a compact tree view), *italic* (`italic="true"`, `setItalic(true)`)
or both, and have a **color** of its own (`color="#C42B1C"`,
`setTextColor()`; `std::nullopt` goes back to the theme's), as PDF bookmarks
can. A fixed color stays the same in every theme, so pick one that reads on
both light and dark backgrounds. A disabled item is greyed out regardless.
Italics come from the font family's italic files where VeloUI knows them
(Segoe UI's, also with Segoe UI Variable, which has none), and otherwise
from SDL_ttf slanting the regular glyphs.

Icons are drawn in their own colors, at reduced opacity while disabled. With
`monochromeicons="true"` (`setMonochromeIcons(true)`) the tree view draws
every icon's shape in the text color instead, so monochrome icons follow the
theme. Icons load like an `IconButton`'s; see
[Icon buttons](toolbars.md#icon-buttons).

## Markup

| Element        | Attributes (default)                                       |
| -------------- | ---------------------------------------------------------- |
| `TreeView`     | `monochromeicons` (`false`), `compact` (`false`), `closebuttons` (`false`), and the common attributes; contains `TreeViewItem`s |
| `TreeViewItem` | `text`, `icon` (none), `expanded` (`false`), `selected` (`false`), `hasunrealizedchildren` (`false`), `bold` (`false`), `italic` (`false`), `color` (the theme's text color, or `#RRGGBB`), `closable` (`true`), `id`, `enabled` (`true`), `tooltip`; contains `TreeViewItem`s and a `ContextMenu` |

A `TreeViewItem` takes only the attributes in the table: sizes, margins and
alignment are the tree view's. At most one item of a tree view can be
`selected`; the tree view scrolls to it when first laid out. A
`TreeViewItem` outside a `TreeView`, or anything but `TreeViewItem`s and a
`ContextMenu` inside one, is an error.

## Limitations

- One selected item at a time; no multiple selection or check boxes.
- Items can't be renamed in place. Reordering them by dragging is the app's:
  the tree view shows where the drop goes (above), and the app moves the
  item in `onDrop`.
- No lines connecting the items, and no row heights but the regular and
  compact ones.
- Items can't be hidden (`setVisible()`); remove them instead.
- The tree view doesn't scroll by itself: put it in a `ScrollViewer`.
