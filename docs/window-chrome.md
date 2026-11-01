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
- Icons must be BMP files (no SDL_image dependency); an icon file is drawn
  scaled from its own size, only the built-in icon is redrawn for the scale.
