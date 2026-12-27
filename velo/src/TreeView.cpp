#include "velo/TreeView.h"

#include "DragSession.h"
#include "NoInline.h"
#include "OleDragDrop.h"
#include "velo/ScrollViewer.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace velo {

namespace {

constexpr Uint8 kDisabledAlpha = 100; // Of an icon in its own colors, while disabled

// The lowercase letter or digit a key types; 0 for any other key
char typedChar(SDL_Keycode key) {
    if (key >= 128 || !std::isalnum(static_cast<int>(key))) return 0;
    return static_cast<char>(std::tolower(static_cast<int>(key)));
}

TreeViewItem& itemOf(const std::unique_ptr<Widget>& child) { return static_cast<TreeViewItem&>(*child); }

// True if widget is item or inside it
bool isInside(const Widget* widget, const Widget& item) {
    for (; widget; widget = widget->parent()) {
        if (widget == &item) return true;
    }
    return false;
}

} // namespace

// --- TreeViewItem ---

void TreeViewItem::setText(const std::string& text) {
    if (text == text_) return;
    text_ = text;
    ++textVersion_;
    invalidate();
}

void TreeViewItem::setTextColor(std::optional<SDL_Color> color) {
    const bool same = color.has_value() == color_.has_value() &&
                      (!color || (color->r == color_->r && color->g == color_->g && color->b == color_->b &&
                                  color->a == color_->a));
    if (same) return;
    color_ = color;
    invalidate(false);
}

void TreeViewItem::setIcon(std::shared_ptr<Image> icon) {
    if (icon == icon_) return;
    icon_ = std::move(icon);
    invalidate(); // An icon makes the row wider
}

void TreeViewItem::setExpanded(bool expanded) {
    if (expanded == expanded_) return;
    if (!expanded && tree_) tree_->collapsing(*this);
    expanded_ = expanded;
    if (!expanded) TreeView::hideSubtree(*this);
    if (tree_) tree_->changed();
    invalidate();
}

bool TreeViewItem::setSubtreeExpanded(bool expanded) {
    bool any = false;
    if (expanded) {
        if (!children.empty() && !expanded_) {
            expanded_ = true;
            any       = true;
        }
        for (const auto& child : children) any |= itemOf(child).setSubtreeExpanded(true);
    } else {
        for (const auto& child : children) {
            TreeViewItem& c = itemOf(child);
            c.bounds        = {0, 0, 0, 0};
            any |= c.setSubtreeExpanded(false);
        }
        if (expanded_) {
            expanded_ = false;
            any       = true;
        }
    }
    return any;
}

void TreeViewItem::expandAll() {
    if (!setSubtreeExpanded(true)) return;
    if (tree_) tree_->changed();
    invalidate();
}

void TreeViewItem::collapseAll() {
    if (tree_) tree_->collapsing(*this);
    if (!setSubtreeExpanded(false)) return;
    if (tree_) tree_->changed();
    invalidate();
}

TreeViewItem& TreeViewItem::addItem(std::string text) { return addItem(std::make_unique<TreeViewItem>(std::move(text))); }

TreeViewItem& TreeViewItem::addItem(std::unique_ptr<TreeViewItem> item) { return insertItem(itemCount(), std::move(item)); }

TreeViewItem& TreeViewItem::insertItem(int index, std::unique_ptr<TreeViewItem> item) {
    return TreeView::insertInto(*this, children, tree_, index, std::move(item));
}

std::unique_ptr<TreeViewItem> TreeViewItem::removeItem(int index) {
    return TreeView::removeFrom(*this, children, tree_, index);
}

void TreeViewItem::clearItems() {
    TreeView::clearFrom(*this, children, tree_);
}

TreeViewItem* TreeViewItem::item(int index) const {
    return index >= 0 && index < itemCount() ? &itemOf(children[index]) : nullptr;
}

int TreeViewItem::indexOf(const TreeViewItem& item) const {
    for (int i = 0; i < itemCount(); ++i) {
        if (children[i].get() == &item) return i;
    }
    return -1;
}

TreeViewItem* TreeViewItem::parentItem() const {
    Widget* p = parent();
    return p && p != tree_ ? static_cast<TreeViewItem*>(p) : nullptr;
}

int TreeViewItem::depth() const {
    int depth = 0;
    for (const TreeViewItem* item = parentItem(); item; item = item->parentItem()) ++depth;
    return depth;
}

// --- Items, shared by TreeView and TreeViewItem ---

TreeViewItem& TreeView::insertInto(Widget& owner, Items& items, TreeView* tree, int index,
                                   std::unique_ptr<TreeViewItem> item) {
    TreeViewItem& added = *item;
    index               = std::clamp(index, 0, static_cast<int>(items.size()));
    attach(added, tree);
    owner.addChild(std::move(item)); // Appends it
    std::rotate(items.begin() + index, items.end() - 1, items.end());
    if (tree) tree->changed();
    return added;
}

