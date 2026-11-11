# Tooltips

```xml
<StackPanel tooltip="Connection settings">
    <Button id="btnTest" text="Test" tooltip="Tries to connect (F5)" />
    <Label text="Server" />  <!-- Shows the panel's tooltip -->
    <TabControl>
        <TabItem header="Advanced" tooltip="Timeouts and retries"> ... </TabItem>
    </TabControl>
</StackPanel>
```

```cpp
auto* test = window.getById<velo::Button>("btnTest");
test->setToolTip("Tries to connect\nLast try: failed"); // Also while it is shown

velo::Application::ToolTipTimes times;
times.initialDelay = 300;
app.setToolTipTimes(times);
```

Every widget element takes a `tooltip` attribute; from code,
`Widget::setToolTip()` sets the text and `toolTip()` returns it. An empty text
means no tooltip.

- **Which**: the innermost widget under the pointer that has a tooltip shows
  it, so a panel's tooltip covers the widgets inside it that have none.
  Disabled widgets show none, and neither do the widgets around them while the
  pointer is over the disabled one. A `TabItem`'s tooltip shows over its tab,
  not over its page (see [Tabs](tabs.md)). Where widgets overlap, it is the
  one on top (see [Overlapping widgets](layout.md#overlapping-widgets)).
- **When**: once the pointer has been over the widget for 500 ms
  (`initialDelay`); moving within the widget doesn't restart that. Moving on
  to another widget while a tooltip is up, or just after, shows the next one
  after 100 ms (`reshowDelay`).
- **Where**: below the pointer, clear of a standard arrow cursor, or above it
  when there's no room below, inside the monitor's work area. It stays where
  it appeared while the pointer moves within the widget. Like menu dropdowns,
  tooltips go in a popup window that never takes focus, so they can extend
  past the window's edges (inside the window if it can't create one).
- **Look**: the caption font (13 px) in the theme's `toolTipText` on
  `toolTipBg`, with a 1 px `toolTipBorder`; lines break at `\n` and to fit
  320 px. On Windows 11 the popup gets the system's rounded corners and
  shadow.
- **Goes away** when the pointer leaves the widget, after 10 s (`duration`;
  0 keeps it up while the pointer stays), and when a mouse button, the wheel
  or a key is pressed. After that it only shows again once the pointer has
  moved on to another widget.
- **Not shown** while a mouse button is held (e.g. dragging a tab), while a
  menu, context menu, combo box list or dialog is open, or in a window that
  isn't active.

Changing a tooltip's text while it is up updates it in place; clearing it
hides it. `Window::toolTipWidget()` and `toolTipRect()` tell which tooltip is
up and where.

A widget's parts can have tooltips of their own, as the cells of a
[list view](list-view.md#context-menus-and-tooltips) do. A custom widget
gets them by calling `setPartToolTips(true)` and overriding
`toolTipAt(x, y, part)`, which returns the text at a point (empty for none)
and a number that tells that part from the widget's others; the window then
treats each part as it treats a widget, hiding the tooltip when the pointer
leaves the part and showing the next part's after the delay. A part that is
a widget of its own, such as a tab, is found with `contextTargetAt()`
instead (see [Context menus](context-menus.md)).

Finding the tooltip under the pointer is a hit test through the widget tree,
done once per batch of mouse events, not per event: about 80 ns for a widget
nine containers deep. While the pointer rests, the event loop sleeps until
the next tooltip is due, so tooltips cost nothing at idle.

## Limitations

- No tooltips on menu items, the title bar's buttons or combo box items.
- A tooltip can't be shown from code.
- Text only: no rich text or images.
