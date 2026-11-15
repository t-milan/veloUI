# Breadcrumb bars

```xml
<BreadcrumbBar id="address" column="4" margin="4,0,0,0">
    <ContextMenu>
        <MenuItem id="mnuCopyAddress" header="_Copy address" />
        <MenuItem id="mnuEditAddress" header="_Edit address" />
    </ContextMenu>
</BreadcrumbBar>
```

```cpp
auto* address = window.getById<velo::BreadcrumbBar>("address");
address->setCrumbs({{"C:"}, {"Users"}, {"tom"}, {"Documents"}});
address->setEditText("C:\\Users\\tom\\Documents");

address->onCrumbClicked = [&](size_t i) { go(pathOfCrumb(i)); };
address->onCrumbMenuOpening = [&](size_t i, velo::ContextMenu& menu) {
    fillWithSubfolders(menu, pathOfCrumb(i));
};
address->onEditSubmitted = [&](const std::string& text) { submitAddress(text); };
```

A `BreadcrumbBar` (`BreadcrumbBar.h`) is an address bar as in Windows
Explorer: a button for each step of a path, each followed by a chevron that
drops down a menu, and a text box in their place when the bar is clicked
beside them. It knows nothing of paths or files. The app gives it the crumbs,
fills the menus, and makes sense of what is typed, so a crumb can as well be
a virtual place such as This PC.

It looks like a text box (the same border, background and height, 32 px at
least), is 160 px wide unless stretched or given a `width`, and draws its
crumbs in the body font, as the text box draws its text. It is in the
layout demo (`examples/layout`), over a made-up hierarchy of folders.

## Crumbs

```cpp
struct Crumb {
    std::string text;
    std::shared_ptr<Image> icon; // Before the text; null for none
    bool hasMenu = true;         // Its chevron is a button that opens a menu
};
```

`setCrumbs()` replaces the crumbs; `crumbs()` returns them. In markup,
`<Crumb text="C:" icon="..." hasmenu="false" />` elements inside the bar set
them, though code usually does.

