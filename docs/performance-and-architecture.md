# Performance & Architecture Notes

An engineering audit of VeloUI's hot paths, startup/memory footprint, and internal architecture, kept as a prioritized working checklist.

## Measured Results (`velo_bench`)

Measured on Windows x86_64 (MinGW GCC 12.1 SJLJ, Release) before and after the first optimization pass (`794/794` `velo_tests` + `diagnostics_tests` passing):

| Benchmark | Before | After | Delta |
|---|---:|---:|---:|
| `parse + build 3000 widgets` | 11.07 ms | 9.17 ms | −17.2% |
| `switch tab (lays out the new page)` | 628 ns | 299 ns | −52.4% |
| `3000 widgets, TTF text` | 237.33 µs | 224.42 µs | −5.4% |
| **Software renderer (default)** | | | |
| `frame + SDL_RenderPresent` | 95.63 µs | 60.91 µs | −36.3% |
| `tabs demo, cached text, no present` | 16.04 µs | 12.25 µs | −23.6% |
| `300 widgets, cached text, no present` | 344.60 µs | 237.65 µs | −31.0% |
| `list view, repaint, nothing changed` | 35.64 µs | 25.53 µs | −28.4% |
| `list view, select all + repaint` | 103.76 µs | 82.70 µs | −20.3% |
| `list view, scroll a row + repaint` | 276.26 µs | 223.86 µs | −19.0% |
| `list view, scroll a page + repaint` | 1.61 ms | 1.45 ms | −9.9% |
| `icons view, 48 px: repaint, nothing changed` | 76.93 µs | 47.72 µs | −38.0% |
| `icons view, 48 px: select all + repaint` | 119.16 µs | 80.09 µs | −32.8% |
| `list view, List: repaint, nothing changed` | 134.93 µs | 85.53 µs | −36.6% |
| `list view, List: select all + repaint` | 233.02 µs | 156.70 µs | −32.8% |
| `list view, List: scroll a page + repaint` | 2.91 ms | 2.62 ms | −10.0% |
| `tiles view: repaint, nothing changed` | 18.49 µs | 12.03 µs | −34.9% |
| `tiles view: scroll a page + repaint` | 431.44 µs | 388.86 µs | −9.9% |
| **Direct3D renderer (no vsync)** | | | |
| `tabs demo, cached text, no present` | 17.21 µs | 14.33 µs | −16.7% |
| `300 widgets, cached text, no present` | 352.49 µs | 288.38 µs | −18.2% |
| `list view, repaint, nothing changed` | 35.61 µs | 29.83 µs | −16.2% |
| `list view, select all + repaint` | 145.94 µs | 93.12 µs | −36.2% |
| `list view, scroll a page + repaint` | 2.54 ms | 2.41 ms | −5.1% |
| `icons view, 48 px: repaint, nothing changed` | 78.20 µs | 56.91 µs | −27.2% |
| `list view, List: repaint, nothing changed` | 189.32 µs | 98.47 µs | −48.0% |
| `list view, List: scroll a page + repaint` | 5.45 ms | 3.93 ms | −27.9% |
| `list view, List: far jump + repaint` | 5.70 ms | 4.87 ms | −14.6% |

> Note: On SDL3's software renderer, tinting white glyph textures via `SDL_SetTextureColorMod` falls back from the fast unmodulated alpha blitter to a slower per-pixel color-multiply loop (+380 µs/frame on a 28-row ListView). `CachedText` is therefore renderer-aware: GPU renderers rasterize white and tint via `SDL_SetTextureColorMod` (zero re-rasterization on color/theme changes), while the software renderer bakes text color directly to stay on the fast unmodulated blitter.

### Pass 2 (`velo_bench`)

Measured on the same Windows x86_64 machine (MinGW GCC 12.1 SJLJ, Release) before and after the second optimization pass (`794/794` `velo_tests` + `diagnostics_tests` passing):

