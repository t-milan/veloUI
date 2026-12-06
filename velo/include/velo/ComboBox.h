#pragma once

#include "velo/Widget.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace velo {

// ============================================================================
// COMBO BOX (Drop-Down List)
// ============================================================================
// Picks one of a list of items, like a native drop-down list (the text can't
// be edited). Shows the selected item, or the placeholder while nothing is
// selected. The list opens in a popup below the box, or above it when there
// is no room below, and shows up to kMaxVisibleItems items at a time,
// scrolling to keep the highlighted one in view.
//  - Mouse: press the box to open the list and again to close it. An item is
//    picked on release over it, so press-drag-release works. A press anywhere
//    else closes the list and does nothing more. The wheel scrolls the list.
//  - Keys while closed: Up/Down, Home/End and PgUp/PgDn select another item
//    without opening the list; a letter or digit selects the next item that
//    starts with it. Space, F4 and Alt+Down/Up open the list.
//  - Keys while open: the same keys move the highlight. Enter, Space, F4 and
//    Alt+Down/Up pick the highlighted item, Tab picks it and moves on, Esc
//    closes without picking. Other plain keys go nowhere while the list is
//    open; keys with Ctrl or Alt close it and go on to the window, so menu
//    access keys and shortcuts keep working.
class ComboBox : public Widget {
public:
    static constexpr int kMinHeight       = 32;
    static constexpr int kItemHeight      = 32;
    static constexpr int kMaxVisibleItems = 10;
    static constexpr int kPaddingX        = 12; // Before the text, in the box and in the list
    static constexpr int kArrowWidth      = 32; // Right end of the box, holding the arrow
    static constexpr int kListGap         = 2;  // Between the box and the list
    static constexpr int kListPadding     = 4;  // Above the first and below the last item

    // Shown dimmed while nothing is selected; the box is wide enough for it
    const std::string& placeholder() const { return placeholder_; }
    void setPlaceholder(const std::string& placeholder) { setField(placeholder_, placeholder); }

    std::function<void()> onSelectionChanged; // After the user picked another item (not after setSelectedIndex)

    ComboBox() = default;

    void addItem(std::string text);
    void setItems(std::vector<std::string> items); // Selects nothing
    void clearItems() { setItems({}); }
    const std::vector<std::string>& items() const { return items_; }

    int selectedIndex() const { return selected_; } // -1 while nothing is selected
    void setSelectedIndex(int index);                // -1, or any index out of range, selects nothing
    std::string selectedText() const;                // Empty while nothing is selected

    // The window only shows the list of its focused widget: focus the box first
    void open(); // Does nothing without items
    void close(); // Without picking anything
    bool isOpen() const { return open_; }
    int highlightedIndex() const { return highlight_; } // In the open list; -1 if none
    int firstVisibleIndex() const { return top_; }      // The open list's scroll position
    int visibleItemCount() const { return rows_; }      // Items the open list has room for

    // The item's rect in the open list, in window coordinates; empty if it is scrolled out of view
    SDL_Rect itemRect(int index) const;

    bool acceptsFocus() const override { return true; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void layout(const SDL_Rect& rect) override;
    void offsetBounds(int dx, int dy) override;
    void render(RenderContext& ctx) override;

    const SDL_Rect* popup() const override { return open_ ? &list_ : nullptr; }
    void setPopupArea(const SDL_Rect& area) override;
    void renderPopup(RenderContext& ctx, SDL_Point origin) override;
    void closePopup() override { close(); }

protected:
    // Wide enough for the widest item (or the placeholder) and the arrow
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    void focusChanged(bool focused) override;

private:
    static constexpr int kPaddingY   = 6;
    static constexpr int kWheelItems = 3; // Scrolled per wheel notch

    void place();               // Positions the open list for the bounds and the popup area
    void pick(int index);       // By the user: selects and calls onSelectionChanged if that changed anything
    void commit();              // Picks the highlighted item and closes
    void highlight(int index);  // Clamped, scrolling it into view
    void scrollTo(int top);     // Clamped
    int itemAt(int x, int y) const;
    int nextStartingWith(char c, int after) const; // Wrapping; -1 if no item starts with c

    std::vector<std::string> items_;
    std::vector<TextMeasureCache> measured_;
    std::vector<std::unique_ptr<CachedText>> itemCache_; // List texts, made when first drawn
    std::string placeholder_;
    TextMeasureCache measuredPlaceholder_;
    CachedText textCache_;
    int widest_ = 0; // Widest item text, from the last measure pass

    int selected_  = -1;
    int highlight_ = -1;
    int top_       = 0;
    int rows_      = 0;
    bool open_     = false;
    bool hovered_  = false;
    SDL_Rect list_ = {0, 0, 0, 0}; // The open list, in window coordinates
    SDL_Rect area_ = {0, 0, 0, 0}; // Where it may go; unbounded until set
    bool hasArea_  = false;
};

} // namespace velo
