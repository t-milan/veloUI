#pragma once

#include "velo/Widgets.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace velo {

class ContextMenu;
class Image;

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
//
// A button with a dropdown menu (setDropdownMenu(), or a <DropdownMenu> in
// markup) shows a chevron after its icon and opens the menu below itself
// instead of clicking: on a press, so press-drag-release over an item picks
// it, and with Space, Enter, Alt+Down or F4 while focused, the menu then
// highlighting its first item. It looks pressed while the menu is open, and
// pressing it again closes the menu. onClick doesn't run, and it isn't
// checked. The menu is a ContextMenu, opened with
// Window::showDropdownMenu(): onOpening(button) runs first. It isn't the
// button's context menu: a right-click shows the button's own context menu,
// or that of the widgets around it, and its items' shortcuts do nothing.
class IconButton : public ButtonBase {
public:
    static constexpr int kIconSize    = 16; // Default
    static constexpr int kPadding     = 4;  // Around the icon
    static constexpr int kChevronGap  = 2;  // Between the icon and a dropdown menu's chevron
    static constexpr int kChevronSize = 8;  // The chevron's width, then kPadding

    // After a click, Space or Enter, once a checkable button has been toggled
    // (not after setChecked()). Not called for a click on a group's checked
    // button, nor for a button with a dropdown menu.
    std::function<void()> onClick;

    bool checkable = false; // Implied by a group
    std::string group;      // Empty: no group

    explicit IconButton(std::shared_ptr<Image> icon = nullptr);
    ~IconButton() override;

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

    // Opened below the button instead of clicking it (see above); null for
    // none. Replaces (and destroys) the menu it had, closing it if open.
    void setDropdownMenu(std::unique_ptr<ContextMenu> menu);
    ContextMenu* dropdownMenu() const override { return dropdown_.get(); }
    bool isDropdownOpen() const; // Its dropdown menu is open

    // Toggles or checks it if it is checkable, then calls onClick, as a click
    // does; with a dropdown menu, opens it instead
    void click() override;

    bool inTabOrder() const override;
    TabGroup tabGroup() const override;
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    void openDropdown();

    std::unique_ptr<ContextMenu> dropdown_;
    std::shared_ptr<Image> icon_;
    int iconSize_    = kIconSize;
    bool monochrome_ = false;
    bool checked_    = false;
};

} // namespace velo