| Benchmark | Before Pass 2 | After Pass 2 | Delta |
|---|---:|---:|---:|
| **Parsing & Building** | | | |
| `parse demo markup` | 4.73 µs | 3.02 µs | −36.2% |
| `parse + build demo document` | 13.76 µs | 6.27 µs | −54.4% |
| `parse + build tabs demo` | 62.89 µs | 21.73 µs | −65.4% |
| `parse + build 300 widgets` | 1.11 ms | 430.87 µs | −61.2% |
| `parse + build 3000 widgets` | 12.05 ms | 4.44 ms | −63.2% |
| `parse + build 30000 widgets` | 118.65 ms | 58.00 ms | −51.1% |
| **Input Dispatch** | | | |
| `demo, no hover change` | 26 ns | 16 ns | −38.5% |
| `3000 widgets, no hover change` | 19.28 µs | 24 ns | −99.9% (803× faster) |
| `tabs demo, over the page` | 74 ns | 52 ns | −29.7% |
| `tabs demo, hover moves between tabs` | 91 ns | 65 ns | −28.6% |
| `switch tab (lays out the new page)` | 304 ns | 274 ns | −9.9% |
| **Direct3D renderer (no vsync)** | | | |
| `frame, cached text, no present` | 9.46 µs | 5.74 µs | −39.3% |
| `frame + SDL_RenderPresent` | 47.70 µs | 23.19 µs | −51.4% |
| `tabs demo, cached text, no present` | 21.62 µs | 14.49 µs | −33.0% |
| `300 widgets, cached text, no present` | 426.56 µs | 282.49 µs | −33.8% |
| `list view, repaint, nothing changed` | 40.27 µs | 21.30 µs | −47.1% |
| `list view, select all + repaint` | 128.87 µs | 94.04 µs | −27.0% |
| `list view, scroll a row + repaint` | 204.76 µs | 133.08 µs | −35.0% |
| `list view, scroll a page + repaint` | 3.25 ms | 620.67 µs | −80.9% (5.2× faster) |
| `list view, drag the thumb (far jump) + repaint` | 3.04 ms | 546.32 µs | −82.0% (5.6× faster) |
| `list view, scroll a page + repaint + present` | 3.22 ms | 624.09 µs | −80.6% (5.2× faster) |
| `icons view, 48 px: repaint, nothing changed` | 63.75 µs | 55.62 µs | −12.8% |
| `icons view, 256 px: scroll a page + repaint` | 212.36 µs | 91.58 µs | −56.9% |
| `icons view, 256 px: far jump + repaint` | 549.14 µs | 52.32 µs | −90.5% (10.5× faster) |
| `list view, List: set the count` | 691.21 µs | 473.84 µs | −31.4% |
| `list view, List: repaint, nothing changed` | 147.85 µs | 97.24 µs | −34.2% |
| `list view, List: select all + repaint` | 307.16 µs | 189.73 µs | −38.2% |
| `list view, List: scroll a page + repaint` | 4.73 ms | 2.07 ms | −56.2% |
| `list view, List: far jump + repaint` | 5.97 ms | 1.79 ms | −70.0% (3.3× faster) |
| `tiles view: scroll a page + repaint` | 590.65 µs | 226.60 µs | −61.6% |
| `tiles view: far jump + repaint` | 914.02 µs | 193.48 µs | −78.8% (4.7× faster) |
| **Software renderer (default)** | | | |
| `first frame (text cache misses)` | 195.00 µs | 145.00 µs | −25.6% |
| `frame, cached text, no present` | 10.78 µs | 4.13 µs | −61.7% |
| `frame + SDL_RenderPresent` | 80.01 µs | 58.11 µs | −27.4% |
| `tabs demo, cached text, no present` | 16.59 µs | 12.14 µs | −26.8% |
| `300 widgets, cached text, no present` | 320.29 µs | 230.47 µs | −28.0% |
| `list view, repaint, nothing changed` | 36.21 µs | 18.03 µs | −50.2% |
| `list view, select all + repaint` | 109.56 µs | 77.81 µs | −29.0% |
| `list view, scroll a row + repaint` | 276.47 µs | 234.67 µs | −15.1% |
| `list view, scroll a page + repaint` | 1.73 ms | 1.10 ms | −36.4% |
| `list view, drag the thumb (far jump) + repaint` | 1.84 ms | 734.24 µs | −60.1% |
| `list view, scroll a page + repaint + present` | 1.80 ms | 1.22 ms | −32.2% |
| `icons view, 48 px: repaint, nothing changed` | 64.69 µs | 48.28 µs | −25.4% |
| `icons view, 256 px: far jump + repaint` | 233.15 µs | 69.13 µs | −70.3% |
| `list view, List: set the count` | 638.78 µs | 477.74 µs | −25.2% |
| `list view, List: repaint, nothing changed` | 119.48 µs | 89.29 µs | −25.3% |
| `list view, List: scroll a page + repaint` | 2.93 ms | 2.55 ms | −13.0% |
| `list view, List: far jump + repaint` | 3.43 ms | 1.91 ms | −44.3% |
| `tiles view: scroll a page + repaint` | 412.04 µs | 369.11 µs | −10.4% |
| `tiles view: far jump + repaint` | 448.22 µs | 235.96 µs | −47.4% |

