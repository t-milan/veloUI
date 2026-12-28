# Icon buttons, images and sliders

Small widgets for toolbars and status bars, such as a document viewer's
bottom bar (see `examples/toolbar`):

```xml
<StackPanel orientation="horizontal" padding="0" spacing="2">
    <IconButton id="btnPrevious" icon="icons/previous.svg" monochrome="true" tooltip="Previous page" />
    <IconButton id="btnNext" icon="icons/next.svg" monochrome="true" tooltip="Next page" />
    <IconButton icon="icons/single-page.svg" monochrome="true" group="view" tooltip="Single page" />
    <IconButton icon="icons/continuous.svg" monochrome="true" group="view" checked="true" tooltip="Continuous" />
    <Slider id="sldZoom" width="120" height="24" valign="center" minimum="10" maximum="400" value="150"
            step="5" ticks="100" />
</StackPanel>
```

```cpp
auto* zoom = window.getById<velo::Slider>("sldZoom");
zoom->onValueChanged = [&] { view.setZoom(zoom->value() / 100); };
zoom->setValue(200);                   // From code: no callback

auto* next = window.getById<velo::IconButton>("btnNext");
next->onClick = [&] { view.nextPage(); };
next->setEnabled(false);               // Fades the icon

// From code: any image, shared by as many buttons as use it. loadIcon()
// finds and shares files as icon="..." does; Image::load() takes the path as is.
auto bold   = std::make_unique<velo::IconButton>(velo::loadIcon("icons/bold.png"));
bold->checkable = true;                // Stays checked until clicked again
bold->setToolTip("Bold (Ctrl+B)");
toolbar->addChild(std::move(bold));
```

## Images

`velo::Image` (`Image.h`) holds an icon: a **PNG**, **BMP** or **SVG** file,
told apart by its contents, SVG text (`Image::fromSvg()`, e.g. an icon
compiled into the program) or a copy of an `SDL_Surface`
(`Image::fromSurface()`). The loaders throw `velo::ImageError` for a file
that can't be read or isn't one of those formats. Widgets hold images in a
`std::shared_ptr`, so one image can serve many buttons.

An image is drawn at whatever size the widget asks for, keeping its aspect
ratio. An **SVG** is rendered for each size it's drawn at, so it stays
sharp at every scale (see [High DPI](high-dpi.md)). This makes it the best
choice for icons. A **bitmap** is scaled smoothly: each pixel averages the
source pixels it covers, weighted by their alpha, so shrinking keeps edges
clean. Bitmaps don't sharpen when enlarged, so give them at the largest size
they will show at, e.g. 32x32 for a 16 px icon that may show at 200%. Each
size is rendered once per window and kept while the image lives.

Drawn as a **mask**, only an image's shape (its alpha) counts, and it takes
the color it is given. That is how monochrome icons follow the theme. SVG
`currentColor`, which icon sets use for their one color, is black when an
SVG is drawn in its own colors.

SVG support comes from [nanosvg](../velo/third_party/nanosvg/README.md):
shapes, paths, strokes, fills, gradients and transforms. Text, images
embedded in the SVG, CSS style sheets, filters, masks and clip paths are not
supported.

In markup, `icon` takes a file path. A relative path is looked for in the
current directory first, then in the program's directory, so icons copied
next to the executable work wherever it is started from. A file used by
several elements, or several windows, is loaded once while widgets use it.
Code gets the same lookup and sharing with `velo::loadIcon(path)`, which
throws `velo::ImageError` for an icon that doesn't load.
An icon that doesn't load is a markup error:

```
line 3, column 9: invalid icon="icons/nxt.svg" on <IconButton>: couldn't read 'icons/nxt.svg': ...
```

## Icon buttons

An `IconButton` is a flat button showing an image. It has no background
until the pointer is over it, and is the icon's size (`iconsize`, 16 px by
default) plus 4 px on every side: 24x24. It is left-aligned and vertically
centered by default, so a horizontal toolbar doesn't stretch it to its
tallest child. It clicks like a `Button`: with the mouse, or while focused
with Space (on release) or Enter. It has no text; give it a `tooltip` to
say what it does.

`monochrome="true"` draws the icon as a mask in the theme's `textPrimary`
(`textDisabled` while disabled), so it suits dark and light themes alike.
Otherwise the icon keeps its own colors and is faded while the button is
disabled.

A **checkable** button (`checkable="true"`) stays checked after a click
until the next one, like a toolbar's Bold button. While checked it is drawn
with a translucent accent fill and border. `onClick` runs after the toggle,
so `isChecked()` is already the new state.

Icon buttons with the same **`group`** are checkable and exclusive, like
radio buttons: checking one, by a click or with `setChecked(true)`,
unchecks the others in its group wherever they are in the window. Clicking
the checked one does nothing and calls no `onClick`. A group is a single tab
stop: its checked button, or its first while none is checked. The arrow
keys move to the previous or next button of the group and check it,
skipping disabled ones.

### Dropdown menus

