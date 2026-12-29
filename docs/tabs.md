# Tabs

```xml
<TabControl id="tabs" allowreorder="true" allowrename="true">
    <TabItem header="General">
        <StackPanel padding="0" margin="0,12,0,0"> ... </StackPanel>
    </TabItem>
    <TabItem id="tabAdvanced" header="Advanced"> ... </TabItem>
</TabControl>
<TabControl placement="left" selectedindex="1"> ... </TabControl>
<TabControl tabstyle="selector"> ... </TabControl>
<TabControl tabstyle="joined"> ... </TabControl>
<TabControl compact="true"> ... </TabControl>
<TabControl strip="multiple"> ... </TabControl>
<TabControl closebuttons="true">
    <TabItem header="Home" closable="false"> ... </TabItem>
    <TabItem header="Report.pdf"> ... </TabItem>
</TabControl>
<TabControl maxtabwidth="220"> ... </TabControl>
```

```cpp
auto* tabs = window.getById<velo::TabControl>("tabs");
tabs->onSelectionChanged = [&] { std::cout << tabs->selectedTab()->header() << "\n"; };
tabs->onTabMoved   = [&](int from, int to) { std::cout << from << " -> " << to << "\n"; };
tabs->onTabRenamed = [&](int index) { std::cout << tabs->tab(index)->header() << "\n"; };

tabs->addTab("Log", std::make_unique<velo::Label>("Nothing yet"));
tabs->setSelectedIndex(2);  // From code: no callbacks
tabs->moveTab(2, 0);
tabs->setTabStyle(velo::TabControl::TabStyle::Selector);
tabs->setCompact(true);
tabs->setStripVisibility(velo::TabControl::StripVisibility::Multiple);
window.getById<velo::TabItem>("tabAdvanced")->setHeader("Expert");

tabs->setCloseButtons(true);
tabs->onTabCloseRequested = [&](int index) {
    if (!isModified(index)) return true;  // Closes it
    askToSave(index);                     // Then tabs->removeTab(index) later
    return false;                         // Keeps it for now
};
std::unique_ptr<velo::TabItem> page = tabs->removeTab(0); // From code: no callbacks

tabs->setMaxTabWidth(220); // Longer headers end in "…"; 0 lifts the limit
```

A `TabControl` shows one of its `TabItem`s at a time, picked with a strip of
tabs. `placement` puts the strip at the `top` (the default) or `bottom`, with
horizontal tabs as wide as their headers, or on the `left` or `right`, with
vertical tabs stacked in a strip as wide as the widest header.

`tabstyle` picks the look:

- **`folder`** (the default, `TabStyle::Folder`): like Qt's (Fusion) tabs,
  bordered tabs with rounded outer corners. The selected tab stands out and
  opens into a framed pane around the page; the others sit 3 px lower in a
  darker shade, and lighten while hovered. The pane pads the page by 8 px
  (`kPanePadding`) inside its 1 px border.
- **`selector`** (`TabStyle::Selector`): as on Windows 11, the selected tab is
  shaded and marked with an accent bar (on the page's side of horizontal tabs,
  on the outer side of vertical ones), and a line separates the strip from the
  page. The pages get no padding: give their content a `margin`.