> Note on `TTF_CreateRendererTextEngine()`: Microbenchmarking 112 strings showed pure `TTF_TextEngine` is 2.9× faster on Direct3D (2.1× on software) for newly appearing strings, but 9× slower on Direct3D (20× on software) than a baked single-texture `CachedText` on repeated static repaints. `CachedText::prepare()` / `draw()` therefore uses a two-tier hybrid for dynamic/scrolling text (`ListView`, `TextBox`, `TreeView`): the first draw of a new single-line string renders straight through a shared `TTF_TextEngine` glyph atlas (zero `SDL_Surface`/`SDL_Texture` allocations), and a second consecutive draw of the same string promotes it to a baked `SDL_Texture` for fast steady-state blits.

---

## Performance Opportunities

### 1. Rendering & Per-Frame Hot Paths

- [x] **Split main-window and popup dirty flags** (`Window.h`, `Window.cpp`): Added `popupDirty_`, `markPopupDirty()`, and `renderFrame(main, popups)` so popup `EXPOSED`, tooltip changes, `ContextMenu` interaction, `MenuBar` dropdown motion/wheel, and `updatePopupArea()` avoid repainting/presenting the main window.
- [x] **Renderer-aware `CachedText` color tinting & `std::string_view` API** (`Widget.h`, `Widget.cpp`, `TextBox.cpp`): GPU renderers rasterize white glyphs and tint via `SDL_SetTextureColorMod`/`SDL_SetTextureAlphaMod`; software renderer bakes color directly for fast unmodulated blits. `CachedText::update()` and `TextMeasureCache::measure()` now accept `std::string_view` with `VELO_NOINLINE` cold paths (zero SJLJ unwind overhead on cache hits).
- [x] **Cache `SDL_PropertiesID rendererProps` on `RenderContext` and remove per-draw `snprintf` + SDL property lookups** (`Widget.h`, `Widget.cpp`, `Image.h`, `Image.cpp`, `Window.cpp`, `TitleBar.cpp`): Replaced `maskTexture()` per-draw `snprintf` + SDL property hash lookups with an ABA-safe per-renderer `MaskCache` + 4-slot `thread_local` cache; `Image::texture()` fast-paths by integer fields with a `VELO_NOINLINE` creation path.
- [x] **Reduce interior overdraw in `fillRoundedRectWithBorder()` & double-shaded rows** (`Widget.cpp`, `Widgets.cpp`, `ListView.cpp`, `TreeView.cpp`): Eliminated interior overdraw in `fillRoundedRectWithBorder()` for `radius <= 0` and `borderWidth <= radius`, switched `Button` focus ring to `strokeRoundedRect()`, and pre-composited selected+hovered row fills in `TreeView` and `ListView`.
- [x] **Eliminate duplicate `renderFrame()` after live resize** (`Application.cpp`, `Window.cpp`): Track `renderedSize_` and clear `dirty_`/`popupDirty_` after `liveResizeWatch()` renders so `SDL_EVENT_WINDOW_RESIZED` skips duplicate repaints.
- [x] **Avoid unnecessary `ClipScope` batch flushes** (`TitleBar.cpp`, `TextBox.cpp`, `ComboBox.cpp`, `BreadcrumbBar.cpp`, `TabControl.cpp`): Skip `ClipScope` when text already fits, and cull scrolled-off tabs in `TabControl::renderStrip()`.
- [x] **Two-tier `SDL3_ttf` `TTF_CreateRendererTextEngine()` glyph atlas hybrid** (`Widget.h`, `Widget.cpp`, `Window.h`, `Window.cpp`, `ListView.cpp`, `ListViewViews.cpp`, `TextBox.cpp`, `TreeView.cpp`): Owned `detail::RendererTextEngine` on `Window` (destroyed before `SDL_DestroyRenderer`) and added `CachedText::prepare()`/`draw()` so first-frame dynamic/scrolling text renders via the shared glyph atlas with zero texture allocations and promotes on the second consecutive draw to a baked `SDL_Texture` (cutting Direct3D `ListView` page-scroll frames by 81% / 5.2× and far jumps by 82%–90%).

### 2. Scrolling, Dragging & Input Latency

