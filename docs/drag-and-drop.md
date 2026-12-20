# Drag and drop

Rows of a `ListView` and items of a `TreeView` can be dragged: onto each
other, to another window of the application, and on Windows out to other
programs (Explorer, the desktop, an email) and in from them. VeloUI does the
drag: starting it, the feedback while it goes on, and the drop. What a drop
means, and doing it (copying files, say), is the app's.

```cpp
#include <velo/ListView.h> // DragDrop.h comes with every widget

using velo::DropEffect;

// Dragging the selected rows out
list->onDragStarting = [&](bool rightButton) -> std::optional<velo::DragData> {
    velo::DragData data;
    data.files   = selectedPaths();                       // UTF-8, absolute
    data.allowed = DropEffect::Copy | DropEffect::Move | DropEffect::Link;
    return data;                                          // nullopt: no drag
};
list->onDragFinished = [&](const velo::DropResult& result) {
    if (result.effect == DropEffect::Move && !result.movedByTarget) deleteOriginals();
    if (result.effect == DropEffect::Move) refresh();
};

// Taking drops
list->onDragOver = [&](const velo::DragOver& drag) {
    velo::ListView::DropFeedback feedback;
    const std::optional<size_t> row = list->rowAt(drag.at.x, drag.at.y);
    if (row && !isFolder(*row)) return feedback;          // On a file: none, the "no" cursor
    feedback.effect  = (drag.mods & SDL_KMOD_CTRL) ? DropEffect::Copy : DropEffect::Move;
    feedback.row     = row;                               // The drop highlight; none for the folder shown
    feedback.message = feedback.effect == DropEffect::Copy ? "Copy to %1" : "Move to %1";
    feedback.insert  = row ? folderName(*row) : currentFolderName();
    return feedback;
};
list->onDrop = [&](const velo::DragOver& drag, DropEffect effect) {
    startFileOperation(drag.files(), targetAt(drag.at), effect); // Copies the paths; runs on its own thread
    return velo::DropResult{effect, effect == DropEffect::Move};  // An optimized move: the source deletes nothing
};
```

## The types (`velo/DragDrop.h`)

- `DropEffect`: `None`, `Copy`, `Move`, `Link`. A source allows any of them,
  combined with `|`; a target answers with one. `allows(effects, effect)`
  tests a combination.
- `DragData`: what a source gives. `files` are absolute UTF-8 paths;
  `formats` are other formats, each a name and its bytes; `allowed` is what a
  target may do. `image` and `imageHotspot` replace the drag image.