- Each crumb is a flat button: no background until the pointer is over it,
  then shaded like an [icon button](toolbars.md#icon-buttons), with the
  theme's `toolHover` and `toolPressed`. Its chevron is a button of its own,
  shaded separately.
- **A click** on a crumb runs `onCrumbClicked(index)`. The bar keeps its
  crumbs until the app sets others, usually from that callback.
- **`hasMenu`** says whether the chevron after the crumb opens a menu. A
  folder without subfolders has none: between two crumbs its chevron is
  then only a separator, and after the last crumb nothing is drawn.
- **Icons** are drawn 16 px before the text. `setMonochromeIcons(true)`
  (`monochromeicons="true"`) draws them as masks in the theme's text color,
  as an icon button's `monochrome` does.

### Too narrow for all of them

The crumbs from the left go first, behind an overflow button (`«`) at the
start of the bar. Its menu lists them, the nearest first, and choosing one
runs `onCrumbClicked` for it. The last crumb always shows. If even that
doesn't fit beside the overflow button, its text is cut with an ellipsis,
and the whole text shows as its tooltip. The bar keeps 40 px at its right
end free of crumbs (`kEmptyRoom`), so there is always somewhere to click to
type a path.

`overflowCount()` tells how many crumbs are behind the button, and
`isCrumbCut(index)` whether a crumb's text is cut.

## Menus

A press on a chevron opens its menu below the bar, from the chevron's left
edge, and the chevron points down while it is open. Pressing it again
closes the menu. The menu opens on the press, so press-drag-release over an
item picks it.

The bar has one menu, a [`ContextMenu`](context-menus.md), which
`dropdownMenu()` returns. Before each opening it is emptied, and
`onCrumbMenuOpening(index, menu)` fills it. Each item has an `onClick` of
its own, and the app decides what choosing it means:

```cpp
address->onCrumbMenuOpening = [&](size_t index, velo::ContextMenu& menu) {
    for (const std::string& name : subfoldersOf(pathOfCrumb(index))) {
        auto item = std::make_unique<velo::MenuItem>("");
        item->setText(name);                         // As it is: "my_notes" keeps its underscore
        item->setBold(name == nextOnPath(index));    // The folder the path goes on through
        item->onClick = [&, index, name] { go(pathOfCrumb(index) / name); };
        menu.addItem(std::move(item));
    }
};
```

- **Names** go in with `MenuItem::setText()`, which takes the text as it
  is. A header (`MenuItem("my_notes")`) would read the underscore as an
  access key marker. In a menu without access keys, typing finds an item:
  see [Typing to find an item](menus.md#typing-to-find-an-item).
- **One item in bold**, as Explorer shows the folder that comes next on
  the path: `MenuItem::setBold(true)`.
- **A menu left empty doesn't open.** `openMenuCrumb()` is the crumb whose
  menu is open; `isOverflowMenuOpen()` tells of the overflow button's.
- **Long menus scroll.** A folder with thousands of subfolders is no
  trouble: the menu is cut to the room below the bar (or above it, if
  there is more) and scrolls. A menu of 20,000 items opens in a few
  milliseconds. See [Long menus](menus.md#long-menus).
- **Between menus.** While a menu is open, hovering another chevron, or
  the overflow button, opens that one's menu instead, and Left and Right
  move to the previous and next one's, round the ends, as in a menu bar.
- `openCrumbMenu(index)` and `openOverflowMenu()` open a menu from code;
  `closeMenu()` closes it. `setCrumbs()` closes an open menu too.

The menu isn't the bar's context menu, and its items' shortcuts do nothing
(their text still shows), as with an icon button's
[dropdown menu](toolbars.md#dropdown-menus).

### Filling a menu late

Reading a folder can take seconds, on a network say, so veloExplorer does it
on a worker thread. Open the menu with what there is, and replace its items
while it is open:

```cpp
address->onCrumbMenuOpening = [&](size_t index, velo::ContextMenu& menu) {
    auto loading = std::make_unique<velo::MenuItem>("Loading...");
    loading->setEnabled(false);
    menu.addItem(std::move(loading));
    readFolderOnWorker(pathOfCrumb(index), [&, index](std::vector<std::string> names) {
        app.post([&, index, names = std::move(names)] {         // Back on the UI thread
            if (address->openMenuCrumb() != index) return;      // Closed, or another crumb's by now
            address->dropdownMenu()->setItems(itemsFor(index, names));
        });
    });
};
```

`ContextMenu::setItems()` replaces all the items at once and keeps the menu
open. It then grows or shrinks to fit them, and moves up above the bar if
there is no longer room below. `clearItems()` followed by `addItem()` would
close it, as a menu left without items closes.

## Editing the path

The crumbs give way to a text box, in the same place, holding the text the
app set with `setEditText()` (for veloExplorer, `C:\Users\tom\Documents`),
all of it selected, with the focus:

- on a click on the bar's empty room, right of the crumbs;
- on `beginEdit()`, which the app calls for its own keys (F4, Ctrl+L and
  Alt+D in Explorer) or commands. Called while editing, it selects the text
  that is there.

```cpp
window.onKeyDown = [&](const SDL_KeyboardEvent& key) {
    const bool ctrl = key.mod & SDL_KMOD_CTRL, alt = key.mod & SDL_KMOD_ALT;
    if ((key.key == SDLK_F4 && !ctrl && !alt) || (key.key == SDLK_L && ctrl) || (key.key == SDLK_D && alt)) {
        address->beginEdit();
        return true;
    }
    return false;
};

address->onEditSubmitted = [&](const std::string& text) {
    if (go(text)) {
        address->endEdit();                      // The path led somewhere
    } else {
        status->setText("Windows can't find '" + text + "'");
        address->editBox()->selectAll();         // Stays in the box, to be corrected
    }
};
```

- **Enter** runs `onEditSubmitted(text)`, and the bar stays in the text
  box. The app ends the edit with `endEdit()` once the path leads
  somewhere; otherwise it leaves the box up and says why.
- **Esc** ends the edit and runs `onEditCancelled`; what was typed is
  dropped. So does the text box **losing the focus**: a click on another
  widget, Tab or Shift+Tab, the app moving the focus, or the bar being
  disabled or hidden. So does a **press anywhere outside the bar**, also
  where nothing takes the focus.
- **Deactivating the window** and coming back keeps the edit. (If the
  focus moves to another widget while the window is inactive, the edit
  ends.)
- **`endEdit()`** brings the crumbs back and runs no callback. If the text
  box had the focus, the bar takes it.
- `onEditCancelled` runs once the window has dealt with the input that
  ended the edit, so it can move the focus or open a dialog.
- `isEditing()` says which of the two the bar shows.

The text box is a plain [`TextBox`](text-boxes.md), which `editBox()`
returns: its keys, its Cut, Copy and Paste menu and its undo work as
everywhere, and the app can read and change it while the edit goes on
(`getText()`, `selectedText()`, `setText()`, `selectAll()`), e.g. to follow
a folder that is renamed while its path is in the box. While editing,
`Window::focusedWidget()` is the text box.

### Suggestions

As in Explorer, typing can drop down a list of paths below the bar. The
app gives the rows through the text box's
[suggestions](text-boxes.md#suggestions):

```cpp
velo::TextBox* box = address->editBox();
box->onTextChanged = [&] {
    listFolderOnWorker(parentOf(box->getText()), [&](std::vector<std::string> names) {
        app.post([&, names = std::move(names)] {                  // Back on the UI thread
            if (!address->isEditing()) return;                   // The edit ended meanwhile
            box->setSuggestions(rowsMatching(box->getText(), names)); // Ignored once it lost the focus
        });
    });
};
```

On top of what a text box's list does:

- **The list is as wide as the bar**, below it (or above it).
- **Enter and Esc go to the list first.** Enter on a highlighted row
  chooses it; Esc with the list open only closes it, and the edit goes on.
  With the list closed they do what they did: Enter submits, Esc cancels.
- **Choosing a row submits the edit**: after `onSuggestionChosen`,
  `onEditSubmitted(text)` runs with the row's text, as if Enter had been
  pressed on it, unless `onSuggestionChosen` ended the edit. The app goes
  there and calls `endEdit()`, or leaves the box up to be corrected.
- `endEdit()`, and the edit being cancelled, close the list. A press
  outside the bar with the list open closes it and ends the edit, as it
  does without one.
- With the list closed, Up and Down go on to the window: the app can give
  its history as rows on Down, as Explorer does.

## Keyboard

The bar is one tab stop. While it has the focus and the crumbs show:

- **Left** and **Right** move a focus ring through the overflow button,
  the crumbs and their chevrons; **Home** and **End** go to the first and
  the last. Tab moves on to the next widget.
- **Enter** or **Space** clicks a crumb, or opens a chevron's menu.
- **Down** and **Alt+Down** open the menu of the chevron with the ring, or
  of the chevron after the crumb with the ring. Opened from the keyboard,
  the menu highlights its first item.

The ring starts on the last crumb. While editing, the text box is the tab
stop instead, and Tab moves on from it (ending the edit).

## Context menu

A right-click on the bar opens its `<ContextMenu>` (`setContextMenu()`),
like any widget's. `contextCrumb()` tells which crumb the click was on (its
button or its chevron), and is empty beside the crumbs. With Shift+F10 or
the Menu key, it is the crumb with the focus ring, and the menu opens below
it. It stays set after the menu closes, for the menu's commands:

```cpp
window.getById<velo::MenuItem>("mnuCopyAddress")->onClick = [&] {
    copyToClipboard(pathOfCrumb(address->contextCrumb().value_or(lastCrumb())));
};
window.getById<velo::MenuItem>("mnuEditAddress")->onClick = [&] { address->beginEdit(); };
```

While editing, a right-click opens the text box's own menu.

## Where things are

For tests, and for placing something beside a crumb, all in window
coordinates from the last layout:

- `crumbRect(index)`: the crumb's button; empty while the crumb is behind
  the overflow button.
- `chevronRect(index)`: its chevron's button; empty for a crumb behind the
  overflow button or without a menu.
- `overflowRect()`: the overflow button; empty while every crumb shows.
- `crumbAt(x, y)`: the crumb whose button is at a point.

In [tests](testing.md), click these with synthetic events, read the open
menu from `Window::openContextMenu()` and `openMenuCrumb()`, click its items
at their `bounds`, and drive the overflow by resizing the window
(`SDL_SetWindowSize()` and an `SDL_EVENT_WINDOW_RESIZED` event).

## Limitations

- Crumbs take no drops yet: files dragged onto a crumb, or a crumb dragged
  out as a folder. `crumbAt()` is there for the first.
- A middle-click on a crumb or a menu item does nothing.
- The text box has no inline completion (the rest of a name selected in
  the box). Suggestions list what the app gives, history included, but the
  bar keeps no history of its own.
- Menu items can't have icons, so a folder menu shows names only.
- The crumbs' menus are one menu, filled for each opening: a submenu can
  be added to its items, but the items aren't kept between openings.