- [x] **Add `Widget::offsetBounds(int dx, int dy)` for scroll translation** (`Widget.h`, `Widget.cpp`, `ScrollViewer.cpp`, `TreeView.cpp`, `TextBox.cpp`, `ComboBox.cpp`, `BreadcrumbBar.cpp`, `TabControl.cpp`, `ListView.cpp`): Shift bounds in place during `ScrollViewer::scrollTo()` and `tick()` instead of running full recursive `arrange()`/`layout()`.
- [x] **Improve smooth-scroll frame pacing on Windows & high-refresh displays** (`PlatformChrome.h`, `PlatformChrome.cpp`, `Application.cpp`, `ScrollViewer.h`, `ScrollViewer.cpp`, `ListView.cpp`): Added `detail::waitEventHighRes()` using `CreateWaitableTimerExW(..., CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, ...)` + `MsgWaitForMultipleObjectsEx` when timers are due within 50 ms (keeping idle at 0% CPU without raising global `timeBeginPeriod`), upgraded `ScrollViewer` smooth-scroll timing to `SDL_GetTicksNS()`, and replaced `ListView`'s hardcoded 16 ms marquee interval with display-refresh-rate `displayFrameMs()`.
- [x] **Fix OLE drag-and-drop stalls** (`OleDragDrop.cpp`): Throttled `DropTarget::DragOver` (`session_.frame(false)`), avoided per-tick `GlobalAlloc`/`LoadCursorW`/cross-process `SendMessageW` in `DropSource::GiveFeedback`, cached `OlePayload::hasFiles()`, deferred `ILCreateFromPathW` (`CFSTR_SHELLIDLIST`) to lazy `DataObject::GetData()`, and skipped `SDL_ConvertSurface` when already `ARGB8888`.
- [x] **Reduce mouse-motion fan-out & redundant hit-testing** (`Widget.h`, `Widget.cpp`, `Grid.h`, `Grid.cpp`, `ScrollViewer.cpp`, `TitleBar.cpp`, `TabDrag.cpp`, `TabControl.cpp`):
  - [x] Track outside state in `ScrollViewer` (`pointerInside_`) so it doesn't broadcast `kFarAway` on every motion outside its viewport.
  - [x] Track hovered child in `Widget::handleEvent` (`hoveredChild_`, `lastPressed_`, `hoverTracked_`) and add O(log R + log C) spatial dispatch in `Grid::handleEvent()` (`cellGrid_` + `rowY_`/`columnX_`), cutting 3,000-widget mouse motion from 19.28 µs to 24 ns (803× faster).
  - [x] Eliminated `TitleBar::buttons()` heap allocations on every `WM_NCHITTEST`.
  - [x] Avoided redundant `tabAt()` scans in `TabControl::handleStripEvent()` and `usableTabAt()`.
  - [x] Rejected non-containing windows before walking widgets in `TabDrag::targetAt()`.

### 3. Text Wrapping, Heavy Widgets & Layout

- [x] **Fast single-pass text wrapping & caret hit-testing** (`TextWrap.h`, `Widget.cpp`, `TextBox.cpp`, `ListViewViews.cpp`): Replaced full-paragraph binary search with galloping search, added `maxLines` cap (3) for 2-line `ListView` icon labels, eliminated per-probe `std::string` allocations in `WrappedText::wrap`, added `TTF_MeasureString` fast path in `TextBox::indexAt()`/`indexOnLine()`, and cached wrapped lines in `TextBox`.
- [x] **Fix `TabControl` hidden-tab layout overhead** (`TabControl.cpp`): Skip arranging already-hidden zero-size tabs in `TabControl::arrangePages()` (cutting tab-switch time by 52%).
- [x] **`ListView` hot-path improvements** (`ListView.h`, `ListView.cpp`, `ListViewViews.cpp`):
  - [x] Avoided full-window relayout on column-border drag (`invalidate(false)` while `resizing_ >= 0`); skipped re-measuring non-truncated cells on column widening.
  - [x] Added `!(block == rectBlock_)` guard in `updateRect()`.
  - [x] Cached `(left, width)` per visible column line in `renderFlow()` (`ListViewMode::List`), probed `slotOf(row)` directly for small `refreshRows()` ranges, and split `prepareLabel()` slow path with `VELO_NOINLINE`.
  - [x] Flattened `RowSlot::cells` into a single contiguous `slotCells_` buffer; replaced nested O(log(lines) × log(M)) `listLineAt()` with direct O(log M) search, batched `listShift_` updates in `measureListColumns()`, and capped `listKnown_` at 512 entries on far jumps.