- `DragOver`: a drag over a target. `at` is the pointer in window
  coordinates, `mods` the modifier keys held now (Ctrl, Shift, Alt),
  `rightButton` whether it is a right-button drag, `allowed` what the source
  allows, and `source` the list or tree view of this application it came
  from (null for another program's). `files()` reads the paths when first
  asked, as a drag from another program may hold many; `hasFiles()` tells
  whether there are any without reading them; `format(name)` gives another
  format's bytes. A `DragOver` and what it returns are only valid during the
  callback: copy what you keep.
- `DropFeedback`: a target's answer. `effect` is what a drop would do: the
  cursor shows it, and an effect the source doesn't allow counts as none.
  `message` and `insert` are the drag image's label, as Explorer's: `"%1"`
  in the message stands for the insert (`"Move to %1"`, `"Documents"`).
  `ListView::DropFeedback` adds `row` and `TreeView::DropFeedback` `item`:
  which one shows the drop highlight. `TreeView::DropFeedback` also has
  `place`: `On` the item (the highlight), or `Before` or `After` it, which
  shows an insertion line in the gap instead (see
  [Between tree items](#between-tree-items)). An effect of none shows no
  highlight and no line.
- `DropResult`: what a target did, for the source. `movedByTarget` says the
  target moved the files itself (an "optimized move"), so the source has
  nothing to delete.

## Starting a drag

A press on a row with the left or the right button, moved further than the
system's drag distance (`SM_CXDRAG`, `SM_CYDRAG`) with the button held,
calls `onDragStarting`. Returning `std::nullopt` refuses: there is no drag,
it isn't asked again for that press, and the press goes on as a press.

**List view** (`onDragStarting(rightButton)`), as in Explorer:

- A press on a row that isn't selected selects only it first, so it alone is
  dragged.
- A press on a selected row keeps the selection, so all of it is dragged.
  After a drag the release doesn't select only that row, as it does after a
  click. With `onDragStarting` set, a Ctrl+press on a selected row keeps it
  selected too, and unselects it on the release instead, unless a drag
  began.
- A press on a list view's background, below the last row or right of the
  last column, starts no drag: it may
  [draw a rectangle](list-view.md#selecting-by-dragging-a-rectangle) that
  selects rows.
- **Dragging only what is already selected**: with
  `rectfromunselected="true"` (`setRectFromUnselected(true)`, off by
  default), a left press on a row that isn't selected, moved that far,
  [draws a rectangle](list-view.md#from-a-row-that-isnt-selected) too
  rather than dragging the row, and `onDragStarting` isn't asked. A press on
  a selected row drags the selection as above, and so does the right button
  on any row. An app can offer it as a setting, against files moved by a
  slip of the mouse.
- A left press that the app takes with
  [`onItemPressed`](list-view.md#taking-a-press-on-a-cell) starts no drag.

**Tree view** (`onDragStarting(item, rightButton)`): while it is set, a left
press on a row neither selects the item nor calls `onItemClicked`; the
release does, over the same row, if no drag began. So dragging a folder
doesn't navigate to it. The chevron still acts on the press, and so does the
second press of a double-click.

Other programs get `files` as Explorer offers files (`CF_HDROP`, and the
shell's item list, `CFSTR_SHELLIDLIST`, for paths that exist), and each of
`formats` under the registered clipboard format of its name.

**The drag image**, on Windows, is the pressed row as its view draws it (icon
and text) on a small card, faded, with a badge that counts the rows if more
than one is dragged; or `DragData::image`. The shell draws it
(`IDragSourceHelper`), over this window and every other.

**The label** beside the drag image ("Move to Documents") is the target's:
over Explorer, the desktop and other shell targets it is theirs, and over a
VeloUI list or tree view, of this application or another, it is what
`onDragOver` answered (`DropFeedback::message` and `insert`). A target that
gives no label shows the effect's symbol alone, and one that doesn't draw
drag images (Notepad, say) shows OLE's cursors and no image. The app needs
nothing for the label: no application manifest, no Common Controls 6.

**While it goes on** the windows keep running: they paint and tick, and
functions posted with `Application::post()` run (a folder listing or a file
operation finishing on another thread), on Windows also inside OLE's own
loop. Input other than the drag's waits until it is over.
`Application::isDragging()` is true from `onDragStarting` until
`onDragFinished` has run.

**Ending it**: releasing the button drops; Esc or pressing the other button
cancels, and so does `Application::cancelDrag()`. `onDragFinished` then
tells what the target did: none (cancelled, or dropped where nothing took
it), copy, move or link, and `movedByTarget`. After a move the target didn't
make itself, delete the originals, as Explorer does. The selection is left
as it was.

## Taking drops

A list or tree view takes drops once it has `onDragOver`. The innermost
widget under the pointer that takes drops is the target, for the app's own
drags and other programs' alike.

- `onDragOver(drag)` runs on each move and each change of the modifier keys,
  and again after the view scrolled or a tree item expanded under the drag.
  Its answer sets the cursor, the highlight (`ListView::dropRow()`,
  `TreeView::dropItem()`: an accent outline, apart from the selection) or a
  tree view's insertion line (`TreeView::dropPlace()`), and the label. The label reaches the shell's drag image (`DROPDESCRIPTION`),
  also for drags from other programs (`IDropTargetHelper`).
- `onDragLeave()` runs when the drag moves off the view or is cancelled, and
  when it is dropped where the last answer was none. The highlight or line
  is gone by then.
- `onDrop(drag, effect)` runs once, with the effect last answered (never
  none) and where it was dropped. On Windows, an external drag's `files()`
  is re-read fresh from `CF_HDROP` during `Drop()` (rather than reusing what
  `DragEnter`/`DragOver` cached), so sources that extract or finalize files on
  drop — such as archive managers like 7-Zip — deliver their final paths. Copy
  what the drag holds and start the work; return what was done. For a move the
  app makes itself, return
  `{DropEffect::Move, true}`: another program that is the source, such as
  Explorer, then deletes nothing (it is told as the shell tells it: no
  effect, and the move as `CFSTR_LOGICALPERFORMEDDROPEFFECT`). No
  `onDragLeave` follows a drop.

`Application::dropTarget()`, `dropEffect()` and `dropLabel()` tell which
widget a drag is over, the effect last answered there (what the cursor
shows) and the label with its insert.

**Right-button drags** drop on the right button's release; the widget's own
context menu doesn't open. Explorer then asks what to do: in `onDrop`, copy
the paths, open a menu with `Window::showContextMenu(list, {at.x, at.y, 0,
0})` (Copy here, Move here, Create shortcuts here, Cancel) and return a
`DropResult` of none; do what the menu says when its command runs. The
source is told nothing happened, and the app's own operation does all of it,
the deleting after a move too. If the window isn't the active one (a drag
from another program), it comes to the front and the menu opens as soon as
it is active.

**Scrolling**: a drag held within 24 px of the top or bottom of a list view,
or of the scroll viewer a tree view is in, for `DragTimes::scrollDelay`
(250 ms) scrolls it, faster the closer to the edge; near the sides,
sideways. A list view's header counts as past the edge.

**Expanding**: a drag held over a collapsed tree item that has a chevron for
`DragTimes::expandDelay` (1 s) expands it, as the user would: `onExpanding`
and `onExpandedChanged` run, so items loaded on demand work. Not while the
answer there is `Before` or `After` the item: hovering over a gap to reorder
never opens a folder. Set the times with `Application::setDragTimes()`.

### Between tree items

For a tree whose order the user sets by dragging, such as a pane of pinned
folders, `onDragOver` answers `Before` or `After` an item rather than `On`
it. The item then gets no highlight: a thin line in the accent color (2 px
at 100%, scaled with the window) shows the gap where the drop goes, from the
start of the item's icon, so its indent shows the level the drop goes to, to
the row's right edge, with a small ring marking its start. Before the first
row and after the last it stays inside the tree view. Before an item and
after the one above it are the same gap; the app may answer either. The
line follows scrolling and items expanding under the drag, as the highlight
does, and goes with `onDragLeave`, a drop, Esc and a refused drop.

What counts as before, after and on is the app's. A reorder within the tree
answers by the half of the row the pointer is in; files dragged in from
elsewhere can keep the middle of a row for a drop into that folder:

```cpp
using Place = velo::TreeView::DropPlace;

pins->onDragOver = [&](const velo::DragOver& drag) {
    velo::TreeView::DropFeedback feedback;
    feedback.item = pins->itemAt(drag.at.x, drag.at.y);
    if (!feedback.item || !isPin(*feedback.item)) return feedback; // None: no line, no highlight
    const SDL_Rect row = pins->rowRect(*feedback.item);
    const int y        = drag.at.y - row.y;
    if (drag.source == pins) {                                       // Reordering the pins
        feedback.place  = y < row.h / 2 ? Place::Before : Place::After;
        feedback.effect = DropEffect::Move;
    } else if (y < row.h / 4 || y >= row.h - row.h / 4) {            // Pinning the folders there
        feedback.place  = y < row.h / 2 ? Place::Before : Place::After;
        feedback.effect = DropEffect::Link;
    } else {                                                         // Into that pinned folder
        feedback.effect = (drag.mods & SDL_KMOD_CTRL) ? DropEffect::Copy : DropEffect::Move;
    }
    return feedback;
};
pins->onDrop = [&](const velo::DragOver& drag, DropEffect effect) {
    // dropItem() and dropPlace() still tell where: they clear after onDrop
    ...
};
```

`dropItem()` and `dropPlace()` tell which item and gap show now, and
`dropLineRect()` where the line is, for tests with
`Application::simulateDragOver()`.

**Dialogs**: a window with a dialog open takes no drops, and neither does
anything under an open menu.

**`Window::onFileDropped`** still runs for files dropped where no widget
takes drops, once per file, and the cursor says "copy" there. It isn't
called for a drop that a widget's `onDrop` got.

## Other widgets

The drop target is a set of `Widget` virtuals, which `ListView` and
`TreeView` pass on to their callbacks: `acceptsDrops()`, `dragOver()`,
`dragLeave()`, `drop()`, and `dragHoldPart()` with `dragHeld()` for a part
that reacts to a drag held over it. A custom widget overrides them to take
drops. Starting a drag is the list and tree view's only, for now.

## Platforms

On Windows the drag is OLE's: `DoDragDrop()` for the source, and a drop
target registered for each window in place of SDL's. Elsewhere, and on
SDL's dummy and offscreen video drivers, VeloUI drives the drag itself from
mouse and key events: it works between the application's own windows, with
the same callbacks, the "no" cursor where a drop is refused, and no drag
image. Files from other programs then arrive through SDL's drop events, as
`onFileDropped` only.

The label takes two things from the source that the documentation of
`IDragSourceHelper2` doesn't tell, both as the shell's own drags do them
(`OleDragDrop.cpp`). The drag image's window belongs to the target's
process, and draws the label only for the effect the source sends it from
`GiveFeedback` (`WM_USER + 2` with 1 for none, 2 move, 3 copy, 4 link, to
the window whose handle the target's helper leaves in the data as
"DragWindow"); without it the symbol shows alone. And the data says it is in
a drag loop (`CFSTR_INDRAGLOOP`), without which Explorer draws the label cut
off and without the folder's name.

## Testing

See [Testing](testing.md#drag-and-drop-in-tests): drags are driven by queued
events, and `Application::simulateDragEnter()` and its companions play a
drag in from another program.

The drag image and its label are the shell's, and need a real drag to
check, by hand: drag a row of a VeloUI list over an Explorer folder
("Move to Music", Explorer's label), over a row of a VeloUI list that takes
drops (the app's, changing with the row), and drag a file from Explorer over
that list (the app's again).

## Limitations

- Only whole rows and items are dragged; a rectangle doesn't select rows.
- Paths come back as the system gives them: on Windows a path dragged
  through OLE has backslashes, also when the app gave it with slashes.
- Items without a path of their own (`CFSTR_FILEDESCRIPTOR`,
  `CFSTR_FILECONTENTS`) are only reachable as raw bytes with
  `DragOver::format()`, and can't be offered.
- Drops are synchronous (no `IDataObjectAsyncCapability`): `onDrop` should
  copy what it needs and return.
- Text boxes neither give nor take drags.
- Without the system's drag and drop there is no drag image.
