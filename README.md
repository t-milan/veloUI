# VeloUI

A small retained-mode GUI library for C++17 on top of SDL3, built to feel instant
while staying light enough for old hardware. UIs are declared in a XAML-like
markup, and application logic follows Model–View–Presenter so it can be tested
without a window.

## Getting started

A window with a label and a button, declared in markup and wired up in C++:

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

### Adding VeloUI to your project

Put VeloUI in your source tree (a copy, or a git submodule) and add it with
`add_subdirectory()`. That builds just the library, not VeloUI's examples
and tests, and on MinGW downloads SDL3 and SDL3_ttf as described under
[Building](#building), unless your project has found SDL3 already:

```cmake
cmake_minimum_required(VERSION 3.21) # For velo_copy_runtime_dlls()
project(hello LANGUAGES CXX)

add_subdirectory(external/VeloUI) # Wherever you put it

add_executable(hello WIN32 main.cpp)
target_link_libraries(hello PRIVATE velo::velo)
velo_copy_runtime_dlls(hello)
```

- `WIN32` makes it a GUI program on Windows, without a console window.
  `SDL_main.h` supplies its `WinMain` entry point, so include it in the file
  that defines `main`.
- `velo_copy_runtime_dlls()` copies `SDL3.dll` and `SDL3_ttf.dll` next to the
  program after each build, so it starts from the build folder. In your own
  project it needs CMake 3.21 or newer; VeloUI itself needs 3.16.
- With MinGW, linking `velo::velo` also links the GCC runtime statically, so
  the program doesn't depend on whichever `libstdc++-6.dll` comes first on
  `PATH`.

There's no install step yet, so `find_package(VeloUI)` isn't supported.

### Errors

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

### Changing what a window shows

Widget setters (`setText()`, `setWidth()`, `setMargin()`, `setChecked()`,
`addItem()`...) tell their window to re-run layout (a new label text may
change its size) or just repaint, and do nothing when the value is
unchanged. Redraws caused by input (hover, press) are tracked too. The few
public fields left (`id`, `tabStop`, callbacks such as `onClick`) don't change
what a window shows. For anything beyond a toy,
put the logic in a Presenter behind a View interface, as `examples/diagnostics`
does, so it can be tested without SDL.

## Design

- **0% CPU at idle.** The loop blocks in `SDL_WaitEvent` instead of spinning at
  60 FPS, drains all queued events with `SDL_PollEvent`, then repaints at most
  once and only if something changed. A fast mouse over a button costs one
  redraw per batch of events, not one per event. A text box's caret blinks
  by waking the loop on a timeout, and stops blinking after 10 s without
  input, so an idle window with a focused text box sleeps too.
- **Retained widget tree.** Widgets keep their geometry and hover/press state;
  `handleEvent` returns whether a redraw is needed.
- **Two-pass layout.** Widgets measure their desired size in the space
  their parent has for them, then parents arrange them in slots with
  alignment. Layout only re-runs on resize or
  when a setter changes something that can affect sizes (a new text), not on
  every hover repaint; see [Layout](docs/layout.md).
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
  are logical pixels; see [High DPI](docs/high-dpi.md).
- **Custom window chrome.** Windows are borderless with a title bar drawn by
  VeloUI (icon, title, minimize/maximize/close) that still behaves natively;
  see [Window chrome](docs/window-chrome.md).
- **Menu bar.** An optional `File`/`Edit`/`Help` style menu bar with dropdowns,
  access keys, shortcuts, item icons and native keyboard and mouse behavior, room
  for a widget after the menus, and an optional line under the row that
  folder tabs there open onto; see
  [Menus](docs/menus.md).
- **Context menus and tooltips.** Any widget can have a right-click menu,
  also opened with Shift+F10 or the Menu key, and a tooltip; a panel's covers
  the widgets inside it. Text boxes come with Cut, Copy and Paste. See
  [Context menus](docs/context-menus.md) and [Tooltips](docs/tooltips.md).
- **Windows and dialogs.** Any number of windows, modal dialogs and message
  boxes in VeloUI's style. Dialogs never block the event loop: results arrive
  in callbacks; see [Windows and dialogs](docs/windows-and-dialogs.md).
- **Keyboard focus.** Tab and Shift+Tab move between the widgets that take
  focus, Space and Enter press buttons, and Enter and Esc reach a dialog's
  default and cancel buttons; see [Keyboard focus](docs/keyboard-focus.md).
- **Themes.** Windows 11 light and dark, following the OS's dark mode as it
  changes, plus a classic and a Nord theme; see [Themes](docs/themes.md).
- **Text styles.** Labels in caption, caption strong, body, body strong,
  subtitle and title styles after Windows 11's type ramp, using a variable
  font's own weights and optical sizes; see [Text styles](docs/text-styles.md).
  Labels can wrap their text to the width they get; see
  [Wrapping](docs/layout.md#wrapping).
- **Text entry.** A single-line `TextBox` with selection, clipboard, undo and
  word movement that behaves like a native edit box, and a list of
  suggestions the app gives it as the user types; see [Text boxes](docs/text-boxes.md).
- **Choices.** `CheckBox`, `RadioButton` groups and a `ComboBox` drop-down
  list with native mouse and keyboard behavior; see
  [Check boxes, radio buttons and combo boxes](docs/choices.md).
- **Toolbars.** Flat `IconButton`s showing PNG, BMP or SVG icons (SVG
  sharp at any scale, monochrome icons following the theme), checkable,
  grouped like radio buttons or dropping down a menu, and a Windows 11
  style `Slider`; see
  [Icon buttons, images and sliders](docs/toolbars.md).
- **Address bars.** A `BreadcrumbBar` shows a path as crumbs, as Windows
  Explorer does: click one to go there, its chevron for a menu the app
  fills (20,000 subfolders scroll), or beside them to type a path; see
  [Breadcrumb bars](docs/breadcrumb-bar.md).
- **Margins and scrolling.** Any widget can have a `margin`, and a
  `ScrollViewer` scrolls its content with Windows 11 style scroll bars, the
  wheel and the keyboard (optionally gliding smoothly), follows the
  keyboard focus, reports its scroll position, passes on Ctrl+wheel for
  zooming and can show a range of the app's own on its bar; see
  [Margins](docs/layout.md#margins) and [Scrolling](docs/scrolling.md).
- **Tabs.** A `TabControl` with horizontal or vertical tabs on any side,
  Qt-like folder tabs or Windows 11 selector tabs, regular or compact,
  optionally reordered by dragging, renamed by double-clicking and closed
  with close buttons, with a strip that can hide while there is only one
  tab or live outside the control in a `TabStrip`, e.g. in the menu bar's
  row; see
  [Tabs](docs/tabs.md).
- **Tree views.** A collapsible `TreeView` of items with icons, expanded and
  collapsed with the mouse or the keys of Windows' tree view, items that load
  their children when first expanded, and per-item tooltips and context
  menus, in regular or compact rows; only the rows in view are drawn. See
  [Tree views](docs/tree-view.md).
- **List views.** A details view like Explorer's, `ListView`, for any number
  of rows: the app says how many there are and supplies the texts and icons
  of the rows in view, so a million rows cost what forty do. Resizable
  columns with sort arrows, Explorer's multiple selection with the mouse and
  keys, also by dragging a rectangle over the rows, type-ahead, tooltips for
  texts that are cut short, and renaming in place: a text box over a cell,
  as Explorer's F2. The app can take a press on a cell for a command of its
  own, such as Ctrl+click on a file's type to select all of that type, and
  the cells that take one are outlined under the pointer. The same items show as icons of any size up to 256 px
  (thumbnails for pictures, asked for at the size drawn), as a list of small
  icons, or as tiles. See
  [List views](docs/list-view.md).

## Project layout

```
velo/                      the library (CMake target velo::velo)
  include/velo/            public headers (see docs/README.md for what each holds)
  src/                     platform-specific code and the built-in themes
docs/                      guides to every part of the library
examples/
  diagnostics/             demo app: Model, IView, View, Presenter + Presenter tests
  layout/                  layout showcase: Grid, horizontal StackPanel, alignment, margins, tabs
                           that can be dragged and renamed, a scrolling summary (make the window
                           smaller), a device tree view, wrapped text on the About tab, menu bar, message boxes, focus,
                           tooltips, context menus on the tabs and the summary,
                           a rename dialog with a text box
                           (File > Rename Window..., F2) whose Rename button is disabled while
                           the title is empty, an options dialog with vertical tabs, a
                           combo box, check box and radio buttons (View > Options..., F9)
  toolbar/                 a document viewer's bottom bar: icon buttons with SVG icons (copied next
                           to the program), a button group for the view and a zoom slider
bench/                     velo_bench micro-benchmarks (opt-in)
tests/                     headless library tests
external/                  SDL3 / SDL3_ttf MinGW dev packages, fetched by CMake (git-ignored)
velo/third_party/nanosvg/  SVG parser and rasterizer (zlib license), used for SVG images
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
| `VELO_BUILD_EXAMPLES` | `ON` when built on its own, `OFF` when added to a project | Build `examples/` |
| `VELO_BUILD_TESTS`    | `ON` when built on its own, `OFF` when added to a project | Build tests and register them with CTest |
| `VELO_BUILD_BENCHMARKS` | `OFF` | Build `velo_bench` (see [Benchmarks](docs/benchmarks.md)) |
| `VELO_FETCH_SDL`      | `ON` with MinGW unless SDL3 was found already, otherwise `OFF` | Download the SDL3/SDL3_ttf MinGW packages into VeloUI's `external/` |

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

`velo_tests` covers the library with synthetic `SDL_Event`s, running window
tests on SDL's offscreen "dummy" video driver, so nothing appears on screen.
`diagnostics_tests` drives the example's Presenter through a fake View,
without velo or SDL. See [Testing](docs/testing.md) for what they cover.

## Documentation

The [docs](docs/README.md) cover each part of the library in depth:

- [Markup reference](docs/markup.md)
- [Layout](docs/layout.md) and [Scrolling](docs/scrolling.md)
- [Menus](docs/menus.md), [Context menus](docs/context-menus.md),
  [Windows and dialogs](docs/windows-and-dialogs.md) and
  [Keyboard focus](docs/keyboard-focus.md)
- Widgets: [Disabled widgets](docs/disabled-widgets.md),
  [Tooltips](docs/tooltips.md), [Text styles](docs/text-styles.md), [Text boxes](docs/text-boxes.md),
  [Check boxes, radio buttons and combo boxes](docs/choices.md),
  [Tabs](docs/tabs.md), [Tree views](docs/tree-view.md), [List views](docs/list-view.md),
  [Icon buttons, images and sliders](docs/toolbars.md) and
  [Breadcrumb bars](docs/breadcrumb-bar.md)
- [Themes](docs/themes.md), [High DPI](docs/high-dpi.md) and
  [Window chrome](docs/window-chrome.md)
- [Benchmarks](docs/benchmarks.md) and [Testing](docs/testing.md)

## Current limitations

- Widgets: `StackPanel`, `Grid`, `ScrollViewer`, `Label`, `Button`, `TextBox`,
  `CheckBox`, `RadioButton`, `ComboBox`, `TabControl`, `TabStrip`, `TreeView`, `ListView`,
  `IconButton`, `Slider` and `BreadcrumbBar`. Only labels wrap their text.
- One font family, with text sizes and weights limited to five label styles.
- Only Windows has been tested: the build, custom chrome (on Windows 11) and
  high DPI.

Each guide in [docs](docs/README.md) ends with the limitations in its area.