std::unique_ptr<TreeViewItem> TreeView::removeFrom(Widget& owner, Items& items, TreeView* tree, int index) {
    if (index < 0 || index >= static_cast<int>(items.size())) return nullptr;
    TreeViewItem& item = itemOf(items[index]);
    if (tree) tree->removing(item);
    std::unique_ptr<Widget> removed = owner.removeChild(item);
    attach(item, nullptr);
    return std::unique_ptr<TreeViewItem>(static_cast<TreeViewItem*>(removed.release()));
}

void TreeView::clearFrom(Widget& owner, Items& items, TreeView* tree) {
    if (items.empty()) return;
    if (tree) tree->clearing(owner);
    owner.clearChildren();
    if (tree) tree->changed();
}

void TreeView::attach(TreeViewItem& item, TreeView* tree) {
    item.tree_  = tree;
    item.bounds = {0, 0, 0, 0}; // Until a layout shows it
    for (const auto& child : item.children) attach(itemOf(child), tree);
}

void TreeView::hideSubtree(TreeViewItem& item) {
    for (const auto& child : item.children) clearBounds(*child);
}

TreeViewItem& TreeView::addItem(std::string text) { return addItem(std::make_unique<TreeViewItem>(std::move(text))); }

TreeViewItem& TreeView::addItem(std::unique_ptr<TreeViewItem> item) { return insertItem(itemCount(), std::move(item)); }

TreeViewItem& TreeView::insertItem(int index, std::unique_ptr<TreeViewItem> item) {
    return insertInto(*this, children, this, index, std::move(item));
}

std::unique_ptr<TreeViewItem> TreeView::removeItem(int index) { return removeFrom(*this, children, this, index); }

void TreeView::clearItems() {
    clearFrom(*this, children, this);
}

TreeViewItem* TreeView::item(int index) const {
    return index >= 0 && index < itemCount() ? &itemOf(children[index]) : nullptr;
}

int TreeView::indexOf(const TreeViewItem& item) const {
    for (int i = 0; i < itemCount(); ++i) {
        if (children[i].get() == &item) return i;
    }
    return -1;
}

void TreeView::expandAll() {
    bool any = false;
    for (const auto& child : children) any |= itemOf(child).setSubtreeExpanded(true);
    if (any) changed();
}

void TreeView::collapseAll() {
    if (selected_ && selected_->parentItem()) {
        TreeViewItem* top = selected_;
        while (TreeViewItem* p = top->parentItem()) top = p;
        collapsing(*top);
    }
    if (hot_ && hot_->parentItem()) hot_ = nullptr;
    if (closeHot_ && closeHot_->parentItem()) closeHot_ = nullptr;
    if (closePressed_ && closePressed_->parentItem()) closePressed_ = nullptr;
    if (middlePressed_ && middlePressed_->parentItem()) middlePressed_ = nullptr;
    bool any = false;
    for (const auto& child : children) any |= itemOf(child).setSubtreeExpanded(false);
    if (any) changed();
}

// --- Rows ---

void TreeView::changed() {
    rowsDirty_     = true;
    layoutPending_ = true;
    invalidate();
}

void TreeView::listRows(const Items& items, int depth, std::vector<TreeViewItem*>& rows) {
    for (const auto& child : items) {
        TreeViewItem& item = itemOf(child);
        item.row_          = static_cast<int>(rows.size());
        item.depth_        = depth;
        rows.push_back(&item);
        if (item.expanded_) listRows(item.children, depth + 1, rows);
    }
}

void TreeView::ensureRows() const {
    if (!rowsDirty_) return;
    rows_.clear();
    listRows(children, 0, rows_);
    rowsDirty_ = false;
}

int TreeView::rowCount() const {
    ensureRows();
    return static_cast<int>(rows_.size());
}

TreeViewItem* TreeView::rowItem(int row) const {
    ensureRows();
    return row >= 0 && row < static_cast<int>(rows_.size()) ? rows_[row] : nullptr;
}

bool TreeView::isShown(const TreeViewItem& item) const {
    if (item.tree_ != this) return false;
    for (const Widget* around = item.parent(); around != this; around = around->parent()) {
        if (!static_cast<const TreeViewItem*>(around)->expanded_) return false;
    }
    return true;
}

int TreeView::rowOf(const TreeViewItem& item) const {
    if (!isShown(item)) return -1;
    ensureRows();
    return item.row_;
}

int TreeView::indentOf(const TreeViewItem& item) const {
    ensureRows(); // For its depth
    return px(sizes().paddingX) + px(sizes().indent) * item.depth_;
}

SDL_Rect TreeView::rowRect(const TreeViewItem& item) const {
    const int row = rowOf(item);
    if (row < 0) return {0, 0, 0, 0};
    const int h = px(sizes().rowHeight);
    return {bounds.x, bounds.y + row * h, bounds.w, h};
}

void TreeView::setCloseButtons(bool show) {
    if (show == closeButtons_) return;
    closeButtons_ = show;
    if (!show) {
        closeHot_      = nullptr;
        closePressed_  = nullptr;
        middlePressed_ = nullptr;
    }
    invalidate();
}

SDL_Rect TreeView::chevronRect(const TreeViewItem& item) const {
    const SDL_Rect row = rowRect(item);
    if (row.h == 0 || !item.isExpandable()) return {0, 0, 0, 0};
    return {row.x + indentOf(item), row.y, px(sizes().chevronWidth), row.h};
}