```xml
<IconButton id="btnMore" icon="icons/more.svg" monochrome="true" tooltip="More">
    <DropdownMenu id="moreMenu">
        <MenuItem id="mnuExport" header="_Export..." />
        <Separator />
        <MenuItem id="mnuShowRulers" header="Show _Rulers" checkable="true" />
    </DropdownMenu>
</IconButton>
```

```cpp
window.getById<velo::MenuItem>("mnuExport")->onClick = [&] { exportDocument(); };

// From code
auto menu = std::make_unique<velo::ContextMenu>();
menu->addItem(std::make_unique<velo::MenuItem>("_Export..."))->onClick = [&] { exportDocument(); };
more->setDropdownMenu(std::move(menu));
```

A button with a **dropdown menu** draws a chevron after its icon, 10 px
wider, and opens the menu below itself instead of clicking:

- **Mouse**: on the press, so press-drag-release over an item picks it, as
  well as clicking the button, then the item. Pressing the button again
  closes the menu. The button looks pressed while its menu is open.
- **Keys while focused**: Space (on release), Enter, Alt+Down or F4 open it,
  with its first item highlighted, as a combo box's list opens.
- `onClick` doesn't run and the button isn't checked: give a button a
  dropdown menu or a click, not both.

The menu is a `ContextMenu`, and works as one (see
[Context menus](context-menus.md)): the same items, keys and placement, and
`onOpening(button)` runs just before it opens. `getById()` finds it and its
items. It is not the button's context menu, though. A right-click or
Shift+F10 on the button opens the button's `<ContextMenu>`, if it has one,
or that of the widgets around it, so a toolbar's own menu still works over
the button. The dropdown menu's item shortcuts do nothing; their text is
still shown. `setDropdownMenu()` replaces the menu, closing it if it is
open; `nullptr` removes it and the chevron.

Custom widgets can drop down a menu of their own the same way: return it
from `dropdownMenu()` and open it with `Window::showDropdownMenu(*this,
anchor)`. A dropdown menu never covers its anchor: one that fits neither
below nor above it is cut to the roomier side and scrolls (see
[Long menus](menus.md#long-menus)). A [breadcrumb bar](breadcrumb-bar.md)
drops its chevrons' menus down this way.

## Sliders

A `Slider` picks a value in a range by dragging a thumb along a track,
drawn like Windows 11's: the track up to the thumb in the accent color, and
a thumb whose accent dot grows under the pointer and shrinks while dragged.
A horizontal slider (the default) has its minimum on the left; a vertical
one (`orientation="vertical"`) has it at the bottom.

- **Mouse**: pressing the thumb drags it from where it was pressed, so it
  doesn't jump. Pressing the track elsewhere moves the thumb there at once
  and drags it from there. The drag goes on while the button is held, even
  outside the slider or the window.
- **Keys while focused**: Left/Down and Right/Up change the value by `step`,
  or by a hundredth of the range when `step` is 0. PgDn/PgUp change it by
  `pagestep`, and Home and End go to the minimum and the maximum.
- **The wheel**, with `wheelstep` (`setWheelStep()`): a notch over the
  slider, focused or not, changes the value by that much, up for more. It is
  0 by default, which leaves the wheel to what the slider is in: on a page
  that scrolls, a slider passing under the pointer would be changed by
  accident. With it, the slider keeps the wheel at the ends of its range too.
- Values the user picks are **snapped** to the nearest multiple of `step`
  counted from the minimum (default 1; 0 allows any value), within the
  range. `setValue()` only keeps the value within the range, without
  snapping.
- `onValueChanged` runs for each change the user makes, as often as the
  value changes during a drag. It doesn't run after `setValue()` or
  `setRange()`.
- `onDragEnded` runs when the button is released after a drag. What is too
  slow to do for every step of one, such as saving the value to a file, can
  wait for it: leave it out of `onValueChanged` while `isDragging()`.
- **Ticks** are short marks across the track: one every `tickfrequency`
  from the minimum, plus one at each value in `ticks`, such as 100 on a
  zoom slider.

A slider stretches along its parent by default. Along its own axis it wants
120 px; across it, 32 px, which holds the 20 px thumb with room to spare.
This means `height="24"` still fits it on a compact toolbar. The value is a
`double`. Markup takes numbers such as `0.5`, `-2` or `1e3`, and `maximum`
must be at least `minimum`, with `value` between them.

## Theme colors

Icon buttons use `toolHover` and `toolPressed`, translucent overlays over
whatever is behind them, plus `toolChecked` and `toolCheckedBorder` while
checked. Sliders use `sliderTrack`, `sliderThumb`, `sliderThumbBorder` and
`sliderTick`, along with the accent colors. See [Themes](themes.md).

## Limitations

- Icon buttons show no text, and there is no drop-down or split icon
  button.
- The window's `icon` attribute still takes only a `.bmp` file.
- Images don't reload when their file changes, and bitmaps have no
  per-scale variants (such as `icon@2x.png`); use SVG for sharp icons at
  every scale.
- Sliders can't be reversed (maximum on the left), and have no tooltip
  showing the value while dragging.
