# Markup reference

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
one `Menu` (see [Menus](menus.md)) and one `TitleBar` (see
[Window chrome](window-chrome.md#widgets-in-the-title-bar)), before or after
the content.

| Element      | Attributes (default)                                          |
| ------------ | ------------------------------------------------------------- |
| `Window`     | `title` ("VeloUI Application"), `width` (420), `height` (250), `bg` (the theme's `windowBg`), `chrome` (`custom`), `resizable` (`true`), `alwaysontop` (`false`), `icon` (built-in), `smallicon` (none), `renderer` (`software`) |
| `StackPanel` | `orientation` (`vertical` or `horizontal`), `padding` (24), `spacing` (14) |
| `Grid`       | `rows` (`*`), `columns` (`*`), `padding` (0), `spacing` (0), `rowspacing`, `columnspacing` (both default to `spacing`) |
| `Border`     | `background` (`none`), `borderbrush` (`none`): `none`, `card` (the theme's card colors) or `#RRGGBB`; `borderthickness` (1), `cornerradius` (0), `padding` (0: `8`, `8,4` or `8,4,8,0` like `margin`); contains the content. See [Borders](layout.md#borders). |
| `GridSplitter` | `resizedirection` (`columns` or `rows`), `minsize` (0), `maxsize` (0: no limit), `collapsible` (`false`): dragged well past `minsize`, the pane folds away. Goes in a `Grid` column (row) of its own; 5 px across. See [Grid splitters](layout.md#grid-splitters). |
| `ScrollViewer` | `vscroll` (`auto`), `hscroll` (`disabled`): `auto`, `visible`, `hidden` or `disabled`; `scrollstep` (`48`, 1 to 1000 px a wheel notch or arrow key); `smoothscroll` (`false`), `smoothscrolltime` (`120`, 20 to 1000 ms a notch): see [Smooth scrolling](scrolling.md#smooth-scrolling); contains the content |
| `Label`      | `text`, `color` (`primary`, `secondary` or `#RRGGBB`), `style` (`body`; also `caption`, `captionstrong`, `bodystrong`, `subtitle` or `title`, see [Text styles](text-styles.md)), `wrap` (`false`: `true` wraps the text to the width it gets, see [Wrapping](layout.md#wrapping)), `trim` (`none`; `end` or `middle` cuts a line that doesn't fit short with an ellipsis, see [Trimming](layout.md#trimming)). Sizes to its text, at least 26 px tall. |
| `Button`     | `text`, `width` (150), `height` (38), `default` (`false`), `cancel` (`false`) |
| `TextBox`    | `text`, `placeholder`, `clearbutton` (`false`: shows a clear `×` button on the right while text is entered), `masked` (`false`: shows dots, for a password). 160 px wide unless stretched or given a `width`; at least 32 px tall. |
| `CheckBox`   | `text`, `checked` (`false`), `switch` (`false`: drawn as a [toggle switch](choices.md#switches)). Left-aligned by default; at least 32 px tall. |
| `RadioButton` | `text`, `checked` (`false`), `group` (none: the radio buttons of the same parent) |
| `ComboBox`   | `placeholder`, `selectedindex` (-1: none); contains `Item`s. As wide as its widest item; at least 32 px tall. |
| `Item`       | `text`: an entry of a `ComboBox`                             |
| `IconButton` | `icon` (a PNG, BMP or SVG file; none), `iconsize` (16), `monochrome` (`false`), `checkable` (`false`), `checked` (`false`), `group` (none); can contain a `DropdownMenu`. The icon plus 4 px on every side; left-aligned and vertically centered by default. See [Icon buttons](toolbars.md#icon-buttons). |
| `BreadcrumbBar` | `edittext` (what its text box starts with), `monochromeicons` (`false`); can contain `Crumb`s, though code usually sets them. 160 px wide unless stretched or given a `width`; at least 32 px tall, as a `TextBox`. See [Breadcrumb bars](breadcrumb-bar.md). |
| `Crumb`      | `text`, `icon` (none), `hasmenu` (`true`), and none of the common attributes: a crumb of a `BreadcrumbBar` |
| `Slider`     | `orientation` (`horizontal` or `vertical`), `minimum` (0), `maximum` (100), `value` (the minimum), `step` (1; 0: any value), `pagestep` (10), `wheelstep` (0: the wheel leaves it), `tickfrequency` (0: none), `ticks` (values such as `25,50`). Wants 120 px along and 32 px across. See [Sliders](toolbars.md#sliders). |
| `TimeChart`  | `timespan` (60 seconds; 0: everything), `minaxismax` (0), `axiswidth` (0: fits the labels), `timeaxis` (`true`), `color` and `darkcolor` (the theme's accent). See [Time charts](time-chart.md). |
| `TabControl` | `placement` (`top`, `bottom`, `left` or `right`), `tabstyle` (`folder`, `selector` or `joined`), `compact` (`false`), `strip` (`always`, `multiple` or `never`), `selectedindex` (0), `allowreorder` (`false`), `allowrename` (`false`), `allowtearoff` (`false`), `draggroup` (empty: tabs stay in this control; see [Between windows](tabs.md#between-windows)), `closebuttons` (`false`), `maxtabwidth` (`0`: no limit; longer headers are cut with an ellipsis, see [Long headers](tabs.md#long-headers)), `mintabwidth` (`0`: only as long as the headers need; short tabs are longer while there is room, see [Short headers](tabs.md#short-headers)); contains `TabItem`s |
| `TabItem`    | `header`, `closable` (`true`), `icon` (a PNG, BMP or SVG file; none), `iconsize` (16), `monochrome` (`false`): see [Icons](tabs.md#icons); contains the page's content. Can't take `visible`. |
| `TabStrip`   | `for` (required): the `id` of a `TabControl`, which then shows only its pages while the strip shows its tabs. The control can come later in the markup; each has one strip at most. `openontoline` (`true`: `false` keeps a menu bar's [bottom line](menus.md#a-line-under-the-row) unbroken under the selected folder tab). See [Tab strips](tabs.md#tab-strips). |
| `TreeView`   | `monochromeicons` (`false`), `compact` (`false`: `true` for 20 px rows in the caption font), `closebuttons` (`false`: shows a close button at the right end of closable rows); contains `TreeViewItem`s. As tall as its shown rows: put it in a `ScrollViewer`. See [Tree views](tree-view.md). |
| `ListView`   | `compact` (`false`), `zoom` (1, 0.5 to 3: see [Zoom](list-view.md#zoom)), `ignorewindowzoom` (`false`), `detailsinset` (0), `singleselect` (`false`), `rectfromunselected` (`false`), `reorderablecolumns` (`false`), `vscroll` and `hscroll` (`auto`), `scrollstep` (48), `smoothscroll` (`false`), `smoothscrolltime` (120); contains `ListViewColumn`s, and a `HeaderContextMenu` besides its `ContextMenu`. Scrolls by itself: wants its columns' width and its header and ten rows. See [List views](list-view.md). |
| `ListViewColumn` | `header`, `width` (120), `minwidth` (32), `align` (`left`, `center` or `right`), `resizable` (`true`), `secondary` (`false`), `visible` (`true`), and none of the common attributes: a column of a `ListView` |
| `TreeViewItem` | `text`, `icon` (none), `expanded` (`false`), `selected` (`false`), `hasunrealizedchildren` (`false`), `bold` (`false`), `italic` (`false`), `color` (the theme's: `#RRGGBB` fixes one), `closable` (`true`), and only `id`, `enabled` and `tooltip` of the common attributes; contains `TreeViewItem`s |
| `Menu`       | Menu bar: `id`, `bottomline` (`false`: `true` draws a line along the bottom of the row; see [Menus](menus.md#a-line-under-the-row)), `menusvisible` (`true`: `false` hides the top-level menus but keeps the row for the widget after them; see [Menus](menus.md#hiding-just-the-menus)), `visible` (`true`: `false` hides it, keeping no row but its shortcuts; see [Menus](menus.md#hiding-the-menu-bar)); contains top-level `MenuItem`s, and at most one widget element for the rest of the row (see [Menus](menus.md#a-widget-after-the-menus)) |
| `TitleBar`   | No attributes; contains at most one widget element, shown in the title's place, and at most one `TitleBarAfter` and one `TitleBarEnd`. An error with `chrome="system"` (see [Window chrome](window-chrome.md#widgets-in-the-title-bar)) |
| `TitleBarAfter` | No attributes; contains the one widget element shown right after the title, or the widget in its place. Only inside a `TitleBar` |
| `TitleBarEnd` | No attributes; contains the one widget element shown before the caption buttons. Only inside a `TitleBar` |
| `MenuItem`   | `header`, `shortcut`, `enabled` (`true`), `checkable` (`false`), `checked` (`false`), `group` (none: items of one menu with the same group are exclusive; see [Menus](menus.md#exclusive-items)), `bold` (`false`), `icon` (a PNG, BMP or SVG file, drawn left of the text; none) and `monochrome` (`false`) for it, only inside a menu (see [Menus](menus.md#icons)); inside a menu, can contain `MenuItem`s and `Separator`s of its own, a submenu (see [Menus](menus.md#submenus)), and then has no `shortcut`, `checkable`, `checked` or `group` |
| `Separator`  | Line between items of a dropdown or context menu              |
| `ContextMenu` | `id`; contains `MenuItem`s and `Separator`s. Goes inside any widget element, at most one each (see [Context menus](context-menus.md)) |
| `DropdownMenu` | `id`; contains `MenuItem`s and `Separator`s. Goes inside an `IconButton`, at most one, which then opens it instead of clicking (see [Dropdown menus](toolbars.md#dropdown-menus)) |
| `HeaderContextMenu` | `id`; contains `MenuItem`s and `Separator`s. Goes inside a `ListView`, at most one: the header's own context menu, which a right-click on the header opens instead of the list view's (see [List views](list-view.md#the-headers-menu)) |

Every widget element (all but `Window`, `TitleBar`, `TitleBarAfter`, `TitleBarEnd`, `Menu`, `MenuItem`, `Separator`,
`Item`, `Crumb`, `ContextMenu`, `DropdownMenu`, `HeaderContextMenu`, `TreeViewItem` and `ListViewColumn`) also accepts:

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
| `enabled`            | `false` disables the widget and everything inside it (see [Disabled widgets](disabled-widgets.md)) |
| `visible`            | `false` hides the widget and everything inside it: no space, no drawing, no input (see [Hidden widgets](hidden-widgets.md)) |
| `tooltip`            | Text shown when the pointer rests on the widget (see [Tooltips](tooltips.md)) |

`width` and `height` are the content size: with custom chrome the window is
32 px taller to fit the title bar. `auto` sizes the window to its content,
but never narrower than the title bar and menu bar need. `resizable="false"` gives a fixed-size window without a maximize button. `alwaysontop="true"` keeps a top-level window above other windows. `chrome="system"` uses the operating
system's title bar instead. `icon` is the window's icon in the title bar,
taskbar and Alt+Tab: an SVG, PNG or BMP file, found as an `IconButton`'s is
(see below), with an optional `smallicon` used instead at 24 px and below,
or `resource:1` for the program's own icon resource on Windows. Without it
VeloUI draws a default icon. See [Window icons](window-chrome.md#window-icons).
`renderer="hardware"` uses the GPU instead of SDL's CPU renderer (see
[Benchmarks](benchmarks.md) for when that's the better choice). When the
GPU device is reset or lost, e.g. as a Remote Desktop session starts or
ends or the graphics driver restarts, the window makes a new renderer and
draws its text, shapes and images again. A custom widget that keeps its
own textures should keep the renderer's properties
(`SDL_GetRendererProperties()`) along with them and make them again for
another renderer, as `CachedText` does.

Colors must be `#RRGGBB`. Leave them out where you can: a `Label`'s
`primary` and `secondary` colors, a `Border`'s `card` colors and the window
background come from the theme, so they work in both light and dark mode.

Attribute values must be in double quotes and are taken as written:
character entities (`&amp;` etc.) are not supported. Comments
(`<!-- ... -->`) may go anywhere between elements; text between tags is
not supported.

Attribute names and element names are case-sensitive. In values, keywords
(`true`, `auto`, `center`, `secondary`...) are case-insensitive, and spaces
around numbers and keywords are ignored. Sizes, minimum sizes, padding,
spacing, `row` and `column` can't be negative, spans are at least 1, and a
`selectedindex` must name an item or tab (or be -1 on a `ComboBox`), and at
most one `TreeViewItem` of a `TreeView` can be `selected`. Margins
may be negative. A `Slider`'s numbers may have decimals (`0.5`, `1e3`); its
`maximum` must be at least its `minimum`, and its `value` between them. An
`IconButton`'s `icon` (and a `Window`'s `icon` and `smallicon`) must load: a
relative path is looked for in the current directory, then in the program's. A menu item's `shortcut` must be one `parseShortcut()`
understands (see [Menus](menus.md)); from code, `setShortcut()` also takes
text that is only shown.

## Custom elements

An app's own widgets can be markup elements too. Register each once, before
loading markup that uses it:

```cpp
velo::UIFactory::registerElement("CenteredPanel", [] { return std::make_unique<CenteredPanel>(); });
```

```xml
<Grid columns="200,*">
    <CenteredPanel column="1" margin="8">
        <StackPanel id="pageTools" orientation="horizontal" />
        <Label id="pageTitle" text="Overview" style="title" />
    </CenteredPanel>
</Grid>
```

The factory then treats the widget like a built-in element's. It takes the
common attributes above (`id`, `margin`, `column`...) and a `ContextMenu`.
Its child elements become its children in the order written (added with
`addChild()`), and their ids are found with `getById()` like any others.

For attributes of its own, list them and read them in the function, which
gets a `velo::ElementAttributes`. They read like built-in attributes:
`number()`, `decimal()`, `size()`, `flag()`, `thickness()`, `color()`,
`keyword()` and `text()` (as written). Each takes a default for a missing
attribute, and a value that doesn't parse or is out of range is a
`MarkupError` at the element. `invalid()` throws one for checks of your own:

```cpp
velo::UIFactory::registerElement("CenteredPanel", {"maxwidth", "align"},
    [](const velo::ElementAttributes& attrs) {
        auto panel = std::make_unique<CenteredPanel>();
        panel->setMaxWidth(attrs.number("maxwidth", 0, 0)); // 0 or more
        panel->setAlign(attrs.keyword("align", "center", {"left", "center"}));
        return panel;
    });
```

Any other attribute is an error, as on built-in elements. A widget that
shouldn't contain widget elements (a chart, a custom control) is registered
with `velo::ElementContent::None` as the last argument; it can then contain
only a `ContextMenu`.

`registerElement()` throws `std::invalid_argument` for a name that is a
built-in element's (`StackPanel`), already registered, or not an element name
(letters, digits, `_` and `-`). `unregisterElement()` removes one. Markup that
uses an element nobody registered gets the usual "unknown element" error.

Write the widget's layout as for any custom widget (see
[Layout](layout.md#custom-containers)).

## Errors

Mistakes in markup are errors: `UIFactory::loadFromMarkup()`, and so
`createWindow()` and `openDialog()`, throw `velo::MarkupError` for malformed
markup (an unclosed or mismatched tag, an unquoted value), an unknown element
or attribute, an attribute value that doesn't parse or is out of range, an
element in the wrong place (a `TabItem` outside a `TabControl`, a
`TreeViewItem` outside a `TreeView`, a `ListViewColumn` outside a `ListView`, a `Crumb`
outside a `BreadcrumbBar`, children of a
`Button` other than a `ContextMenu`, two `ContextMenu`s in one element, a
`DropdownMenu` outside an `IconButton`, a `HeaderContextMenu` outside a
`ListView`, two
widget elements in a `Menu` or a `TitleBar`) or an `id` used twice, an icon that doesn't load,
or a `TabStrip` whose `for` names no `TabControl`, or one that already has a strip. Its `what()` gives the place, counting lines
from the start of the markup string; errors about an element or its
attributes point at the element's `<`:

```
line 4, column 13: unknown attribute 'minWidth' on <Label> (attribute names are lowercase: 'minwidth')
line 7, column 9: invalid halign="middle" on <Button>: expected 'left', 'center', 'right' or 'stretch'
```

## Limitations

- An error in an attribute points at its element, not at the attribute.