- **`joined`** (`TabStyle::Joined`): like a web browser's. The strip is darker
  than the window, and the selected tab, with rounded outer corners, has the
  window's color and runs into the page without a line. The others are only
  their headers, dimmer, with a thin line between them, and shaded while
  hovered. The tabs are drawn 4 px (`kJoinedInset`) in from the strip's outer
  edge, but take the mouse up to it. The pages get no padding here either.
  Made for the title bar, which turns as dark as the strip: see
  [Tab strips](#tab-strips).

`compact="true"` (`setCompact(true)`) makes the tabs of any look smaller,
for a denser strip: headers in the 13 px caption font (the title bar's and
menus') rather than the 16 px body font, also in the rename box, tabs 28 px tall rather than 36 (or
the header's height plus 8 rather than 12, if more), 8 px either side of a
horizontal tab's header rather than 12, and 10 px either side of a vertical
tab's header rather than 16. `TabControl::kRegular` and `kCompact` hold the
two sets of sizes. The page gets the same room either way, including the folder
pane's padding.

`strip` (`setStripVisibility()`) says when the strip shows: `always` (the
default, `StripVisibility::Always`), only with two or more tabs (`multiple`),
e.g. for a document view that needs tabs only once a second document is
open, or `never`, for pages switched from code. `isStripShown()` tells
whether it shows with the current tabs; adding or removing a tab lays the
window out again, so the strip comes and goes with them. While it is hidden:

- The selected page takes the whole control: no line, and with the folder
  style, no pane or padding. The control is as large as its largest page.
- `stripRect()`, `tabRect()` and `closeButtonRect()` are empty, and
  `tabAt()` finds nothing.
- Ctrl+Tab, Ctrl+PgUp/PgDn and, with reordering, Ctrl+Shift+PgUp/PgDn still
  work from a widget on the page (with one tab they do nothing). The tab
  control is no tab stop, and while it has the focus (when the focused widget's
  page was hidden, or the strip went while it was focused) the keys for its
  strip, the arrows, Home, End and F2, do nothing; Tab moves on into the page.
- A rename or drag in progress when the strip is hidden from code ends,
  keeping the new name or place, and `startRename()` returns `false`.

- **Mouse**: pressing a tab selects it. The wheel scrolls a strip whose tabs
  don't fit; selecting a tab scrolls it into view.
- **Keys** while the tab control is focused: Left/Right (Up/Down for vertical
  tabs) select the previous or next tab, Home/End the first or last.
  Anywhere inside it, also on a widget in a page: Ctrl+Tab and Ctrl+PgDn select
  the next tab, Ctrl+Shift+Tab and Ctrl+PgUp the previous one, wrapping around.
- **Reordering** (`allowreorder="true"`, `allowReorder`): dragging a tab along
  the strip moves it; the other tabs slide aside to make room as it passes the
  middle of each, and let go of, it slides into its place. Without animations
  (`Application::setAnimations()`, or the system's setting) they jump there.
  Esc cancels the drag, as does the focus moving away. Ctrl+Shift+PgUp/PgDn
  move the selected tab back or forward, sliding too; `moveTab()` doesn't.
- **Renaming** (`allowrename="true"`, `allowRename`): double-clicking the
  selected tab, or F2 while the tab control is focused, edits its header in a
  text box over the tab, with all the text selected. A click in the box right
  after the double-click places the caret: the box counts clicks afresh. Enter, or moving the focus
  away (clicking elsewhere, Tab, switching windows), keeps the new name; Esc
  keeps the old one, and an empty name is ignored. Keys the box doesn't use
  end the edit and then work as usual, apart from Up/Down, which do nothing.
  `startRename(index)` starts it from code once the tab control is focused.
- **Closing** (`closebuttons="true"`, `setCloseButtons(true)`): each tab gets
  a close button at its end, a cross that is shaded while the pointer is over
  it, except tabs with `closable="false"` (`TabItem::setClosable(false)`).
  Clicking it closes the tab, as does middle-clicking anywhere on the tab; a
  press on the button acts on release over it, and neither selects the tab
  nor takes the focus. The button makes the tab 20 px longer (16 px when
  compact), and a vertical strip as much wider.
  `onTabCloseRequested(index)` is asked first: return `false` to keep the tab,
  e.g. to ask about unsaved changes and remove it later. Without a handler,
  or returning `true`, the tab is removed, and if it was selected, the next
  tab is selected (the one before if it was the last) and
  `onSelectionChanged` runs. `closeTab(index)` does the same from code, for
  any tab, e.g. for a Close Tab menu item with `Ctrl+W`; `removeTab(index)`
  just removes the tab and returns it, without callbacks. The window lets go
  of a removed tab's widgets: nothing on its page stays pressed or hovered,
  the focus on it moves to the tab control, and `getById()` no longer finds
  them (see `Widget::removeChild()`).
- **Moving tabs**: `insertTab(std::move(item), index)` puts a tab that
  `removeTab()` returned back into a tab control, the same one or another,
  also in another window, as the tab at `index` (clamped; `-1`, the default:
  the last). The tab keeps its header, page, tooltip, context menu and state,
  and code holding the `TabItem*` keeps working. It isn't selected unless it
  is the only tab, and no callbacks run. In another window its widgets start
  over: laid out at that window's scale, drawn with its renderer (also once
  the old window is gone), and found by `Widget::window()`. Neither window's
  `getById()` finds them, as for widgets added from code.

  ```cpp
  // Move Tab to New Window
  velo::WindowPlacement place = window.placement();
  place.position->x += 32;
  place.position->y += 32;
  velo::Window& other = app.createWindow(markup, place);
  auto* otherTabs     = other.getById<velo::TabControl>("tabs");
  otherTabs->insertTab(tabs->removeTab(tabs->selectedIndex()));
  ```
- **Disabled tabs** (`enabled="false"` on a `TabItem`) are greyed out, can't
  be pressed, renamed or closed with the mouse, and the keys above skip them. `setSelectedIndex()`
  still selects one, showing its page with everything on it disabled.
- The tab control takes focus from clicks on its tabs, not on its pages, and
  is a tab stop before the widgets of the shown page. Widgets on hidden pages
  take no clicks, as the page is laid out with no size, and Tab skips them. If the
  focused widget's page is hidden, the tab control gets the focus; focusing a
  widget on a hidden page with `setFocus()` shows its page.
- **Tooltips and context menus**: a `TabItem`'s `tooltip` and
  `<ContextMenu>` belong to its tab: they show over the tab, not over its
  page, where the tab control's apply to widgets without their own, as any
  container's do. A right-click on a tab opens its menu without selecting it,
  and Shift+F10 or the Menu key, while the tab control is focused, opens the
  selected tab's menu below it. A menu on the tab control itself serves every
  tab: `ContextMenu::target()` is the `TabItem` that was right-clicked (see
  [Context menus](context-menus.md)).
- It is as large as its strip (if shown) plus its largest page, so switching
  tabs never resizes it.
- `onSelectionChanged`, `onTabMoved` and `onTabRenamed` run after the user's
  changes (a drag is reported once, on release), not after
  `setSelectedIndex()`, `moveTab()` or `setHeader()`. A renamed tab is resized
  at once, and the window lays out again so a vertical strip can grow to fit
  it.

## Between windows

Tabs can be dragged out into a window of their own and onto another window's
strip, as in a web browser, among tab controls with the same `draggroup`.
The tab controls a tab can be dragged out of need `allowreorder="true"` and
`allowtearoff="true"`; the application makes and closes the windows:

```cpp
tabs->allowReorder = tabs->allowTearOff = true;
tabs->dragGroup    = "documents"; // Also in markup: draggroup="documents"
tabs->onTabTearOff = [&](int index, SDL_Point screen) -> velo::Window* {
    velo::WindowPlacement place = window.placement(); // Its size; VeloUI places it under the pointer
    place.position  = screen;
    place.maximized = false;
    return &newViewerWindow(place).window(); // Has a tab control of the same group
};
tabs->onTabMovedOut = [&](int) {
    if (tabs->tabCount() == 0) window.close(); // Left without tabs
};
tabs->onTabMovedIn = [&](int index) { showDocument(index); };
```

- **Tearing off**: dragging a tab more than 24 px (`kTearOffDistance`)
  across its strip asks `onTabTearOff` for a window. VeloUI moves the tab into
  that window's tab control of the same group, and the window follows the
  pointer, the pointer staying where it was on the tab, until the button is
  released. Returning null refuses, and the drag stays a reorder until
  release. The only tab of a window has nothing to tear off from: dragging it
  off the strip moves its whole window instead (restoring it first if it is
  maximized), and in the title bar dragging it anywhere does, at once.
- **Dropping**: over the strip of a tab control of the group in another
  window, or back over the strip it came from, the tab joins that strip, the
  other tabs making room as in a reorder, the window that followed the
  pointer hides, and the other window comes to the front. Moving more than 24
  px off the strip takes the tab out again. Releasing there leaves the tab
  there, selected; releasing anywhere else leaves the window that followed
  the pointer where it is. Hidden strips (`strip="multiple"` with one tab, or
  `"never"`) take no tabs: switch them to `"always"` while there are other
  windows to drag between, if one-tab windows should take tabs. A strip that
  another window covers there, of any program, takes none either (on Windows).
- **In the title bar**: a strip in the
  [title bar](window-chrome.md#widgets-in-the-title-bar) takes tabs from
  the bar's left edge to 24 px past its own (or past the widget after them),
  and with `strip="multiple"` and one tab, past the title shown in its place.
  In the empty room beyond, a window or tab dragged there stays as it is. A window with one tab in its title bar is
  itself that tab: moved by the title bar onto another window's, it becomes a
  tab there, with everything below as for a dragged tab. The system moves
  the window until then, so it snaps as ever (this needs `allowtearoff`; on
  Windows only). In tests, `Application::simulateWindowMove()` and
  `simulateWindowMoveEnd()` play it.
- **Esc** cancels: the tab goes back to its place, the window made for it is
  closed (its `onClosed` runs), and a window that followed the pointer goes
  back to where it was.
- **Callbacks** run once the button is released: `onTabMovedOut(index)` on
  the tab control the tab came from (with its index there) and
  `onTabMovedIn(index)` on the one it is in now, if those differ; otherwise
  `onTabMoved(from, to)` if it changed places. The window made for the tab is
  closed if the tab left it again. A window left without tabs is the
  application's to close, e.g. from `onTabMovedOut`; a window whose only tab
  was dragged onto another strip is invisible until then, and shows again,
  empty, if the application keeps it open.
- While the drag lasts, the window it began in keeps the mouse and the
  keyboard focus: windows shown or raised meanwhile don't take it, and the
  window the tab ends up in becomes active on release. Other input waits.
  `insertTab()` and `removeTab()` run no callbacks, so a window's other state
  (its title, say) catches up in the callbacks.

To move tabs from code, e.g. for Move Tab to New Window and Merge All Windows
menu items, use `removeTab()` and `insertTab()` (see above).

Folder tabs fill the pane and the selected tab with `inputBg` and border
them with `dialogBorder`; the other tabs are as far below `windowBg` as
`inputBg` is above it (darker in both light and dark themes), with
`menuHighlight` over them while hovered. Selector tabs use the menu colors:
`menuHighlight` shades the selected and hovered tabs, `menuSeparator` draws
the line, and a dragged tab is lifted in `menuBg` with a `menuBorder`. Joined
tabs are drawn on `tabStripBg`, the selected one in `windowBg`, with `divider`
between the others and `menuHighlight` over a hovered one; their corners are
3 px rounder than `cornerRadius`, unless that is 0. A close
button's cross has its header's color, over `menuHighlight` while hovered
and twice that while pressed.

## Icons

```xml
<TabItem header="General" icon="icons/gear.svg" monochrome="true"> ... </TabItem>
```

```cpp
tab->setIcon(velo::Image::fromSvg(kGearSvg)); // Null takes it away
tab->setMonochromeIcon(true);                 // Drawn in the header's color
tab->setIconSize(20);
```

A tab can have an icon before its header, 16 px large (`iconsize`), with 8 px
between them; the tab, or a vertical strip, gets that much longer or wider.
In its own colors it is drawn fainter while the tab is disabled; a monochrome
one takes the color of the header, so it follows the theme, and is dimmer on
the tabs that aren't selected in the `selector` and `joined` styles. A tab without a header
shows just its icon: give it a `tooltip`. Among vertical tabs, give every tab
an icon or none, so that their headers line up.

## Long headers

`maxtabwidth` (`setMaxTabWidth()`, in logical pixels) limits how long a tab
can be, its padding and close button included; `0`, the default, sets no
limit. A header too long for it is cut short with an ellipsis ("…"), at a
character boundary and never right after a space, while the padding and the
close button keep their room. It applies wherever the tabs are drawn,
including a [tab strip](#tab-strips). For vertical tabs it limits the
strip's width. It never makes a tab shorter than the minimum tab width (48
px, 40 when compact) or a vertical strip narrower than its minimum (96 px, 72
when compact).

Only the drawn header is cut: `TabItem::header()` returns it whole, and
renaming edits it whole. `TabItem::shownHeader()` returns the header as the
tab last drew it, e.g. to give a cut tab a `tooltip` with the full name.

## Short headers

```xml
<TabControl tabstyle="joined" mintabwidth="180" maxtabwidth="220"> ... </TabControl>
```

`mintabwidth` (`setMinTabWidth()`, in logical pixels) makes short tabs longer
while there is room, as a web browser's: a few tabs are then easy to hit, and
all as long as each other unless a header needs more. As the strip fills up
the minimum goes down, the same for every tab, so that they still fit, until
each is only as long as its header needs; from then on the strip scrolls. It
goes up again as tabs close or the window grows. `0`, the default, leaves
only the minimum tab width of the size (48 px, 40 when compact), which it
never goes below. `maxtabwidth` goes first if it is smaller. In a
[tab strip](#tab-strips), the room is what the strip is given: in the title
bar, all of it but the stretch that stays empty. For vertical tabs it is the
least width of the strip.

In a tab longer than its header, the header is centered, or with the `joined`
style at the start.

## Tab strips

```xml
<Window title="Viewer" width="640" height="400">
    <Menu>
        <MenuItem header="_File"> ... </MenuItem>
        <TabStrip id="strip" for="documents" />
    </Menu>
    <TabControl id="documents" compact="true" tabstyle="selector" strip="multiple"
                closebuttons="true" allowreorder="true">
        <TabItem header="Home" closable="false"> ... </TabItem>
        <TabItem header="Report.pdf"> ... </TabItem>
    </TabControl>
</Window>
```

```cpp
auto* strip = window.getById<velo::TabStrip>("strip");
strip->tabControl();             // The documents tab control
tabs->tabStrip();                // And back
strip->setTabControl(nullptr);   // The tabs go back into the control
toolbar->addChild(std::make_unique<velo::TabStrip>(tabs)); // Or from code
```

A `TabStrip` shows the tabs of the tab control its `for` names (its `id`;
the control can come later in the markup, as in the menu row above) wherever
the strip is placed: in the
[title bar](window-chrome.md#widgets-in-the-title-bar), where the tabs take no
height, the [menu row](menus.md#a-widget-after-the-menus), a toolbar, or a grid cell beside the pages. The tab control then shows only its
pages, as with a hidden strip: the selected page takes the whole control, with
no line or pane.

The tabs look and work as they would in the control. The control's
`placement` (horizontal tabs for `top` and `bottom`, the accent bar on the
page's side), `tabstyle`, `compact`, `closebuttons`, `allowreorder` and
`allowrename` apply, as do its callbacks and `tabRect()`, `tabAt()` and the
like, now in the strip. Selecting, dragging, closing, renaming (double-click
or F2), the wheel, tooltips and context menus work as described above; a
press on a tab focuses the strip, which then takes the keys of a focused tab
control. Ctrl+Tab and the like still work from the widgets on the pages,
through the tab control, which takes the focus from a page that is hidden.
Over a tab, the tooltip and context menu are its `TabItem`'s, or else the tab
control's; over the rest of the strip, the strip's own.

With the `joined` style, a strip in the title bar's main widget makes the
whole bar `tabStripBg`, so that the selected tab stands out and runs into
whatever is at the top of the content: leave that in the window's color. While
the strip shows no tabs, as with `strip="multiple"` and one tab, the bar is as
it is without a strip. A theme with a `titleBarBg` keeps that instead. Anywhere
else, `tabStripBg` is only behind the strip itself.

- It is as long as its tabs and as thick as the strip, unless it is stretched
  (in the menu row it fills the rest of the row; in the title bar it stops
  where the bar must stay empty). The tabs scroll within it.
- `strip` applies to it: with `multiple` and one tab, it takes no room, draws
  nothing and is no tab stop. It draws nothing while the tab control is hidden.
- It draws only the tabs. The folder style's selected tab has no pane to
  join, so it stands out only by its color and by sitting a little higher,
  except in a menu row with a [bottom line](menus.md#a-line-under-the-row)
  (`<Menu bottomline="true">`): with the strip at the `top`, the tabs sit on
  the line and the selected one is drawn over it, opening onto the page
  below; `openontoline="false"` (`setOpenOntoLine(false)`) keeps the line
  unbroken under it. Elsewhere the selector style suits a strip best.
- A disabled strip greys out its tabs and takes no input; Ctrl+Tab from the
  pages still works.
- A tab control has one strip at most: binding another unbinds the first.
  When either is destroyed, the other lets go of it. Remove both from the
  window together, or unbind them first.

## Limitations

- A tab dragged between windows can't be dropped onto
  a hidden strip outside the title bar, there's no translucent preview of it while it is over
  another strip, and the drag doesn't scroll a strip whose tabs don't fit. There's no built-in key for closing a tab; give the window a
  menu item with a shortcut that calls `closeTab()`.
- A strip whose tabs don't fit scrolls with the wheel and to the selected
  tab, but has no scroll buttons, and doesn't scroll by itself while a tab is
  dragged past its end.
- Vertical tabs show their headers on one line, clipped if too long unless
  `maxtabwidth` cuts them short with an ellipsis.
- A cut header doesn't show in full anywhere by itself: no tooltip appears
  for it unless the `TabItem` has one.
- A rename box is at least 120 px wide, so it can cover the neighbours of a
  short tab.