SDL_Rect TreeView::closeButtonRect(const TreeViewItem& item) const {
    const SDL_Rect row = rowRect(item);
    if (row.h == 0 || !hasCloseButton(item)) return {0, 0, 0, 0};
    const Sizes& size = sizes();
    const int button  = px(size.closeButton);
    const int right   = row.x + row.w - px(size.shadeInsetX) - px(size.paddingX) / 2;
    return {right - button, row.y + (row.h - button) / 2, button, button};
}

int TreeView::rowAt(int x, int y) const {
    if (!contains(bounds, x, y)) return -1;
    ensureRows();
    const int row = (y - bounds.y) / px(sizes().rowHeight);
    return row < static_cast<int>(rows_.size()) ? row : -1;
}

TreeViewItem* TreeView::itemAt(int x, int y) const {
    const int row = rowAt(x, y);
    return row >= 0 ? rows_[row] : nullptr;
}

TreeViewItem* TreeView::closeButtonAt(int x, int y) const {
    TreeViewItem* item = itemAt(x, y);
    if (!item || !item->isEnabled() || !hasCloseButton(*item)) return nullptr;
    return contains(closeButtonRect(*item), x, y) ? item : nullptr;
}

// --- Selection and expansion ---

void TreeView::setSelectedItem(TreeViewItem* item) {
    if (item && item->tree_ != this) item = nullptr;
    if (item != selected_) {
        selected_ = item;
        invalidate(false);
    }
    if (item) bringIntoView(*item);
}

void TreeView::bringIntoView(TreeViewItem& item) {
    if (item.tree_ != this) return;
    for (TreeViewItem* around = item.parentItem(); around; around = around->parentItem()) around->setExpanded(true);
    if (layoutPending_) {
        reveal_ = &item; // Its row isn't placed yet, nor the scroll viewers' extent
        return;
    }
    scrollToRow(rowOf(item));
}

void TreeView::scrollToRow(int row) {
    if (row < 0) return;
    const int h = px(sizes().rowHeight);
    scrollIntoView(*this, {bounds.x, bounds.y + row * h, bounds.w, h});
}

void TreeView::removing(TreeViewItem& item) {
    if (isInside(selected_, item)) {
        // The next item at its level, or else the one before, or else its parent
        Widget* owner    = item.parent();
        const auto& list = owner->getChildren();
        const auto it    = std::find_if(list.begin(), list.end(), [&](const auto& c) { return c.get() == &item; });
        if (it + 1 != list.end()) {
            selected_ = &itemOf(*(it + 1));
        } else if (it != list.begin()) {
            selected_ = &itemOf(*(it - 1));
        } else {
            selected_ = owner != this ? static_cast<TreeViewItem*>(owner) : nullptr;
        }
    }
    if (isInside(hot_, item)) hot_ = nullptr;
    if (isInside(closeHot_, item)) closeHot_ = nullptr;
    if (isInside(closePressed_, item)) closePressed_ = nullptr;
    if (isInside(middlePressed_, item)) middlePressed_ = nullptr;
    if (isInside(reveal_, item)) reveal_ = nullptr;
    if (isInside(dropItem_, item)) {
        dropItem_  = nullptr;
        dropPlace_ = DropPlace::On;
    }
    if (isInside(pressed_, item)) {
        pressed_   = nullptr;
        dragArmed_ = false;
    }
    if (TreeViewItem* const* waiting = presses_.waiting(); waiting && isInside(*waiting, item)) presses_.forget();
    for (RowCache& slot : rowCaches_) {
        if (slot.item && isInside(slot.item, item)) slot.item = nullptr;
    }
    changed();
}

void TreeView::clearing(Widget& owner) {
    auto strictlyInside = [&](const Widget* w) { return w && w != &owner && isInside(w, owner); };
    if (strictlyInside(selected_)) {
        selected_ = &owner != this ? static_cast<TreeViewItem*>(&owner) : nullptr;
    }
    if (strictlyInside(hot_)) hot_ = nullptr;
    if (strictlyInside(closeHot_)) closeHot_ = nullptr;
    if (strictlyInside(closePressed_)) closePressed_ = nullptr;
    if (strictlyInside(middlePressed_)) middlePressed_ = nullptr;
    if (strictlyInside(reveal_)) reveal_ = nullptr;
    if (strictlyInside(dropItem_)) {
        dropItem_  = nullptr;
        dropPlace_ = DropPlace::On;
    }
    if (strictlyInside(pressed_)) {
        pressed_   = nullptr;
        dragArmed_ = false;
    }
    if (TreeViewItem* const* waiting = presses_.waiting(); waiting && strictlyInside(*waiting)) presses_.forget();
    for (RowCache& slot : rowCaches_) slot.item = nullptr;
}

