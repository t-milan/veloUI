# Text boxes

```xml
<TextBox id="txtName" placeholder="Your name" />
<Button id="btnOk" text="Skip" default="true" />
```

```cpp
auto* name = window.getById<velo::TextBox>("txtName");
auto* ok   = window.getById<velo::Button>("btnOk");
name->onTextChanged = [&] {
    ok->setText(name->getText().empty() ? "Skip" : "OK");
};
name->setText("Ada"); // From code: caret at the end, undo history cleared
name->selectAll();
```

A `TextBox` edits one line of UTF-8 text and behaves like a native edit box:

- **Keys**: Left/Right and Home/End move the caret, Ctrl+Left/Right by
  words, and Shift extends the selection. Backspace and Delete remove a
  character or the selection, with Ctrl a word. Ctrl+A selects everything;
  Ctrl+C/X/V (or Ctrl+Ins, Shift+Del, Shift+Ins) copy, cut and paste, and
  pasting keeps only the first line. Ctrl+Z undoes and Ctrl+Y or
  Ctrl+Shift+Z redoes; consecutive typing or deleting undoes as one step.
- **Keys it leaves alone**: Enter, Esc, Tab, Up/Down and Ctrl shortcuts it
  doesn't use go on to the window, so the default and cancel buttons, Tab
  and menu shortcuts like Ctrl+S work while typing. The keys it does use,
  including Ctrl+A/C/X/V/Z/Y, win over menu shortcuts. Characters typed with
  AltGr work; Left Alt is left to menu access keys.
- **Mouse**: a click places the caret, Shift+click and dragging select, a
  double-click selects a word and a triple-click everything; a fourth fast
  click places the caret again, and so on round. The pointer is
  an I-beam over the box.
- **Context menu**: right-clicking (or Shift+F10 and the Menu key) opens
  Undo, Cut, Copy, Paste, Delete and Select All, each enabled when it can act.
  A right-click focuses the box and, outside the selection, places the caret
  first. `setContextMenu()` replaces the menu; an empty one turns it off (see
  [Context menus](context-menus.md)).
- Text wider than the box scrolls to keep the caret in view.
- The caret blinks every 530 ms (Windows' default) for 10 s after the last
  input, then stays on (as GTK does), so the event loop goes back to sleeping.
  Only the focused text box of an active window has a caret.
- `onTextChanged` runs after every change by the user, not after `setText()`.
  The selection only shows while the box has focus.
- `setCaptionFont(true)` uses the smaller caption font (13 px, the title
  bar's and menus') rather than the body font, as a compact tab control's
  rename box does.
- `setTextStyle(style)` uses the font of a [text style](text-styles.md)
  instead, and `setPaddingX(px)` sets the room between the box's sides and
  its text (8 px by default). A list view's
  [edit box](list-view.md#editing-a-cell-in-place) uses both to put its text
  exactly where the cell's was. `lineHeight()` is the height of its line of
  text, and `isMenuOpen()` and `closeMenu()` are for a widget that owns the
  box.

## Wrapping

`setWrapping(true)` breaks the text into lines that fit the box, before a
word that doesn't fit and between the characters of a word too wide for a
line, and centers each line, as the box that renames an item under its icon
in a [list view](list-view.md#views). The text is still one line of text:
typing and pasting take no line breaks, and the box doesn't scroll sideways.

- **Up** and **Down** move the caret a line, keeping where it is across; at
  the first and last line they do nothing, and the box takes them all the
  same. **Home** and **End** go to the ends of the caret's line, and with
  Ctrl to the ends of the text. Clicks and drags find the line under the
  pointer.
- The box doesn't size itself: its owner gives it a height.
  `heightFor(width)` says how tall a box that wide must be to show all its
  lines (its border, 2 px of padding above and below, and the lines a line
  skip apart), and `lineCount()` how many lines the text takes as laid out.
  `onTextChanged` is the time to ask again.

While a text box is focused, its window turns on SDL text input, so typed
characters (including those from input methods) arrive as text rather than
key presses. Text from a key press that the menu bar used, such as an access
key, is never typed into the box.

## Limitations

- Text boxes edit one line of text (wrapped onto several, with wrapping),
  with no password mode, read-only mode or length limit. A wrapping box
  doesn't scroll: it shows every line, and its owner makes room for them.
- Input method (IME) composition isn't drawn inside the box; only the
  system's own composition window is positioned at it, which is untested.
- The caret moves by code point, not by grapheme cluster (an emoji with a
  modifier takes several presses), and right-to-left text isn't supported.
