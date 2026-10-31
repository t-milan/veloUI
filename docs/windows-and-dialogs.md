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
- The application quits once its last top-level window has closed.

`onKeyDown` receives the key presses that nothing else used (see
[Keyboard focus](keyboard-focus.md)). `setTitle()` renames a window.
`Application::processEvents()` handles the queued events once, without
waiting, for driving VeloUI from another loop or tests.

`onFileDropped(path, at)` runs for each file dropped on a window, e.g. from
Explorer, with its UTF-8 path and where it was dropped, in window
coordinates; not while the window has a dialog open.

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

## Limitations

- Message box lines don't wrap; break long messages with `\n`.
