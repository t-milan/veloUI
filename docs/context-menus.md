# Context menus

```xml
<StackPanel id="panel">
    <ContextMenu>
        <MenuItem id="mnuRefresh" header="_Refresh" shortcut="F5" />
    </ContextMenu>
    <Button id="btnSave" text="Save">
        <ContextMenu id="saveMenu">
            <MenuItem id="mnuSaveAs" header="Save _As..." />
            <MenuItem id="mnuSaveCopy" header="Save a _Copy..." />
            <Separator />
            <MenuItem id="mnuAutoSave" header="A_uto Save" checked="true" />
        </ContextMenu>
    </Button>
    <Label text="Right-click anywhere here" />
    <TextBox />  <!-- Has Cut, Copy and Paste of its own -->
</StackPanel>
```

```cpp
window.getById<velo::MenuItem>("mnuSaveAs")->onClick = [&] { saveAs(); };

// Built from code, for a widget that has none in markup
auto menu = std::make_unique<velo::ContextMenu>();
velo::MenuItem* open = menu->addItem(std::make_unique<velo::MenuItem>("_Open"));
open->onClick = [&] { ... };
menu->addItem(velo::MenuItem::separator());
someWidget->setContextMenu(std::move(menu));

// Prepared for whatever was right-clicked, just before it opens
auto* saveMenu = window.getById<velo::ContextMenu>("saveMenu");
saveMenu->onOpening = [&](velo::Widget& target) {
    window.getById<velo::MenuItem>("mnuSaveCopy")->setEnabled(document.isSaved());
};
```