- [ ] **`Menu` lazy measurement, O(N) progressive batching & fast shortcuts** (`Menu.h`, `Menu.cpp`, `Window.cpp`):
  - [x] Skipped closed-menu `setDropdownArea()` updates and full-window repaints during `Window` moves (`Window::updatePopupArea()`), and added equality early-out in `MenuBar::setDropdownArea()`.
  - [x] Resumed `MenuDropdown::measure()` incrementally from `box.measured` with running max widths, deduplicated per-pass submenu measurement, and removed `std::string` allocations in `measureLabel()`.
  - [x] Checked `valid()` and modifier booleans before `SDL_GetKeyFromScancode()` in `Shortcut::matches()`.
  - [x] Replaced full-window `invalidate(true)` during `measureMore()` with in-place `MenuBar::tick()`/`ContextMenu::tick()` measurement and `markPopupDirty()`.
  - [ ] Defer closed-menu measurement until `open()` (requires updating unit tests that assert closed menu item bounds immediately after layout).
- [x] **`Grid` scratch buffers, spatial dispatch & `TreeView` bulk ops** (`Grid.h`, `Grid.cpp`, `TreeView.h`, `TreeView.cpp`, `Widget.h`, `Widget.cpp`, `Window.cpp`, `RadioGroup.h`):
  - [x] Reused `columnX_`/`rowY_` scratch buffers in `Grid::layout()`, replaced `std::vector<bool>` with `std::vector<uint8_t>`, guarded wasted `shareColumns()` call, replaced `dynamic_cast` in `TreeViewItem::parentItem()` with O(1) parent check, and pre-resolved 4 font variants in `TreeView::render()`.
  - [x] Added `Widget::clearChildren()` for O(N) `TreeView::clearItems()`/`TreeViewItem::clearItems()` and single-pass O(N) `collapseAll()`/`expandAll()`; eliminated O(R × W) `dynamic_cast` DFS in `RadioButton`/`IconButton` via `Widget::tabGroup()` and single-pass O(W) `Window::collectTabStops()`.
- [x] **Direct font-table lookup** (`Application.h`, `Application.cpp`): Changed `fonts_` to pointer-stable `std::deque<Fonts>` and passed `Fonts&` directly to `styleFont`/`italicFont`, eliminating the linear `fonts_` scan on every `fontFor()` call.

### 4. Startup Latency, Memory & Build

- [x] **Lazy `CoCreateInstance(CLSID_DragDropHelper)`** (`OleDragDrop.cpp`): Initialized on first `DropTarget::DragEnter()` instead of every `Window` constructor.
- [x] **Optimize font probing & High-DPI opening** (`Application.cpp`):
  - [x] Read font file once into memory (`SDL_LoadFile` + `SDL_IOFromConstMem`) in `findStyleSources()` instead of reopening from disk ~20 times.
  - [x] Pre-open fonts at the primary display's effective content scale (`SDL_GetDisplayContentScale * scaleFactor_`) instead of eagerly opening unused `1.0f` fonts on High-DPI displays.
- [x] **Reuse `NSVGrasterizer`, remove redundant surface copies & bound `Image` cache** (`Svg.cpp`, `Image.h`, `Image.cpp`): Reused a `thread_local` RAII `NSVGrasterizer`, dropped redundant row `memset`, checked `loadIcon()`'s in-memory map before `SDL_GetPathInfo`, skipped `SDL_DuplicateSurface` at native size, and capped cached sizes per `Image` at 16.
- [x] **Paint initial frame before `SDL_ShowWindow()`** (`Window.cpp`): Render the first frame before showing non-maximized windows to avoid blank first-frame flash.
- [x] **Flat markup attributes** (`Markup.h`, `Markup.cpp`, `Document.cpp`): Replaced per-node `std::unordered_map` with `std::vector<std::pair<std::string, std::string>>`, added zero-allocation `std::string_view` lookup (`findAttr`/`hasAttr`/`attr`), eliminated happy-path error-string formatting in `Markup.cpp`, and rewrote `applyCommonAttributes()` to iterate only present attributes (cutting `parse + build 3000 widgets` by 63%).
- [ ] **Toolchain & CMake flags** (`velo/CMakeLists.txt`, `NoInline.h`):
  - [x] Enabled `-ffunction-sections -fdata-sections` and `-Wl,--gc-sections` for Release/MinSizeRel in `velo/CMakeLists.txt`.
  - [ ] Prefer x86_64 MinGW **SEH** over **SJLJ** for zero-cost exceptions across all TUs, and evaluate Release LTO/IPO (`CMAKE_INTERPROCEDURAL_OPTIMIZATION`).

