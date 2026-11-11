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
  - the menu bar: markup, shortcut parsing, dropdown layout, mouse and
    keyboard navigation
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
  - disabled widgets: markup and inheritance; in windows no clicks, focus or
    Tab, the focus moving on, letting go of a press, Enter and Esc, radio
    groups, scroll viewers, combo boxes, disabled tabs and tab controls
  - text boxes: editing, UTF-8, selection, word movement, undo, mouse,
    scrolling, caret blinking, text input routing, clipboard
  - check boxes and radio buttons: markup, toggling, radio groups, their Tab
    order and arrow keys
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
  - sliders: markup and its errors, size, range and snapping, track presses
    and thumb drags (also outside the window), keys, vertical sliders,
    disabling mid-drag
  - combo boxes: markup, keys while closed and open, mouse, list placement
    and scrolling, how the open list takes the input in a window
  - tab controls: markup, strip and page layout on every side, strip
    scrolling; in windows selecting with the mouse and keys, Ctrl+Tab from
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
    columns, header clicks, selecting with the mouse and the keys, single
    selection, changed data, type-ahead with and without `onFindPrefix`,
    scrolling, 5,000,000 and 10,000,000 rows at 300%; in windows that only
    the rows in view are asked for (and nothing for an unchanged repaint),
    a glide 150,000,000 pixels down, the context menu's row and the
    tooltips of cut cells and rows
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
    rows, collapsing with their pane; in a window, a drag and a key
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
