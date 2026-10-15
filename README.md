# VeloUI

A small retained-mode GUI library for C++17 on top of SDL3, built to feel instant
while staying light enough for old hardware. UIs are declared in a XAML-like
markup, and application logic follows Model–View–Presenter so it can be tested
without a window.

## Design

- **0% CPU at idle.** The loop blocks in `SDL_WaitEvent` instead of spinning at
  60 FPS, drains all queued events with `SDL_PollEvent`, then repaints at most
  once and only if something changed. A fast mouse over a button costs one
  redraw per batch of events, not one per event. A text box's caret blinks
  by waking the loop on a timeout, and stops blinking after 10 s without
  input, so an idle window with a focused text box sleeps too.
- **Retained widget tree.** Widgets keep their geometry and hover/press state;
  `handleEvent` returns whether a redraw is needed.
- **Two-pass layout.** Widgets measure their desired size, then parents
  arrange them in slots with alignment. Layout only re-runs on resize or
  when a setter changes something that can affect sizes (a new text), not on
  every hover repaint; see [Layout](#layout).
- **Cached text.** Each widget holds its rendered text as an `SDL_Texture`
  and only re-runs `TTF_RenderText_Blended` when the text or color changes.
- **Zero-dependency markup parser.** A single-pass `std::string_view` parser,
  no XML library.
- **Renderer choice.** Uses SDL's software renderer, which opens a window in
  well under a millisecond and a few MB; `renderer="hardware"` opts into the
  GPU renderer with vsync for large or maximized windows, falling back to
  software when acceleration is unavailable.
- **MVP.** Models and Presenters have no SDL dependency; only the concrete View
  touches widgets.
- **High DPI.** Every window draws its UI at its monitor's scale (125%,
  150%, ...): text is rendered at the larger size and borders, corners and
  glyphs are drawn for it, so nothing is stretched or blurry. Sizes in markup
  are logical pixels; see [High DPI](#high-dpi).
- **Custom window chrome.** Windows are borderless with a title bar drawn by
  VeloUI (icon, title, minimize/maximize/close) that still behaves natively;
  see [Window chrome](#window-chrome).
- **Menu bar.** An optional `File`/`Edit`/`Help` style menu bar with dropdowns,
  access keys, shortcuts and native keyboard and mouse behavior; see
  [Menus](#menus).
- **Windows and dialogs.** Any number of windows, modal dialogs and message
  boxes in VeloUI's style. Dialogs never block the event loop: results arrive
  in callbacks; see [Windows and dialogs](#windows-and-dialogs).
- **Keyboard focus.** Tab and Shift+Tab move between the widgets that take
  focus, Space and Enter press buttons, and Enter and Esc reach a dialog's
  default and cancel buttons; see [Keyboard focus](#keyboard-focus).
- **Themes.** Windows 11 light and dark, following the OS's dark mode as it
  changes, plus a classic and a Nord theme; see [Themes](#themes).
- **Text entry.** A single-line `TextBox` with selection, clipboard, undo and
  word movement that behaves like a native edit box; see [Text boxes](#text-boxes).
- **Choices.** `CheckBox`, `RadioButton` groups and a `ComboBox` drop-down
  list with native mouse and keyboard behavior; see
  [Check boxes, radio buttons and combo boxes](#check-boxes-radio-buttons-and-combo-boxes).
- **Margins and scrolling.** Any widget can have a `margin`, and a
  `ScrollViewer` scrolls its content with Windows 11 style scroll bars, the
  wheel and the keyboard, and follows the keyboard focus; see
  [Margins](#margins) and [Scrolling](#scrolling).
- **Tabs.** A `TabControl` with horizontal or vertical tabs on any side,
  optionally reordered by dragging and renamed by double-clicking; see
  [Tabs](#tabs).

## Project layout

```
velo/                      the library (CMake target velo::velo)
  include/velo/
    Application.h          SDL lifetime, fonts and the event loop; creates windows
    ComboBox.h             drop-down list
    Document.h             UIDocument and UIFactory (markup -> widget tree)
    Grid.h                 Grid panel and GridLength track sizes
    Icon.h                 built-in procedurally drawn app icon
    Markup.h               XAML-lite parser
    Menu.h                 MenuBar, MenuItem and keyboard Shortcut parsing
    MessageBox.h           showMessageBox(): modal message box with buttons
    ScrollViewer.h         scrolling container with scroll bars
    TabControl.h           TabControl and TabItem: pages behind horizontal or vertical tabs
    TextBox.h              single-line text entry
    Theme.h                themes (light, dark, classic, nord, system), parseHexColor, parseInt
    TitleBar.h             custom title bar, caption buttons, window hit testing
    ToggleButton.h         CheckBox and RadioButton
    Widget.h               Widget base class, two-pass layout and margins, scaling (scaled(), px()),
                           focus/text input/tick/popup hooks, drawing helpers (incl. rounded
                           rectangles, glyphs and ClipScope),
                           CachedText
    Widgets.h              StackPanel, Label, ButtonBase, Button
    Window.h               a window or dialog: getById<T>(), markDirty(), openDialog(), close(), focus, theme()
  src/
    PlatformChrome.cpp     Windows-specific window fixes: borderless maximize, corners, dark frame
    Theme.cpp              the built-in themes and Theme::system()
examples/
  diagnostics/             demo app: Model, IView, View, Presenter + Presenter tests
  layout/                  layout showcase: Grid, horizontal StackPanel, alignment, margins, tabs
                           that can be dragged and renamed, a scrolling summary (make the window
                           smaller), menu bar, message boxes, focus, a rename dialog with a text box
                           (File > Rename Window..., F2) whose Rename button is disabled while
                           the title is empty, an options dialog with vertical tabs, a
                           combo box, check box and radio buttons (View > Options..., F9)
bench/                     velo_bench micro-benchmarks (opt-in)
tests/                     headless library tests
  support/check.h          tiny test harness (shared with example tests)
  support/sdl_events.h     offscreen app fixture and synthetic SDL input for window tests
external/                  SDL3 / SDL3_ttf MinGW dev packages, fetched by CMake (git-ignored)
```

## Building

Requirements: CMake 3.16+, a C++17 compiler, SDL3 (3.2 or newer) and SDL3_ttf
(3.2 or newer) with CMake config packages.

### Windows (MinGW)

On first configure, CMake downloads the official SDL3 3.4.18 and SDL3_ttf
3.2.2 MinGW development packages into `external/` and verifies their SHA-256
hashes. Later configures reuse them. Pass `-DVELO_FETCH_SDL=OFF` to use your
own SDL install instead.

```
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Executables are written to `build/bin/` with `SDL3.dll` and `SDL3_ttf.dll`
copied alongside. The GCC runtime is linked statically, so the binaries don't
depend on whichever `libstdc++-6.dll` happens to be first on `PATH`.

### Other platforms

Install SDL3 and SDL3_ttf development packages that ship CMake config files,
then:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Only the Windows/MinGW build has been tested so far.

### Options

| Option               | Default | Effect                     |
| -------------------- | ------- | -------------------------- |
| `VELO_BUILD_EXAMPLES` | `ON`   | Build `examples/`          |
| `VELO_BUILD_TESTS`    | `ON`   | Build tests and register them with CTest |
| `VELO_BUILD_BENCHMARKS` | `OFF` | Build `velo_bench` (see [Benchmarks](#benchmarks)) |
| `VELO_FETCH_SDL`      | `ON` with MinGW, otherwise `OFF` | Download the SDL3/SDL3_ttf MinGW packages into `external/` |

## Running

```
build/bin/diagnostics_demo                 # uses the platform's default font
build/bin/diagnostics_demo path/to/font.ttf
build/bin/layout_demo
```

The `SDL_RENDER_DRIVER` environment variable (e.g. `software`, `direct3d`,
`direct3d11`, `direct3d12`, `opengl`) overrides the renderer chosen in the markup, which is
handy for comparing renderers without rebuilding.

The default font is Segoe UI Variable (`C:/Windows/Fonts/SegUIVar.ttf`) on
Windows 11, Segoe UI (`C:/Windows/Fonts/segoeui.ttf`) on older Windows,
`/System/Library/Fonts/Supplemental/Arial.ttf` on macOS and
`/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf` elsewhere. If the font can't
be loaded the UI still runs, without text.

## Testing

```
ctest --test-dir build --output-on-failure
```

- `velo_tests` covers:
  - the markup parser, color/int parsing, document building and `getById`
    type checks
  - layout: alignment, margins, both StackPanel orientations, Grid track
    sizing, spans and placement, using a fake text measurer
  - scroll viewers: markup, viewport and scroll bar layout, clamping,
    bringing rects into view; in windows the wheel (also nested and
    sideways), the scroll bar, scroll keys, scrolling the focus into view,
    no clicks on content scrolled out of view; nested clipping
  - button hover/press/click logic and the built-in icon
  - the title bar: caption buttons, drag area, resize-edge hit testing
  - the menu bar: markup, shortcut parsing, dropdown layout, mouse and
    keyboard navigation
  - windows and dialogs: event routing, modality, closing and quitting,
    message boxes, sizing to content
  - keyboard focus: Tab order, click to focus, button keys, default and
    cancel buttons, key routing with a menu bar
  - disabled widgets: markup and inheritance; in windows no clicks, focus or
    Tab, the focus moving on, letting go of a press, Enter and Esc, radio
    groups, scroll viewers, combo boxes, disabled tabs and tab controls
  - text boxes: editing, UTF-8, selection, word movement, undo, mouse,
    scrolling, caret blinking, text input routing, clipboard
  - check boxes and radio buttons: markup, toggling, radio groups, their Tab
    order and arrow keys
  - combo boxes: markup, keys while closed and open, mouse, list placement
    and scrolling, how the open list takes the input in a window
  - tab controls: markup, strip and page layout on every side, strip
    scrolling; in windows selecting with the mouse and keys, Ctrl+Tab from
    inside a page and nested tab controls, the focus leaving hidden pages,
    dragging tabs, renaming them
  - themes: the presets, theme colors from markup, switching themes
  - scaling: rounding, layout, widget parts and title bar hit testing at
    150% and 200%; windows opening at a scale factor, rescaling open windows,
    the scroll position, fonts sized for the scale, `VELO_SCALE`

  It uses synthetic `SDL_Event`s; the window tests run SDL's offscreen
  "dummy" video driver, so nothing appears on screen.
- `diagnostics_tests` drives the Presenter through a fake View. It links
  neither velo nor SDL.

## Benchmarks

```
cmake -S . -B build -DVELO_BUILD_BENCHMARKS=ON
cmake --build build --target velo_bench
build/bin/velo_bench                 # all benchmarks
build/bin/velo_bench --startup       # startup phases only
```

`velo_bench` times markup parsing, layout (with fake and real text metrics),
input dispatch, rendering (Direct3D with and without vsync, and software) and
the startup phases, including scaling up to 30,000 widgets, and a three-tab
`TabControl` (building, layout, input, switching tabs, repainting). Run
`--startup` with different `SDL_RENDER_DRIVER` values to compare renderers.

Reference numbers from a Release build on a modern desktop (Windows 11):

| Operation                                   | Time          |
| ------------------------------------------- | ------------- |
| Parse + build the diagnostics demo          | ~7 µs         |
| Parse + build, per widget                   | ~2 µs         |
| Layout of the demo (text sizes cached)      | ~55 ns        |
| Layout, per widget                          | ~35–45 ns     |
| Mouse motion through the demo tree          | ~10 ns        |
| Repaint of the demo, cached text, no present | ~5–7 µs      |
| Repaint after a label text change           | ~60 µs        |
| Renderer creation (Direct3D 9)              | ~155 ms       |

Idle CPU is 0%, and moving the mouse within a widget doesn't repaint.

Renderer creation dominates startup, so the window is only shown once its
first frame is ready. The GPU renderer also accounts for most of the memory:

| `<Window renderer=...>`   | Renderer creation | Private memory | Repaint, 440x262 | Repaint, 2560x1392 |
| ------------------------- | ----------------- | -------------- | ---------------- | ------------------ |
| `hardware` (Direct3D 9)   | ~155 ms           | ~37 MB         | ~0.18 ms         | ~0.21 ms           |
| `software`                | ~0.2 ms           | ~4.3 MB        | ~0.17 ms         | ~4.1 ms            |

On Windows, `hardware` uses SDL's Direct3D 9 renderer. SDL's own default,
Direct3D 11 (`SDL_RENDER_DRIVER=direct3d11`), takes about as long to create
but needs ~57 MB. Elsewhere, and if Direct3D 9 is unavailable, `hardware`
uses SDL's default GPU renderer. Private memory is that of the idle
diagnostics demo. Repaint is the median time to clear, draw the demo and title
bar, and present a visible window without vsync.

`software` is the default: it suits the small tool windows VeloUI is made for,
especially on old hardware with little memory or slow GPU drivers.
`hardware` scales better to large or maximized windows, where a software
repaint takes a few milliseconds.

## Markup reference

```xml
<Window title="VeloUI - Diagnostics" width="440" height="230">
    <StackPanel id="root" padding="28" spacing="16">
        <Label id="lblTitle" text="System Telemetry" />
        <Label id="lblStatus" text="Status: Idle" color="secondary" />
        <Button id="btnAction" text="Run Diagnostic" width="165" height="40" />
    </StackPanel>
</Window>
```

The root must be a `Window` with a single content child, which fills the
window's content area (unless it has its own alignment). It may also contain
one `Menu` (see [Menus](#menus)), before or after the content.

| Element      | Attributes (default)                                          |
| ------------ | ------------------------------------------------------------- |
| `Window`     | `title` ("VeloUI Application"), `width` (420), `height` (250), `bg` (the theme's `windowBg`), `chrome` (`custom`), `resizable` (`true`), `icon` (built-in), `renderer` (`software`) |
| `StackPanel` | `orientation` (`vertical` or `horizontal`), `padding` (24), `spacing` (14) |
| `Grid`       | `rows` (`*`), `columns` (`*`), `padding` (0), `spacing` (0), `rowspacing`, `columnspacing` (both default to `spacing`) |
| `ScrollViewer` | `vscroll` (`auto`), `hscroll` (`disabled`): `auto`, `visible`, `hidden` or `disabled`; contains the content |
| `Label`      | `text`, `color` (`primary`, `secondary` or `#RRGGBB`). Sizes to its text, at least 26 px tall. |
| `Button`     | `text`, `width` (150), `height` (38), `default` (`false`), `cancel` (`false`) |
| `TextBox`    | `text`, `placeholder`. 160 px wide unless stretched or given a `width`; at least 32 px tall. |
| `CheckBox`   | `text`, `checked` (`false`). Left-aligned by default; at least 32 px tall. |
| `RadioButton` | `text`, `checked` (`false`), `group` (none: the radio buttons of the same parent) |
| `ComboBox`   | `placeholder`, `selectedindex` (-1: none); contains `Item`s. As wide as its widest item; at least 32 px tall. |
| `Item`       | `text`: an entry of a `ComboBox`                             |
| `TabControl` | `placement` (`top`, `bottom`, `left` or `right`), `selectedindex` (0), `allowreorder` (`false`), `allowrename` (`false`); contains `TabItem`s |
| `TabItem`    | `header`; contains the page's content                         |
| `Menu`       | Menu bar; contains top-level `MenuItem`s                      |
| `MenuItem`   | `header`, `shortcut`, `enabled` (`true`), `checkable` (`false`), `checked` (`false`) |
| `Separator`  | Line between items of a dropdown                              |

Every widget element (all but `Window`, `Menu`, `MenuItem`, `Separator` and
`Item`) also accepts:

| Attribute            | Meaning                                                |
| -------------------- | ------------------------------------------------------ |
| `id`                 | Registers the widget for lookup with `getById<T>()`    |
| `width`, `height`    | Explicit size in (logical) pixels; `auto` sizes to content |
| `minwidth`, `minheight` | Lower bound for the size, explicit or content       |
| `margin`             | Space around the widget: `8`, `8,4` (left and right, top and bottom) or `8,4,8,0` (left, top, right, bottom) |
| `halign`             | `left`, `center` (or `centre`), `right`, `stretch` (default) |
| `valign`             | `top`, `center` (or `centre`), `bottom`, `stretch` (default) |
| `row`, `column`      | Cell inside a `Grid` parent (0-based, default 0)       |
| `rowspan`, `columnspan` | Number of grid rows/columns to cover (default 1)    |
| `tabstop`            | `false` leaves a focusable widget out of the Tab order |
| `enabled`            | `false` disables the widget and everything inside it (see [Disabled widgets](#disabled-widgets)) |

Enum values such as `orientation`, `halign` and `auto` are case-insensitive.

`width` and `height` are the content size: with custom chrome the window is
32 px taller to fit the title bar. `auto` sizes the window to its content,
but never narrower than the title bar and menu bar need. `resizable="false"`
gives a fixed-size window without a maximize button. `chrome="system"` uses the operating
system's title bar instead. `icon` takes a path to a `.bmp` file, used for the
title bar, taskbar and Alt+Tab; without it VeloUI draws a default icon.
`renderer="hardware"` uses the GPU instead of SDL's CPU renderer (see
[Benchmarks](#benchmarks) for when that's the better choice).

Colors must be `#RRGGBB`. Leave them out where you can: a `Label`'s
`primary` and `secondary` colors and the window background come from the
theme, so they work in both light and dark mode.

Attribute values must be in double quotes and are taken as written:
character entities (`&amp;` etc.) are not supported. Comments
(`<!-- ... -->`) may go anywhere between elements; text between tags is
not supported.

Mistakes in markup are errors: `UIFactory::loadFromMarkup()`, and so
`createWindow()` and `openDialog()`, throw `velo::MarkupError` for malformed
markup (an unclosed or mismatched tag, an unquoted value), an unknown element
or attribute, an element in the wrong place (a `TabItem` outside a
`TabControl`, children of a `Button`) or an `id` used twice. Its `what()` gives
the place, counting lines from the start of the markup string:

```
line 4, column 13: unknown attribute 'minWidth' on <Label> (attribute names are lowercase: 'minwidth')
```

Attribute names and element names are case-sensitive. Attribute *values*
that don't parse (`width="wide"`, `halign="middle"`) are not errors yet: they
keep the default.

## Using the library

```cpp
#include <velo/Application.h>
#include <velo/Widgets.h>

#include <SDL3/SDL_main.h> // Entry point: WinMain on Windows

int main(int argc, char* argv[]) {
    velo::Application app(argc > 1 ? argv[1] : nullptr); // Font; null for the system default
    velo::Window& window = app.createWindow(R"xaml(
        <Window title="Hello" width="300" height="140">
            <StackPanel padding="20" spacing="12">
                <Label id="msg" text="Not clicked yet" />
                <Button id="btn" text="Click me" />
            </StackPanel>
        </Window>
    )xaml");

    auto* msg = window.getById<velo::Label>("msg");
    auto* btn = window.getById<velo::Button>("btn");
    btn->onClick = [&] {
        msg->setText("Clicked!"); // The window lays out again and repaints
    };

    return app.run(); // Returns once the last window has closed
}
```

Link against `velo::velo`. `WIN32` makes it a GUI program on Windows, without
a console window; `SDL_main.h` supplies its `WinMain` entry point, so include
it in the file that defines `main`:

```cmake
add_executable(hello WIN32 main.cpp)
target_link_libraries(hello PRIVATE velo::velo)
velo_copy_runtime_dlls(hello)
```

`Application` initializes SDL and throws `std::runtime_error` if it can't;
`createWindow()` throws `velo::MarkupError` for markup with mistakes. A
`WIN32` program has no console to print an uncaught exception to, so it
would just end without a word. The examples catch exceptions in `main` and
show them with SDL's native message box, which needs no window or font and
adds well under 1 KB:

```cpp
int main(int argc, char* argv[]) try {
    velo::Application app;
    // ...
    return app.run();
} catch (const std::exception& e) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Hello", e.what(), nullptr);
    return 1;
}
```

Widget setters (`setText()`, `setChecked()`, `addItem()`...) tell their window
to re-run layout (a new label text may change its size) or just repaint, and
do nothing when the value is unchanged. Redraws caused by input (hover, press)
are tracked too. Public fields such as `width`, `margin` or `placeholder` can't
do that: after changing one in a shown window, call `Window::markDirty()`.
For anything beyond a toy,
put the logic in a Presenter behind a View interface, as `examples/diagnostics`
does, so it can be tested without SDL.

## Layout

Layout runs in two passes over the widget tree. First every widget measures
its desired size (labels measure their text; panels add up their children).
Then each parent gives every child a slot, and the child places itself in
that slot by its alignment:

- `stretch` fills the slot, unless the widget has an explicit size on that
  axis, in which case it sits at the start (left/top). That's why a `Button`
  with its default 150x38 size stays left-aligned in a vertical stack.
- `left`/`top`, `center`, `right`/`bottom` use the desired size and position
  it in the slot. A widget never grows beyond its slot.

**StackPanel** gives each child its desired size along the stacking direction
and the full content size across it. In a vertical stack, `halign` positions
children horizontally; in a horizontal stack, `valign` positions them
vertically.

**Grid** sizes each row and column from a comma-separated list:

| Track  | Size                                                              |
| ------ | ----------------------------------------------------------------- |
| `auto` | Fits the largest child placed only in that track                  |
| `120`  | Fixed, in pixels                                                  |
| `*`    | Shares the space left after fixed and auto tracks; `2*` gets twice the share of `*` |

A child spanning several tracks that doesn't fit grows the last `auto` track
it covers. Cells outside the grid are clamped to the last row/column.

Centering a row of buttons under a centered heading:

```xml
<Window title="Example" width="400" height="200">
    <Grid rows="auto,*,auto" padding="24" spacing="16">
        <Label text="Are you sure?" halign="center" />
        <StackPanel row="2" orientation="horizontal" padding="0" spacing="12" halign="center">
            <Button text="Yes" width="100" />
            <Button text="No" width="100" />
        </StackPanel>
    </Grid>
</Window>
```

Layout uses the font for text sizes, so it first runs when the window is
created. Setters that can change a widget's size (a new text, combo box
items, a tab header) re-run it before the next repaint; after changing a
size field such as `width` from code, call `Window::markDirty()`. Repaints
caused by input (hover, press) and setters that can't change sizes (a check
mark, a scroll offset) skip layout.

### Margins

A `margin` is space around a widget, kept free inside the slot its parent
gives it, as in WPF. Its desired size includes the margin, so panels and
`auto` grid tracks make room for it; `width`, `height` and the alignment
apply to the widget within it. Where a panel's `padding` and `spacing` are
the same for every child, a margin sets one child apart:

```xml
<StackPanel spacing="8">
    <Label text="Name" />
    <TextBox id="txtName" margin="0,0,0,8" />   <!-- More room below this one -->
    <CheckBox text="Remember me" margin="16,0" />
</StackPanel>
```

`margin="8"` is 8 px on every side, `margin="16,0"` is 16 px left and right,
and `margin="0,0,0,8"` gives left, top, right and bottom. From code, set
`Widget::margin` (a `velo::Thickness`) and call `Window::markDirty()`.

## Scrolling

A `ScrollViewer` shows its content through a viewport and scrolls it:

```xml
<Window title="Settings" width="360" height="300">
    <ScrollViewer>
        <StackPanel>
            <CheckBox text="Option 1" />
            ...
            <CheckBox text="Option 40" />
        </StackPanel>
    </ScrollViewer>
</Window>
```

It wants its content's size, so it only scrolls where its parent gives it
less, as in WPF: as the window's content, in a `*` grid row, or with a
`height`. In a vertical `StackPanel` it would be as tall as its content and
never scroll.

`vscroll` and `hscroll` choose, for each direction, whether it scrolls and
shows a bar. By default it scrolls vertically and not sideways, so the content
is as wide as the viewport and stretches like in any other container.

| Value      | Behavior                                                       |
| ---------- | -------------------------------------------------------------- |
| `auto`     | A bar while the content doesn't fit (the default for `vscroll`) |
| `visible`  | Always a bar, without a thumb while the content fits           |
| `hidden`   | Scrolls with the wheel and keys, without a bar                 |
| `disabled` | Doesn't scroll: the content gets the viewport's size (the default for `hscroll`) |

Scroll bars are 12 px wide and take room from the viewport. Like Windows
11's, they show a thin thumb that thickens over a shaded track while the
pointer is over the bar. Drag the thumb, or press the track to move a page
towards the pointer.

- **Wheel**: 48 px per notch, and smooth scrolling from touchpads.
  Shift+wheel scrolls sideways. The wheel scrolls the innermost scroll viewer
  under the pointer that can still move that way, so a list inside a
  scrolling page scrolls first and the page takes over at its end.
- **Keys**: Up/Down and Left/Right scroll 48 px, PgUp/PgDn a page (less 48
  px, so a little stays in view), Home/End to the top and bottom. They go to
  the scroll viewers around the focused widget, innermost first, once the
  widget, menu shortcuts, Tab and the default and cancel buttons have passed
  on them, and before `Window::onKeyDown`. A focused text box keeps
  Left/Right and Home/End; a combo box keeps the arrows. With nothing
  focused, the window's first scroll viewer gets them.
- **Focus**: moving the focus with the keyboard (Tab, arrows between radio
  buttons) or `Window::setFocus()` scrolls the focused widget into view, in
  every scroll viewer around it. Clicking a partly hidden widget focuses it
  without scrolling, so the click lands where it was aimed.
- Content scrolled out of view takes no clicks and isn't hovered; content
  that a press started on keeps the mouse until the release, so dragging a
  text box selection past the edge works.

```cpp
auto* list = window.getById<velo::ScrollViewer>("list");
list->scrollTo(0, INT_MAX);                       // To the bottom; clamped to the content
list->bringIntoView(window.getById<velo::Widget>("txtNotes")->bounds);
SDL_Point at = list->offset(), most = list->maxOffset();
```

Scrolling only moves the content, without measuring it again, and repaints
skip widgets that are scrolled out of view. Widgets draw in window
coordinates and a scroll viewer clips them to its viewport; a custom widget
that clips its own drawing must use `velo::ClipScope`, which narrows the clip
already set, rather than `SDL_SetRenderClipRect`, which would replace it.
A custom container that clips its children overrides `childClip()`, so
clicks outside it don't reach them.

## Menus

```xml
<Window title="Editor" width="480" height="300">
    <Menu>
        <MenuItem header="_File">
            <MenuItem id="mnuOpen" header="_Open..." shortcut="Ctrl+O" />
            <MenuItem id="mnuSave" header="_Save" shortcut="Ctrl+S" enabled="false" />
            <Separator />
            <MenuItem id="mnuExit" header="E_xit" />
        </MenuItem>
        <MenuItem header="_View">
            <MenuItem id="mnuWrap" header="_Word Wrap" checked="true" />
        </MenuItem>
        <MenuItem header="_Help">
            <MenuItem id="mnuAbout" header="_About" shortcut="F1" />
        </MenuItem>
    </Menu>
    <StackPanel>...</StackPanel>
</Window>
```

```cpp
window.getById<velo::MenuItem>("mnuExit")->onClick = [&] { window.close(); };
window.getById<velo::MenuItem>("mnuAbout")->onClick = [&] {
    velo::showMessageBox(window, "About", "Editor 1.0");
};
```

The menu bar is a 28 px row between the title bar and the content (with
`chrome="system"`, at the top of the client area). Like the title bar, it adds
to the window's declared `height`.

Dropdowns open in a popup window, so they can extend past the window's edges,
like native menus: below their header, shifted left at the right edge of the
screen, and upwards when there's no room below. The popup never takes focus
(the window stays active) and uses SDL's software renderer, so it costs
under a millisecond and a few MB rather than a second GPU renderer. On
Windows 11 it gets the system's rounded menu corners and shadow. If a popup
window can't be created, dropdowns are drawn inside the window instead.

- **`header`**: an underscore marks the access key (`_File`, `E_xit`); `__` is
  a literal underscore.
- **`shortcut`**: shown right-aligned and active whenever no menu is open.
  Modifiers `Ctrl`, `Shift`, `Alt` plus a single character or one of `F1`-`F24`,
  `Enter`, `Esc`, `Space`, `Tab`, `Backspace`, `Del`, `Ins`, `Home`, `End`,
  `PgUp`, `PgDn`, `Up`, `Down`, `Left`, `Right` (case-insensitive). A shortcut
  must match the held modifiers exactly, so `Ctrl+S` doesn't fire on
  `Ctrl+Shift+S`.
- **`enabled="false"`** greys an item out and disables its shortcut; on a
  top-level menu it disables the whole menu. Disabling the open menu from code
  (or the whole menu bar) closes it; disabling the highlighted item clears the
  highlight, so Enter can't run it. A command chosen just before it is
  disabled doesn't run.
- **`checked="true"`** (which implies `checkable`) draws a check mark;
  activating a checkable item toggles `checked` before `onClick` runs.

It behaves like a native Windows menu bar:

- **Mouse.** Pressing a header opens its menu and pressing it again closes it.
  While a menu is open, hovering another header switches to it. An item
  activates when the button is released over it, so press-drag-release works.
  Clicking outside, including on the title bar, only closes the menu.
- **Keyboard.** Tap the left `Alt` key or `F10` to focus the bar (access keys
  are underlined), or press `Alt`+letter to open a menu directly. Right `Alt`
  is left alone, as it is `AltGr` on many keyboard layouts. `Left`/`Right`
  move between menus, `Up`/`Down`/`Home`/`End` between items (skipping
  separators and disabled items), `Enter`/`Space` activate, a letter
  activates the item with that access key, and `Esc` steps back out.
- The menu closes when the window loses focus.

Menu commands run after the closed menu has been repainted, so a command that
blocks (e.g. a native dialog) never shows over a stale dropdown. Items are
`Widget`s, so `getById<velo::MenuItem>()` finds them, and `setEnabled()`,
`setChecked()`, `setHeader()` and `setShortcut()` update the menu at once.

## Windows and dialogs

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
[Keyboard focus](#keyboard-focus)). `setTitle()` renames a window.
`Application::processEvents()` handles the queued events once, without
waiting, for driving VeloUI from another loop or tests.

## Keyboard focus

Each window has at most one focused widget, which gets key presses first.
Buttons, text boxes, check boxes, radio buttons and combo boxes take focus;
labels and panels don't.

- **Tab** and **Shift+Tab** move through the tab stops in markup order (not
  by position on screen), wrapping around. `tabstop="false"` leaves a widget
  out; it can still be focused by clicking it. A group of radio buttons is a
  single tab stop, and the arrow keys move within it.
- **Clicking** a widget that takes focus focuses it. Clicking anything else
  leaves the focus where it was.
- **Disabled widgets** take no focus, and Tab skips them (see
  [Disabled widgets](#disabled-widgets)).
- **Focus rings** appear once the keyboard moves focus and disappear when a
  click focuses a widget, as on Windows. A widget isn't `isFocused()` while
  its window is inactive; the window remembers it and restores it.
- **Dialogs** start on their first tab stop; top-level windows start with
  nothing focused.
- **Buttons**: Space presses the focused button and clicks it on release
  (moving the focus away first cancels), Enter clicks it at once.
- **Default and cancel buttons**: Enter clicks the `default="true"` button,
  unless the focused widget uses Enter itself (a focused button clicks
  itself instead). Esc clicks the `cancel="true"` button. The default button
  is filled with the theme's accent color (in the classic theme, it has a
  stronger border instead).

A key press goes to the first of these that uses it:

1. An open menu, or the menu bar when it has keyboard focus
2. The focused widget. This comes before menu shortcuts, so a widget keeps
   keys it uses (a text box keeps `Del` even if an Edit menu declares it).
   Left Alt always goes to the menu bar.
3. Menu shortcuts, Alt and F10
4. Ctrl+Tab, Ctrl+PgUp/PgDn and the like for the tab controls around the
   focused widget, innermost first (see [Tabs](#tabs))
5. Tab and Shift+Tab
6. Enter and Esc for the default and cancel buttons
7. Scroll keys for the scroll viewers around the focused widget (see
   [Scrolling](#scrolling))
8. `Window::onKeyDown`

From code, `focusedWidget()` returns the focused widget, `setFocus(widget)`
focuses one (or clears the focus with `nullptr`), and `moveFocus()` does what
Tab does.

Custom widgets take focus by overriding `acceptsFocus()` and `handleKey()`,
which returns whether the widget used the key. A widget that edits text also
overrides `wantsTextInput()` and `handleTextInput()`, and one with timed
state (like the caret) overrides `nextTick()` and `tick()`: the event loop
sleeps until the focused widget's next tick is due. `inTabOrder()` takes a
widget out of the Tab order for the moment (radio buttons use it), and
`passFocus()` hands the focus to another widget from `handleKey()`.
`takesFocusAt()` limits where a click focuses the widget (a tab control only
takes focus from its tabs), and `textInputArea()` says where input method
windows should appear, the bounds by default. A widget that draws and drives a
widget of its own outside the tree, as the tab control does with its rename
box, gives it the focus state with `setFocusOf()`. A container that hides some
of its children, as a tab control hides its other pages, returns false from
`showsChild()` for them, and the window then moves the focus off them.

A focused widget can also show a popup, as the combo box does with its list:
`popup()` returns its rect while it is open, and `renderPopup()` draws it.
The window shows it in the same kind of popup window as menu dropdowns
(inside the window if it can't create one), sends the widget all mouse input
while it is open, tells it where popups may go with `setPopupArea()`, and
closes it with `closePopup()` when a menu or dialog opens.

## Disabled widgets

```xml
<CheckBox id="chkProxy" text="Use a proxy" />
<StackPanel id="proxy" padding="0" enabled="false">
    <TextBox id="host" placeholder="Host" />
    <TextBox id="port" placeholder="Port" />
</StackPanel>
```

```cpp
auto* useProxy = window.getById<velo::CheckBox>("chkProxy");
useProxy->onChanged = [&window, useProxy] {
    window.getById<velo::Widget>("proxy")->setEnabled(useProxy->isChecked());
};
```

`enabled="false"` or `setEnabled(false)` disables a widget and everything
inside it. `isEnabled()` is false for a widget that is disabled itself or sits
inside a disabled one; enabling the panel again enables its contents, apart
from those disabled on their own. A disabled widget:

- takes no clicks, wheel or hover, and can't be focused: clicking it leaves the
  focus where it was, Tab skips it, and `setFocus()` returns false for it.
- lets go at once of a press or drag in progress, so a button that disables
  itself in its `onClick` doesn't stay pressed.
- loses the focus, if it has it, to the next tab stop (to nothing if there is
  none), before the window handles any more input.
- isn't clicked by Enter or Esc as the default or cancel button; the key then
  goes on to `Window::onKeyDown`.
- is skipped by the arrow keys in its radio group. If the group's checked
  button is disabled, Tab reaches the group at its first enabled button.
- doesn't scroll, if it is a scroll viewer; the wheel over it scrolls the
  scroll viewer around it.
- is drawn greyed out, in the theme's disabled colors (see [Themes](#themes)).

Tabs can be disabled too (see [Tabs](#tabs)), and so can menus and menu items
(see [Menus](#menus)): a disabled top-level menu disables its items.

Custom widgets need nothing extra to take no input: a container only passes
mouse events on to its enabled children. A container that passes them on
itself, rather than through `Widget::handleEvent()`, should skip children that
aren't `isEnabled()`. `render()` checks `isEnabled()` to draw the disabled look.

## Text boxes

```xml
<TextBox id="txtName" placeholder="Your name" />
<Button id="btnOk" text="Skip" default="true" />
```

```cpp
auto* name = window.getById<velo::TextBox>("txtName");
auto* ok   = window.getById<velo::Button>("btnOk");
name->onTextChanged = [&] {
    ok->setText(name->getText().empty() ? "Skip" : "OK");
};
name->setText("Ada"); // From code: caret at the end, undo history cleared
name->selectAll();
```

A `TextBox` edits one line of UTF-8 text and behaves like a native edit box:

- **Keys**: Left/Right and Home/End move the caret, Ctrl+Left/Right by
  words, and Shift extends the selection. Backspace and Delete remove a
  character or the selection, with Ctrl a word. Ctrl+A selects everything;
  Ctrl+C/X/V (or Ctrl+Ins, Shift+Del, Shift+Ins) copy, cut and paste, and
  pasting keeps only the first line. Ctrl+Z undoes and Ctrl+Y or
  Ctrl+Shift+Z redoes; consecutive typing or deleting undoes as one step.
- **Keys it leaves alone**: Enter, Esc, Tab, Up/Down and Ctrl shortcuts it
  doesn't use go on to the window, so the default and cancel buttons, Tab
  and menu shortcuts like Ctrl+S work while typing. The keys it does use,
  including Ctrl+A/C/X/V/Z/Y, win over menu shortcuts. Characters typed with
  AltGr work; Left Alt is left to menu access keys.
- **Mouse**: a click places the caret, Shift+click and dragging select, a
  double-click selects a word and a triple-click everything. The pointer is
  an I-beam over the box.
- Text wider than the box scrolls to keep the caret in view.
- The caret blinks every 530 ms (Windows' default) for 10 s after the last
  input, then stays on (as GTK does), so the event loop goes back to sleeping.
  Only the focused text box of an active window has a caret.
- `onTextChanged` runs after every change by the user, not after `setText()`.
  The selection only shows while the box has focus.

While a text box is focused, its window turns on SDL text input, so typed
characters (including those from input methods) arrive as text rather than
key presses. Text from a key press that the menu bar used, such as an access
key, is never typed into the box.

## Check boxes, radio buttons and combo boxes

```xml
<ComboBox id="cmbSize" placeholder="Pick a size" selectedindex="1">
    <Item text="Small" />
    <Item text="Medium" />
    <Item text="Large" />
</ComboBox>
<CheckBox id="chkWrap" text="Wrap long lines" checked="true" />
<RadioButton id="optLf" text="LF" group="eol" checked="true" />
<RadioButton id="optCrLf" text="CRLF" group="eol" />
```

```cpp
auto* size = window.getById<velo::ComboBox>("cmbSize");
size->onSelectionChanged = [&] { std::cout << size->selectedText() << "\n"; };
size->addItem("Huge");                 // Lays out again: the items decide the width
size->setSelectedIndex(3);             // From code: no callback

auto* wrap = window.getById<velo::CheckBox>("chkWrap");
wrap->onChanged = [&] { std::cout << (wrap->isChecked() ? "on\n" : "off\n"); };

auto* crlf = window.getById<velo::RadioButton>("optCrLf");
crlf->onChecked = [&] { std::cout << "CRLF\n"; };
crlf->setChecked(true);                // Unchecks LF
```

**Check boxes and radio buttons** draw a 20 px box or circle followed by
their text, checked in the theme's accent color like Windows 11's. They are
left-aligned by default, so only the mark and its text take clicks. A click,
or Space while focused, toggles a check box or checks a radio button; Enter
is left to the default button. `onChanged` and `onChecked` run after the
user's changes, not after `setChecked()`.

Checking a radio button unchecks the others in its group. Radio buttons with
the same `group` form a group wherever they are in the window; those without
one form a group with the other ungrouped radio buttons of the same parent.
A group is a single tab stop, its checked button (or its first, while none is
checked), and the arrow keys move to the previous or next button of the group
and check it, as in native dialogs. Markup should check at most one button
per group.

**Combo boxes** pick one item of a list, like a native drop-down list (the
text can't be edited). The box shows the selected item, or the placeholder
while nothing is selected, and is as wide as its widest item unless given a
`width` or stretched.

- **Mouse**: pressing the box opens the list and pressing it again closes it.
  An item is picked on release over it, so press-drag-release works. A press
  anywhere else just closes the list. The wheel scrolls a long list.
- **Keys while closed**: Up/Down, Home/End and PgUp/PgDn select another item
  without opening the list, and a letter or digit selects the next item
  starting with it. Space, F4 and Alt+Down/Up open the list.
- **Keys while open**: the same keys move the highlight. Enter, Space, F4 and
  Alt+Down/Up pick the highlighted item, Tab picks it and moves on, and Esc
  closes the list without picking anything (and without reaching the cancel
  button). Shortcuts and menu access keys close the list and work as usual.
- The list opens in a popup window, like menu dropdowns: below the box, above
  it if it doesn't fit below, otherwise on the side with more room. It shows
  up to 10 items and scrolls to keep the highlighted one in view; a thin
  thumb shows where in the list it is. The selected item is marked with an
  accent bar.
- `onSelectionChanged` runs after the user picked another item, once the
  list has closed, not after `setSelectedIndex()` or `setItems()`.

## Tabs

```xml
<TabControl id="tabs" allowreorder="true" allowrename="true">
    <TabItem header="General">
        <StackPanel padding="0" margin="0,12,0,0"> ... </StackPanel>
    </TabItem>
    <TabItem id="tabAdvanced" header="Advanced"> ... </TabItem>
</TabControl>
<TabControl placement="left" selectedindex="1"> ... </TabControl>
```

```cpp
auto* tabs = window.getById<velo::TabControl>("tabs");
tabs->onSelectionChanged = [&] { std::cout << tabs->selectedTab()->header() << "\n"; };
tabs->onTabMoved   = [&](int from, int to) { std::cout << from << " -> " << to << "\n"; };
tabs->onTabRenamed = [&](int index) { std::cout << tabs->tab(index)->header() << "\n"; };

tabs->addTab("Log", std::make_unique<velo::Label>("Nothing yet"));
tabs->setSelectedIndex(2);  // From code: no callbacks
tabs->moveTab(2, 0);
window.getById<velo::TabItem>("tabAdvanced")->setHeader("Expert");
```

A `TabControl` shows one of its `TabItem`s at a time, picked with a strip of
tabs. `placement` puts the strip at the `top` (the default) or `bottom`, with
horizontal tabs as wide as their headers, or on the `left` or `right`, with
vertical tabs stacked in a strip as wide as the widest header. As on Windows
11, the selected tab is shaded and marked with an accent bar (on the page's
side of horizontal tabs, on the outer side of vertical ones), and a line
separates the strip from the page. The pages get no padding of their own: give
their content a `margin`.

- **Mouse**: pressing a tab selects it. The wheel scrolls a strip whose tabs
  don't fit; selecting a tab scrolls it into view.
- **Keys** while the tab control is focused: Left/Right (Up/Down for vertical
  tabs) select the previous or next tab, Home/End the first or last.
  Anywhere inside it, also on a widget in a page: Ctrl+Tab and Ctrl+PgDn select
  the next tab, Ctrl+Shift+Tab and Ctrl+PgUp the previous one, wrapping around.
- **Reordering** (`allowreorder="true"`, `allowReorder`): dragging a tab along
  the strip moves it; the other tabs make room as it passes the middle of each.
  Esc cancels the drag, as does the focus moving away. Ctrl+Shift+PgUp/PgDn
  move the selected tab back or forward.
- **Renaming** (`allowrename="true"`, `allowRename`): double-clicking the
  selected tab, or F2 while the tab control is focused, edits its header in a
  text box over the tab, with all the text selected. Enter, or moving the focus
  away (clicking elsewhere, Tab, switching windows), keeps the new name; Esc
  keeps the old one, and an empty name is ignored. Keys the box doesn't use
  end the edit and then work as usual, apart from Up/Down, which do nothing.
  `startRename(index)` starts it from code once the tab control is focused.
- **Disabled tabs** (`enabled="false"` on a `TabItem`) are greyed out, can't
  be pressed or renamed, and the keys above skip them. `setSelectedIndex()`
  still selects one, showing its page with everything on it disabled.
- The tab control takes focus from clicks on its tabs, not on its pages, and
  is a tab stop before the widgets of the shown page. Widgets on hidden pages
  are laid out with no size, so they take no clicks and Tab skips them. If the
  focused widget's page is hidden, the tab control gets the focus; focusing a
  widget on a hidden page with `setFocus()` shows its page.
- It is as large as its strip plus its largest page, so switching tabs never
  resizes it.
- `onSelectionChanged`, `onTabMoved` and `onTabRenamed` run after the user's
  changes (a drag is reported once, on release), not after
  `setSelectedIndex()`, `moveTab()` or `setHeader()`. A renamed tab is resized
  at once, and the window lays out again so a vertical strip can grow to fit
  it.

Tabs use the menu colors: `menuHighlight` shades the selected and hovered
tabs, `menuSeparator` draws the line, and a dragged tab is lifted in `menuBg`
with a `menuBorder`.

## Themes

By default an application follows the OS: `Theme::dark()` while Windows is in
dark mode, `Theme::light()` otherwise (also when the OS doesn't say), and it
switches open windows over when the user changes the setting. Both follow
Windows 11: grey buttons with 4 px corners, and the default button filled with
the accent color.

```cpp
velo::Application app(nullptr, velo::Theme::nord()); // A fixed theme instead
app.setTheme(velo::Theme::classic());               // Restyles every open window
app.followSystemTheme();                              // Back to following dark mode
```

| Theme              | Look                                                        |
| ------------------ | ----------------------------------------------------------- |
| `Theme::light()`   | Windows 11 light; also what `Theme{}` is                    |
| `Theme::dark()`    | Windows 11 dark, with a light-blue accent and black text on it |
| `Theme::classic()` | VeloUI's original look: zinc greys, blue buttons, square corners |
| `Theme::nord()`    | Slate greys with a frost-blue accent and 6 px corners       |

For your own theme, start from one of these and change its fields, e.g.
`accentNormal`, `windowBg` or `cornerRadius` (a radius above half a widget's
height makes pills). Combo boxes use the text box colors (`input...`) and
their lists, like tabs, the menu colors (`menu...`); unchecked check boxes and radio
buttons use `toggleBg`, `toggleBgHover`, `toggleBgPressed` and `toggleBorder`.
Disabled widgets draw their text in `textDisabled`, and buttons, text boxes,
combo boxes and unchecked marks in `controlDisabled` with a `borderDisabled`;
the default button and checked marks are filled with `accentDisabled` and
marked in `accentTextDisabled`. `isDark` asks Windows for a matching window frame: the
border of custom-chrome windows and the title bar with `chrome="system"`.
The built-in window icon is drawn in `accentNormal`.

Widgets look colors up in the theme when they draw, so nothing needs rebuilding
when it changes. Colors fixed in markup (`bg`, a `Label`'s `#RRGGBB`) stay as
they are in every theme. From code, `Label::setTone()` picks the theme's
primary or secondary text color and `Label::setColor()` fixes one.

A theme is about 200 bytes. Rounded corners are drawn from one small
antialiased disc texture per radius and renderer, made on first use: a rounded
rectangle is three rectangle fills and four corner blits, a few microseconds
per frame for a typical window.

## High DPI

Sizes in markup, themes and widget properties are logical pixels, as are the
sizes in this README. Each window has a scale, `Window::scale()`: the scale of
its monitor (the "Scale" setting in Windows' display settings, 1.5 for 150%).
At 150%, a `width="100"` button is 150 pixels wide, text uses a 24 px font
instead of 16 px, and a 1 px border is 2 px. Text is rendered at its scaled
size, never stretched, and rounded corners, check marks and caption glyphs
are drawn for the new size, so the UI stays sharp. At 100% nothing changes:
VeloUI draws exactly what it drew before it scaled.

When a window moves to a monitor with another scale, or the user changes the
setting, it lays out at the new scale and resizes to keep its logical size
(unless it is maximized). SDL counts a window as being on the other monitor
once most of it (80%) is there; while the window is being dragged, it switches
when the drag ends. Dialogs open at their parent's scale.

Positions are window pixels: `bounds`, mouse coordinates in SDL events,
`ScrollViewer::offset()` and SDL window sizes. A custom widget converts its
logical sizes with `px()`, which uses the scale its last `measure()` got;
`velo::scaled(size, scale)` does the same anywhere.

`Application::setScaleFactor()` multiplies every window's scale, e.g. for a
zoom setting; the `VELO_SCALE` environment variable sets it at startup. With
`VELO_SCALE=2` a 100% monitor previews the UI at 200%:

```
VELO_SCALE=1.5 build/bin/layout_demo
```

`SDL_WINDOWS_DPI_AWARENESS=unaware` in the environment opts out: VeloUI then
draws at 100% and Windows stretches the window as a bitmap, blurry but at the
right size.

## Window chrome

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

## Current limitations

- Widgets: `StackPanel`, `Grid`, `ScrollViewer`, `Label`, `Button`, `TextBox`,
  `CheckBox`, `RadioButton`, `ComboBox` and `TabControl`. No text wrapping yet, and
  `padding` is the same on every side (use a child's `margin` otherwise).
- Scroll viewers jump rather than animate, and scroll bars have no arrow
  buttons; holding a press on the track pages once, not repeatedly. Dragging
  a selection or a pressed button past the edge doesn't scroll. A scroll
  viewer doesn't take focus itself, and the content is measured whole, so
  very long lists cost layout time for every item (repaints only draw what
  is in view).
- Keyboard focus: arrow keys don't move between buttons, and the Tab order
  can't be changed.
- Text boxes are single-line, with no password mode, read-only mode or
  length limit. Input method (IME) composition isn't drawn inside the box;
  only the system's own composition window is positioned at it, which is
  untested. The caret moves by code point, not by grapheme cluster (an emoji
  with a modifier takes several presses), and right-to-left text isn't
  supported.
- Combo boxes can't be edited and have no disabled items; their lists scroll
  with the keys and the wheel, but the scroll thumb can't be dragged. Typing
  a letter matches only the first character of items, and only ASCII. Check
  boxes have no third (indeterminate) state.
- Tabs have no close buttons or icons, and can't be dragged
  to another tab control or out into a window. A strip whose tabs don't fit
  scrolls with the wheel and to the selected tab, but has no scroll buttons,
  and doesn't scroll by itself while a tab is dragged past its end. Vertical
  tabs show their headers on one line, clipped if too long. A rename box is
  at least 120 px wide, so it can cover the neighbours of a short tab.
- Message box lines don't wrap; break long messages with `\n`.
- Menus can't nest (no submenus), and top-level menus must contain items.
  A dropdown taller than the screen doesn't scroll.
- One font at a fixed 16 px size (scaled with the window).
- All windows of an application share one theme.
- Public widget fields (`width`, `margin`, `placeholder`...) don't update a
  shown window when changed; call `Window::markDirty()` afterwards.
- Attribute values that don't parse keep their default instead of being
  reported as errors.
- Custom chrome has only been tested on Windows 11. The Windows 11 Snap
  Layouts flyout (hovering the maximize button) isn't supported.
- Icons must be BMP files (no SDL_image dependency); an icon file is drawn
  scaled from its own size, only the built-in icon is redrawn for the scale.
- High DPI has only been tested on Windows.
