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

---

## Performance Opportunities

### 1. Rendering & Per-Frame Hot Paths

- [x] **Split main-window and popup dirty flags** (`Window.h`, `Window.cpp`): Added `popupDirty_`, `markPopupDirty()`, and `renderFrame(main, popups)` so popup `EXPOSED`, tooltip changes, `ContextMenu` interaction, `MenuBar` dropdown motion/wheel, and `updatePopupArea()` avoid repainting/presenting the main window.
- [x] **Renderer-aware `CachedText` color tinting & `std::string_view` API** (`Widget.h`, `Widget.cpp`, `TextBox.cpp`): GPU renderers rasterize white glyphs and tint via `SDL_SetTextureColorMod`/`SDL_SetTextureAlphaMod`; software renderer bakes color directly for fast unmodulated blits. `CachedText::update()` and `TextMeasureCache::measure()` now accept `std::string_view` with `VELO_NOINLINE` cold paths (zero SJLJ unwind overhead on cache hits).
- [x] **Cache `SDL_PropertiesID rendererProps` on `RenderContext` and remove per-draw `snprintf` + SDL property lookups** (`Widget.h`, `Widget.cpp`, `Image.h`, `Image.cpp`, `Window.cpp`, `TitleBar.cpp`): Replaced `maskTexture()` per-draw `snprintf` + SDL property hash lookups with an ABA-safe per-renderer `MaskCache` + 4-slot `thread_local` cache; `Image::texture()` fast-paths by integer fields with a `VELO_NOINLINE` creation path.
- [x] **Reduce interior overdraw in `fillRoundedRectWithBorder()` & double-shaded rows** (`Widget.cpp`, `Widgets.cpp`, `ListView.cpp`, `TreeView.cpp`): Eliminated interior overdraw in `fillRoundedRectWithBorder()` for `radius <= 0` and `borderWidth <= radius`, switched `Button` focus ring to `strokeRoundedRect()`, and pre-composited selected+hovered row fills in `TreeView` and `ListView`.
- [x] **Eliminate duplicate `renderFrame()` after live resize** (`Application.cpp`, `Window.cpp`): Track `renderedSize_` and clear `dirty_`/`popupDirty_` after `liveResizeWatch()` renders so `SDL_EVENT_WINDOW_RESIZED` skips duplicate repaints.
- [x] **Avoid unnecessary `ClipScope` batch flushes** (`TitleBar.cpp`, `TextBox.cpp`, `ComboBox.cpp`, `BreadcrumbBar.cpp`, `TabControl.cpp`): Skip `ClipScope` when text already fits, and cull scrolled-off tabs in `TabControl::renderStrip()`.
- [ ] **Benchmark `SDL3_ttf`'s `TTF_CreateRendererTextEngine()` glyph atlas** (`Widget.cpp`, `ListView.cpp`): Evaluate replacing per-string `SDL_Surface` + `SDL_Texture` creation with a shared glyph atlas for dynamic/scrolling text (`ListView` page jumps, `TextBox` editing) across both software and hardware renderers.

### 2. Scrolling, Dragging & Input Latency

- [x] **Add `Widget::offsetBounds(int dx, int dy)` for scroll translation** (`Widget.h`, `Widget.cpp`, `ScrollViewer.cpp`, `TreeView.cpp`, `TextBox.cpp`, `ComboBox.cpp`, `BreadcrumbBar.cpp`, `TabControl.cpp`, `ListView.cpp`): Shift bounds in place during `ScrollViewer::scrollTo()` and `tick()` instead of running full recursive `arrange()`/`layout()`.
- [ ] **Improve smooth-scroll frame pacing on Windows & high-refresh displays** (`Application.cpp`, `ScrollViewer.cpp`, `ListView.cpp`): Address Windows' 15.6 ms `SDL_WaitEventTimeout` granularity (high-res timer only while animations are active), sub-millisecond frame-time drift (`SDL_GetTicksNS()`), vsync anchoring, and `ListView`'s hardcoded 16 ms marquee scroll interval.
- [x] **Fix OLE drag-and-drop stalls** (`OleDragDrop.cpp`): Throttled `DropTarget::DragOver` (`session_.frame(false)`), avoided per-tick `GlobalAlloc`/`LoadCursorW`/cross-process `SendMessageW` in `DropSource::GiveFeedback`, cached `OlePayload::hasFiles()`, deferred `ILCreateFromPathW` (`CFSTR_SHELLIDLIST`) to lazy `DataObject::GetData()`, and skipped `SDL_ConvertSurface` when already `ARGB8888`.
- [ ] **Reduce mouse-motion fan-out & redundant hit-testing** (`Widget.cpp`, `ScrollViewer.cpp`, `TitleBar.cpp`, `TabDrag.cpp`, `TabControl.cpp`):
  - [x] Track outside state in `ScrollViewer` (`pointerInside_`) so it doesn't broadcast `kFarAway` on every motion outside its viewport.
  - [ ] Track hovered child in `Widget::handleEvent` to avoid traversing non-hovered subtrees (requires careful protocol for popups/widgets extending outside bounds).
  - [x] Eliminated `TitleBar::buttons()` heap allocations on every `WM_NCHITTEST`.
  - [x] Avoided redundant `tabAt()` scans in `TabControl::handleStripEvent()` and `usableTabAt()`.
  - [x] Rejected non-containing windows before walking widgets in `TabDrag::targetAt()`.

