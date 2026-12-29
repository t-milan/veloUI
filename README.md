# VeloUI

A small retained-mode GUI library for C++17 on top of SDL3, built to feel instant
while staying light enough for old hardware. UIs are declared in a XAML-like
markup, and application logic follows Model–View–Presenter so it can be tested
without a window.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/explorer-photos-dark.png">
  <img src="docs/images/explorer-photos-light.png" alt="veloExplorer, a file manager built with VeloUI, showing a folder of photos">
</picture>

*veloExplorer, a file manager built with VeloUI. The screenshots on this page
follow your GitHub theme, as VeloUI's apps follow the system's.*

[Built with VeloUI](#built-with-veloui) · [Examples](#examples) ·
[Features](#features) · [Getting started](#getting-started) ·
[Documentation](docs/README.md)

## Built with VeloUI

VeloUI grows with real apps, and these are three of them.

### veloExplorer

A fast alternative to Windows Explorer, for Windows and Linux: tabs, a folder
tree, thumbnails, search as you type, drag and drop with other programs, and
undo. It uses the list view, tree view, breadcrumb bar, tabs in the title bar
and splitters.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/explorer-details-dark.png">
  <img src="docs/images/explorer-details-light.png" alt="veloExplorer showing a project folder in its details view">
</picture>

### veloPDF

A minimal PDF viewer on MuPDF: continuous, side by side and grid layouts,
bookmarks, search and tabs that tear off into windows of their own. Its pages
are a [custom widget](docs/custom-widgets.md) inside a `ScrollViewer`.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/pdf-search-dark.png">
  <img src="docs/images/pdf-search-light.png" alt="veloPDF searching a document, with its bookmarks beside the pages">
</picture>

### veloUnison

[veloUnison](https://github.com/t-milan/unison) compares two folders and shows
what a sync will copy, replace, rename and delete before it runs. Three list
views scroll as one, and its tests load a review of 100,000 changes.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/unison-review-dark.png">
  <img src="docs/images/unison-review-light.png" alt="veloUnison reviewing the differences between two folders">
</picture>

## Examples

The form and the menu below are exactly the markup under them.

### A form

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/form-dark.png">
  <img src="docs/images/form-light.png" alt="An export form with a text box, combo box, slider, check box and two buttons" width="380">
</picture>

```xml
<Window title="Export" width="380" height="auto">
    <Grid columns="auto,*" rows="auto,auto,auto,auto,auto" padding="20" columnspacing="16" rowspacing="12">
        <Label text="File name" valign="center" />
        <TextBox column="1" text="holiday.mp4" />
        <Label row="1" text="Format" valign="center" />
        <ComboBox row="1" column="1" halign="stretch" selectedindex="0">
            <Item text="MP4 (H.264)" />
            <Item text="WebM (VP9)" />
        </ComboBox>
        <Label row="2" text="Quality" valign="center" />
        <Slider row="2" column="1" value="70" ticks="0,50,100" />
        <CheckBox row="3" column="1" text="Include subtitles" checked="true" />
        <StackPanel row="4" column="1" orientation="horizontal" halign="right" padding="0" spacing="8">
            <Button text="Export" width="96" default="true" />
            <Button text="Cancel" width="96" cancel="true" />
        </StackPanel>
    </Grid>
</Window>
```

`Export` is the default button, so Enter clicks it, and Esc clicks `Cancel`.
More in [Layout](docs/layout.md), [Text boxes](docs/text-boxes.md) and
[Choices](docs/choices.md).

### Menus

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/menu-dark.png">
  <img src="docs/images/menu-light.png" alt="A File menu with shortcuts, a check mark and an open submenu" width="420">
</picture>

```xml
<Window title="Notes" width="420" height="250">
    <Menu>
        <MenuItem header="_File">
            <MenuItem header="_New" shortcut="Ctrl+N" />
            <MenuItem header="_Open..." shortcut="Ctrl+O" />
            <Separator />
            <MenuItem header="_Theme">
                <MenuItem header="_Light" group="theme" checked="true" />
                <MenuItem header="_Dark" group="theme" />
            </MenuItem>
            <MenuItem header="_Word Wrap" checked="true" />
        </MenuItem>
        <MenuItem header="_Edit" />
    </Menu>
</Window>
```

Access keys, shortcuts, check marks and radio groups work as they do in native
menus. More in [Menus](docs/menus.md) and [Context menus](docs/context-menus.md).

### Live charts

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/chart-dark.png">
  <img src="docs/images/chart-light.png" alt="Two charts of temperature and fan speed that share a time axis and a mark" width="560">
</picture>

```xml
<TimeChart id="temperature" color="#C42B1C" darkcolor="#FF7882" />
```

```cpp
window.getById<velo::TimeChart>("temperature")->addPoint(seconds, degrees); // Each reading
```

The whole program is [examples/chart](examples/chart/main.cpp). More in
[Time charts](docs/time-chart.md).

### Themes

![The same window in the light, dark, Nord and classic themes](docs/images/themes.png)

```cpp
app.setTheme(velo::Theme::nord()); // Or light(), dark(), classic() or your own
```

Without a call, an app follows the system's light or dark mode, also when it
changes. More in [Themes](docs/themes.md).

## Features

- **Markup** declares windows in a XAML-like language, with errors that
  give the line and column, and an app's own widgets as elements; see the
  [Markup reference](docs/markup.md).
- **Layout** with `StackPanel`, `Grid` and splitters, `Border`, margins,
  wrapping text and `ScrollViewer`s that can glide; see
  [Layout](docs/layout.md) and [Scrolling](docs/scrolling.md).
- **Controls**: buttons, text boxes with suggestions, check boxes, radio
  buttons, combo boxes, sliders, toolbars of SVG, PNG or BMP icon buttons,
  and an address bar of breadcrumbs, as in Explorer; see
  [Text boxes](docs/text-boxes.md), [Choices](docs/choices.md),
  [Toolbars](docs/toolbars.md) and [Breadcrumb bars](docs/breadcrumb-bar.md).
- **Tabs** on any side, reordered, renamed and closed by the user, and
  dragged between windows; see [Tabs](docs/tabs.md).
- **Tree and list views**: a tree that loads children as they expand, and
  an Explorer-like list view for any number of rows, in details, icons,
  list and tiles views; see [Tree views](docs/tree-view.md) and
  [List views](docs/list-view.md).
- **Menus, context menus and tooltips** with access keys and shortcuts;
  see [Menus](docs/menus.md).
- **Windows and dialogs**: any number of windows, modal dialogs and message
  boxes that never block the event loop, a custom title bar that behaves
  natively, and single-instance apps; see
  [Windows and dialogs](docs/windows-and-dialogs.md).
- **Drag and drop** of list and tree items, within the app and to and from
  other programs; see [Drag and drop](docs/drag-and-drop.md).
- **Windows 11's look**: light and dark themes that follow the system,
  Windows 11's type ramp, and sharp drawing at every display scale; see
  [Themes](docs/themes.md) and [High DPI](docs/high-dpi.md).
- **Native keyboard behavior**: Tab order, default and cancel buttons, and
  the keys each control has on Windows; see
  [Keyboard focus](docs/keyboard-focus.md).
- **Testable**: app logic can follow Model-View-Presenter, and UI tests run
  headless on SDL's offscreen driver; see [Testing](docs/testing.md).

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

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/hello-dark.png">
  <img src="docs/images/hello-light.png" alt="The window before and after a click on its button" width="620">
</picture>

### Adding VeloUI to your project

Put VeloUI in your source tree (a copy, or a git submodule of
`https://github.com/t-milan/veloUI.git`) and add it with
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

## How it works

- **0% CPU at idle.** The event loop sleeps in `SDL_WaitEvent` instead of
  spinning at 60 FPS, handles everything queued when it wakes, then lays
  out and repaints only the windows that changed, at most once. A fast mouse
  over a button costs one redraw per batch of events, not one per event. A
  text box's caret blinks by waking the loop on a timeout, and stops after
  10 s without input.
- **Retained widget tree.** Widgets keep their geometry and state between
  frames. Layout runs in two passes (measure, then arrange) and only when
  something that can change sizes changed, not on every hover repaint; see
  [Layout](docs/layout.md).
- **Cached text.** Each widget keeps its rendered text as an `SDL_Texture`
  and renders it again only when the text, color or font changes.
- **Zero-dependency markup parser.** A single-pass `std::string_view`
  parser, no XML library.
- **Software rendering by default.** SDL's software renderer opens a window
  in well under a millisecond and a few MB; `renderer="hardware"` opts into
  the GPU, with vsync, for large or maximized windows (see
  [Benchmarks](docs/benchmarks.md)).

## Project layout

```
velo/                      the library (CMake target velo::velo)
  include/velo/            public headers (see docs/README.md for what each holds)
  src/                     platform-specific code and the built-in themes
docs/                      guides to every part of the library
examples/
  chart/                   two live time charts that share their time axis and mark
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

VeloUI is developed on Windows 11 with MinGW. It also runs on Linux, on Wayland
and X11, where veloExplorer uses it.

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
build/bin/toolbar_demo
build/bin/chart_demo
```

`layout_demo` shows most of the widgets in one window:

![The layout demo: a tree with columns in the light theme, a tiles view in the dark theme](docs/images/layout-demo.png)

The `SDL_RENDER_DRIVER` environment variable (e.g. `software`, `direct3d`,
`direct3d11`, `direct3d12`, `opengl`) overrides the renderer chosen in the markup, which is
handy for comparing renderers without rebuilding.

The default font is Segoe UI Variable (`C:/Windows/Fonts/SegUIVar.ttf`) on
Windows 11, Segoe UI (`C:/Windows/Fonts/segoeui.ttf`) on older Windows,
`/System/Library/Fonts/Supplemental/Arial.ttf` on macOS and Noto Sans
elsewhere, or DejaVu Sans if that isn't found, looked for in the usual folders
of Arch, Debian and Fedora. If the font can't be loaded the UI still runs,
without text.

## Testing

```
ctest --test-dir build --output-on-failure
```

`velo_tests` covers the library with synthetic `SDL_Event`s, running window
tests on SDL's offscreen "dummy" video driver, so nothing appears on screen.
`diagnostics_tests` drives the example's Presenter through a fake View,
without velo or SDL. See [Testing](docs/testing.md) for what they cover.

## Documentation

The [docs](docs/README.md) cover each part of the library in depth. New to
VeloUI? Start with [Concepts](docs/concepts.md), then
[Custom widgets](docs/custom-widgets.md) once the built-in ones aren't enough.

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

## Changing VeloUI

VeloUI grows with the apps built on it. When an app needs something VeloUI
doesn't have and other apps could use it too, add it here rather than
working around it in the app, then move the app's submodule to the new
commit. Something only one app needs stays in that app, built on VeloUI's
public API, even when it works around what VeloUI does.

- Make the API general: something any app could use, named for what it
  does rather than for the app that asked. No app's concepts, names or
  defaults.
- Prefer extending an existing widget, callback or markup attribute to adding
  a parallel one.
- Add tests, document the change in its guide under [docs](docs/README.md)
  (including that guide's limitations), and show it in an example when it is
  visible.

## Current limitations

- Widgets: `StackPanel`, `Grid`, `ScrollViewer`, `Label`, `Button`, `TextBox`,
  `CheckBox`, `RadioButton`, `ComboBox`, `TabControl`, `TabStrip`, `TreeView`, `ListView`,
  `IconButton`, `Slider`, `ProgressBar`, `TimeChart` and `BreadcrumbBar`. Only labels wrap their text.
- One font family, with text sizes and weights limited to five label styles.
- Windows 11 gets the most testing. Linux is newer, and macOS hasn't been tested.

Each guide in [docs](docs/README.md) ends with the limitations in its area.

## License

VeloUI is available under the [MIT license](LICENSE). It includes
[NanoSVG](velo/third_party/nanosvg/LICENSE.txt) (zlib license) and uses SDL3 and
SDL3_ttf (zlib license).
