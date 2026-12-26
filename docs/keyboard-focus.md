# Keyboard focus

Each window has at most one focused widget, which gets key presses first.
Buttons, text boxes, check boxes, radio buttons, combo boxes, tab controls
and tree views take focus; labels and panels don't.

- **Tab** and **Shift+Tab** move through the tab stops in markup order (not
  by position on screen), wrapping around. `tabstop="false"` leaves a widget
  out; it can still be focused by clicking it. A group of radio buttons is a
  single tab stop, and the arrow keys move within it.
- **Clicking** a widget that takes focus focuses it. Clicking anything else
  leaves the focus where it was.
- **Disabled widgets** take no focus, and Tab skips them (see
  [Disabled widgets](disabled-widgets.md)).
- **Focus rings** appear once the keyboard moves focus and disappear when a
  click focuses a widget, as on Windows. A widget isn't `isFocused()` while
  its window is inactive; the window remembers it and restores it.
- **Dialogs** start on their first tab stop; top-level windows start with
  nothing focused.
- **Buttons**: Space presses the focused button and clicks it on release
  (moving the focus away first cancels), Enter clicks it at once.
- **Default and cancel buttons**: Enter clicks the `default="true"` button,
  unless the focused widget uses Enter itself (a focused button clicks
  itself instead). Esc clicks the `cancel="true"` button. The default button
  is filled with the theme's accent color (in the classic theme, it has a
  stronger border instead).

A key press goes to the first of these that uses it:

1. An open menu or context menu, or the menu bar when it has keyboard focus
2. `Window::onPreviewKeyDown`, for keys that should work the same wherever the
   focus is, even if the focused widget uses them (a list view takes
   Ctrl+PgUp/PgDn, say). It gets every key press, so return `true` only for
   those
3. The focused widget. This comes before menu shortcuts, so a widget keeps
   keys it uses (a text box keeps `Del` even if an Edit menu declares it).
   Left Alt always goes to the menu bar.
4. Shortcuts of the context menus of the focused widget and those around it,
   innermost first (see [Context menus](context-menus.md))
5. Menu shortcuts, Alt and F10
6. Shift+F10 and the Menu key, which open the context menu of the focused
   widget or the one around it
7. Ctrl+Tab, Ctrl+PgUp/PgDn and the like for the tab controls around the
   focused widget, innermost first (see [Tabs](tabs.md))
8. Tab and Shift+Tab
9. Enter and Esc for the default and cancel buttons
10. Scroll keys for the scroll viewers around the focused widget (see
    [Scrolling](scrolling.md))
11. `Window::onKeyDown`

Text input follows its key press: if the key went to a menu, a menu
shortcut, `onPreviewKeyDown` or `onKeyDown` (which returned true), its text
isn't typed.

From code, `focusedWidget()` returns the focused widget, `setFocus(widget)`
focuses one (or clears the focus with `nullptr`), and `moveFocus()` does what
Tab does.

Custom widgets take focus by overriding `acceptsFocus()` and `handleKey()`,
which returns whether the widget used the key. A widget that edits text also
overrides `wantsTextInput()` and `handleTextInput()`, and one with timed
state (like the caret) overrides `nextTick()` and `tick()`: the event loop
sleeps until the focused widget's next tick is due. `inTabOrder()` takes a
widget out of the Tab order for the moment (radio buttons use it), and
`passFocus()` hands the focus to another widget from `handleKey()`.
`takesFocusAt()` limits where a click focuses the widget (a tab control only
takes focus from its tabs), and `textInputArea()` says where input method
windows should appear, the bounds by default. A widget that takes text only
to find things by it, as a list view's type-ahead does, returns false from
`textInputShowsKeyboard()`: its window then asks SDL for no on-screen
keyboard. A widget that draws and drives a
widget of its own outside the tree, as the tab control does with its rename
box and the list view with its edit box, gives it the focus state with
`setFocusOf()`. `focusChanged()` runs while the window is moving the focus,
where the app's code can't safely move it again or open a dialog: a callback
raised from there goes through `notifyLater()`, which runs it once the window
has dealt with the input at hand. `focusLeft()` runs when the widget stops
being the window's focused widget, also while the window is inactive, and
not when the window is only deactivated, which `focusChanged(false)` can't
tell apart: a breadcrumb bar's text box ends its edit there, and so keeps it
while another program is in front. A container that hides some
of its children, as a tab control hides its other pages, returns false from
`showsChild()` for them, and the window then moves the focus off them.
`focusRect()` is the part of the widget that getting the focus scrolls into
view, the bounds by default; a tree view returns its selected row, so tabbing
into a long tree doesn't scroll to its top.

A focused widget can also show a popup, as the combo box does with its list:
`popup()` returns its rect while it is open, and `renderPopup()` draws it.
The window shows it in the same kind of popup window as menu dropdowns
(inside the window if it can't create one), sends the widget all mouse input
while it is open, tells it where popups may go with `setPopupArea()`, and
closes it with `closePopup()` when a menu or dialog opens. A press outside
the popup only closes it, as with a combo box's list, unless the widget's
`popupPassesPresses()` returns true: the window then closes it and deals
with the press as if no popup had been open, as a text box's
[suggestions](text-boxes.md#suggestions) need.

## Limitations

- Arrow keys don't move between buttons, and the Tab order can't be changed.
