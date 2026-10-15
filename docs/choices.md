# Check boxes, radio buttons and combo boxes

```xml
<ComboBox id="cmbSize" placeholder="Pick a size" selectedindex="1">
    <Item text="Small" />
    <Item text="Medium" />
    <Item text="Large" />
</ComboBox>
<CheckBox id="chkWrap" text="Wrap long lines" checked="true" />
<RadioButton id="optLf" text="LF" group="eol" checked="true" />
<RadioButton id="optCrLf" text="CRLF" group="eol" />
```

```cpp
auto* size = window.getById<velo::ComboBox>("cmbSize");
size->onSelectionChanged = [&] { std::cout << size->selectedText() << "\n"; };
size->addItem("Huge");                 // Lays out again: the items decide the width
size->setSelectedIndex(3);             // From code: no callback

auto* wrap = window.getById<velo::CheckBox>("chkWrap");
wrap->onChanged = [&] { std::cout << (wrap->isChecked() ? "on\n" : "off\n"); };

auto* crlf = window.getById<velo::RadioButton>("optCrLf");
crlf->onChecked = [&] { std::cout << "CRLF\n"; };
crlf->setChecked(true);                // Unchecks LF
```

**Check boxes and radio buttons** draw a 20 px box or circle followed by
their text, checked in the theme's accent color like Windows 11's. They are
left-aligned by default, so only the mark and its text take clicks. A click,
or Space while focused, toggles a check box or checks a radio button; Enter
is left to the default button. `onChanged` and `onChecked` run after the
user's changes, not after `setChecked()`.

Checking a radio button unchecks the others in its group. Radio buttons with
the same `group` form a group wherever they are in the window; those without
one form a group with the other ungrouped radio buttons of the same parent.
A group is a single tab stop, its checked button (or its first, while none is
checked), and the arrow keys move to the previous or next button of the group
and check it, as in native dialogs. Markup should check at most one button
per group.

**Combo boxes** pick one item of a list, like a native drop-down list (the
text can't be edited). The box shows the selected item, or the placeholder
while nothing is selected, and is as wide as its widest item unless given a
`width` or stretched.

- **Mouse**: pressing the box opens the list and pressing it again closes it.
  An item is picked on release over it, so press-drag-release works. A press
  anywhere else just closes the list. The wheel scrolls a long list.
- **Keys while closed**: Up/Down, Home/End and PgUp/PgDn select another item
  without opening the list, and a letter or digit selects the next item
  starting with it. Space, F4 and Alt+Down/Up open the list.
- **Keys while open**: the same keys move the highlight. Enter, Space, F4 and
  Alt+Down/Up pick the highlighted item, Tab picks it and moves on, and Esc
  closes the list without picking anything (and without reaching the cancel
  button). Shortcuts and menu access keys close the list and work as usual.
- The list opens in a popup window, like menu dropdowns: below the box, above
  it if it doesn't fit below, otherwise on the side with more room. It shows
  up to 10 items and scrolls to keep the highlighted one in view; a thin
  thumb shows where in the list it is. The selected item is marked with an
  accent bar.
- `onSelectionChanged` runs after the user picked another item, once the
  list has closed, not after `setSelectedIndex()` or `setItems()`.

## Limitations

- Combo boxes can't be edited and have no disabled items; their lists scroll
  with the keys and the wheel, but the scroll thumb can't be dragged. Typing
  a letter matches only the first character of items, and only ASCII.
- Check boxes have no third (indeterminate) state.