---

## Architecture Recommendations

The core architecture (retained widget tree, two-pass measure/arrange, `TreeHost` invalidation/notification boundary, zero-dependency markup, Win32 platform isolation, MVP testability) is clean and does not need a rewrite. Targeted structural improvements as the library grows:

- [ ] **Decompose `ListView` (~4,200 LOC) & `UIFactory::buildWidget` (`Document.cpp`)**:
  - [x] Replaced `Document.cpp`'s 345-line `if/else` chain with a compile-time sorted `kWidgetBuilders` tag-to-builder dispatch table (`std::lower_bound`), replaced `thread_local pendingStrips` with a `BuildContext` struct, and removed private builder declarations from `Document.h`.
  - [ ] Extract cohesive internal helpers (`RowSlotCache`, `MarqueeSelection`, `InlineEditorHost`) / Pimpl out of `ListView.h`.
- [ ] **Unify duplicated internal primitives**:
  - [ ] Shared `RendererTexture` / renderer-generation lifecycle helper (`CachedText`, `Image`, `TitleBar`, `maskTexture`).
  - [x] Centralized system `SDL_Cursor*` cache on `Application` (`Application::systemCursor`, replacing per-widget cursor creation in `TextBox`, `ListView`, `GridSplitter`, `DragSession`).
  - [x] Made `CachedText` movable and converted `TextBox::lineTexts_` and `ListView::whole_.texts` to contiguous `std::vector<CachedText>` (ComboBox/BreadcrumbBar can follow when convenient).
  - [x] Unified duplicated radio-group traversal into `velo/src/RadioGroup.h` (`RadioButton` + `IconButton`).
  - [ ] Shared `PopupList` helper (decoupling `TextBox.cpp` from `ComboBox.h`), shared `InlineEditor` host (`ListView` + `TabControl`), and shared `ScrollBarTrack` / menu-item mutation helpers.
- [ ] **Trim public header weight**:
  - [x] Lazy-allocated inline `TextBox` (`editor_`) in `ListView` and `TabControl`, and forward-declared `Image`/`ContextMenu`/`TextBox` in `BreadcrumbBar.h` and `IconButton.h`.
  - [ ] Move `detail::MenuBox`/`MenuLevels`/`MenuCommands` internals out of `Menu.h`.
- [x] **Lighten `TreeViewItem` & `MenuItem` footprint** (`TreeView.h`, `TreeView.cpp`, `Menu.h`, `Menu.cpp`): Lazy-allocated `MenuItem`'s submenu `detail::MenuBox` (`box_`), removed 4 duplicate `TextMeasureCache` string fields inside `MenuItem`, and moved `TreeViewItem`'s per-node `CachedText`/fit cache (~136 B/node) to a bounded visible-slot pool (`rowCaches_`) on `TreeView`.

## Subtle Correctness / Lifetime Fixes

- [x] **`SingleInstance::claim()` `WM_COPYDATA` timeout & lazy payload encoding** (`SingleInstance.cpp`): Fall through on `ERROR_TIMEOUT` instead of exiting and dropping launched files/args, and defer `currentDirectory()`/`encode()` until a secondary instance actually finds a listener.
- [x] **Missing `disown()` when replacing menus** (`Widget.cpp`, `IconButton.cpp`): Call `disown()` on the replaced menu in `Widget::setContextMenu()` and `IconButton::setDropdownMenu()`.
- [x] **`TabDrag` open check on `floating_`** (`TabDrag.cpp`): Guard `isOpen(floating_)` in `TabDrag::handleEvent()` and check `restored.position` before dereferencing.
- [x] **`GridSplitter` cursor update on `setResizeDirection()`** (`GridSplitter.h`, `GridSplitter.cpp`): Recreate cursor when orientation changes after hovering.
- [x] **`ScrollViewer::measureContent()` `topInset()` consistency** (`ScrollViewer.cpp`): Subtract `topInset()` in `barsFor()` during `measureContent()`, matching `layout()`.
- [x] **Use `SetWindowSubclass` instead of raw `GWLP_WNDPROC`** (`PlatformChrome.cpp`, `velo/CMakeLists.txt`): Made `installBorderlessMaximizeFix()` idempotent and composable with IMEs/overlays via `SetWindowSubclass`/`DefSubclassProc`/`RemoveWindowSubclass` (linked `comctl32`).
