#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace velo {

class Image;
class Widget;

namespace detail {
class DragPayload;
class DragSession;
} // namespace detail

// ============================================================================
// DRAG AND DROP (Rows Dragged within the App and to and from Other Programs)
// ============================================================================
// See docs/drag-and-drop.md. A ListView and a TreeView are drag sources
// (onDragStarting, onDragFinished) and drop targets (onDragOver, onDragLeave,
// onDrop); these are the types their callbacks share.

// What a drop does. A drag source allows any of them, as flags; a drop target
// answers with one.
enum class DropEffect : unsigned { None = 0, Copy = 1, Move = 2, Link = 4 };

constexpr DropEffect operator|(DropEffect a, DropEffect b) {
    return static_cast<DropEffect>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
}
constexpr DropEffect operator&(DropEffect a, DropEffect b) {
    return static_cast<DropEffect>(static_cast<unsigned>(a) & static_cast<unsigned>(b));
}
inline DropEffect& operator|=(DropEffect& a, DropEffect b) { return a = a | b; }

// Whether effects has any of the effects of effect
constexpr bool allows(DropEffect effects, DropEffect effect) { return (effects & effect) != DropEffect::None; }

// What a drag source gives to be dragged, from onDragStarting
struct DragData {
    // Absolute paths, UTF-8. Other programs get them as Explorer offers files
    // (CF_HDROP and the shell's item list, CFSTR_SHELLIDLIST).
    std::vector<std::string> files;

    // Other formats, for whatever the app wants to add: a name (on Windows a
    // registered clipboard format's) and its bytes
    std::vector<std::pair<std::string, std::string>> formats;

    // What a target may do with it: any of copy, move and link
    DropEffect allowed = DropEffect::Copy;

    // The image that follows the pointer, in place of the dragged row as its
    // list or tree view draws it; hotspot is where the pointer holds it, from
    // its top-left, in the image's own pixels
    std::shared_ptr<const Image> image;
    SDL_Point imageHotspot = {0, 0};
};

// What the target did, for the source (onDragFinished), and what a target
// says it did (onDrop)
struct DropResult {
    DropEffect effect = DropEffect::None; // None: no drop, or cancelled

    // An "optimized move": the target moved the files itself, so the source
    // has nothing to delete. After a move without it, the source deletes the
    // originals, as Explorer does.
    bool movedByTarget = false;
};

// What a drop target answers while a drag is over it (onDragOver). ListView
// and TreeView add which row or item shows as the target.
struct DropFeedback {
    // One of none, copy, move and link, among those the source allows (else
    // it counts as none): the cursor shows it, and a drop does it
    DropEffect effect = DropEffect::None;

    // The drag image's label, as Explorer's: "%1" in message stands for
    // insert, which shows emphasized ("Move to %1", "Documents"). Empty for
    // the system's own.
    std::string message, insert;
};

// A drag over a drop target, or dropped on it: where it is and what it holds.
// Only valid during the callback it is passed to.
class DragOver {
public:
    SDL_Point at       = {0, 0};        // The pointer, in window coordinates
    SDL_Keymod mods    = SDL_KMOD_NONE; // Ctrl, Shift and Alt, as held now
    bool rightButton   = false;         // Dragged with the right button
    DropEffect allowed = DropEffect::None; // What the source allows

    // The list or tree view of this application the drag came from; null for
    // a drag from another program
    Widget* source = nullptr;

    // The files it holds: absolute paths, UTF-8. Read when first asked for (a
    // drag from another program may hold many), so ask source first where
    // that tells enough.
    const std::vector<std::string>& files() const;

    // Whether it holds files at all, without reading them
    bool hasFiles() const;

    // Another format's bytes, by name; nullopt if it holds none
    std::optional<std::string> format(std::string_view name) const;

private:
    friend class detail::DragSession;
    detail::DragPayload* payload_ = nullptr;
};

} // namespace velo