### 3. Text Wrapping, Heavy Widgets & Layout

- [x] **Fast single-pass text wrapping & caret hit-testing** (`TextWrap.h`, `Widget.cpp`, `TextBox.cpp`, `ListViewViews.cpp`): Replaced full-paragraph binary search with galloping search, added `maxLines` cap (3) for 2-line `ListView` icon labels, eliminated per-probe `std::string` allocations in `WrappedText::wrap`, added `TTF_MeasureString` fast path in `TextBox::indexAt()`/`indexOnLine()`, and cached wrapped lines in `TextBox`.
- [x] **Fix `TabControl` hidden-tab layout overhead** (`TabControl.cpp`): Skip arranging already-hidden zero-size tabs in `TabControl::arrangePages()` (cutting tab-switch time by 52%).
- [ ] **`ListView` hot-path improvements** (`ListView.cpp`, `ListViewViews.cpp`):
  - [x] Avoided full-window relayout on column-border drag (`invalidate(false)` while `resizing_ >= 0`); skipped re-measuring non-truncated cells on column widening.
  - [x] Added `!(block == rectBlock_)` guard in `updateRect()`.
  - [x] Cached `(left, width)` per visible column line in `renderFlow()` (`ListViewMode::List`), probed `slotOf(row)` directly for small `refreshRows()` ranges, and split `prepareLabel()` slow path with `VELO_NOINLINE`.
  - [ ] Cap/optimize `listKnown_` for huge jumps and flatten `RowSlot::cells` into one contiguous buffer.
- [ ] **`Menu` lazy measurement, O(N) progressive batching & fast shortcuts** (`Menu.h`, `Menu.cpp`, `Window.cpp`):
  - [x] Skipped closed-menu `setDropdownArea()` updates and full-window repaints during `Window` moves (`Window::updatePopupArea()`), and added equality early-out in `MenuBar::setDropdownArea()`.
  - [x] Resumed `MenuDropdown::measure()` incrementally from `box.measured` with running max widths, deduplicated per-pass submenu measurement, and removed `std::string` allocations in `measureLabel()`.
  - [x] Checked `valid()` and modifier booleans before `SDL_GetKeyFromScancode()` in `Shortcut::matches()`.
  - [ ] Avoid full-window `invalidate(true)` during `measureMore()` and defer closed-menu measurement until `open()` (requires updating unit tests that assert closed menu item bounds immediately after layout).
- [ ] **`Grid` scratch buffers & `TreeView` bulk ops** (`Grid.h`, `Grid.cpp`, `TreeView.cpp`):
  - [x] Reused `columnX_`/`rowY_` scratch buffers in `Grid::layout()`, replaced `std::vector<bool>` with `std::vector<uint8_t>`, guarded wasted `shareColumns()` call, replaced `dynamic_cast` in `TreeViewItem::parentItem()` with O(1) parent check, and pre-resolved 4 font variants in `TreeView::render()`.
  - [ ] Fix O(N²) `TreeView::clearItems()` and O(N·depth) `collapseAll()`; eliminate O(R × W) `dynamic_cast` DFS in `RadioButton`/`IconButton::inTabOrder()`.
- [x] **Direct font-table lookup** (`Application.h`, `Application.cpp`): Changed `fonts_` to pointer-stable `std::deque<Fonts>` and passed `Fonts&` directly to `styleFont`/`italicFont`, eliminating the linear `fonts_` scan on every `fontFor()` call.

### 4. Startup Latency, Memory & Build

- [x] **Lazy `CoCreateInstance(CLSID_DragDropHelper)`** (`OleDragDrop.cpp`): Initialized on first `DropTarget::DragEnter()` instead of every `Window` constructor.
- [ ] **Optimize font probing & High-DPI opening** (`Application.cpp`):
  - [x] Read font file once into memory (`SDL_LoadFile` + `SDL_IOFromConstMem`) in `findStyleSources()` instead of reopening from disk ~20 times.
  - [ ] Defer opening 1.0× fonts eagerly if unused on High-DPI displays.
