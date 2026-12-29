# Themes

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
their lists, like tabs and context menus, the menu colors (`menu...`).
A menu bar's [bottom line](menus.md#a-line-under-the-row) is drawn in
`menuBarLine`, the folder tabs' border color (`dialogBorder`) in the
built-in themes, so the line meets their sides.
[Joined tabs](tabs.md) are on `tabStripBg`, darker than the `windowBg` of the
selected one: with your own `windowBg`, set both.
Tooltips have their own (`toolTipBg`, `toolTipBorder`, `toolTipText`), the
menu colors in the built-in themes. Unchecked check boxes and radio
buttons use `toggleBg`, `toggleBgHover`, `toggleBgPressed` and `toggleBorder`.
Icon buttons use `toolHover`, `toolPressed`, `toolChecked` and
`toolCheckedBorder`, and draw monochrome icons in `textPrimary`; sliders use
`sliderTrack`, `sliderThumb`, `sliderThumbBorder` and `sliderTick` with the
accent colors (see [Icon buttons, images and sliders](toolbars.md)). A `Border`'s `card` colors are `cardBg` and `cardBorder`
(see [Borders](layout.md#borders)). Grid
splitters draw their line in `divider`, translucent in the light and dark
themes so it shows over any background.
Disabled widgets draw their text in `textDisabled`, and buttons, text boxes,
combo boxes and unchecked marks in `controlDisabled` with a `borderDisabled`;
the default button and checked marks are filled with `accentDisabled` and
marked in `accentTextDisabled`. While a window isn't active, what is
selected in its list and tree views is grey, as in Explorer: the accent bar
in `accentInactive`, and a list view's rows and cells, shaded in
`selectionBg` otherwise, in `selectionInactive`. `isDark` asks Windows for a matching window frame: the
border of custom-chrome windows and the title bar with `chrome="system"`.
The built-in window icon is drawn in `accentNormal`.

Widgets look colors up in the theme when they draw, so nothing needs rebuilding
when it changes. Colors fixed in markup (`bg`, a `Label`'s or a `Border`'s `#RRGGBB`) stay as
they are in every theme. From code, `Label::setTone()` picks the theme's
primary or secondary text color and `Label::setColor()` fixes one.

A theme is about 200 bytes. Rounded corners are drawn from one small
antialiased disc texture per radius and renderer, made on first use: a rounded
rectangle is three rectangle fills and four corner blits, a few microseconds
per frame for a typical window.

## Limitations

- All windows of an application share one theme.
