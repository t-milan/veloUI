#pragma once

#include "velo/Widget.h"

#include <vector>

namespace velo::detail {

// Fonts lent to list views that show their rows at a zoom of their own
// (ListView::setZoom()), each resized in place as the zoom changes: a slider
// passes through a hundred sizes, too many to keep a font open for each, as
// the Application does for the scales of its windows. One given back is lent
// again; they are closed with the Application, as text drawn with one may
// still know it. Shared with the list views, which can outlive it.
class ZoomFonts {
public:
    struct Lent {
        TextStyle style = TextStyle::Body;
        TTF_Font* font  = nullptr;
        bool taken      = false;
    };

    void giveBack(TTF_Font* font) {
        for (Lent& lent : fonts) {
            if (lent.font == font) lent.taken = false;
        }
    }

    void close() {
        for (const Lent& lent : fonts) TTF_CloseFont(lent.font);
        fonts.clear();
    }

    std::vector<Lent> fonts;
};

} // namespace velo::detail