- [x] **Reuse `NSVGrasterizer`, remove redundant surface copies & bound `Image` cache** (`Svg.cpp`, `Image.h`, `Image.cpp`): Reused a `thread_local` RAII `NSVGrasterizer`, dropped redundant row `memset`, checked `loadIcon()`'s in-memory map before `SDL_GetPathInfo`, skipped `SDL_DuplicateSurface` at native size, and capped cached sizes per `Image` at 16.
- [x] **Paint initial frame before `SDL_ShowWindow()`** (`Window.cpp`): Render the first frame before showing non-maximized windows to avoid blank first-frame flash.
- [ ] **Flat markup attributes** (`Markup.h`, `Markup.cpp`, `Document.cpp`): Replace per-node `std::unordered_map` with flat vector / transparent lookup and avoid 16 absent-key `std::string` probes per widget.
- [ ] **Toolchain & CMake flags** (`velo/CMakeLists.txt`, `NoInline.h`): Prefer x86_64 MinGW **SEH** over **SJLJ** for zero-cost exceptions across all 32 TUs; enable Release LTO/IPO (`CMAKE_INTERPROCEDURAL_OPTIMIZATION`) and `-ffunction-sections -fdata-sections` + `--gc-sections`.

---

## Architecture Recommendations

The core architecture (retained widget tree, two-pass measure/arrange, `TreeHost` invalidation/notification boundary, zero-dependency markup, Win32 platform isolation, MVP testability) is clean and does not need a rewrite. Targeted structural improvements as the library grows:

- [ ] **Decompose `ListView` (~4,200 LOC) & `UIFactory::buildWidget` (`Document.cpp`)**: Extract cohesive internal helpers (`RowSlotCache`, `MarqueeSelection`, `InlineEditorHost`) / Pimpl out of `ListView.h`; replace `Document.cpp`'s 345-line `if/else` chain with a tag-to-builder dispatch table and replace `thread_local pendingStrips` with a `BuildContext` struct.
- [ ] **Unify duplicated internal primitives**:
  - [ ] Shared `RendererTexture` / renderer-generation lifecycle helper (`CachedText`, `Image`, `TitleBar`, `maskTexture`).
  - [ ] Centralized system `SDL_Cursor*` cache on `Application` (`TextBox`, `ListView`, `GridSplitter`, `DragSession`).
  - [x] Made `CachedText` movable and converted `TextBox::lineTexts_` and `ListView::whole_.texts` to contiguous `std::vector<CachedText>` (ComboBox/BreadcrumbBar can follow when convenient).
  - [ ] Shared `PopupList` helper (decoupling `TextBox.cpp` from `ComboBox.h`), shared `InlineEditor` host (`ListView` + `TabControl`), and shared radio-group / `ScrollBarTrack` / menu-item mutation helpers.
- [ ] **Trim public header weight**: Move `detail::MenuBox`/`MenuLevels`/`MenuCommands` internals out of `Menu.h`, lazy-allocate inline `TextBox` in `ListView`/`TabControl`, and forward-declare `Image`/`ContextMenu`/`TextBox` in `BreadcrumbBar.h` and `IconButton.h`.
- [ ] **Lighten `TreeViewItem` & `MenuItem` footprint**: Lazy-allocate `MenuItem`'s submenu state, remove duplicate `TextMeasureCache` strings inside `MenuItem`, and bound `TreeView` text texture retention with a visible-slot pool.

## Subtle Correctness / Lifetime Fixes

- [x] **`SingleInstance::claim()` `WM_COPYDATA` timeout & lazy payload encoding** (`SingleInstance.cpp`): Fall through on `ERROR_TIMEOUT` instead of exiting and dropping launched files/args, and defer `currentDirectory()`/`encode()` until a secondary instance actually finds a listener.
- [x] **Missing `disown()` when replacing menus** (`Widget.cpp`, `IconButton.cpp`): Call `disown()` on the replaced menu in `Widget::setContextMenu()` and `IconButton::setDropdownMenu()`.
- [x] **`TabDrag` open check on `floating_`** (`TabDrag.cpp`): Guard `isOpen(floating_)` in `TabDrag::handleEvent()` and check `restored.position` before dereferencing.
- [x] **`GridSplitter` cursor update on `setResizeDirection()`** (`GridSplitter.h`, `GridSplitter.cpp`): Recreate cursor when orientation changes after hovering.
- [x] **`ScrollViewer::measureContent()` `topInset()` consistency** (`ScrollViewer.cpp`): Subtract `topInset()` in `barsFor()` during `measureContent()`, matching `layout()`.
- [ ] **Use `SetWindowSubclass` instead of raw `GWLP_WNDPROC`** (`PlatformChrome.cpp`): Make `installBorderlessMaximizeFix()` idempotent and composable with IMEs/overlays.
