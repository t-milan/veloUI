#pragma once

#include "velo/Image.h"

#include <SDL3/SDL.h>

#include <memory>

namespace velo {

// Procedurally drawn app icon (anti-aliased rounded square with a "V"), so a
// window has an icon without shipping image files. Caller owns the surface.
SDL_Surface* createDefaultIcon(int size, SDL_Color accent);

// A window's icon, for the taskbar, Alt+Tab and the title bar: an image, with
// an optional small image used instead at kSmallSize px and below, or on
// Windows the program's own icon resource. The window draws it at each size it
// shows at, for its scale, and again when the scale changes, so an SVG stays
// sharp and an .ico's hand-made small sizes are used as they are.
class WindowIcon {
public:
    // Sizes up to this take the small image
    static constexpr int kSmallSize = 24;

    WindowIcon() = default; // None: the window draws the built-in icon

    // Null small uses image at every size
    explicit WindowIcon(std::shared_ptr<Image> image, std::shared_ptr<Image> small = nullptr);

    // The program's icon resource with this ID (the ID in the .rc file, such
    // as 1 in "1 ICON app.ico"), drawn from the size it has that fits best:
    // the exact size, or else the next larger one scaled down. Throws
    // ImageError on Windows if the program has no such icon; elsewhere there
    // are no icon resources, and it is an empty icon.
    static WindowIcon fromResource(int id);

    bool empty() const { return !image_ && resource_ == 0; }
    const std::shared_ptr<Image>& image() const { return image_; }
    const std::shared_ptr<Image>& smallImage() const { return small_; }
    int resource() const { return resource_; }

    // The icon at size x size px, centered at its own aspect ratio; null if
    // it is empty or can't be drawn. The caller owns the surface.
    SDL_Surface* render(int size) const;

private:
    std::shared_ptr<Image> image_;
    std::shared_ptr<Image> small_;
    int resource_ = 0;
};

} // namespace velo
