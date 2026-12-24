# Windows and dialogs

`Application` owns everything shared (SDL, fonts, theme, the event loop) and
every `Window`. Each window has its own document, title bar, menu bar and
renderer, and is painted and shown when it is created:

```cpp
velo::Application app;
velo::Window& main = app.createWindow(mainMarkup);
velo::Window& tools = app.createWindow(toolsMarkup); // A second top-level window
return app.run(); // Until the last top-level window has closed, or app.quit()
```

While an app runs, the screensaver and the display timeout work as with any
other app (SDL, made for games, keeps the screen on by default). An app that
should keep it on for a while, to play a video or a slideshow, calls
`SDL_DisableScreenSaver()`, and `SDL_EnableScreenSaver()` once done.

`openDialog()` opens a modal dialog over a window and returns at once. The
parent ignores input until the dialog closes (on Windows the system also
disables it), and dialogs are centered on their parent, have no minimize
button, and open instantly, as windows do with the default software
renderer. Results come back through callbacks rather than a nested
event loop, which keeps one predictable loop and works with SDL3's callback
main loop on platforms that need it:

```cpp
velo::Window& dialog = window.openDialog(R"xaml(
    <Window title="Rename" width="auto" height="auto" resizable="false">...</Window>
)xaml");
dialog.getById<velo::Button>("ok")->onClick = [&dialog] { /* apply */ dialog.close(); };
dialog.onClosed = [&] { /* runs however the dialog closed */ };
```

`showMessageBox()` builds a sized-to-fit message box in VeloUI's style. The
first button is the default and starts focused, so Enter picks it unless Tab
moved the focus to another button; Esc and the close button dismiss it (-1):

```cpp
velo::showMessageBox(window, "Unsaved changes", "Save before closing?", {"Save", "Discard", "Cancel"},
                     [&](int button) { if (button == 0) save(); if (button != 2 && button != -1) window.close(); });
```

Closing:

- `onCloseRequested` runs when the user closes a window (title bar, Alt+F4,
  taskbar); return `false` to keep it open, e.g. to ask about unsaved changes
  first. While a dialog is open, closing its parent brings the dialog forward
  instead.
- `close()` closes a window without asking. Its dialogs close first, then its
  `onClosed` runs. The `Window` stays valid until control returns to the event
  loop, so it's safe to close a window from its own button.
- The application quits once its last top-level window has closed, unless
  `setQuitWhenLastWindowCloses(false)` keeps it running with none, sleeping
  until `quit()`: for an app that waits in the background to open a window on
  a hotkey (a message hook that `post()`s) or a later launch
  (`onSecondInstance`). Both still run with no window open, and can
  `createWindow()`. Set back to `true` with no top-level window open, the
  application quits as it would have when the last one closed.
- `Application::quit()` makes `run()` return after the current events; `run()`
  then closes the windows still open, newest first, without asking
  `onCloseRequested`, and each window's `onClosed` runs. With
  `processEvents()` driving the loop instead, nothing is closed: the windows
  go, without `onClosed`, along with the `Application`.

A `WindowPlacement` sizes and places a top-level window before it shows,
so it doesn't open centered and then jump:

```cpp
velo::WindowPlacement place = window.placement(); // Position, size, maximized
place.position->x += 32;                          // Cascaded
place.position->y += 32;
velo::Window& next = app.createWindow(markup, place);
```

- `position` is the top-left corner in SDL screen coordinates (pixels on
  Windows); unset, the window opens centered on the primary display. It isn't
  kept on a display: check `SDL_GetDisplayUsableBounds()` for that.
- `size` is in logical pixels, but of the whole window: title bar and menu bar
  included with custom chrome, what is inside the system's frame with system
  chrome. Unset, the document's `width` and `height` size the content.
- `maximized` opens a resizable window maximized; `position` and `size` are
  then where it restores to.
- `Window::placement()` gives the same for an open window. A maximized or
  minimized one gives where it restores to, so a window opened with its
  placement restores the same way. `setPosition(screen)` moves a window, as
  `position`; it does nothing while the window is maximized or fullscreen.