bool TreeView::collapsing(TreeViewItem& item) {
    if (hot_ != &item && isInside(hot_, item)) hot_ = nullptr;
    if (closeHot_ != &item && isInside(closeHot_, item)) closeHot_ = nullptr;
    if (closePressed_ != &item && isInside(closePressed_, item)) closePressed_ = nullptr;
    if (middlePressed_ != &item && isInside(middlePressed_, item)) middlePressed_ = nullptr;
    if (selected_ == &item || !isInside(selected_, item)) return false;
    selected_ = &item;
    invalidate(false);
    return true;
}

void TreeView::select(TreeViewItem* item) {
    if (item == selected_) {
        if (item) bringIntoView(*item);
        return;
    }
    selected_ = item;
    invalidate(false);
    if (item) bringIntoView(*item);
    if (onSelectionChanged) onSelectionChanged();
}

void TreeView::toggle(TreeViewItem& item) {
    if (item.expanded_) {
        collapse(item);
    } else {
        expand(item);
    }
}

void TreeView::expand(TreeViewItem& item) {
    if (item.expanded_ || !item.isExpandable() || !item.isEnabled()) return;
    if (onExpanding) onExpanding(item); // May add its items
    if (item.tree_ != this || item.expanded_) return;
    if (item.unrealized_) {
        item.unrealized_ = false;
        item.invalidate(false);
    }
    if (item.children.empty()) return; // Nothing came: the chevron goes
    item.setExpanded(true);
    if (onExpandedChanged) onExpandedChanged(item);
}

void TreeView::collapse(TreeViewItem& item) {
    if (!item.expanded_ || !item.isEnabled()) return;
    const bool moved = selected_ != &item && isInside(selected_, item);
    item.setExpanded(false);
    if (onExpandedChanged) onExpandedChanged(item);
    if (moved && onSelectionChanged) onSelectionChanged();
}

void TreeView::expandSubtree(TreeViewItem& item) {
    expand(item);
    if (!item.expanded_) return;
    for (int i = 0; i < item.itemCount(); ++i) expandSubtree(*item.item(i)); // Callbacks may add items
}

// --- Keys ---

int TreeView::caretRow() const {
    ensureRows();
    if (rows_.empty()) return -1;
    const int row = selected_ ? rowOf(*selected_) : -1;
    return row >= 0 ? row : 0;
}

int TreeView::pageRows() const {
    // The part of the tree view in view, inside the clips of the widgets around it
    SDL_Rect visible = bounds;
    for (const Widget* around = parent(); around; around = around->parent()) {
        const SDL_Rect clip = around->childClip();
        if (!SDL_GetRectIntersection(&visible, &clip, &visible)) return 1;
    }
    return std::max(visible.h / px(sizes().rowHeight) - 1, 1);
}

int TreeView::nextUsableRow(int from, int step) const {
    for (int row = from + step; row >= 0 && row < static_cast<int>(rows_.size()); row += step) {
        if (usable(row)) return row;
    }
    return -1;
}

int TreeView::usableRowNear(int row, int step) const {
    if (row >= 0 && row < static_cast<int>(rows_.size()) && usable(row)) return row;
    const int found = nextUsableRow(row, step);
    return found >= 0 ? found : nextUsableRow(row, -step);
}

int TreeView::rowStartingWith(char c, int after) const {
    const int count = static_cast<int>(rows_.size());
    for (int i = 1; i <= count; ++i) {
        const int row           = ((after + i) % count + count) % count;
        const std::string& text = rows_[row]->text_;
        if (usable(row) && !text.empty() && std::tolower(static_cast<unsigned char>(text[0])) == c) return row;
    }
    return -1;
}

bool TreeView::handleKey(const SDL_KeyboardEvent& key) {
    if (!key.down || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) return false;
    ensureRows();
    const int count = static_cast<int>(rows_.size());
    if (count == 0) return false;

    const int caret        = caretRow();
    TreeViewItem* current  = selected_ && rowOf(*selected_) >= 0 ? selected_ : nullptr;
    auto go                = [this](int row) {
        if (row >= 0) select(rows_[row]);
        return true; // Also at either end: the scroll viewers around don't scroll instead
    };
    switch (key.key) {
    case SDLK_UP:       return go(current ? nextUsableRow(caret, -1) : usableRowNear(0, 1));
    case SDLK_DOWN:     return go(current ? nextUsableRow(caret, 1) : usableRowNear(0, 1));
    case SDLK_HOME:     return go(usableRowNear(0, 1));
    case SDLK_END:      return go(usableRowNear(count - 1, -1));
    case SDLK_PAGEUP:   return go(usableRowNear(std::max(caret - pageRows(), 0), -1));
    case SDLK_PAGEDOWN: return go(usableRowNear(std::min(caret + pageRows(), count - 1), 1));
    case SDLK_RIGHT:
        if (!current) return go(usableRowNear(0, 1));
        if (!current->expanded_) {
            expand(*current);
        } else if (current->itemCount() > 0 && usable(caret + 1)) {
            select(rows_[caret + 1]);
        }
        return true;
    case SDLK_LEFT:
        if (!current) return go(usableRowNear(0, 1));
        if (current->expanded_) {
            collapse(*current);
        } else if (TreeViewItem* up = current->parentItem()) {
            select(up);
        }
        return true;
    case SDLK_EQUALS: // Shift+= types + on US keyboards
        if (!(key.mod & SDL_KMOD_SHIFT)) return false;
        [[fallthrough]];
    case SDLK_KP_PLUS:
    case SDLK_PLUS:
        if (current) expand(*current);
        return current != nullptr;
    case SDLK_KP_MINUS:
    case SDLK_MINUS:
        if (current) collapse(*current);
        return current != nullptr;
    case SDLK_KP_MULTIPLY:
    case SDLK_ASTERISK:
        if (current) expandSubtree(*current);
        return current != nullptr;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (!current || !onItemInvoked) return false; // Left for the default button
        if (!key.repeat) onItemInvoked(*current);
        return true;
    default:
        if (const char c = typedChar(key.key)) {
            const int row = rowStartingWith(c, caret - (current ? 0 : 1));
            if (row >= 0) select(rows_[row]);
            return row >= 0;
        }
        return false;
    }
}

