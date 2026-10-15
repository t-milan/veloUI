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

- **Wheel**: 48 px per notch, and smooth scrolling from touchpads.
  Shift+wheel scrolls sideways. The wheel scrolls the innermost scroll viewer
  under the pointer that can still move that way, so a list inside a
  scrolling page scrolls first and the page takes over at its end.
- **Keys**: Up/Down and Left/Right scroll 48 px, PgUp/PgDn a page (less 48
  px, so a little stays in view), Home/End to the top and bottom. They go to
  the scroll viewers around the focused widget, innermost first, once the
  widget, menu shortcuts, Tab and the default and cancel buttons have passed
  on them, and before `Window::onKeyDown`. A focused text box keeps
  Left/Right and Home/End; a combo box keeps the arrows. With nothing
  focused, the window's first scroll viewer gets them.
- **Focus**: moving the focus with the keyboard (Tab, arrows between radio
  buttons) or `Window::setFocus()` scrolls the focused widget into view, in
  every scroll viewer around it. Clicking a partly hidden widget focuses it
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

Scrolling only moves the content, without measuring it again, and repaints
skip widgets that are scrolled out of view. Widgets draw in window
coordinates and a scroll viewer clips them to its viewport; a custom widget
that clips its own drawing must use `velo::ClipScope`, which narrows the clip
already set, rather than `SDL_SetRenderClipRect`, which would replace it.
A custom container that clips its children overrides `childClip()`, so
clicks outside it don't reach them.

## Limitations

- Scroll viewers jump rather than animate, and scroll bars have no arrow
  buttons; holding a press on the track pages once, not repeatedly.
- Dragging a selection or a pressed button past the edge doesn't scroll.
- A scroll viewer doesn't take focus itself.
- The content is measured whole, so very long lists cost layout time for
  every item (repaints only draw what is in view).
