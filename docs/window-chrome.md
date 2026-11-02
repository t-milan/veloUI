# Window chrome

With the default `chrome="custom"`, the window is borderless and VeloUI draws
a 32 px title bar: the icon and title on the left, minimize, maximize/restore
and close on the right, in the Windows 11 style (red close hover, dimmed title
and glyphs when the window is inactive). The title bar takes its colors from
`Theme` (`titleBarBg`, `titleText`, `captionHover`, `closeHover`, ...).

Window management is still left to the OS, so it behaves like a native window:

- On Windows 11, windows and dialogs use the system's 8 px rounded corners;
  maximized or snapped windows have square corners. Older Windows and other
  platforms keep their existing corner appearance.
- Drag the title bar to move; drag any edge or corner (5 px, with 12 px corner
  zones) to resize. Implemented with `SDL_SetWindowHitTest`.
- On Windows, the window keeps its caption and resizable-frame styles, so Aero
  Snap, double-click to maximize, Win+arrow keys, the right-click system menu,
  Alt+F4 and the minimize animation all work.
- Maximizing fills the monitor's work area and doesn't cover the taskbar.
- Content is re-laid out and repainted from an SDL event watch while an edge
  is being dragged, rather than only when the mouse is released.

## Window icons

A window's `icon` shows in its title bar (custom chrome), the taskbar and
Alt+Tab, and in the system's title bar with `chrome="system"`:

```xml
<Window title="Viewer" icon="icons/app.svg" smallicon="icons/app-small.svg">
```

- An **SVG, PNG or BMP file**, found as icon buttons find theirs: a relative
  path is looked for in the current directory, then next to the program, so
  the icon is found when the app is opened from a file association. Ship the
  files next to the exe. A file that doesn't load is a markup error.
- **`smallicon`** is drawn instead of `icon` wherever the icon is 24 px or
  smaller: the 16 px title bar icon at 100% and 150%, and the system's small
  icon. Small sizes need a simpler drawing with fewer, pixel-aligned
  details; a detailed icon scaled down to 16 px gets muddy.
- **`icon="resource:1"`** (Windows) takes the program's own icon resource 1,
  as in `1 ICON "app.ico"` in its `.rc` file: the same icon Explorer shows for
  the exe. Each size is drawn from the `.ico`'s image of that size, so its
  hand-made 16, 20 and 24 px images are used as they are; a size it doesn't
  have is scaled down from the next larger one. It can't have a `smallicon`.
  A resource the program doesn't have is a markup error; on other platforms
  the window has the built-in icon.

The window draws the icon at each size it shows at, for its scale, and again
when the scale changes: the title bar's at 16 px times the window's scale,
and on Windows the system's small and big icons at their exact sizes for the
display (16 and 32 px at 100%, 24 and 48 px at 150%), so an SVG stays sharp.
Without an icon, VeloUI draws its built-in icon in the theme's accent color.
Dialogs have no icon of their own. From code, set `UIDocument::icon` to a
`velo::WindowIcon` (`Icon.h`) before the window is created.

## Fullscreen

`Window::setFullscreen(true)` (see [Windows and dialogs](windows-and-dialogs.md))
takes the title bar away: it isn't laid out or drawn, the menu row and the
content move up to the top of the screen, and nothing drags or resizes the
window, edges included. The corners are square on Windows 11. Leaving
fullscreen brings the title bar back, with the maximize or restore glyph of
the state the window went back to. A window whose tab control has a single
tab doesn't follow a dragged tab while it is fullscreen.

## Limitations

- Custom chrome has only been tested on Windows 11. The Windows 11 Snap
  Layouts flyout (hovering the maximize button) isn't supported.
- A window's icon is set when it is created; it can't be changed while it is
  open. Other platforms than Windows get one icon, at 32 px times the
  display's scale.
