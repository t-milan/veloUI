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
- `setClearButton(true)` (or `clearbutton="true"` in markup) shows a small
  `×` button at the right end of the box while it holds text (and is enabled
  and single-line). Text scrolls left of it, the pointer becomes an arrow over
  it, and clicking it clears the text as a user edit (running `onTextChanged`
  and pushing an undo step). `clearButtonRect()` gives its rectangle in window
  coordinates (empty while hidden).
- `setMasked(true)` (or `masked="true"` in markup) is for a password: every
  character shows as a dot, and the text can't be copied or cut (it can be
  pasted). A double-click, Ctrl+Left/Right and Ctrl+Backspace/Delete take all
  of it up to that end, as where its words end isn't told either.
  `getText()` has the text as typed. A masked box doesn't wrap.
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
key, or that `Window::onKeyDown` took, is never typed into the box.

## Suggestions

```cpp
auto* search = window.getById<velo::TextBox>("txtSearch");
search->onTextChanged = [&] {
    search->setSuggestions(recentSearchesStartingWith(search->getText())); // Empty closes the list
};
search->onSuggestionChosen = [&](size_t index) { runSearch(search->getText()); };
```

A text box can show a list of suggestions below it as the user types, as
Explorer's address bar lists folders, or a search box recent searches. The
app gives the rows; the box never makes them up, filters or sorts them:

```cpp
struct Suggestion {
    std::string text;            // Shown, and put in the box when highlighted or chosen
    std::shared_ptr<Image> icon; // 16 px before the text; null for none
};
```

- **Opening.** `setSuggestions(rows)` with rows opens the list, or replaces
  the rows of the open one; with none it closes it. The app gives rows
  whenever it has them: from `onTextChanged`, or later, when a search it
  started in the background finishes. Only the focused box of an active
  window takes rows; others ignore them.
- **The focus stays in the box.** The caret blinks, and typing, Backspace,
  Left/Right, Home/End, Cut, Paste and Undo edit the text and run
  `onTextChanged` as ever. The list stays open meanwhile, showing the rows
  it has until the app gives others or closes it.
- **Where.** Below the box, from its left edge and as wide as it, or above
  it when there is no room below, past the window's edges if need be.
  It is drawn as a [combo box's](choices.md) open list, in the theme's
  colors, with the same row height, shows up to 10 rows and then scrolls (the
  wheel scrolls it). A text too wide for the list is cut with an ellipsis.
- **Replacing the rows** while a row is highlighted keeps the highlight on
  the row with the same text, if there is one. Otherwise nothing is
  highlighted, and the box keeps the text it has. Background results don't
  move the highlight from under the user or change the box's text.
- `setText()` doesn't open, close or change the list.

### Keys and the mouse

- **Down** highlights the next row, or the first; **Up** the previous one,
  or the last. Past either end nothing is highlighted again. **PgDn** and
  **PgUp** move a page (the rows showing, less one), stopping at the ends.
  The list scrolls to keep the highlight in view.
- **The highlighted row's text is in the box**, with the caret at its end.
  With no highlight, the box goes back to what was typed before the first
  move, with its caret and selection as they were. Neither runs
  `onTextChanged`: it isn't typing, and an app matching again would replace
  the list being moved through. Undo after moving through the list goes
  back to before the moves.
- **Typing or any other edit** drops the highlight and edits the text in
  the box (the highlighted row's, if one was), running `onTextChanged`.
- **Enter** on a highlighted row chooses it. With none, Enter closes the
  list and goes on as ever: to the window (the default button, say).
- **Esc** closes the list, putting back what was typed if a row was
  highlighted, and goes no further: a dialog's cancel button doesn't run.
  The next Esc does what Esc does.
- **Tab** and **Shift+Tab** close the list, keeping the text, and move the
  focus on. Home, End, Left and Right stay with the text; other keys go on
  as ever. With the list closed, Up and Down go on to the window
  (`onKeyDown`), so the app can open a history on Down.
- **The pointer** over a row shades it, without highlighting it or changing
  the text. **A click on a row chooses it**; a right-click on a row does
  nothing. **A press outside the list** closes it and then does what it
  would have done anyway: on the box it places the caret, on a button it
  presses it.

**Choosing a row** puts its text in the box with the caret at the end,
closes the list and runs `onSuggestionChosen(index)` (not `onTextChanged`).

**Closing.** The list also closes when the box loses the focus, when the
window is deactivated (the box keeps the focus and the text), when the box
is hidden or disabled, when its context menu or any menu or dialog opens,
and on `closeSuggestions()`. Closing keeps the rows (`suggestions()`), but
only `setSuggestions()` opens the list again.

`areSuggestionsOpen()` and `highlightedSuggestion()` tell its state. For
[tests](testing.md), `suggestionListRect()` and `suggestionRect(index)` are
the list and a row of it in window coordinates (empty while closed or
scrolled out of view), and `firstVisibleSuggestion()` and
`visibleSuggestionCount()` its scroll position and size.

A [breadcrumb bar's](breadcrumb-bar.md#editing-the-path) text box shows
its list as wide as the bar, and a chosen row submits the edit.

Not there: inline completion (the rest of a name selected in the box),
marking the part of a row that matches, and a second, dimmed text on a row.
Matching, sorting and history are the app's.

## Limitations

- Text boxes edit one line of text (wrapped onto several, with wrapping),
  with no read-only mode or length limit. A wrapping box
  doesn't scroll: it shows every line, and its owner makes room for them.
- A list view's [edit box](list-view.md#editing-a-cell-in-place) can't show
  suggestions: it isn't the window's focused widget.
- Input method (IME) composition isn't drawn inside the box; only the
  system's own composition window is positioned at it, which is untested.
- The caret moves by code point, not by grapheme cluster (an emoji with a
  modifier takes several presses), and right-to-left text isn't supported.
