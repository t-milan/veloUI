# VeloUI

A small retained-mode GUI library for C++17 on top of SDL2, built to feel instant
while staying light enough for old hardware. UIs are declared in a XAML-like
markup, and application logic follows Model–View–Presenter so it can be tested
without a window.

## Design

- **0% CPU at idle.** The loop blocks in `SDL_WaitEvent` instead of spinning at
  60 FPS, drains all queued events with `SDL_PollEvent`, then repaints at most
  once and only if something changed. A fast mouse over a button costs one
  redraw per batch of events, not one per event.
- **Retained widget tree.** Widgets keep their geometry and hover/press state;
  `handleEvent` returns whether a redraw is needed.
- **Cached text.** Each `Label`/`Button` holds its rendered text as an
  `SDL_Texture` and only re-runs `TTF_RenderUTF8_Blended` when the text or
  color changes.
- **Zero-dependency markup parser.** A single-pass `std::string_view` parser,
  no XML library.
- **Renderer fallback.** Uses the hardware renderer with vsync and falls back
  to the software renderer when acceleration is unavailable.
- **MVP.** Models and Presenters have no SDL dependency; only the concrete View
  touches widgets.

## Project layout

```
velo/                      the library (CMake target velo::velo)
  include/velo/
    App.h                  window + event loop host, getById<T>(), markDirty()
    Document.h             UIDocument and UIFactory (markup -> widget tree)
    Markup.h               XAML-lite parser
    Theme.h                colors, parseHexColor, parseInt
    Widget.h               Widget base class, CachedText
    Widgets.h              StackPanel, Label, Button
  src/
examples/
  diagnostics/             demo app: Model, IView, View, Presenter + Presenter tests
tests/                     headless library tests
  support/check.h          tiny test harness (shared with example tests)
external/                  SDL2 / SDL2_ttf MinGW dev packages, fetched by CMake (git-ignored)
```

## Building

Requirements: CMake 3.16+, a C++17 compiler, SDL2 and SDL2_ttf with CMake
config packages.

### Windows (MinGW)

On first configure, CMake downloads the official SDL2 2.32.10 and SDL2_ttf
2.24.0 MinGW development packages into `external/` and verifies their SHA-256
hashes. Later configures reuse them. Pass `-DVELO_FETCH_SDL=OFF` to use your
own SDL install instead.

```
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Executables are written to `build/bin/` with `SDL2.dll` and `SDL2_ttf.dll`
copied alongside. The GCC runtime is linked statically, so the binaries don't
depend on whichever `libstdc++-6.dll` happens to be first on `PATH`.

### Other platforms

Install SDL2 and SDL2_ttf development packages that ship CMake config files
(SDL2_ttf 2.20 or newer), then:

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
| `VELO_FETCH_SDL`      | `ON` with MinGW, otherwise `OFF` | Download the SDL2/SDL2_ttf MinGW packages into `external/` |

## Running

```
build/bin/diagnostics_demo                 # uses the platform's default font
build/bin/diagnostics_demo path/to/font.ttf
```

The default font is `C:/Windows/Fonts/segoeui.ttf` on Windows,
`/System/Library/Fonts/Supplemental/Arial.ttf` on macOS and
`/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf` elsewhere. If the font can't
be loaded the UI still runs, without text.

## Testing

```
ctest --test-dir build --output-on-failure
```

- `velo_tests` covers the markup parser, color/int parsing, document building
  and `getById` type checks, StackPanel layout, and button hover/press/click
  logic. It uses synthetic `SDL_Event`s and never opens a window.
- `diagnostics_tests` drives the Presenter through a fake View. It links
  neither velo nor SDL.

## Markup reference

```xml
<Window title="VeloUI - Diagnostics" width="440" height="230" bg="#18181B">
    <StackPanel id="root" padding="28" spacing="16">
        <Label id="lblTitle" text="System Telemetry" color="#F4F4F5" />
        <Label id="lblStatus" text="Status: Idle" color="#A1A1AA" />
        <Button id="btnAction" text="Run Diagnostic" width="165" height="40" />
    </StackPanel>
</Window>
```

The root must be a `Window` with a single child. Any element can have an `id`,
which registers it for lookup with `getById<T>()`.

| Element      | Attributes (default)                                          |
| ------------ | ------------------------------------------------------------- |
| `Window`     | `title` ("VeloUI Application"), `width` (420), `height` (250), `bg` (`#18181B`) |
| `StackPanel` | `padding` (24), `spacing` (14). Stacks children vertically; children without a width fill the content width. |
| `Label`      | `text`, `color` (`#F4F4F5`). Height is fixed at 26 px.        |
| `Button`     | `text`, `width` (150), `height` (38)                          |

Colors must be `#RRGGBB`. Attribute values must be in double quotes. Comments,
character entities (`&amp;` etc.) and text content between tags are not
supported. Unknown elements become plain containers.

## Using the library

```cpp
#include <velo/App.h>
#include <velo/Widgets.h>

int main(int argc, char* argv[]) {
    velo::App app(R"xaml(
        <Window title="Hello" width="300" height="140">
            <StackPanel padding="20" spacing="12">
                <Label id="msg" text="Not clicked yet" />
                <Button id="btn" text="Click me" />
            </StackPanel>
        </Window>
    )xaml");

    auto* msg = app.getById<velo::Label>("msg");
    auto* btn = app.getById<velo::Button>("btn");
    btn->onClick = [&] {
        msg->setText("Clicked!");
        app.markDirty();   // request a repaint after changing widget state
    };

    return app.run(argc > 1 ? argv[1] : nullptr);
}
```

Link against `velo::velo` (and `SDL2::SDL2main` on Windows):

```cmake
add_executable(hello main.cpp)
target_link_libraries(hello PRIVATE SDL2::SDL2main velo::velo)
velo_copy_runtime_dlls(hello)
```

Call `markDirty()` whenever you change widget state yourself. Redraws caused by
input (hover, press) are tracked automatically. For anything beyond a toy,
put the logic in a Presenter behind a View interface, as `examples/diagnostics`
does, so it can be tested without SDL.

## Current limitations

- Widgets: `StackPanel` (vertical only), `Label` and `Button`.
- Mouse input only; no keyboard focus or text entry.
- One font at a fixed 16 px size.
- Changing a widget's text doesn't repaint on its own; call `App::markDirty()`.
- The parser does no error reporting; malformed markup produces a partial tree.
