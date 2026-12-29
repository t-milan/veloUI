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
- **`group`** makes the items of one menu with the same group exclusive, like
  radio buttons; see [Exclusive items](#exclusive-items).
- **`bold="true"`** (`setBold(true)`) draws an item's text in a heavier
  font, the caption strong [text style](text-styles.md): for a menu's
  default command, or the item that is the current one, as Explorer shows
  the folder that is on the path.
- **Items of its own** make an item a submenu; see [Submenus](#submenus).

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

## Long menus

A menu whose items need more height than its screen's work area has is cut
to fit, and scrolls. This goes for every menu: the menu bar's dropdowns,
context menus, the dropdown menus of icon buttons and breadcrumb bars, and
submenus.

- An **arrow** shows at each end that has more items, 16 px tall, over the
  items. Holding the pointer on one scrolls that way, an item every 50 ms
  at first and faster the longer it is held; a press on it scrolls a page.
- **The wheel** scrolls three items a notch: the menu under the pointer,
  or, away from the menus, the innermost open one.
- **The keys** bring the highlight into view as they move it: `Up` and
  `Down` (round the ends), `Home` and `End`, and `PgUp` and `PgDn`, which
  move by what the menu shows.
- Scrolling a menu closes a submenu open beside one of its items.

Where the menu goes when it is cut depends on what it opened from. A
right-click's menu takes the height of the work area. A menu that drops
down from something (the menu bar, an icon button, a breadcrumb bar's
chevron, or a context menu opened with the keyboard below its widget) takes
the room below it, or above it if there is more, and never covers it. A
dropdown menu does that too when it fits the work area but neither below
nor above what it drops from, where a context menu goes as low as it fits.
A menu is never wider than the work area either.

Length costs nothing to speak of. Only the items in view are drawn, and of
a long menu only the first 512 items are measured before it opens; the rest
follow while it is open, 1,024 with each frame, and the menu widens if one
of them needs it. A menu of 20,000 file names opens in about 5 ms and draws
its first frame in about 12 ms, where measuring them all first would take
150 ms, and it has measured them all some twenty frames later. The app
still makes a `MenuItem` for each item (about 1 KB, and 17 ms for 20,000);
there is no virtual menu that asks for the items in view.

`scrollOffset()` and `maxScrollOffset()`, on `MenuBar` and `ContextMenu`,
tell how far a menu (or with a level, a submenu) is scrolled and can be, in
pixels; each item's `bounds` are where it shows now.

## Typing to find an item

In a menu none of whose items has an access key, such as a menu of file or
folder names, typing highlights the next item that starts with what was
typed, as in a [list view](list-view.md): letters typed within a second of
each other add up (`do` finds Documents, not Desktop), and a letter typed
again goes on to the next item starting with it. ASCII letters match in
either case. Space is part of the name while one is being typed, and
chooses the highlighted item otherwise, as `Enter` always does. The item
found scrolls into view. In a menu with access keys, a letter chooses the
item with that key, as before.

Give such items their text with **`setText()`**, which takes it as it is:

```cpp
auto item = std::make_unique<velo::MenuItem>("");
item->setText("my_notes");                 // A header would make this "mynotes", with n as access key
```

## Icons

```xml
<MenuItem header="_File">
    <MenuItem id="mnuOpen" header="_Open..." icon="icons/open.svg" monochrome="true" />
    <MenuItem id="mnuOpenWith" header="Open _with" />
</MenuItem>
```

```cpp
// Open with: each app with its icon, which a worker thread reads out of its exe
for (const App& app : apps) {
    auto item = std::make_unique<velo::MenuItem>("");
    item->setText(app.name);
    item->setIcon(iconCache.find(app.exe)); // Null until the worker has it
    openWith->addItem(std::move(item));
}
...
// Later, on the UI thread (Application::post()), with the menu still open
item->setIcon(velo::Image::fromSurface(surface));
```

**`setIcon(image)`** (`icon="..."` in markup, a PNG, BMP or SVG file as an
[icon button](toolbars.md#icon-buttons) takes) draws an image left of an
item's text, centered in the gutter where a check mark goes, 16 logical
pixels square (`MenuItem::kIconSize`, 24 px at 150%). It goes for every
menu: the menu bar's dropdowns, context menus, the dropdown menus of icon
buttons and breadcrumb bars, and submenus. `icon()` returns it; null takes
it away.

- **Its own colors.** The image is drawn as it is, as a full-color app
  icon is, and dimmed while the item is disabled, as its text is.
  `monochrome="true"` (`setIconMonochrome(true)`) draws it as a mask in
  the text's color instead, so a single-color icon follows the theme, as
  an icon button's `monochrome` does.
- **Size.** A bitmap is scaled smoothly to fit, keeping its aspect ratio:
  give it at the size it will show at, or larger (32x32 covers 200%). An
  SVG is rendered sharp at each size.
- **Checked.** A checked item with an icon shows the icon in a frame, as a
  checked icon button does, instead of a check mark or a group's dot.
- **No room.** The gutter is there for every item, so items with and
  without icons line up, and an icon doesn't change the menu's size.
- **Late.** Setting or changing an icon while its menu or submenu is open
  draws it on the next frame; the menu stays where it is, with its
  highlight. Set it on the UI thread, as any widget; a worker hands the
  pixels over with `Application::post()`.
- **Cost.** An icon is not measured, and only the items in view draw
  theirs, so a long menu stays as fast. Each size of an image is rendered
  once per window and kept while the image lives; items can share one
  image (markup loads a file once).

Top-level menus in the menu bar show no icon; in markup they can't have one.

## Exclusive items

```xml
<MenuItem header="_View">
    <MenuItem id="mnuThemeSystem" header="Follow _System" group="theme" checked="true" />
    <MenuItem id="mnuThemeLight" header="_Light" group="theme" />
    <MenuItem id="mnuThemeDark" header="_Dark" group="theme" />
</MenuItem>
```

Items with a `group` are checkable, and the checked one shows a dot instead
of a check mark. Checking one, by activating it or with `setChecked(true)`,
unchecks the others of its group in the same menu; a group of the same name
in another menu is separate. Activating the checked item changes nothing and
doesn't call `onClick`, so `onClick` runs only when the choice changes, after
the check has moved. Code may uncheck the checked item and leave the group
with none. In markup, at most one item of a group in a menu can be
`checked`, and top-level menus can't have a group. Items of context menus
can be grouped the same way.

## Submenus

```xml
<MenuItem header="_View">
    <MenuItem header="_Theme">
        <MenuItem id="mnuThemeSystem" header="Follow _System" group="theme" checked="true" />
        <MenuItem id="mnuThemeLight" header="_Light" group="theme" />
        <MenuItem id="mnuThemeDark" header="_Dark" group="theme" />
    </MenuItem>
    <MenuItem id="mnuStatus" header="_Status Bar" checked="true" />
</MenuItem>
```

An item inside a menu that holds `MenuItem`s and `Separator`s of its own opens
them as a submenu, beside its menu, and shows an arrow where a shortcut would
be. Submenus can hold submenus too. Choosing the item opens its submenu rather
than running a command, so it can't have a `shortcut`, `checkable`, `checked`
or `group` in markup. From code, `addItem()` on any item gives it a submenu,
and `hasSubmenu()` tells whether it has one.

- **Mouse.** Hovering the item opens its submenu after 400 ms, Windows'
  default menu delay; pressing it opens it at once. Hovering another item of
  the menu highlights that item at once, but the open submenu waits as long
  before it closes, so the pointer can cross other items on its way into it.
  Leaving the menus keeps the open submenus. Clicking a command in any of them
  closes them all and runs it; releasing over an item with a submenu doesn't.
- **Keyboard.** `Right`, `Enter`, `Space` or the item's access key opens its
  submenu with the first item highlighted; the keys then act on the submenu.
  `Left` and `Esc` close it again, leaving its item highlighted. In a menu
  bar, `Right` on an item without a submenu moves to the next menu, and
  `Left` in a dropdown to the one before, as before.
- A submenu opens to the right, overlapping its menu's edge by 2 px, with its
  first item level with its item; to the left when there's no room on the
  right, and shifted up at the bottom of the screen.
- Disabled items with submenus are greyed out and don't open. Disabling one
  while its submenu is open closes the submenu. Shortcuts of items in
  submenus work as in any menu, unless an item around them is disabled.

Each open submenu gets a popup window of its own, created when one first
opens at that depth and reused afterwards. If one can't be created, the
submenu still works but isn't shown. Without popups at all, submenus are
drawn inside the window with the dropdown. Context menus, and the dropdown
menus of icon buttons, take submenus the same way.

## Changing items

```cpp
// File > Open Recent: newest first, rebuilt whenever a document opens
void Editor::rebuildRecent() {
    velo::MenuItem* recent = window.getById<velo::MenuItem>("mnuRecent");
    recent->clearItems();
    if (recentFiles.empty()) {
        auto none = std::make_unique<velo::MenuItem>("No recent files");
        none->setEnabled(false);
        recent->addItem(std::move(none));
    }
    for (const std::string& file : recentFiles) {
        velo::MenuItem* item = recent->addItem(std::make_unique<velo::MenuItem>(file));
        item->onClick = [this, file] { openDocument(file); }; // Calls rebuildRecent()
    }
    recent->addItem(velo::MenuItem::separator());
    velo::MenuItem* clear = recent->addItem(std::make_unique<velo::MenuItem>("_Clear Recent Files"));
    clear->onClick = [this] { recentFiles.clear(); rebuildRecent(); };
}
```

The items of a menu or submenu can change at any time:

- **`addItem(item)`** adds at the end, **`insertItem(index, item)`** before the
  item at `index` (at the end if `index` is past it).
- **`removeItem(index)`** takes the item at `index` out, with any items of its
  own, and returns it, so it can go into another menu; out of range it returns
  null. **`clearItems()`** removes them all.
- **`setItems(items)`** replaces them all with a vector of new ones. It is
  the way to fill a menu again while it is open, and to replace thousands
  of items: it takes them in one step, where removing 20,000 one by one
  would take a third of a second.

A removed item is gone from the menu as if it had never been there: its
window lets go of it, `getById()` no longer finds it, its shortcut stops
working, and a command chosen from it that hasn't run yet doesn't run. An
item may remove itself, and the rest of its menu, from its own `onClick`, as
the files above do.

The menu is measured again before it next shows. Items can also change while
the menu is open, e.g. from a timer:

- The highlight stays on its item as items come and go before it. Removing
  the highlighted item clears the highlight (`Down` highlights one again).
- Removing an item whose submenu is open closes that submenu.
- A submenu left without items closes, and its item becomes a command:
  `hasSubmenu()` turns false until it gets items again. Keep at least one item
  in a submenu, such as a disabled "No recent files", to keep it a submenu.
- A top-level menu left without items closes, and doesn't open again until it
  has some.
- Removing a group's checked item leaves the group with none checked.
- `setItems()` keeps the menu open, unless it is given no items: the
  highlight is cleared, the menu scrolls back to its top, and a submenu
  open beside one of the old items closes. So a menu can open at once
  with a disabled "Loading..." and get its items when a worker thread has
  them (see [Filling a menu late](breadcrumb-bar.md#filling-a-menu-late)).
  `clearItems()` and then `addItem()` would close it in between.
- An open menu is laid out again for its new items: it grows or shrinks
  where it is, and moves if it no longer fits there.

Context menus have the same `insertItem()`, `removeItem()`, `setItems()` and
`clearItems()`.

## A widget after the menus

```xml
<Menu>
    <MenuItem header="_File"> ... </MenuItem>
    <TabStrip for="documents" />
</Menu>
```

```cpp
auto* bar = window.document().menu.get();
std::unique_ptr<velo::Widget> old = bar->setTrailing(std::make_unique<velo::Button>("Sync", 60, 24));
```

One widget element in `<Menu>`, other than its `MenuItem`s, or
`MenuBar::setTrailing()` from code, puts a widget in the rest of the row:
right of the last header, to the window's right edge, 28 px tall
(`MenuBar::kHeight`, as tall as compact tabs). It is laid out in that slot like
any widget (it stretches unless it has a size or an alignment), wherever it
is in the markup, and drawn under a dropdown that opens over it.
`trailing()` returns it, and `setTrailing()` replaces it, handing back the
old one (null removes it).

While no menu is open or has the keyboard (`capturesInput()`), it takes the
mouse in its area, the focus, tooltips and context menus as the content's
widgets do; its tab stops come before the content's. While one is, a click
on it only closes the menu. Disabling the menu bar disables it too. A [`TabStrip`](tabs.md#tab-strips) there puts a tab control's
tabs in the menu row, as browsers and editors do.

## A line under the row

```xml
<Menu bottomline="true">
    <MenuItem header="_File"> ... </MenuItem>
    <TabStrip for="documents" />
</Menu>
```

`bottomline="true"` (`MenuBar::setBottomLine(true)`) draws a 1 px line along
the bottom of the whole row, under the menus and the widget after them, in
the theme's `menuBarLine` (the folder tabs' border color in the built-in
themes). The bar stays 28 px tall: the line is its bottom pixel row, and the
widget's slot (`trailingSlot()`) ends above it, so it is 27 px tall.
`bottomLineRect()` gives the line's rect from the last layout.

Folder-style and joined tabs in a [`TabStrip`](tabs.md#tab-strips) there, with the
strip at the `top` and right above the line, sit on it; the selected tab is
drawn over it, leaving a gap, so the tab opens onto the page below as it
would join its tab control's pane. The selector style and tabs at the
`bottom` leave the line whole, and so does `openontoline="false"` on the
strip (`TabStrip::setOpenOntoLine(false)`): the selected tab still sits on
the line, lighter and a little higher than the others.

## Hiding the menu bar

```xml
<Menu id="menu" visible="false"> ... </Menu>
```

```cpp
// Full screen without menus or tabs; the shortcuts keep working
void showFullscreen(velo::Window& window, bool on) {
    window.setFullscreen(on);
    window.document().menu->setVisible(!on);
}
```

A hidden menu bar (`visible="false"`, `setVisible(false)`) keeps no row: the
content moves up into its place, and the widget after its menus is hidden
with it, so its tab stops, tooltips and context menus go too and the focus
moves off it. Its open menu closes. Item shortcuts (Ctrl+O, F1...) still
work, as do the context menu shortcuts that come before them; Alt, F10 and
access keys don't bring the bar back, and its headers take no clicks.
Showing it again puts the row back as it was.

### Hiding just the menus

```xml
<Menu id="menu" bottomline="true" menusvisible="false"> ... <TabStrip for="documents" /></Menu>
```

```cpp
// Distraction-free: the tabs stay in the row, the menus go
window.document().menu->setMenusVisible(!on);
```

`menusvisible="false"` (`MenuBar::setMenusVisible(false)`) hides the
top-level menus but keeps the row. Their headers take no room and aren't
drawn, so the widget after them starts where it would in a bar without menus
(after the 4 px padding, with its own margins). The [bottom
line](#a-line-under-the-row) stays, and a folder `TabStrip` still sits on it
and opens onto it. The widget keeps the mouse, the focus, its tab stops,
tooltips and context menus. Hiding the menus closes an open one and ends
keyboard mode; from then on they work as in a hidden bar: item shortcuts
still work, while Alt, F10, access keys and clicks don't open them.
`menusVisible()` tells whether they show (`true` by default), and showing
them again puts the row back as it was.

The row stays 28 px tall even when the widget takes no room, e.g. a
`TabStrip` whose tab control hides its strip with one tab
(`strip="multiple"`). To drop the row then, hide the bar while
`TabControl::isStripShown()` is false.

[Context menus](context-menus.md) hold the same `MenuItem`s and `Separator`s
and behave like a dropdown, but open from a right-click or Shift+F10. Their
shortcuts work too, for the focused widget, and come before the menu bar's.

Menu commands run after the closed menu has been repainted, so a command that
blocks (e.g. a native dialog) never shows over a stale dropdown. Items are
`Widget`s, so `getById<velo::MenuItem>()` finds them, and `setEnabled()`,
`setChecked()`, `setHeader()`, `setShortcut()` and `setIcon()` update the menu at
once.

## Limitations

- Top-level menus must contain items in markup; one left without items by
  code doesn't open.
- The menu bar's top-level menus can't be removed or reordered.
- The row holds one widget after the menus, none before them; put several in
  a panel. There is no keyboard path from the menu bar's keyboard mode to it.
- A long menu scrolls with arrows at its ends, without a scroll bar to drag,
  and its width settles only once all its items are measured.
- Typing finds an item by ASCII letters, digits and punctuation, not by
  other characters, as it follows the keys rather than the text they type.
- Where dropdowns are drawn inside the window (no popup window could be
  created), the menu bar's aren't cut to the window and don't scroll.

