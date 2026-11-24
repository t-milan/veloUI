# Benchmarks

```
cmake -S . -B build -DVELO_BUILD_BENCHMARKS=ON
cmake --build build --target velo_bench
build/bin/velo_bench                 # all benchmarks
build/bin/velo_bench --startup       # startup phases only
```

`velo_bench` times markup parsing, layout (with fake and real text metrics),
input dispatch, rendering (Direct3D with and without vsync, and software) and
the startup phases, including scaling up to 30,000 widgets, and a three-tab
`TabControl` (building, layout, input, switching tabs, repainting), and a
`ListView` of 1,000,000 rows of 4 columns (setting the count, repainting,
scrolling a row, a page and far away). Run
`--startup` with different `SDL_RENDER_DRIVER` values to compare renderers.

Reference numbers from a Release build on a modern desktop (Windows 11):

| Operation                                   | Time          |
| ------------------------------------------- | ------------- |
| Parse + build the diagnostics demo          | ~7 µs         |
| Parse + build, per widget                   | ~2 µs         |
| Layout of the demo (text sizes cached)      | ~55 ns        |
| Layout, per widget                          | ~35–45 ns     |
| Mouse motion through the demo tree          | ~10 ns        |
| Tooltip lookup, per batch of mouse motion, 9 levels deep | ~80 ns |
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

### List views

A [list view](list-view.md) only works on the rows in view, so its times
don't grow with the row count. 1,000,000 rows of 4 columns, 800x600 with
compact rows (about 28 in view), `software` renderer:

| Operation                                 | Time     |
| ----------------------------------------- | -------- |
| `setItemCount()`, 100 or 1,000,000 rows   | ~55 ns   |
| Repaint, nothing changed                  | ~30 µs   |
| Scroll a row and repaint                  | ~0.2 ms  |
| Scroll a page, or jump anywhere, and repaint | ~1.5 ms |

A page of new rows is about 110 texts to render, ~13 µs each; dragging the
thumb through the whole list costs that per frame at most.

### Smooth scrolling

Each frame of a [glide](scrolling.md#smooth-scrolling) moves the content
and repaints the window. Measured on a page of 300 rows (two labels, a check
box and a button each), scrolled a few pixels per frame:

| Window, `software` renderer | Frame (move, repaint, present) | Of which present |
| --------------------------- | ------------------------------ | ---------------- |
| 1000x700                    | ~1.6 ms                        | ~0.6 ms          |
| 2400x1300                   | ~4.9 ms                        | ~2.7 ms          |

Both fit easily in a 60 Hz frame (16.7 ms), and frames come every 16 ms
with either renderer. About half of a large software frame is presenting it,
which copies the whole window whatever changed, so drawing only what
changed would save little. A machine several times slower, or a 144 Hz
display (6.9 ms a frame), is where `hardware` pays off for large windows.
