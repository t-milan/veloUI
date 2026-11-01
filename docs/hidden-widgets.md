# Hidden widgets

```xml
<Grid columns="240,auto,*">
    <ScrollViewer id="outline" column="0" visible="false">
        <TreeView id="bookmarks" />
    </ScrollViewer>
    <GridSplitter id="outlineSplitter" column="1" visible="false" />
    <ScrollViewer id="pages" column="2" />
</Grid>
```

```cpp
// Shows the outline pane for documents that have bookmarks, and lets a toggle hide it
void showOutline(velo::Window& window, bool show) {
    window.getById<velo::Widget>("outline")->setVisible(show);
    window.getById<velo::Widget>("outlineSplitter")->setVisible(show);
}
```

`visible="false"` or `setVisible(false)` hides a widget and everything inside
it. `isVisible()` is false for a widget that is hidden itself or sits inside a
hidden one; showing the panel again shows its contents, apart from those
hidden on their own. A hidden widget:

- takes no space: it measures as nothing, a `StackPanel` leaves out the
  spacing next to it, and a `Grid` row or column whose widgets are all hidden
  collapses (see below);
- isn't drawn;
- takes no clicks, wheel or hover, and can't be focused: Tab skips it and
  `setFocus()` returns false for it;
- lets go at once of a press or drag in progress, as a disabled widget does;
- loses the focus, if it has it, to the next tab stop (to nothing if there is
  none), before the window handles any more input;
- closes its tooltip and its context menu, if they are open;
- isn't clicked by Enter or Esc as the default or cancel button.

Hiding a widget keeps it in the tree, with its state, its id and its
callbacks: showing it again puts it back where it was. To take a widget out
for good, use `removeChild()`.

## Collapsing grid tracks

A `Grid` row or column that holds widgets, all of them hidden, collapses
whatever its size: a fixed `240` column as much as an `auto` one. It takes
no space, and no spacing either, so the shown tracks close up as if it
weren't there. In the example above, hiding the outline and its splitter
gives the pages the whole width. The column keeps its size for when they come
back, including a width the user dragged it to with the
[`GridSplitter`](layout.md#grid-splitters).

A track that holds nothing keeps its size: an empty column is still a gap.
A widget spanning several tracks counts in each of them: while it is shown,
none of them collapses, and once it is hidden, those that hold no other
shown widget do.

## Limitations

- Tab items and tree view items can't be hidden: remove a tab
  (`TabControl::removeTab()`) or an item (`removeItem()`) instead. Markup
  rejects `visible` on a `TabItem`, and a `TreeViewItem` doesn't take it.
- Hiding and showing is instant: nothing fades or slides.