// --- Mouse ---

bool TreeView::updateHot() {
    TreeViewItem* hot = itemAt(pointer_.x, pointer_.y);
    if (hot && !hot->isEnabled()) hot = nullptr;
    TreeViewItem* closeHot = hot && hasCloseButton(*hot) && contains(closeButtonRect(*hot), pointer_.x, pointer_.y)
                                 ? hot
                                 : nullptr;
    if (hot == hot_ && closeHot == closeHot_) return false;
    hot_      = hot;
    closeHot_ = closeHot;
    return true;
}

bool TreeView::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        if (dragArmed_) {
            const SDL_Point distance = detail::dragDistance();
            if ((std::abs(x - dragFrom_.x) > distance.x || std::abs(y - dragFrom_.y) > distance.y) && startDrag()) {
                return true; // The drag has the pointer from here on
            }
        }
        pointer_ = {x, y};
        return updateHot();
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        return pressed(e.button);
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        if (e.button.button == SDL_BUTTON_LEFT && closePressed_) {
            TreeViewItem* closing = std::exchange(closePressed_, nullptr);
            const bool over       = closeButtonAt(x, y) == closing;
            pointer_              = {x, y};
            updateHot();
            invalidate(false);
            if (over && onItemCloseRequested) onItemCloseRequested(*closing);
            updateHot();
            return true;
        }
        if (e.button.button == SDL_BUTTON_MIDDLE && middlePressed_) {
            TreeViewItem* closing = std::exchange(middlePressed_, nullptr);
            const bool over       = itemAt(x, y) == closing && closing->isEnabled() && hasCloseButton(*closing);
            pointer_              = {x, y};
            if (over && onItemCloseRequested) onItemCloseRequested(*closing);
            updateHot();
            return true;
        }
        if (!pressed_ || e.button.button != (dragRight_ ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT)) return false;
        // The press that waited for a drag: a click after all
        TreeViewItem* item = std::exchange(pressed_, nullptr);
        dragArmed_         = false;
        if (dragRight_ || itemAt(x, y) != item || !item->isEnabled()) return false;
        select(item);
        if (onItemClicked && selected_ == item) onItemClicked(*item);
        return true;
    }
    default:
        return false;
    }
}

VELO_NOINLINE bool TreeView::pressed(const SDL_MouseButtonEvent& button) {
    const bool left   = button.button == SDL_BUTTON_LEFT;
    const bool middle = button.button == SDL_BUTTON_MIDDLE;
    // Only a left press on an item pairs with the next one into a
    // double-click; any other press breaks the run
    if (!left) presses_.forget();
    if (!left && !middle && !(button.button == SDL_BUTTON_RIGHT && onDragStarting)) return false;
    pressed_       = nullptr;
    dragArmed_     = false;
    closePressed_  = nullptr;
    middlePressed_ = nullptr;
    const int x = toPixel(button.x), y = toPixel(button.y);
    TreeViewItem* item = itemAt(x, y);
    if (!item || !item->isEnabled()) {
        presses_.forget();
        return false;
    }
    if (contains(chevronRect(*item), x, y)) {
        presses_.forget();
        if (left) toggle(*item); // Without selecting it
        return left;
    }
    if (left && hasCloseButton(*item) && contains(closeButtonRect(*item), x, y)) {
        presses_.forget();
        closePressed_ = item;
        pointer_      = {x, y};
        updateHot();
        invalidate(false);
        return true;
    }
    if (middle) {
        if (hasCloseButton(*item)) {
            middlePressed_ = item;
            return true;
        }
        return false;
    }
    const bool again = left && presses_.press(button.clicks, item); // The second press of a double-click
    if (onDragStarting && (!left || !again)) {
        // It may become a drag, which doesn't select: a left press selects
        // on release instead. A right press only ever drags (the context
        // menu is the window's).
        pressed_   = item;
        dragArmed_ = true;
        dragRight_ = !left;
        dragFrom_  = {x, y};
        return false;
    }
    if (!left) return false;
    select(item);
    if (onItemClicked && selected_ == item) onItemClicked(*item);
    if (again && selected_ == item) { // Unless a callback selected another item (or removed it)
        toggle(*item);
        if (onItemInvoked) onItemInvoked(*item);
    }
    return true;
}