`setFullscreen(true)` makes a top-level window borderless fullscreen on its
current monitor, at the desktop's resolution, covering the taskbar;
`setFullscreen(false)` takes it back to normal or maximized, whichever it was
before, at the same place. `isFullscreen()` tells which, and `placement()`
meanwhile gives the state it goes back to, so a session saved while
fullscreen restores as it would after leaving. With custom chrome the title
bar goes (see [Window chrome](window-chrome.md#fullscreen)). Going in or out
closes an open menu, popup, context menu and tooltip. Dialogs don't go
fullscreen. If the system takes the window in or out of fullscreen on its
own, `onFullscreenChanged` runs once the window has laid out for it (not
after `setFullscreen()`), e.g. to update a View menu's check mark. To hide
the menus and tabs too, hide the menu bar (see [Menus](menus.md#hiding-the-menu-bar)).

`onScaleChanged` runs when `scale()` changes (see [High DPI](high-dpi.md)),
once the window has laid out for the new scale.

`setAlwaysOnTop(true)` (or `alwaysontop="true"` on `<Window>`) keeps a
top-level window floating above other windows, e.g. for a tool palette or
window switcher; `isAlwaysOnTop()` reports its state. No effect on a dialog.
Of several such windows, the one clicked or raised last is in front.

`Window::isActive()` says whether a window has the keyboard focus, as SDL
last reported; a new window starts active. `onActivated` runs when a window
becomes the active one again, e.g. to remember the last active window, which
is where a document opened from the command line can go.
`Widget::window()` finds the window that shows a widget, wherever it moves.

`onKeyDown` receives the key presses that nothing else used (see
[Keyboard focus](keyboard-focus.md)); a key it takes (returns true) types
no text into a text box or a list view's type-ahead. `setTitle()` renames a window.
`Application::processEvents()` handles the queued events once, without
waiting, for driving VeloUI from another loop or tests.

`onMouseBack` and `onMouseForward` run when the mouse's back or forward
button, often at its side, is clicked anywhere in the window, for an app that
goes from place to place as a browser does:

```cpp
window.onMouseBack    = [&] { goBack(); };
window.onMouseForward = [&] { goForward(); };
```

They run on the button's release, as Windows' own apps take it, and leave the
focus where it is. A press that closes a menu or a dropdown does only that, and
one made while another button is held, as in a drag, does nothing.

`onFileDropped(path, at)` runs for each file dropped on a window, e.g. from
Explorer, with its UTF-8 path and where it was dropped, in window
coordinates; not while the window has a dialog open, and not for a drop on a
widget that takes drops itself (see [Drag and drop](drag-and-drop.md)).

`Application::post(fn)` runs `fn` on the UI thread: in `run()` or the next
`processEvents()`, after the events waiting then and before the windows
repaint, waking `run()` if it is waiting for events. It is safe to call from
any thread while the `Application` exists, so callbacks that SDL runs on
another thread can hand their results to the UI:

```cpp
SDL_ShowOpenFileDialog(
    [](void* data, const char* const* files, int) {
        auto* viewer = static_cast<Viewer*>(data);
        if (!files || !files[0]) return;           // Cancelled, or an error
        std::string path = files[0];
        viewer->app.post([viewer, path] { viewer->open(path); });
    },
    &viewer, window.sdlWindow(), filters, 1, nullptr, false);
```

From the UI thread, `post()` runs something once the current events are
handled. Functions run in the order posted; those still waiting when the
application quits don't run.

## Single instance

`SingleInstance::claim(name, args)` makes an application run once per user
session: a later launch hands its command line to the running one and exits,
so that opening a file from Explorer (Open With, a double-click) adds it to
the open window instead of starting a second copy. Call it at the top of
`main`, before the `Application`, on the thread that will run it; a launch
that hands over doesn't start SDL or open a window:

```cpp
int main(int argc, char* argv[]) {
    const std::vector<std::string> args(argv + 1, argv + argc); // UTF-8 with SDL_main.h
    if (!velo::SingleInstance::claim("veloPDF", args)) return 0; // The running one has them
    velo::Application app;
    velo::Window& window = app.createWindow(markup);
    app.onSecondInstance = [&](std::vector<std::string> args, std::string workingDir) {
        for (const std::string& file : args) openTab(window, workingDir, file);
        window.bringToFront();
    };
    for (const std::string& file : args) openTab(window, "", file);
    return app.run();
}
```

- `claim()` returns true for the first instance, which then listens, and
  false once the running one has received the arguments (UTF-8, without
  `argv[0]`) and the folder the launch started in, which relative paths are
  relative to.
- `Application::onSecondInstance` runs on the UI thread, from `run()` or
  `processEvents()` as a `post()`ed function does, once per launch in the
  order they came. Launches that arrive before the `Application` exists or
  before the callback is set wait for it, so files opened while the first
  instance is still starting aren't lost.
- Several launches at once (choosing Open With on a selection of files) all
  reach whichever process wins. One that finds the winner not listening yet,
  or quitting, tries again for up to 10 seconds, after which it carries on as
  an instance of its own rather than lose its files. The first instance
  stops listening when `run()` returns or the `Application` is destroyed;
  launches after that start the next instance.
- On Windows only the process the user just launched may take the
  foreground. Before handing over it lets the running one take it
  (`AllowSetForegroundWindow`), so `bringToFront()` in the callback can
  activate a window that is behind others or minimized.

It is a mutex in the session's `Local\` namespace and a message-only window
that receives the command line as `WM_COPYDATA`; SDL's event loop dispatches
its messages, so there is no extra thread.

`Window::bringToFront()` restores a minimized window, raises it and activates
it. If it has a dialog open, the newest dialog comes forward on top of it and
takes the focus. When Windows doesn't let the application take the
foreground (outside the cases above), the window's taskbar button flashes
until the user picks it.

## Limitations

- Message box lines don't wrap; break long messages with `\n`.
- `SingleInstance` works on Windows only; elsewhere `claim()` always returns
  true. An elevated (administrator) instance doesn't receive launches from
  a normal one: Windows blocks the message, so after its 10 seconds the
  launch opens an instance of its own.