Any widget element can hold one `<ContextMenu>`, among its children or
instead of them (a `Button` or `Label` has nothing else inside). It holds
`MenuItem`s and `Separator`s, which take the same attributes as in the menu
bar, and items can open submenus (see [Menus](menus.md#submenus)). From code,
`Widget::setContextMenu()` gives a widget a menu, replacing the one it had,
and `contextMenu()` returns it.

## Where a menu opens

- **Right-click**: releasing the right button opens the menu of the
  innermost widget under the pointer that has one, at the pointer. A label
  without a menu shows the menu of the panel around it, and so on outwards.
  The press must also have been over the window's content. A right press
  that closes an open context menu counts, so right-clicking elsewhere opens
  the menu there straight away, as on Windows; one that closes a menu bar
  dropdown doesn't. A press on a list view's header opens the header's own
  menu instead, if it has one (see
  [The header's menu](list-view.md#the-headers-menu)).
- **Keyboard**: Shift+F10 and the Menu key open the menu of the focused
  widget, or of the innermost widget around it with one, below the focused
  widget (where it is scrolled into view). With nothing focused, the
  content's menu opens at its top-left corner. The focused widget gets the
  key first, and menu bar shortcuts come before it, as on Windows.
- **From code**: `Window::showContextMenu(target, anchor)` opens the menu
  a right-click on `target` would, below `anchor` (see below).
- **Placement**: below the pointer (or the widget), or above it when there's
  no room below; from its left edge, or ending at its right edge when there's
  no room to the right. Like dropdowns, context menus go in a popup window,
  so they can extend past the window's edges, and stay on its monitor.
- **Disabled widgets** open no menu, and neither do the widgets around them
  while the pointer is over the disabled one.
- **Text boxes** have a standard menu: Undo, Cut, Copy, Paste, Delete and
  Select All, each enabled when it can act (Paste while the clipboard has
  text). A right-click focuses the box and, outside the selection, places the
  caret first, so the commands act where you clicked. Give a text box a menu
  of its own to replace it; an empty one turns it off.
- **Tabs**: a `TabItem`'s menu opens from its tab, not from its page (see
  [Tabs](tabs.md)). Over a page, the tab control's menu applies to widgets
  without one, as any container's does. A right-click doesn't select the tab.

`target()` is the widget the menu opened for: the innermost widget under the
pointer (for a tab, its `TabItem`), or from the keyboard the focused widget
(a tab control's selected tab). It is the menu's widget or one inside it, so
one menu on a container can act on whichever child was clicked. It is kept
after the menu closes, for its commands.

## How it was invoked

A command can act differently when chosen from the menu than from its
shortcut: Paste from a folder's menu goes into that folder, Ctrl+V into the
folder being shown. `invocation()` tells which it was this time:

| `velo::MenuInvocation` | The menu was...                                       |
| ---------------------- | ----------------------------------------------------- |
| `Pointer`              | opened by a right-click                               |
| `Keyboard`             | opened by Shift+F10 or the Menu key                   |
| `Shortcut`             | not opened: an item's shortcut was pressed (see [Shortcuts](#shortcuts)) |

```cpp
pasteItem->onClick = [&] {
    const bool fromMenu = menu->invocation() != velo::MenuInvocation::Shortcut;
    paste(fromMenu ? clickedFolder() : currentFolder());
};
```

It is set together with `target()`, before `onOpening` runs, and kept the
same way until the menu is next invoked, so commands, which run after the
menu has closed, see it. Each menu has its own, and it is `Pointer` until the
menu is first invoked. A menu opened from code (`showContextMenu()`, or a
[dropdown menu](toolbars.md#dropdown-menus)) reports `Keyboard` if the last
key or mouse button pressed was a key, as it then opens with its first item
highlighted, and `Pointer` otherwise.

## Opening one from code

```xml
<Button id="btnMore" text="More" halign="left">
    <ContextMenu>
        <MenuItem id="mnuExport" header="_Export..." />
        <MenuItem id="mnuPrint" header="_Print..." />
    </ContextMenu>
</Button>
```

```cpp
auto* more = window.getById<velo::Button>("btnMore");
more->onClick = [&window, more] { window.showContextMenu(*more, more->bounds); };
```

`showContextMenu(target, anchor)` opens the menu of `target`, or of the
innermost widget around it that has one, as a right-click on `target` would:
`onOpening(target)` runs first, and the menu goes below `anchor`, or above it
when there's no room below (see Placement above). `anchor` is in window
coordinates, as a widget's `bounds` are, so a widget's bounds drop the menu
down from it. `showContextMenu(target)` places it as Shift+F10 would, below
`target` where the scroll viewers around it show it.

- **Toggling**: as any press outside an open menu does, a second click on the
  button only closes the menu; the button doesn't see it, so it doesn't open
  the menu again.
- **Keyboard**: if the last key or mouse button pressed was a key, such as
  Enter or Space on the button, the menu opens as from the keyboard, with its
  first item highlighted and access keys underlined. Holding Enter doesn't
  choose that item.
- **What else closes**: a menu bar dropdown and a context menu that are open,
  the menu's own included (it opens again at `anchor`), and the focused
  widget's popup.
- **Nothing opens**, and it returns false, if no menu applies or it is still
  empty after `onOpening`, if `target` is disabled (or one around it is),
  hidden or not in the window, or while the window is inactive or has a
  dialog open.

The menu is still the button's context menu: a right-click on the button or
Shift+F10 opens it too, and its shortcuts work while the button is focused.
For a menu that only the button opens, give an `IconButton` a
[dropdown menu](toolbars.md#dropdown-menus) instead.

## While it is open

Items behave as in a menu bar's dropdown:

- **Mouse**: hovering highlights an item; releasing the left or right button
  over it activates it, so press-drag-release works with either button. A
  left press anywhere outside only closes the menu; it doesn't reach what is
  under the pointer. A right press outside closes it and goes on as a new
  right-click (see above).
- **Keys**: Up/Down and Home/End move the highlight, skipping separators and
  disabled items. Enter and Space activate the highlighted item, a letter
  activates the item with that access key (or cycles through several with the
  same key), and Esc or Alt closes the menu. Opened from the keyboard, the
  menu highlights its first item and underlines access keys.
- **Long menus** are cut to the screen's work area and scroll, with the
  wheel, the arrows at their ends and the keys (PgUp and PgDn too), and in
  a menu without access keys, typing finds an item: see
  [Long menus](menus.md#long-menus) and
  [Typing to find an item](menus.md#typing-to-find-an-item).
- The menu takes every key while it is open: nothing else in the window,
  menu bar shortcuts included, sees them.
- It closes when the window loses focus or opens a dialog, and when its
  widget is disabled or hidden (another tab is selected). Disabling the
  highlighted item clears the highlight.

`onOpening(target)` runs just before the menu opens, and before a shortcut
activates an item (see below), to enable, check or add items for the target.
A menu that is still empty afterwards doesn't open. Items can also be inserted
and removed with `insertItem()`, `removeItem()` and `clearItems()`, also while
the menu is open, as for a menu bar's menus (see
[Changing items](menus.md#changing-items)); a menu left without items closes.
`setItems()` replaces them all and keeps the menu open, e.g. to fill it once
a worker thread has what it shows.
Commands run once the closed menu has been repainted, as menu bar commands do,
and a command disabled before its turn doesn't run. `Window::openContextMenu()`
returns the open menu, if any; `ContextMenu::isOpen()`, `highlightedItem()`
and `openRect()` describe it.

## Shortcuts

While no menu is open, an item's `shortcut` works like a menu bar shortcut,
for the menu that Shift+F10 would open and the menus of the widgets around
it: with the focus on the Save button above, F5 runs Refresh, and with
nothing focused, the content's menu counts. The innermost menu with an
enabled item for the key wins.

- **Order**: the focused widget gets the key first, then context menu
  shortcuts, then the menu bar's (see [Keyboard focus](keyboard-focus.md)).
  So a widget keeps the keys it uses (a focused text box does its own Ctrl+C,
  the same as its menu's Copy), and a context menu's shortcut wins over the
  menu bar's for the same key.
- **`onOpening(target)` runs first**, with the target Shift+F10 would have,
  so the items' enabled state fits it, as when the menu opens. It only runs
  for a key that one of the menu's items has. A disabled item's shortcut does
  nothing, and the key goes on to the menu bar.
- **`invocation()` is `Shortcut`** in that `onOpening` and in the item's
  `onClick` (see [How it was invoked](#how-it-was-invoked)). If only disabled
  items have the key, `target()` and `invocation()` go back to what they were
  once `onOpening` has run.
- **Tabs**: a tab's menu shortcuts work while the tab control is focused, for
  the selected tab, not while the focus is on its page.
- Disabled widgets' menus, and those around them, take no shortcuts. Like
  chosen items, the command runs once the window has been repainted.

Custom widgets can take part: `contextTargetAt(x, y)` names a part of the
widget that is a widget of its own (a tab control returns the `TabItem` of the
tab at x, y), `contextCoversChildren()` returning false keeps the widget's
menu and tooltip off its children (a `TabItem`'s page, a `TreeViewItem`'s
items), `contextAnchor()` is where the keyboard opens the menu (a tab
control's selected tab, a tree view's selected row, a list view's focused row), and
`takesFocusOnRightClick()` makes a right-click focus the widget, as a text box
does. A widget can offer a menu without one being set by overriding
`standardContextMenu()`. A part that isn't a widget can have a menu of its
own, as a list view's header does: `partContextMenu()` returns the menu, which
the widget keeps as its parent (`adopt()`), and `partMenuAt(x, y)` says
whether a right press at x, y was on that part. A right-click pressed there
then opens it instead of the context menus, for the widget; the keyboard and
shortcuts don't reach it.

A widget that drops menus down from several places, as a
[breadcrumb bar](breadcrumb-bar.md) does from its chevrons, can move between
them as a menu bar moves between its menus. While the menu is open,
`ContextMenu::onPointerOutside(x, y)` runs when the pointer moves away from
the menu and its submenus, and `onUnusedKey(key)` for a key press the menu
has no use for: Left in the menu itself, Right on an item without a submenu,
and keys such as Tab (not Esc and Alt, which close it). Either may open the
menu again elsewhere with `Window::showDropdownMenu()`, and returns true if
it did something.
