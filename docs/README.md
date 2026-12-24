# VeloUI documentation

Start with the [README](../README.md) for a first program and adding VeloUI
to a project, then [Concepts](concepts.md).

## Guides

- [Concepts](concepts.md): the Application and its windows, markup and the
  widget tree, callbacks, setters and repainting, threads and structuring
  an app
- [Custom widgets](custom-widgets.md): writing a widget of your own, from
  measuring and drawing to the mouse, keys and markup
- [Markup reference](markup.md): elements, attributes, an app's own widgets
  as elements, and markup errors
- [Layout](layout.md): the two layout passes, `StackPanel`, `Grid`,
  `Border`, `GridSplitter`, margins, wrapping text and custom containers
- [Scrolling](scrolling.md): `ScrollViewer`, scroll bars, the wheel and keys,
  smooth scrolling, following the scroll position and zooming
- [Menus](menus.md): the menu bar, access keys and shortcuts, submenus,
  long menus that scroll, bold items and typing to find an item
- [Context menus](context-menus.md): right-click menus, which one opens
  where, and the text box's standard menu
- [Windows and dialogs](windows-and-dialogs.md): several windows, modal
  dialogs, message boxes, closing, dropped files, running code on the UI
  thread, and a single instance that later launches hand their files to
- [Keyboard focus](keyboard-focus.md): Tab order, default and cancel buttons,
  key routing and focus in custom widgets
- [Disabled widgets](disabled-widgets.md)
- [Hidden widgets](hidden-widgets.md): `setVisible()`, and grid rows and
  columns that collapse with their widgets
- [Tooltips](tooltips.md): which tooltip shows, when, and where
- [Text styles](text-styles.md): caption, body, subtitle and title text, and
  where their fonts come from
- [Text boxes](text-boxes.md)
- [Check boxes, radio buttons and combo boxes](choices.md)
- [Tabs](tabs.md): `TabControl`, reordering, renaming and closing tabs
- [Tree views](tree-view.md): `TreeView`, expanding, selecting, clicks,
  items loaded on demand, bold, italic and colored items
- [List views](list-view.md): `ListView`, a details view of any number of
  rows that the app supplies as they come into view; columns, a tree in the
  first one, sorting arrows, multiple selection, selecting by dragging a rectangle, type-ahead,
  editing a cell in place, presses on cells taken by the app with the cells
  outlined; icons, list and tiles views, with icons and thumbnails at any
  size
- [Drag and drop](drag-and-drop.md): dragging rows of a list view and items
  of a tree view, within the app and to and from other programs; effects,
  the drop highlight and label, right-button drags
- [Icon buttons, images and sliders](toolbars.md): toolbar buttons with PNG,
  BMP or SVG icons, button groups and `Slider`
- [Time charts](time-chart.md): `TimeChart`, live values over time, marks shared
  between stacked charts
- [Breadcrumb bars](breadcrumb-bar.md): `BreadcrumbBar`, an address bar of
  crumbs with dropdown menus that turns into a text box to type a path
- [Themes](themes.md): the built-in themes and making your own
- [High DPI](high-dpi.md): scaling, logical pixels and `VELO_SCALE`
- [Window chrome](window-chrome.md): the custom title bar
- [Benchmarks](benchmarks.md): `velo_bench` and reference numbers
- [Testing](testing.md): what the tests cover
- [Performance & Architecture Notes](performance-and-architecture.md): prioritized optimization and architecture roadmap

Most guides end with what isn't supported yet in their area.

## Headers

```
velo/include/velo/
  Application.h          SDL lifetime, fonts and the event loop; creates windows; post() to the UI thread
  Border.h               Border: a background, border and rounded corners behind its content, with padding
  BreadcrumbBar.h        BreadcrumbBar and Crumb: a path as buttons with dropdown menus, edited as text
  ComboBox.h             drop-down list
  Document.h             UIDocument and UIFactory (markup -> widget tree)
  Grid.h                 Grid panel and GridLength track sizes
  GridSplitter.h         divider dragged to resize a grid column or row
  Icon.h                 WindowIcon: a window's icon at every size; the built-in app icon
  IconButton.h           flat toolbar button showing an image; checkable, grouped, dropdown menu
  Image.h                images from PNG, BMP and SVG files, SVG text or surfaces, drawn at any size
  ListView.h             ListView and ListViewColumn: rows of cells under column headers, or icons,
                         list and tiles views, supplied by the app for the rows in view; RowSelection
                         and RowRange
  DragDrop.h             drag and drop: DropEffect, DragData, DragOver, DropFeedback, DropResult
  Markup.h               XAML-lite parser
  Menu.h                 MenuBar, MenuItem, ContextMenu and keyboard Shortcut parsing; menus that
                         scroll, and MenuLevels, which they share while open
  MessageBox.h           showMessageBox(): modal message box with buttons
  ScrollViewer.h         scrolling container with scroll bars; scrollIntoView() for the viewers around a widget
  SingleInstance.h       claim(): later launches hand their command line to the running instance
  Slider.h               slider: a value picked by dragging a thumb along a track
  TabControl.h           TabControl and TabItem: pages behind horizontal or vertical tabs
  TextBox.h              single-line text entry
  Theme.h                themes (light, dark, classic, nord, system), parseHexColor, parseInt
  TimeChart.h            TimeChart: a value over time as a filled line, with a mark under the pointer
  TitleBar.h             custom title bar, caption buttons, window hit testing
  TreeView.h             TreeView and TreeViewItem: a collapsible hierarchy of items
  ToggleButton.h         CheckBox and RadioButton
  Widget.h               Widget base class, two-pass layout and margins, scaling (scaled(), px()),
                         tooltips and context menus (setToolTip(), setContextMenu()),
                         addChild() and removeChild(), setEnabled() and setVisible(),
                         notify() for callbacks during layout, notifyLater() for
                         those raised while the window moves the focus, focusLeft(),
                         TextStyle and the contexts' fontFor() (also italic), ellipsize(),
                         focus/text input/tick/popup hooks, drawing helpers (incl. rounded
                         rectangles, glyphs and ClipScope),
                         WrappedText (line breaking) and CachedText
  Widgets.h              StackPanel, Label, ButtonBase, Button
  Window.h               a window or dialog: getById<T>(), markDirty(), updateLayout(), openDialog(), close(),
                         focus, theme(), onFileDropped, when context menus open and tooltips show
velo/src/
  DragSession.cpp        the application's drags: targets, feedback, scrolling and expanding under a drag
  OleDragDrop.cpp        Windows: OLE drag source and drop target, the shell's drag image and labels
  PlatformChrome.cpp     Windows-specific window fixes: borderless maximize, corners, dark frame
  Theme.cpp              the built-in themes and Theme::system()
  ToolTip.cpp            measures, places and draws a tooltip for Window
```
