#pragma once

#include "velo/DragDrop.h"

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace velo {

class Application;
class Image;
class ScrollViewer;
class Widget;
class Window;

namespace detail {

// What a drag holds, wherever it comes from: the app's own DragData, or
// another program's data object, read when asked for
class DragPayload {
public:
    virtual ~DragPayload() = default;
    virtual const std::vector<std::string>& files() = 0;
    virtual bool hasFiles()                         = 0;
    virtual std::optional<std::string> format(std::string_view name) = 0;
};

// One of copy, move and link if effect is just that and allowed; none
// otherwise: what an answer counts as
inline DropEffect single(DropEffect effect, DropEffect allowed) {
    const bool one = effect == DropEffect::Copy || effect == DropEffect::Move || effect == DropEffect::Link;
    return one && allows(allowed, effect) ? effect : DropEffect::None;
}

// What the default drag image shows: the pressed row as its view draws it
struct DragImageSpec {
    const Image* icon = nullptr; // Null for none
    std::string text;
    size_t count   = 1;       // More than one: a badge says how many
    TTF_Font* font = nullptr; // Null: no text
};

// The application's drags (see docs/drag-and-drop.md), kept by the
// Application for as long as it lives.
//
// The target side is the same for every drag: enter(), over(), leave() and
// drop() find the widget under the pointer that accepts drops, ask it, keep
// its answer, and scroll and expand under a drag held in place. They are
// called by the window's OLE drop target on Windows, by this class's own
// driver elsewhere, and by the Application's simulate functions for tests.
//
// The source side has two drivers. On Windows, for a window with a handle,
// OLE's DoDragDrop() runs the drag: start() blocks in it until the drop, and
// the windows keep running through frame(). Elsewhere (and on SDL's dummy and
// offscreen drivers, in tests) the drag is driven by the mouse and key events
// the Application hands to handleEvent(), over this application's windows
// only.
class DragSession {
public:
    explicit DragSession(Application& app);
    ~DragSession();
    DragSession(const DragSession&)            = delete;
    DragSession& operator=(const DragSession&) = delete;

    // --- Source ---
    // From a widget whose press was dragged far enough; pointer in window
    // coordinates. The drag starts once the event at hand is dealt with
    // (pending(), start()). Returns false if the widget is in no window or a
    // drag is going on already.
    static bool begin(Widget& source, DragData data, bool rightButton, SDL_Point pointer, const DragImageSpec& image);

    bool pending() const { return pending_; }
    void start();                             // Runs an OLE drag to its end, or starts the event-driven one
    bool active() const { return active_; }   // The event-driven drag is going on
    bool handleEvent(const SDL_Event& event); // While active(): true if the event was used up
    void cancel();                            // Ends an event-driven drag; an OLE drag at its next query
    bool cancelRequested() const { return cancelRequested_; }
    bool sourcing() const { return pending_ || active_ || running_; }
    Widget* source() const { return source_; }
    Uint64 serial() const { return serial_; } // Tells this drag from earlier ones

    // --- Target ---
    DropEffect enter(Window& window, DragPayload& payload, Widget* source, DropEffect allowed, bool rightButton,
                     SDL_Point at, SDL_Keymod mods);
    DropEffect over(Window& window, SDL_Point at, SDL_Keymod mods);
    void leave();
    DropResult drop(Window& window, SDL_Point at, SDL_Keymod mods);

    bool entered() const { return payload_ != nullptr; }
    bool dropping() const { return dropping_; } // In drop(): the target's callback is running
    Widget* target() const { return target_; }
    Window* targetWindow() const { return overWindow_; }
    DropEffect effect() const { return feedback_.effect; }
    const DropFeedback& feedback() const { return feedback_; }
    std::string label() const; // The message with its insert

    // A drag from another program, played in by tests
    DropEffect simulateEnter(Window& window, DragData data, SDL_Point at, SDL_Keymod mods, bool rightButton);
    DropEffect simulateOver(Window& window, SDL_Point at, SDL_Keymod mods);
    void simulateLeave();
    DropResult simulateDrop();
    DropResult simulateDrop(DragData data);

    // Scrolling and expanding under a drag held in place
    Uint64 nextTick() const;
    void tick(Uint64 now);

    // During an OLE drag: lets the windows tick and paint, and runs what was
    // posted. Throttled unless now.
    void frame(bool now);

    // A widget leaves its tree, or a window closes
    void removing(Widget& subtree);
    void windowClosed(Window& window);

private:
    struct ScrollPlan {
        ScrollViewer* viewer = nullptr;
        float x = 0, y = 0; // Window pixels a second
    };

    void finish(const DropResult& result); // The source hears of it
    void moveTo(SDL_Point screen);         // The event-driven drag
    SDL_Point screenPointer(const SDL_Event& event) const;
    Window* windowAt(SDL_Point screen, SDL_Point& local) const;
    void leaveTarget();
    DragOver info() const;
    ScrollPlan scrollPlan() const;
    void updateCursor();

    Application& app_;

    // Source
    Widget* source_       = nullptr;
    Window* sourceWindow_ = nullptr;
    DragData data_;
    bool rightButton_     = false;
    SDL_Point startPoint_ = {0, 0};
    SDL_Surface* image_   = nullptr; // For the shell's drag image
    SDL_Point hotspot_    = {0, 0};
    bool pending_         = false;
    bool active_          = false;
    bool running_         = false;   // In DoDragDrop()
    bool cancelRequested_ = false;
    Uint64 serial_        = 0;
    std::unique_ptr<DragPayload> ownPayload_; // data_'s, for the event-driven drag
    SDL_Keymod keyMods_ = SDL_KMOD_NONE;
    SDL_Cursor* noCursor_ = nullptr;
    bool cursorSet_       = false;

    // Target
    DragPayload* payload_  = nullptr; // The drag over the application; null for none
    Widget* payloadSource_ = nullptr;
    DropEffect allowed_    = DropEffect::None;
    bool payloadRight_     = false;
    Window* overWindow_    = nullptr;
    Widget* target_        = nullptr;
    bool fileFallback_     = false; // No widget takes it: the window's onFileDropped will
    DropFeedback feedback_;
    SDL_Point at_          = {0, 0};
    SDL_Keymod mods_       = SDL_KMOD_NONE;
    bool dropping_         = false;
    std::unique_ptr<DragPayload> simulated_;

    Uint64 holdPart_ = 0; // The part under the drag that reacts to being held, due at holdDue_
    Uint64 heldPart_ = 0; // The part that was told already
    Uint64 holdDue_  = 0;
    Uint64 scrollDue_  = 0; // 0: not near an edge
    Uint64 scrollLast_ = 0; // 0: hasn't scrolled yet
    float carryX_ = 0, carryY_ = 0; // Fractions of a pixel left over

    Uint64 lastFrame_ = 0;
    bool inFrame_     = false;
};

} // namespace detail
} // namespace velo
