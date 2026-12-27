#pragma once

#include "velo/DragDrop.h"

#include <SDL3/SDL.h>

namespace velo {

class Window;

namespace detail {

class DragSession;

// Drag and drop between programs, which on Windows is OLE's. Elsewhere, and
// for windows without a Windows handle (SDL's dummy and offscreen drivers),
// these do nothing and VeloUI drives drags within the application itself.

// OleInitialize() and OleUninitialize() for the thread, in pairs
void oleStart();
void oleStop();

// Whether drags from and over the window are OLE's
bool oleDrags(SDL_Window* window);

// Makes the window an OLE drop target that passes drags on to session, in
// place of SDL's, which only tells of dropped files once they are dropped.
// Returns what oleRevokeDropTarget() takes before the window goes; null if
// the window gets none.
void* oleRegisterDropTarget(Window& window, SDL_Window* sdlWindow, DragSession& session);
void oleRevokeDropTarget(void* target);

// Runs a drag of data with DoDragDrop(), until it is dropped or cancelled:
// session.frame() keeps the windows running meanwhile. image, if not null,
// becomes the shell's drag image, held at hotspot.
DropResult oleDoDragDrop(DragSession& session, const DragData& data, bool rightButton, SDL_Surface* image,
                         SDL_Point hotspot);

// How far the pointer moves with a button held before that is a drag, in
// pixels each way: the system's, SM_CXDRAG and SM_CYDRAG on Windows
SDL_Point dragDistance();

// How soon after a press the next one makes a double-click, in milliseconds:
// SDL_HINT_MOUSE_DOUBLE_CLICK_TIME if it is set, as SDL counts clicks by it,
// or else the system's on Windows, and SDL's own 500 elsewhere
Uint64 doubleClickTime();

} // namespace detail
} // namespace velo