// The pointer moved further than the system's drag distance from where a
// press on a row went down
VELO_NOINLINE bool TreeView::startDrag() {
    dragArmed_         = false;
    TreeViewItem* item = pressed_;
    if (!item || !onDragStarting || !window()) return false;
    const bool right = dragRight_;
    std::optional<DragData> data = onDragStarting(*item, right);
    if (!data) return false;                          // Refused: the press goes on as a press
    if (pressed_ != item || !window()) return false;  // The callback removed it

    detail::DragImageSpec image; // What follows the pointer: the item as it is drawn
    image.icon = item->icon_.get();
    image.text = item->text_;
    image.font = font_;
    if (!detail::DragSession::begin(*this, std::move(*data), right, dragFrom_, image)) return false;
    pressed_ = nullptr; // The release belongs to the drag: nothing is selected
    return true;
}

// --- The drop target ---

void TreeView::setDropItem(TreeViewItem* item, DropPlace place) {
    if (item && item->tree_ != this) item = nullptr;
    if (!item) place = DropPlace::On;
    if (item == dropItem_ && place == dropPlace_) return;
    dropItem_  = item;
    dropPlace_ = place;
    invalidate(false);
}

velo::DropFeedback TreeView::dragOver(const DragOver& drag) {
    DropFeedback feedback;
    if (onDragOver) feedback = onDragOver(drag);
    // Between items, nothing expands, whatever the effect; a refused drop shows no target
    dropBetween_ = feedback.item && feedback.place != DropPlace::On;
    const bool refused = detail::single(feedback.effect, drag.allowed) == DropEffect::None;
    setDropItem(refused ? nullptr : feedback.item, feedback.place);
    return feedback; // Without the item
}

void TreeView::dragLeave() {
    setDropItem(nullptr);
    dropBetween_ = false;
    if (onDragLeave) onDragLeave();
}

DropResult TreeView::drop(const DragOver& drag, DropEffect effect) {
    DropResult result;
    if (onDrop) result = onDrop(drag, effect);
    setDropItem(nullptr);
    dropBetween_ = false;
    return result;
}

SDL_Rect TreeView::dropLineRect() const {
    if (!dropItem_ || dropPlace_ == DropPlace::On) return {0, 0, 0, 0};
    const int row = rowOf(*dropItem_);
    if (row < 0) return {0, 0, 0, 0};
    const Sizes& size   = sizes();
    const int rowHeight = px(size.rowHeight);
    // Centred on the gap between the two rows, so that it belongs to neither;
    // a gap at an edge of the tree view is pushed in, so that its clip leaves
    // the line whole, with its mark
    const int thickness = px(kDropLineThickness);
    const int mark      = std::max(px(kDropMarkSize), thickness);
    const int gap       = bounds.y + (row + (dropPlace_ == DropPlace::After ? 1 : 0)) * rowHeight;
    const int middle    = std::max(std::min(gap, bounds.y + bounds.h - (mark - mark / 2)), bounds.y + mark / 2);
    // From the start of its icon to the row's right edge, where its shading ends
    const int left  = bounds.x + indentOf(*dropItem_) + px(size.chevronWidth);
    const int right = bounds.x + bounds.w - px(size.shadeInsetX);
    return {left, middle - thickness / 2, std::max(right - left, 0), thickness};
}

Uint64 TreeView::dragHoldPart(int x, int y) {
    if (dropBetween_) return 0; // Over a gap, to reorder: no folder opens
    const TreeViewItem* item = itemAt(x, y);
    if (!item || !item->isEnabled() || !item->isExpandable() || item->expanded_) return 0;
    return static_cast<Uint64>(reinterpret_cast<uintptr_t>(item));
}

void TreeView::dragHeld(Uint64 part) {
    ensureRows();
    for (TreeViewItem* item : rows_) { // If it is still there
        if (static_cast<Uint64>(reinterpret_cast<uintptr_t>(item)) != part) continue;
        expand(*item);
        return;
    }
}

void TreeView::dragFinished(const DropResult& result) {
    if (onDragFinished) onDragFinished(result);
}

// --- Layout and drawing ---

TextStyle TreeView::textStyle(const TreeViewItem& item) const {
    if (compact_) return item.bold_ ? TextStyle::CaptionStrong : TextStyle::Caption;
    return item.bold_ ? TextStyle::BodyStrong : TextStyle::Body;
}

SDL_Point TreeView::measureContent(const LayoutContext& ctx, SDL_Point) {
    ensureRows();
    const Sizes& size = sizes();
    int widest        = 0;
    for (TreeViewItem* item : rows_) {
        TTF_Font* font   = ctx.fontFor(textStyle(*item), item->italic_);
        item->textWidth_ = item->measured_.measure(ctx, item->text_, font).x;
        int width        = indentOf(*item) + px(size.chevronWidth) + item->textWidth_ + px(size.paddingX);
        if (item->icon_) width += px(kIconSize) + px(size.iconGap);
        if (hasCloseButton(*item)) width += px(size.closeButton) + px(size.iconGap);
        widest = std::max(widest, width);
    }
    return {widest, static_cast<int>(rows_.size()) * px(size.rowHeight)};
}

