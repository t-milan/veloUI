# Menus

```xml
<Window title="Editor" width="480" height="300">
    <Menu>
        <MenuItem header="_File">
            <MenuItem id="mnuOpen" header="_Open..." shortcut="Ctrl+O" />
            <MenuItem id="mnuSave" header="_Save" shortcut="Ctrl+S" enabled="false" />
            <Separator />
            <MenuItem id="mnuExit" header="E_xit" />
        </MenuItem>
        <MenuItem header="_View">
            <MenuItem id="mnuWrap" header="_Word Wrap" checked="true" />
        </MenuItem>
        <MenuItem header="_Help">
            <MenuItem id="mnuAbout" header="_About" shortcut="F1" />
        </MenuItem>
    </Menu>
    <StackPanel>...</StackPanel>
</Window>
```

```cpp
window.getById<velo::MenuItem>("mnuExit")->onClick = [&] { window.close(); };
window.getById<velo::MenuItem>("mnuAbout")->onClick = [&] {
    velo::showMessageBox(window, "About", "Editor 1.0");
};
```

The menu bar is a 28 px row between the title bar and the content (with
`chrome="system"`, at the top of the client area). Like the title bar, it adds
to the window's declared `height`.

Dropdowns open in a popup window, so they can extend past the window's edges,
like native menus: below their header, shifted left at the right edge of the
screen, and upwards when there's no room below. The popup never takes focus
(the window stays active) and uses SDL's software renderer, so it costs
under a millisecond and a few MB rather than a second GPU renderer. On
Windows 11 it gets the system's rounded menu corners and shadow. If a popup
window can't be created, dropdowns are drawn inside the window instead.

- **`header`**: an underscore marks the access key (`_File`, `E_xit`); `__` is
  a literal underscore.
- **`shortcut`**: shown right-aligned and active whenever no menu is open.
  Modifiers `Ctrl`, `Shift`, `Alt` plus a single character or one of `F1`-`F24`,
  `Enter`, `Esc`, `Space`, `Tab`, `Backspace`, `Del`, `Ins`, `Home`, `End`,
  `PgUp`, `PgDn`, `Up`, `Down`, `Left`, `Right` (case-insensitive). A shortcut
  must match the held modifiers exactly, so `Ctrl+S` doesn't fire on
  `Ctrl+Shift+S`.
- **`enabled="false"`** greys an item out and disables its shortcut; on a
  top-level menu it disables the whole menu. Disabling the open menu from code
  (or the whole menu bar) closes it; disabling the highlighted item clears the
  highlight, so Enter can't run it. A command chosen just before it is
  disabled doesn't run.
- **`checked="true"`** (which implies `checkable`) draws a check mark;
  activating a checkable item toggles `checked` before `onClick` runs.

It behaves like a native Windows menu bar:

- **Mouse.** Pressing a header opens its menu and pressing it again closes it.
  While a menu is open, hovering another header switches to it. An item
  activates when the button is released over it, so press-drag-release works.
  Clicking outside, including on the title bar, only closes the menu.
- **Keyboard.** Tap the left `Alt` key or `F10` to focus the bar (access keys
  are underlined), or press `Alt`+letter to open a menu directly. Right `Alt`
  is left alone, as it is `AltGr` on many keyboard layouts. `Left`/`Right`
  move between menus, `Up`/`Down`/`Home`/`End` between items (skipping
  separators and disabled items), `Enter`/`Space` activate, a letter
  activates the item with that access key, and `Esc` steps back out.
- The menu closes when the window loses focus.

[Context menus](context-menus.md) hold the same `MenuItem`s and `Separator`s
and behave like a dropdown, but open from a right-click or Shift+F10. Their
shortcuts work too, for the focused widget, and come before the menu bar's.

Menu commands run after the closed menu has been repainted, so a command that
blocks (e.g. a native dialog) never shows over a stale dropdown. Items are
`Widget`s, so `getById<velo::MenuItem>()` finds them, and `setEnabled()`,
`setChecked()`, `setHeader()` and `setShortcut()` update the menu at once.

## Limitations

- Menus can't nest (no submenus), and top-level menus must contain items.
- A dropdown taller than the screen doesn't scroll.
