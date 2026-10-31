#pragma once

#include "velo/Image.h"
#include "velo/Widgets.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace velo {

// ============================================================================
// ICON BUTTONS
// ============================================================================

// --- IconButton: a small flat button showing an image, as on a toolbar ---
// It has no background until the pointer is over it, and is the icon's size
// (16 px by default) plus kPadding on every side. Clicked like a Button: with
// the mouse, or while focused with Space or Enter. Give it a tooltip to say
// what it does. Aligned to the left and centered vertically by default, so a
// horizontal panel doesn't stretch it to the height of its tallest child.
//
// A monochrome icon is drawn as a mask in the theme's text color, so a
// single-color icon follows the theme; otherwise it keeps its own colors and
// is faded while the button is disabled.
//
// A checkable button stays checked (drawn with an accent fill and border)
// after a click, until the next click, like a toolbar's Bold button. Icon
// buttons with the same group are checkable and exclusive, like radio
// buttons: checking one unchecks the others of the group wherever they are in
// the window, and clicking the checked one does nothing. A group is a single
// tab stop, its checked button (or its first, while none is checked), and the
// arrow keys move to the previous or next button of the group and check it.
class IconButton : public ButtonBase {
public:
    static constexpr int kIconSize = 16; // Default
    static constexpr int kPadding  = 4;  // Around the icon

    // After a click, Space or Enter, once a checkable button has been toggled
    // (not after setChecked()). Not called for a click on a group's checked button.
    std::function<void()> onClick;

    bool checkable = false; // Implied by a group
    std::string group;      // Empty: no group

    explicit IconButton(std::shared_ptr<Image> icon = nullptr);

    const std::shared_ptr<Image>& icon() const { return icon_; }
    void setIcon(std::shared_ptr<Image> icon);

    // The icon's longer side, in logical pixels
    int iconSize() const { return iconSize_; }
    void setIconSize(int size) { setField(iconSize_, size); }

    bool isMonochrome() const { return monochrome_; }
    void setMonochrome(bool monochrome) { setField(monochrome_, monochrome, false); }

    bool isCheckable() const { return checkable || !group.empty(); }
    bool isChecked() const { return checked_; }
    void setChecked(bool checked); // Checking it unchecks the others in its group

    // The buttons of its group in markup order, including this one; just this
    // one without a group
    std::vector<IconButton*> groupMembers() const;

    // Toggles or checks it if it is checkable, then calls onClick, as a click does
    void click() override;

    bool inTabOrder() const override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    std::shared_ptr<Image> icon_;
    int iconSize_    = kIconSize;
    bool monochrome_ = false;
    bool checked_    = false;
};

} // namespace velo