int TreeView::placeSubtree(TreeViewItem& item, int rowHeight) {
    int last = item.row_;
    if (item.expanded_) {
        for (const auto& child : item.children) last = placeSubtree(itemOf(child), rowHeight);
    }
    item.bounds = {bounds.x, bounds.y + item.row_ * rowHeight, bounds.w, (last - item.row_ + 1) * rowHeight};
    return last;
}

void TreeView::layout(const SDL_Rect& rect) {
    bounds         = rect;
    layoutPending_ = false;
    ensureRows();
    const int rowHeight = px(sizes().rowHeight);
    for (const auto& child : children) placeSubtree(itemOf(child), rowHeight);
    updateHot(); // The rows may have moved under the pointer

    // Once it has a place on screen (not on a hidden tab page)
    if (reveal_ && bounds.w > 0 && bounds.h > 0) {
        TreeViewItem* item = std::exchange(reveal_, nullptr);
        scrollToRow(rowOf(*item)); // Lays it out again if a scroll viewer moves it
    }
}

void TreeView::offsetBounds(int dx, int dy) {
    if (bounds.w > 0 || bounds.h > 0) {
        bounds.x += dx;
        bounds.y += dy;
    }
    ensureRows();
    for (TreeViewItem* item : rows_) {
        if (item->bounds.w > 0 || item->bounds.h > 0) {
            item->bounds.x += dx;
            item->bounds.y += dy;
        }
    }
    updateHot();
}

Widget* TreeView::contextTargetAt(int x, int y) {
    // Over a row, the window finds its item itself; this is for the keyboard,
    // which asks at the selected row
    if (selected_ && contains(rowRect(*selected_), x, y)) return selected_;
    return this;
}

SDL_Rect TreeView::contextAnchor() const {
    const SDL_Rect row = selected_ ? rowRect(*selected_) : SDL_Rect{0, 0, 0, 0};
    return row.h > 0 ? row : bounds;
}

SDL_Rect TreeView::focusRect() const {
    const TreeViewItem* caret = rowItem(caretRow());
    return caret ? rowRect(*caret) : bounds;
}

