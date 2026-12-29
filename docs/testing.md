# Testing

```
ctest --test-dir build --output-on-failure
```

- `velo_tests` covers:
  - the markup parser, color/int parsing, document building and `getById`
    type checks
  - custom elements: registering and its errors, ids, order, common and own
    attributes, leaf elements; `clearBounds()` in layout and for clicks in a
    window
  - layout: alignment, margins, both StackPanel orientations, Grid track
    sizing, spans and placement, using a fake text measurer
  - borders: markup and its errors, the room the padding and border take
    (also scaled), see-through only without a background, drawing fixed
    and card colors, rounded corners and a border alone
  - scroll viewers: markup, viewport and scroll bar layout, clamping,
    bringing rects into view; in windows the wheel (also nested and
    sideways), the scroll bar, scroll keys, scrolling the focus into view,
    no clicks on content scrolled out of view; `onScrolled` from every
    source and after a layout that clamps, `Window::updateLayout()`,
    Ctrl+wheel zooming; nested clipping
  - button hover/press/click logic and the built-in icon
  - the title bar: caption buttons, drag area, resize-edge hit testing
  - widgets in the title bar: markup and its errors, the room they get and
    leave empty, their bare parts dragging the window, the title showing or
    not, tabs and an icon button used there, tab stops, drops, open menus and
    dialogs, fullscreen, scales, the window's minimum width, dimming, joined
    tabs darkening the bar
  - the menu bar: markup, shortcut parsing, dropdown layout, mouse and
    keyboard navigation
  - long menus: a menu cut to its area scrolling with the wheel, the
    arrows at its ends (held, and pressed) and the keys, where a dropdown
    goes when it fits neither below nor above its anchor, items changing
    under a scrolled menu, `setItems()` on an open menu and submenu,
    literal texts and bold items, typing to find an item, the callbacks for
    the pointer outside and unused keys, a menu bar dropdown; in windows a
    menu of 20,000 items opening and scrolling to its end by wheel and by
    End, the rest of a long menu measured while it is open, a submenu far
    down a long menu
  - context menus: markup and its errors, which menu opens for a
    right-click and for Shift+F10 and the Menu key, placement at the area's
    edges, mouse and keys while open, right-clicking elsewhere, shortcuts,
    `onOpening`, closing with their widget, the window and dialogs, the
    text box's standard menu, tab menus, opening one from code
  - tooltips: which one shows (innermost, disabled widgets, tabs), the
    delays and duration, what hides them and keeps them away, text changes
  - windows and dialogs: event routing, modality, closing and quitting,
    message boxes, sizing to content, `Application::post()` from another
    thread and waking the event loop, dropped files
  - GPU device resets and losses: the window replacing its renderer and
    drawing the same frame (text, shapes, images, the title bar's icon),
    also with a dialog open; resets queued for an earlier renderer or
    another window ignored
  - single instance: a later launch handing its arguments and working
    directory to the first, launches kept until there is an Application and
    a callback, several at once, one refused while quitting reaching the
    next instance, letting go of the name with the Application;
    `bringToFront()` with dialogs open
  - removing widgets: the window letting go of the focus, tooltips, context
    menus, their pending commands and ids
  - overlapping widgets: clicks, hovering, focus, tooltips and the wheel
    going to the widget on top, through panels where they are bare, disabled
    and hidden widgets on top, presses holding on to their widget while
    dragging, a lost release, removing the pressed widget
  - keyboard focus: Tab order, click to focus, button keys, default and
    cancel buttons, key routing with a menu bar
  - the mouse's back and forward buttons: on release, anywhere in the
    window, not with another button held or after closing a menu
  - disabled widgets: markup and inheritance; in windows no clicks, focus or
    Tab, the focus moving on, letting go of a press, Enter and Esc, radio
    groups, scroll viewers, combo boxes, disabled tabs and tab controls
  - text boxes: editing, UTF-8, selection, word movement, undo, mouse,
    scrolling, caret blinking, text input routing, clipboard; wrapping:
    the lines and the height they take, Up/Down, Home/End and clicks by line
  - check boxes and radio buttons: markup, toggling, radio groups, their Tab
    order and arrow keys; check boxes drawn as switches, in every theme, and
    their knob sliding over
  - images: PNG, BMP and SVG files told apart by their contents, SVG sizes
    and `currentColor`, rendering at other sizes (sharp SVG, averaged
    bitmaps without color bleeding, masks), load errors, textures per
    renderer outliving or outlived by the image
  - icon buttons: markup and icon errors, size and alignment, clicks and
    keys, checkable buttons, exclusive groups, a group's single tab stop and
    arrow keys, dropdown menus (markup, press, keys, not the context menu,
    replacing and removing)
  - window icons: `icon` and `smallicon` in markup and their errors, the
    small image at 24 px and below, `resource:` icons drawn from the
    `.ico`'s image of each size (the test program has one), the title bar
    drawing the icon for the scale
  - breadcrumb bars: markup and its errors, the crumbs' and chevrons'
    layout, the overflow button taking crumbs from the left as the bar
    narrows and its menu listing them, the last crumb cut with its text as
    a tooltip; in windows clicks, a chevron's menu filled when it opens and
    again while open, hovering and Left/Right moving between menus, a
    second press closing one, `setCrumbs()` with a menu open, editing begun
    by a click on the empty room and by `beginEdit()`, Enter submitting and
    staying, `endEdit()`, Esc, a click elsewhere, Tab and the app's
    `setFocus()` cancelling, deactivating the window keeping the edit, the
    text box's own keys and menu, the bar's keys, `contextCrumb()`, every
    theme and 150%
  - sliders: markup and its errors, size, range and snapping, track presses
    and thumb drags (also outside the window), keys, the wheel with `wheelstep`
    and without, vertical sliders, disabling mid-drag
  - time charts: markup and its errors, round value axes that follow the points
    in view, time not going back, averaging and thinning, gaps, the mark by
    pointer and keys, linked charts, every theme
  - trimmed labels: cuts at the end and in the middle, two-byte characters
  - combo boxes: markup, keys while closed and open, mouse, list placement
    and scrolling, how the open list takes the input in a window
  - tab controls: markup, strip and page layout on every side and in every
    style, the joined style's colors in every theme, strip scrolling; in windows selecting with the mouse and keys, Ctrl+Tab from
    inside a page and nested tab controls, the focus leaving hidden pages,
    dragging tabs, renaming them, close buttons, `onTabCloseRequested`,
    `removeTab()` and `closeTab()`
  - moving tabs: `insertTab()` within a window and into another one at
    another scale, after the old window and its renderer are gone;
    `Widget::window()`, `WindowPlacement`, `isActive()` and `onActivated`
  - dragging tabs between windows: tearing off, following the pointer,
    dropping on another window's strip, back on its own, Esc, a window's only
    tab moving its window and merging, refusals, drag groups and hidden strips
  - list views: the set of selected rows as ranges, markup and its errors,
    the header and rows' layout, resizing, fitting, hiding and removing
    columns, secondary columns' fainter texts, header clicks, selecting with
    the mouse and the keys, single
    selection, changed data, type-ahead with and without `onFindPrefix`
    from the text typed (Shift's and AltGr's characters, Alt codes, the
    keypad with and without Num Lock, a two-byte character typed again,
    an input method's text of several characters, Space while typing and
    after, Ctrl, Alt and the Windows key typing nothing, the text the app is
    given, waiting for a rectangle), the input method's area,
    scrolling, 5,000,000 and 10,000,000 rows at 300%; in windows text input
    turned on for type-ahead and off as for a text box, without an
    on-screen keyboard, typing from key presses and their text, AltGr's
    keys `onKeyDown` takes typing nothing, typing into an edit; that only
    the rows in view are asked for (and nothing for an unchanged repaint),
    a glide 150,000,000 pixels down, the context menu's row and the
    tooltips of cut cells and rows; rows ending with their last column, and
    a rectangle dragged from the background: the rows it touches, growing
    and shrinking, Ctrl, Shift and Ctrl+Shift, the focused row, scrolling
    past each edge and with the wheel, Esc, what ends it and its callback,
    1,000,000 rows, 150%, after an edit; a press the app takes
    (`onItemPressed`): the row, column (hidden columns, the icon's room),
    keys and clicks it is told, what a taken press leaves alone (selection,
    focused row, anchor, no drag, rectangle or invoke), a press not taken
    being as without the callback, presses it isn't asked for, rows changed
    by it, the other views; the outline of `cellPressable`: following the
    pointer and Ctrl (also with the focus elsewhere), asked again after
    changed data, waiting for presses, drags, rectangles, resizes and edits,
    the window deactivated, drawn round the text in every theme, regular and
    compact, selected or not, and in the other views; reordering columns from
    code and by dragging headers: indexes staying, hidden columns, what
    cancels a drag, scrolling past the edge, the other columns sliding aside;
    the slow second click that asks for an edit (`onEditRequested`): on the
    text only, in every view, what isn't one and what calls it off; Tab in
    the edit box (`onEditTabbed`), and edits that end unchanged; the
    selection of list and tree views going grey with the window, in every
    theme and view
  - list view views: `view`, `iconsize` and `tilecolumns` in markup and
    their errors; the Icons, List and Tiles views' cells at a few widths,
    heights and scales, the background between them, the List view's
    columns fitting their names up to 320 px and measured as they come into
    view without moving what shows, the wheel scrolling it sideways; the
    keys in two dimensions, the selection, focus and anchor kept across
    views, flowing anew when resized and `onScrolled` for it, the rectangle
    over cells (lines and columns, Ctrl, Shift, cells leaving it); in
    windows `rowIcon` asked at the size drawn, again after `setIconSize()`,
    `setViewMode()` and a new scale, with `onIconSizeChanged` and
    `Window::onScaleChanged`, images let go of as items scroll out and after
    refreshes, tiles' columns, renaming under an icon and beside it, the
    focused item's whole name, drops on cells, Ctrl+wheel and a million
    items in each view
  - the application's zoom: windows keeping their size, dialogs and fixed
    windows growing, one too large for the display opening at less, a window
    that doesn't follow it, texts at each of many zooms drawn at its size
    with few fonts, a list view that ignores it
  - list view zoom: `zoom` in markup and its limits, the rows, header,
    columns and cells at a zoom and on top of a scale, the first row staying
    at the top through every step of a slider and back; in windows the texts
    drawn as much larger, two list views at zooms of their own, `rowIcon`
    asked again only once the zoom settled, the edit box; and the slider's
    `onDragEnded`
  - drag and drop: starting a drag from a list view (one row, a kept
    selection, Ctrl, none from the background or when refused) and from a
    tree view (no selection on the press, a click still selecting), the
    highlight, effect and label following the answers, modifier keys and
    the right button, a drop calling back once, Esc, the other button and
    `cancelDrag()`, leaving, scrolling and expanding under a held drag,
    drags played in from another program, no drops with a dialog open,
    `onFileDropped` where no widget takes the drop, two windows, a source
    or target that goes mid-drag
  - tree views: markup and its errors, the shown rows and their layout,
    expanding and collapsing from code and by the user, selection, keys,
    mouse, items loaded on expanding, removing items; in windows scrolling
    the selected row into view (also after expanding, and on Tab), page
    keys, item context menus, clicks, `onItemClicked`, bold, italic and
    colored items, `ellipsize()`
  - hidden widgets: the `visible` attribute and its inheritance, no space in
    stack panels, collapsing grid rows and columns, not drawn; in windows no
    clicks, focus or Tab, the focus, a press and a context menu leaving a
    widget that is hidden, Enter skipping a hidden default button
  - grid splitters: markup and its errors, which track they resize, dragging
    within limits and the star columns' room, Esc, scale, the arrow keys,
    rows, collapsing with their pane, folding it away by dragging past the
    minimum and from code; in a window, a drag and a key
  - themes: the presets, theme colors from markup, switching themes
  - text styles: Segoe UI Variable's variants, Segoe UI's semibold file and
    SDL_ttf's bold (each skipped where the font isn't installed), fonts kept
    per scale, labels sized by their style, no font at all
  - wrapping: line breaking (between words, within long words, UTF-8,
    newlines), labels wrapping to stack panels, grid columns, beside a
    scroll bar and in tab pages, windows sized to wrapped text, multi-line
    text drawn the size it measures
  - scaling: rounding, layout, widget parts and title bar hit testing at
    150% and 200%; windows opening at a scale factor, rescaling open windows,
    the scroll position, fonts sized for the scale, `VELO_SCALE`

  It uses synthetic `SDL_Event`s; the window tests run SDL's offscreen
  "dummy" video driver, so nothing appears on screen.
- `diagnostics_tests` drives the Presenter through a fake View. It links
  neither velo nor SDL.

The tests share a tiny harness, `tests/support/check.h`, and
`tests/support/sdl_events.h` provides an offscreen app fixture and synthetic
SDL input for the window tests.

### Type-ahead in tests

A list view's [type-ahead](list-view.md#type-ahead) takes text input, which
the window passes to the focused widget on the offscreen driver too: focus
the list view (`setFocus()` or a click), then send each key press and the
text it types after it, as SDL does (`press()` or `tap()`, then
`typeText(window, "_")`). Nothing else is needed; `SDL_TextInputActive()`
tells that text input is on.

- The text goes by the time of the key press before it, so give key events
  a timestamp (`key.timestamp`, in nanoseconds) to say when they were
  typed: more than `ListView::kTypeAheadTime` (1000 ms) apart starts a new
  search. Events pushed without one get the time they are pushed, so
  characters typed one after the other in a test add up.
- Text with no key press before it, as an input method's, goes by the
  time it is handled.
- The modifiers that matter are the key event's `mod`: `SDL_KMOD_NUM` for
  the keypad's digits, `SDL_KMOD_LCTRL | SDL_KMOD_RALT` for AltGr.

### Menus in tests

SDL's dummy and offscreen drivers can't create popup windows, so there a
menu is drawn inside its window and cut to it: a menu taller than the
window scrolls, as one taller than the screen does on a desktop.

- Click an item at its `bounds`, which are where it shows now, scrolled or
  not; read the menu from `Window::openContextMenu()` (or the menu bar),
  and its scrolling from `scrollOffset()` and `maxScrollOffset()`.
- The wheel scrolls the menu under the pointer the event names
  (`wheelAt(window, notches, x, y)` in `sdl_events.h`), or the innermost
  open menu if that is over none, as with plain `wheel(window, notches)`.
- The arrows at a cut menu's ends follow the clock: move the pointer onto
  one (within `MenuLevels::kScrollArrowHeight` of the end), then
  `SDL_Delay()` and `processEvents()`. A bare `ContextMenu` or `MenuBar`
  takes the time as an argument instead: `tick(nextTick())`.
- Typing to find an item goes by the key events' timestamps; events
  pushed without one get the time they are pushed.
- A [breadcrumb bar](breadcrumb-bar.md#where-things-are) tells where its
  crumbs, chevrons and overflow button are, and which crumb's menu is
  open; resize the window to drive its overflow.

### Dragging tabs between windows in tests

A drag between windows follows the pointer on the screen. On a real desktop
VeloUI asks SDL where it is; SDL's dummy and offscreen drivers don't know, so
there the pointer is where each event says, in its window, plus the window's
position. Tests can therefore drive a drag with queued events:

- Open the windows at known places, with `createWindow(markup, placement)`.
- Send every event of the drag to the window it began in, which keeps the
  mouse, with coordinates relative to that window (they may be negative or
  past its edges). Motion events need `motion.state = SDL_BUTTON_LMASK`: a
  motion without the left button ends the drag, as a lost release would.
- Press on a tab, move a few pixels along the strip (a reorder drag), then
  more than `TabControl::kTearOffDistance` across it. Release, or tap Esc
  (to the same window), to end the drag.

`tests/test_tabdrag.cpp` has a small `Pointer` helper that does this in screen
coordinates.

### Drag and drop in tests

On SDL's dummy and offscreen drivers there is no OLE, so VeloUI drives a
drag of rows itself, from the queued events, with the same callbacks as a
real one (see [Drag and drop](drag-and-drop.md)):

- Press on a row and move further than the drag distance (4 px by default
  on Windows; 12 is safe): `onDragStarting` runs, and
  `Application::isDragging()` is true from then on. Plain motion events do;
  no button state is needed.
- Send every later event of the drag to the window it began in, which keeps
  the mouse, as for tabs: a point in another window of the app is its
  position on the screen less the first window's. Open the windows at known
  places.
- Modifier keys come from key events: `key(window, SDLK_LCTRL, true,
  SDL_KMOD_LCTRL)` changes what `DragOver::mods` holds and asks the target
  again; the key up with `SDL_KMOD_NONE` takes it back. (The list view's own
  Ctrl and Shift on a press still come from `SDL_SetModState()`.)
- Release the drag's button to drop; tap Esc, press the other button or
  call `Application::cancelDrag()` to cancel.
- Read the feedback with `Application::dropTarget()`, `dropEffect()` (what
  the cursor shows) and `dropLabel()`, and the highlight with
  `ListView::dropRow()` and `TreeView::dropItem()`.
- A drag from another program is played in with
  `Application::simulateDragEnter(window, data, at)`, `simulateDragOver()`
  (also onto another window, or with other modifier keys),
  `simulateDragLeave()` and `simulateDrop()`. The targets see a `DragOver`
  whose `source` is null.
- `Window::hitTestAt(at)` gives what the window tells the system is at a
  point: `SDL_HITTEST_DRAGGABLE` where a press drags the window, a resize
  edge, or `SDL_HITTEST_NORMAL` where input reaches its widgets.
- Scrolling and expanding under a held drag follow the clock, as tooltips
  do: shorten the waits with `Application::setDragTimes({scrollDelay,
  expandDelay})`, then `SDL_Delay()` and `processEvents()`.

### Pressing cells in tests

A list view's [`onItemPressed`](list-view.md#taking-a-press-on-a-cell) and
[`cellPressable`](list-view.md#showing-which-cells-take-a-press) are driven
by queued events too:

- Press and release at a cell's centre (`cellRect(row, column)`), with the
  modifier keys set by `SDL_SetModState()` before the press: the list view
  reads them there, as for its own Ctrl and Shift. Set `button.clicks` to 2
  for the second press of a double-click. Then read the selection back.
- The outline follows the pointer: move it onto a cell with a motion event,
  and read `pressableCell()`, the row and column outlined, or
  `std::nullopt`.
- To change the modifier keys with the pointer still, do what SDL does:
  `SDL_SetModState(SDL_KMOD_LCTRL)` and then a key event for the key, whose
  `mod` holds the new state (`key(window, SDLK_LCTRL, true,
  SDL_KMOD_LCTRL)`; going up, `SDL_SetModState(SDL_KMOD_NONE)` and
  `key(window, SDLK_LCTRL, false)`). A key event whose Ctrl, Shift, Alt or
  GUI differ from the window's last one makes the window hover again where
  the pointer is, whichever widget has the focus, and `cellPressable` is
  then asked with `SDL_GetModState()`. The state alone, without the event,
  is seen at the next motion.
- `SDL_EVENT_WINDOW_FOCUS_LOST` takes the outline away;
  `SDL_EVENT_WINDOW_FOCUS_GAINED` brings it back where the pointer is.
- Reset the state with `SDL_SetModState(SDL_KMOD_NONE)` at the end of a
  test: it outlives the window.

### Slow second clicks in tests

A list view's [`onEditRequested`](list-view.md#a-slow-second-click) runs the
double-click time after a click. Rather than wait for it:

- Select the row and click its text. Give the press a `button.timestamp`
  (nanoseconds, as `SDL_GetTicksNS()`) a second from now: a press within
  250 ms of the list view getting the focus counts as the click that brought
  it.
- `list.nextTick()` is then when it is due, in milliseconds, and 0 if the
  click asked for nothing; `list.tick(list.nextTick())` is that moment.
- `button.clicks` is 0 or 1 for it, and 2 for the second press of a
  double-click.

### Selection rectangles in tests

A list view's [rectangle](list-view.md#selecting-by-dragging-a-rectangle) is
driven by queued events too:

- Press the left button on the background (right of the last column, below
  the last row, or in the strip left of the first column that
  `setDetailsInset()` leaves; `rowAt()` returns nothing there) and move further than
  the drag distance (12 px is safe): `isSelectingRect()` is true from then
  on. Plain motion events do; no button state is needed.
- Ctrl and Shift are read at the press, from `SDL_SetModState()`.
- After each move, read `selectedRanges()`, `focusedRow()` and
  `selectionRect()`.
- Send the moves and the release to the list view's window, also for points
  outside it (negative, or past its edges), as SDL does while a button is
  held. Release the button, or tap Esc, to end it.
- Scrolling past an edge follows the clock, without a delay: move the
  pointer past the viewport's edge, then `SDL_Delay()` and
  `processEvents()` until `offset()` is where the test wants it.
- The wheel and the scroll keys scroll during the drag. On these drivers the
  pointer stays where the last motion event put it, also when the window
  hovers again what scrolled under it.
