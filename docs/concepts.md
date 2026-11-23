# Concepts

The ideas every other guide builds on: what owns what, how markup becomes
widgets, how code reacts to the user and changes what a window shows, and
the one rule about threads. The [README](../README.md#getting-started) has a
first program to read alongside.

## Application and windows

An app has one `velo::Application`. It starts SDL, opens the fonts, keeps
the theme and runs the event loop. It also owns every window:

```cpp
velo::Application app;                                // Throws std::runtime_error if SDL can't start
velo::Window& window = app.createWindow(markup);      // Painted and shown at once
return app.run();                                     // Until the last window closes
```

`createWindow()` returns a reference, not an owning pointer: the
Application destroys a window after it closes, once its `onClosed` has run
and control is back in the event loop. Don't keep a `Window&` or a widget
pointer for later use past that point. `Window::isOpen()` tells whether a
window is still open.

A dialog is a window too, opened over another with `openDialog()` (see
[Windows and dialogs](windows-and-dialogs.md)). It returns at once: VeloUI
has one event loop and never runs a nested one, so results come back
through callbacks.

## Markup and the widget tree

A window shows a tree of widgets: panels such as `StackPanel` and `Grid`
contain other widgets, and each widget draws itself and takes input inside
the rectangle the layout gives it. Markup is the usual way to build that
tree:

```xml
<Window title="Search" width="360" height="auto">
    <StackPanel>
        <TextBox id="query" placeholder="Find" halign="stretch" />
        <Button id="go" text="Search" default="true" />
    </StackPanel>
</Window>
```

`createWindow()` parses it with `UIFactory::loadFromMarkup()`, builds the
widgets and lays them out. A mistake in the markup throws
`velo::MarkupError`, with the line and column. The
[Markup reference](markup.md) lists every element and attribute, and
[Layout](layout.md) explains how sizes and alignment work.

Widgets with an `id` are found with `getById<T>()`, which returns null if
there is no widget with that id or it isn't a `T`:

```cpp
auto* query = window.getById<velo::TextBox>("query");
auto* go    = window.getById<velo::Button>("go");
```

The window owns its widgets. A pointer from `getById()` stays valid while
the widget is in the window, so look widgets up once, after creating the
window, and keep the pointers.

The tree can also be built or changed from code: `addChild()` adds a widget
(made with `std::make_unique`) to a panel, and `removeChild()` takes one out
and hands it back. `getById()` only finds widgets that came from markup.

## Reacting to the user

Widgets report what the user did through `std::function` members, set from
code:

```cpp
go->onClick = [query, &window] {
    if (query->getText().empty()) window.setFocus(query);
    else search(query->getText());
};
```

Each widget's guide lists its callbacks: `onClick` on buttons,
`onTextChanged` on text boxes, `onChanged` on check boxes,
`onValueChanged` on sliders, `onSelectionChanged` on combo boxes, tabs,
tree views and list views, and so on. A window has some of its own, such
as `onCloseRequested`, `onClosed` and `onKeyDown`.

Callbacks run on the UI thread, inside `run()`, between events. A callback
can do anything the rest of the app can: change widgets, open a dialog,
close its own window or create others.

Most callbacks report what the user did, not changes made from code:
`setText()` on a text box doesn't call its `onTextChanged`, and
`setChecked()` doesn't call a check box's `onChanged`. A few report a state
however it changed, such as a scroll viewer's `onScrolled`. The comment on
each callback in its header says which.

## Changing what a window shows

Change a widget through its setters: `setText()`, `setChecked()`,
`setEnabled()`, `setVisible()`, `addItem()` and the rest. A setter tells
the window what it changed, and the window does the minimum before the
next frame:

- a change that can affect sizes, such as a new text, lays the window out
  again and repaints it;
- a change that can't, such as a new color, only repaints it;
- a setter given the value the widget already has does nothing.

However many widgets change in one callback, the window lays out and paints
once afterwards, so there's no need to batch changes or ask for a redraw.
`Window::markDirty()` is for anything else the drawing depends on, and
`Window::updateLayout()` lays out at once, for code that needs the new
sizes straight away.

The few public fields that aren't setters (`id`, `tabStop`, the callbacks)
don't change what a window shows.

## Sizes and pixels

Sizes in markup and in setters are logical pixels. On a display scaled to
150%, a window draws everything 1.5 times as large, so the UI keeps its size
and stays sharp. Widgets' `bounds`, mouse positions and scroll offsets are
window pixels. Only custom widgets and code that works with raw positions
need to tell them apart; see [High DPI](high-dpi.md).

## The event loop and threads

`run()` sleeps until something happens: input, a window event, a timer a
widget asked for (a blinking caret), or a function `post()`ed from another
thread. It then handles everything queued, runs the callbacks, and lays
out and repaints only the windows that changed. An idle app uses no CPU.

Widgets and windows may only be used from the UI thread, the one that runs
`run()`. Work on other threads hands its result over with `post()`, which
runs a function on the UI thread before the next repaint:

```cpp
// Runs on a worker thread when a download finishes
void Downloads::finished(std::string status) {
    app_.post([this, status] { statusLabel_->setText(status); });
}
```

Check that the window is still open in the posted function if it can close
while the work runs. `processEvents()` handles what is queued without
waiting, to drive VeloUI from another loop or from tests.

## Themes

Colors come from the theme. By default the app follows Windows' light or
dark mode as it changes; `Application::setTheme()` picks one instead (see
[Themes](themes.md)). Leave colors out of markup where you can: a label's
`primary` and `secondary` colors, and card backgrounds, follow the theme.

## Structuring an app

For anything beyond a small tool, keep the app's logic out of the widget
code, so it can be tested without a window. `examples/diagnostics` shows
one way, Model-View-Presenter:

- the **Model** holds the app's state and rules, with no UI code;
- the **View** is an interface (`IDiagnosticsView`) of what the presenter
  needs from the screen, such as `setStatusText()` and
  `onActionTriggered()`, and a class that implements it with VeloUI:
  it creates the window and looks up its widgets;
- the **Presenter** reacts to the View's events, updates the Model and
  tells the View what to show.

The presenter's tests (`DiagnosticsPresenter_test.cpp`) use a fake View
and need neither VeloUI nor SDL. VeloUI's own tests show how to test the
UI itself, by sending SDL events to windows on SDL's offscreen video driver;
see [Testing](testing.md).

## Making your own widgets

Every widget, built-in or not, is a subclass of `velo::Widget`. An app can
write its own, use them in markup like the built-in ones, and give them
focus, tooltips, context menus and the theme's colors; see
[Custom widgets](custom-widgets.md).