void TreeView::render(RenderContext& ctx) {
    ensureRows();
    if (rows_.empty()) return;
    SDL_Renderer* renderer = ctx.renderer;
    const Theme& theme     = ctx.theme;
    ClipScope scope(renderer, bounds);
    if (scope.empty()) return;

    // Only the rows in view
    SDL_Rect visible;
    SDL_GetRenderClipRect(renderer, &visible);
    const Sizes& size   = sizes();
    const int rowHeight = px(size.rowHeight);
    const int count     = static_cast<int>(rows_.size());
    const int first     = std::max((visible.y - bounds.y) / rowHeight, 0);
    const int last      = std::min((visible.y + visible.h - 1 - bounds.y) / rowHeight, count - 1);

    // Pre-resolve the 4 font variants (regular/bold x upright/italic) once per frame
    TTF_Font* regularFont = ctx.fontFor(compact_ ? TextStyle::Caption : TextStyle::Body);
    TTF_Font* boldFont    = nullptr;
    TTF_Font* italicFont  = nullptr;
    TTF_Font* boldItFont  = nullptr;
    auto fontForItem      = [&](const TreeViewItem& item) -> TTF_Font* {
        if (!item.bold_ && !item.italic_) return regularFont;
        if (item.bold_ && !item.italic_) {
            if (!boldFont) boldFont = ctx.fontFor(compact_ ? TextStyle::CaptionStrong : TextStyle::BodyStrong);
            return boldFont;
        }
        if (!item.bold_) {
            if (!italicFont) italicFont = ctx.fontFor(compact_ ? TextStyle::Caption : TextStyle::Body, true);
            return italicFont;
        }
        if (!boldItFont) boldItFont = ctx.fontFor(compact_ ? TextStyle::CaptionStrong : TextStyle::BodyStrong, true);
        return boldItFont;
    };
    // Double highlight pre-composited for selected + hovered rows (avoids 2x rounded-rect draw)
    SDL_Color doubleHighlight = theme.menuHighlight;
    doubleHighlight.a = static_cast<Uint8>(255 - (255 - theme.menuHighlight.a) * (255 - theme.menuHighlight.a) / 255);

    // Maintain a bounded visible-slot text cache pool (prevents unbounded texture retention)
    const size_t visibleNeed = static_cast<size_t>(last - first + 1);
    if (rowCaches_.size() < visibleNeed || rowCaches_.size() > std::max<size_t>(visibleNeed * 4, 64)) {
        rowCaches_.clear();
        rowCaches_.resize(std::max<size_t>(visibleNeed * 2, 16));
    }

    font_                  = regularFont;
    const bool treeEnabled = isEnabled();
    const int caret        = isFocused() && ctx.focusVisible ? caretRow() : -1;
    const int radius = px(theme.cornerRadius), chevronSize = px(size.chevronSize), iconSize = px(kIconSize);
    const int insetX = px(size.shadeInsetX), insetY = px(size.shadeInsetY), barHeight = px(size.barHeight);
    const int chevronWidth = px(size.chevronWidth), paddingX = px(size.paddingX);
    for (int row = first; row <= last; ++row) {
        TreeViewItem& item = *rows_[row];
        const bool enabled = treeEnabled && item.isEnabled();
        const int top = bounds.y + row * rowHeight, cy = top + rowHeight / 2;
        const SDL_Rect face = {bounds.x + insetX, top + insetY, bounds.w - 2 * insetX, rowHeight - 2 * insetY};

        // As in the combo box list: the selected item is shaded and marked
        // with an accent bar, the hovered one shaded on top
        const bool selected = &item == selected_;
        const bool hot      = &item == hot_ && enabled;
        if (selected && hot) {
            fillRoundedRect(renderer, face, radius, doubleHighlight);
        } else if (selected || hot) {
            fillRoundedRect(renderer, face, radius, theme.menuHighlight);
        }
        if (selected) {
            fillRoundedRect(renderer, {face.x, cy - barHeight / 2, px(3), barHeight}, px(1),
                            !treeEnabled ? theme.accentDisabled : ctx.windowActive ? theme.accentNormal : theme.accentInactive);
        }
        if (row == caret) strokeRoundedRect(renderer, face, radius, theme.focusRing, px(1));
        if (&item == dropItem_ && dropPlace_ == DropPlace::On) {
            // Where a drag would drop: shaded and outlined in the accent color, selected or not
            fillRoundedRect(renderer, face, radius, theme.toolChecked);
            strokeRoundedRect(renderer, face, radius, theme.accentNormal, px(1));
        }

        int x = bounds.x + indentOf(item);
        if (item.isExpandable()) {
            const int cx = x + chevronWidth / 2;
            drawGlyph(renderer, item.expanded_ ? Glyph::ChevronDown : Glyph::ChevronRight,
                      {cx - chevronSize / 2, cy - chevronSize / 2, chevronSize, chevronSize},
                      enabled ? theme.textSecondary : theme.textDisabled);
        }
        x += chevronWidth;
        if (item.icon_) {
            const SDL_Rect dst = {x, cy - iconSize / 2, iconSize, iconSize};
            if (monochrome_) {
                item.icon_->drawMask(renderer, dst, enabled ? theme.textPrimary : theme.textDisabled);
            } else {
                item.icon_->draw(renderer, dst, enabled ? 255 : kDisabledAlpha);
            }
            x += iconSize + px(size.iconGap);
        }
        // Cut short with an ellipsis where it would reach into the padding or close button
        const SDL_Rect closeBtn = closeButtonRect(item);
        TTF_Font* font          = fontForItem(item);
        const int room          = (closeBtn.w > 0 ? closeBtn.x - px(size.iconGap) : bounds.x + bounds.w - paddingX) - x;
        const SDL_Color ink     = !enabled ? theme.textDisabled : item.color_ ? *item.color_ : theme.textPrimary;
        if (room > 0) {
            RowCache& slot = rowCaches_[static_cast<size_t>(row) % rowCaches_.size()];
            std::string_view shown;
            if (item.textWidth_ <= room) {
                shown = item.text_;
            } else {
                if (slot.item != &item || slot.textVersion != item.textVersion_ || slot.font != font || slot.room != room) {
                    slot.fitted      = ellipsize(font, item.text_, room);
                    slot.item        = &item;
                    slot.textVersion = item.textVersion_;
                    slot.font        = font;
                    slot.room        = room;
                }
                shown = slot.fitted;
            }
            slot.text.prepare(ctx, shown, ink, font);
            if (slot.text.ready()) {
                slot.text.draw(ctx, x, cy - slot.text.height / 2);
            }
        }
        if (closeBtn.w > 0) {
            if (enabled && &item == closeHot_) {
                fillRoundedRect(renderer, closeBtn, radius, theme.menuHighlight);
                if (&item == closePressed_) fillRoundedRect(renderer, closeBtn, radius, theme.menuHighlight);
            }
            const int glyph          = px(kCloseGlyph);
            const SDL_Color crossInk = !enabled             ? theme.textDisabled
                                       : &item == closeHot_ ? theme.textPrimary
                                                            : theme.textSecondary;
            drawGlyph(renderer, Glyph::Cross,
                      {closeBtn.x + (closeBtn.w - glyph) / 2, closeBtn.y + (closeBtn.h - glyph) / 2, glyph, glyph},
                      crossInk);
        }
    }

    // Where a drag would drop between two rows: the line, over both rows as
    // the gap is half in each, and a ring just before it that marks its start
    // as Windows does, clear of the item's icon
    if (const SDL_Rect line = dropLineRect(); line.h > 0) {
        const int mark   = std::max(px(kDropMarkSize), line.h);
        const int middle = line.y + line.h / 2;
        fillRoundedRect(renderer, line, 0, theme.accentNormal);
        strokeRoundedRect(renderer, {line.x - mark, middle - mark / 2, mark, mark}, mark / 2, theme.accentNormal, line.h);
    }
}

} // namespace velo
