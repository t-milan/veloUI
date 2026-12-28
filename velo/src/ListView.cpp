#include "velo/ListView.h"
#include "velo/Application.h"

#include "DragSession.h"
#include "NoInline.h"
#include "OleDragDrop.h"
#include "Slide.h"
#include "ZoomFonts.h"
#include "velo/Menu.h"
#include "velo/Window.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace velo {

namespace {

constexpr Uint8 kDimmedAlpha  = 100; // Of the icon of a dimmed row, or in a disabled list view
constexpr int kDividerGrip    = 4;   // Either side of a column's border, where a press resizes it
constexpr int kDividerInset   = 6;   // Above and below the line between two headers
constexpr int kArrowGap       = 6;   // Between a header's text and its sort arrow
constexpr int kEditSlack      = 8;   // Room in the edit box after its text, for what is typed next
constexpr int kEditMinWidth   = 32;  // Of the edit box, where its cell leaves it less
constexpr int kTextGrip       = 4;   // Either side of a cell's text, where a click is still on it
constexpr Uint64 kFocusingNs  = 250000000; // A press this soon after the focus came is what brought it
constexpr float kFarAway      = -1.0e9f; // Where the edit box is told the pointer is while it isn't over it
constexpr Uint8 kRectAlpha    = 70;  // The most a selection rectangle's fill covers the rows under it
constexpr int kGone           = -100000000; // A pointer further left or up than this is nowhere (Widget::letGo())
constexpr char kEllipsis[]    = "\xE2\x80\xA6"; // U+2026
constexpr size_t kEllipsisLen = sizeof kEllipsis - 1;

bool isContinuationByte(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

char lowerAscii(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// The length in bytes of the UTF-8 character text starts with
size_t charLength(std::string_view text) {
    size_t n = 1;
    while (n < text.size() && isContinuationByte(text[n])) ++n;
    return n;
}

// Whether text is one character over and over, twice or more
bool oneCharOver(std::string_view text) {
    const size_t n = charLength(text);
    if (text.size() <= n || text.size() % n != 0) return false;
    for (size_t at = n; at < text.size(); at += n) {
        if (text.compare(at, n, text, 0, n) != 0) return false;
    }
    return true;
}

bool isKeypadDigit(SDL_Keycode key) { return (key >= SDLK_KP_1 && key <= SDLK_KP_0) || key == SDLK_KP_PERIOD; }

// Keys whose text type-ahead takes, when it comes as text input: the list
// view takes the key, so that menu shortcuts and onKeyDown don't see it, as
// a text box does. Space is the caller's: it also selects.
bool typesText(const SDL_KeyboardEvent& key) {
    switch (key.key) {
    case SDLK_KP_DIVIDE:
    case SDLK_KP_MULTIPLY:
    case SDLK_KP_MINUS:
    case SDLK_KP_PLUS:
        return true;
    default:
        break;
    }
    if (isKeypadDigit(key.key)) return (key.mod & SDL_KMOD_NUM) != 0;
    if (key.key & (SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK)) return false;
    return key.key > SDLK_SPACE && key.key != SDLK_DELETE;
}

// Whether the text a key press brings is typed: not with Ctrl (shortcuts),
// Alt alone (menu access keys) or the Windows key, nor from the keypad's
// digits with Num Lock off. AltGr, which Windows reports as Ctrl+Alt, types,
// and so do Alt and the keypad's digits (an Alt code).
bool keyTypes(const SDL_KeyboardEvent& key) {
    if (key.mod & SDL_KMOD_GUI) return false;
    const bool digit = isKeypadDigit(key.key);
    if (digit && !(key.mod & SDL_KMOD_NUM)) return false;
    const bool ctrl = (key.mod & SDL_KMOD_CTRL) != 0, alt = (key.mod & SDL_KMOD_ALT) != 0;
    return ctrl == alt || (alt && digit);
}

// Whether text starts with prefix, which is lowercase, whatever text's ASCII case
bool startsWith(std::string_view text, std::string_view prefix) {
    if (text.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (lowerAscii(text[i]) != prefix[i]) return false;
    }
    return true;
}

void setColor(SDL_Renderer* renderer, SDL_Color c) { SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a); }

SDL_Event pointerFarAway() {
    SDL_Event e{};
    e.type     = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = e.motion.y = kFarAway;
    return e;
}

// Scrolling while a rectangle's pointer is held past an edge of the rows:
// from the slowest speed at the edge to the fastest this far past it and
// beyond, in logical pixels a second and logical pixels; the speeds of a
// drag held near an edge (DragSession)
constexpr float kRectScrollSlowest = 120.0f;
constexpr float kRectScrollFastest = 1800.0f;
constexpr int kRectScrollReach     = 64;

// The rows of a that aren't in b, into out: none, one range or two. Null is
// no rows.
int rowsOutside(const RowRange* a, const RowRange* b, RowRange out[2]) {
    if (!a) return 0;
    if (!b || b->last < a->first || b->first > a->last) {
        out[0] = *a;
        return 1;
    }
    int count = 0;
    if (a->first < b->first) out[count++] = {a->first, b->first - 1};
    if (a->last > b->last) out[count++] = {b->last + 1, a->last};
    return count;
}

// The parts of range that are in set or, inverted, that aren't, ascending
void partsOf(const RowSelection& set, RowRange range, bool inverted, std::vector<RowRange>& out) {
    const std::vector<RowRange>& ranges = set.ranges();
    auto it = std::lower_bound(ranges.begin(), ranges.end(), range.first,
                               [](const RowRange& r, size_t first) { return r.last < first; });
    size_t next = range.first; // The first row not looked at yet
    for (; it != ranges.end() && it->first <= range.last; ++it) {
        const size_t first = std::max(it->first, range.first), last = std::min(it->last, range.last);
        if (!inverted) {
            out.push_back({first, last});
        } else if (first > next) {
            out.push_back({next, first - 1});
        }
        next = last + 1;
    }
    if (inverted && next <= range.last) out.push_back({next, range.last});
}

// Makes the rows of range in to what they are in from or, inverted, what
// they aren't there. Returns true if that changed any. Takes as long as there
// are ranges within range, however many rows those hold.
bool copyRows(RowSelection& to, const RowSelection& from, RowRange range, bool inverted) {
    std::vector<RowRange> wanted, has;
    partsOf(from, range, inverted, wanted);
    partsOf(to, range, false, has);
    if (wanted == has) return false;
    to.remove(range);
    for (const RowRange& part : wanted) to.add(part);
    return true;
}

} // namespace

// --- RowSelection ---

bool RowSelection::contains(size_t row) const {
    const auto it = std::lower_bound(ranges_.begin(), ranges_.end(), row,
                                     [](const RowRange& range, size_t value) { return range.last < value; });
    return it != ranges_.end() && it->first <= row;
}

bool RowSelection::clear() {
    if (ranges_.empty()) return false;
    ranges_.clear();
    count_ = 0;
    return true;
}

bool RowSelection::set(RowRange range) {
    if (ranges_.size() == 1 && ranges_[0] == range) return false;
    ranges_.assign(1, range);
    count_ = range.count();
    return true;
}

bool RowSelection::add(RowRange range) {
    // The ranges that overlap or touch it become one with it
    const auto from = std::lower_bound(ranges_.begin(), ranges_.end(), range.first,
                                       [](const RowRange& r, size_t first) { return r.last + 1 < first; });
    auto to        = from;
    size_t first = range.first, last = range.last, had = 0;
    for (; to != ranges_.end() && to->first - (to->first ? 1 : 0) <= last; ++to) {
        first = std::min(first, to->first);
        last  = std::max(last, to->last);
        had += to->count();
    }
    if (to - from == 1 && from->first == first && from->last == last) return false; // All in it already
    count_ += last - first + 1 - had;
    if (from == to) {
        ranges_.insert(from, RowRange{first, last});
    } else {
        *from = {first, last};
        ranges_.erase(from + 1, to);
    }
    return true;
}

bool RowSelection::remove(RowRange range) {
    const auto from = std::lower_bound(ranges_.begin(), ranges_.end(), range.first,
                                       [](const RowRange& r, size_t first) { return r.last < first; });
    if (from == ranges_.end() || from->first > range.last) return false;

    // What is left of the first and last ranges it reaches into
    RowRange left, right;
    bool hasLeft = false, hasRight = false;
    size_t removed = 0;
    auto to        = from;
    for (; to != ranges_.end() && to->first <= range.last; ++to) {
        removed += std::min(to->last, range.last) - std::max(to->first, range.first) + 1;
        if (to->first < range.first) {
            hasLeft = true;
            left    = {to->first, range.first - 1};
        }
        if (to->last > range.last) {
            hasRight = true;
            right    = {range.last + 1, to->last};
        }
    }
    auto at = ranges_.erase(from, to);
    if (hasRight) at = ranges_.insert(at, right);
    if (hasLeft) ranges_.insert(at, left);
    count_ -= removed;
    return true;
}

bool RowSelection::toggle(size_t row) { return contains(row) ? remove({row, row}) : add({row, row}); }

bool RowSelection::clampTo(size_t rows) { return remove({rows, static_cast<size_t>(-1)}); }

// --- ListViewColumn ---

ListViewColumn::ListViewColumn(ListView& list, std::string header, int width)
    : list_(&list), header_(std::move(header)), width_(std::max(width, kDefaultMinWidth)) {}

void ListViewColumn::setHeader(std::string header) {
    if (header == header_) return;
    header_     = std::move(header);
    fittedRoom_ = -1;
    list_->invalidate(false);
}

void ListViewColumn::setWidth(int width) {
    width = std::max(width, minWidth_);
    if (width == width_) return;
    width_ = width;
    list_->columnsChanged(true);
}

void ListViewColumn::setMinWidth(int minWidth) {
    minWidth_ = std::max(minWidth, 1);
    if (width_ < minWidth_) setWidth(minWidth_);
}

void ListViewColumn::setSecondary(bool secondary) {
    if (secondary == secondary_) return;
    secondary_ = secondary;
    list_->invalidate(false);
}

void ListViewColumn::setAlignment(Alignment alignment) {
    if (alignment == alignment_) return;
    alignment_ = alignment;
    list_->invalidate(false);
}

void ListViewColumn::setVisible(bool visible) {
    if (visible == visible_) return;
    visible_ = visible;
    list_->columnsChanged(true);
}

// --- ListView: columns ---

ListView::ListView() {
    setHorizontalScrollBar(ScrollBar::Auto);
    setPartToolTips(true);
}

VELO_NOINLINE TextBox& ListView::ensureEditor() {
    if (!editor_) {
        editor_ = std::make_unique<TextBox>();
        adopt(*editor_);
        editor_->setTextStyle(textStyle());
        editor_->setPaddingX(sizes().editPadding);
        editor_->setWrapping(mode_ == ListViewMode::Icons && !smallIcons());
        editor_->onTextChanged = [this] { placeEditor(); }; // It grows with its text
        if (hasMeasured_) editor_->measure(itemScale() == scale() ? layoutCtx_ : zoomedContext(layoutCtx_, font_));
    }
    return *editor_;
}

ListView::~ListView() {
    if (cursor_ && SDL_GetCursor() == cursor_) SDL_SetCursor(SDL_GetDefaultCursor());
    giveBackZoomFont();
}

void ListView::setHeaderContextMenu(std::unique_ptr<ContextMenu> menu) {
    if (headerMenu_) disown(*headerMenu_);
    if (menu) adopt(*menu);
    headerMenu_ = std::move(menu); // The window finds the menu through the list view: an open one it had is gone
}

ListViewColumn& ListView::addColumn(std::string header, int width) {
    return insertColumn(columnCount(), std::move(header), width);
}

ListViewColumn& ListView::insertColumn(int index, std::string header, int width) {
    index = std::clamp(index, 0, columnCount());
    std::unique_ptr<ListViewColumn> column(new ListViewColumn(*this, std::move(header), width));
    ListViewColumn& added = *column;
    const int before      = columnCount();
    columns_.insert(columns_.begin() + index, std::move(column));
    const auto place   = index < before ? std::find(order_.begin(), order_.end(), index) : order_.end();
    const auto inOrder = order_.insert(place, index);
    for (auto it = order_.begin(); it != order_.end(); ++it) {
        if (it != inOrder && *it >= index) ++*it;
    }
    if (sortColumn_ >= index) ++sortColumn_;
    if (editColumn_ >= index) ++editColumn_;
    if (contextColumn_ && *contextColumn_ >= index) ++*contextColumn_;
    for (int& tile : tileColumns_) {
        if (tile >= index && tile < before) ++tile; // Columns that exist move; one to come stays what it names
    }
    slots_.clear(); // Their cells go by column index
    slotCells_.clear();
    slotColumns_ = 0;
    columnsChanged(false);
    return added;
}

void ListView::removeColumn(int index) {
    if (index < 0 || index >= columnCount()) return;
    const size_t editedRow = editRow_;
    const bool edited      = index == editColumn_;
    if (edited) closeEdit(); // Its cell goes
    columns_.erase(columns_.begin() + index);
    order_.erase(std::find(order_.begin(), order_.end(), index));
    for (int& other : order_) {
        if (other > index) --other;
    }
    if (sortColumn_ == index) {
        sortColumn_ = -1;
    } else if (sortColumn_ > index) {
        --sortColumn_;
    }
    if (editColumn_ > index) --editColumn_;
    if (contextColumn_ == index) {
        contextColumn_.reset();
    } else if (contextColumn_ && *contextColumn_ > index) {
        --*contextColumn_;
    }
    tileColumns_.erase(std::remove(tileColumns_.begin(), tileColumns_.end(), index), tileColumns_.end());
    for (int& tile : tileColumns_) {
        if (tile > index) --tile;
    }
    slots_.clear();
    slotCells_.clear();
    slotColumns_ = 0;
    columnsChanged(false);
    if (edited) editCancelled(editedRow, index);
}

void ListView::clearColumns() {
    if (columns_.empty()) return;
    const size_t editedRow = editRow_;
    const int editedColumn = editColumn_;
    if (editedRow != kNone) closeEdit();
    columns_.clear();
    order_.clear();
    sortColumn_ = -1;
    contextColumn_.reset();
    tileColumns_.clear();
    slots_.clear();
    slotCells_.clear();
    slotColumns_ = 0;
    columnsChanged(false);
    if (editedRow != kNone) editCancelled(editedRow, editedColumn);
}

ListViewColumn* ListView::column(int index) const {
    return index >= 0 && index < columnCount() ? columns_[index].get() : nullptr;
}

void ListView::setSortIndicator(int column, bool ascending) {
    if (column < 0 || column >= columnCount()) column = -1;
    if (column == sortColumn_ && ascending == sortAscending_) return;
    sortColumn_    = column;
    sortAscending_ = ascending;
    invalidate(false);
}

// --- ListView: the columns' order ---

bool ListView::setColumnOrder(std::vector<int> order) {
    if (order.size() != order_.size()) return false;
    std::vector<bool> seen(order.size());
    for (const int column : order) {
        if (column < 0 || column >= columnCount() || seen[column]) return false;
        seen[column] = true;
    }
    if (order != order_) {
        order_ = std::move(order);
        orderChanged();
    }
    return true;
}

void ListView::moveColumn(int column, int position) {
    if (column < 0 || column >= columnCount()) return;
    const int to   = std::clamp(position, 0, columnCount() - 1);
    const auto was = std::find(order_.begin(), order_.end(), column);
    if (was - order_.begin() == to) return;
    order_.erase(was);
    order_.insert(order_.begin() + to, column);
    orderChanged();
}

void ListView::orderChanged() {
    endHeaderDrag();
    stopSliding();
    if (flows()) return; // Nothing of it shows
    tipPart_ = tipMiss_ = 0;
    placeEditor(); // Its cell moved
    updateHot();
    invalidate(false);
}

void ListView::setReorderableColumns(bool on) {
    reorderable_ = on;
    if (!on) endHeaderDrag();
}

int ListView::dropBefore() const {
    // By where the columns' places are, not where they have slid to, so it
    // doesn't flicker between two
    const int x  = headerPointer_.x;
    int left     = rowsLeft();
    int previous = -1;
    for (const int i : order_) {
        const int width = columnWidth(i);
        if (width <= 0) continue;
        if (x < left + width / 2) return previous == draggedHeader_ ? previous : i; // Either side of itself it stays
        left += width;
        previous = i;
    }
    return previous == draggedHeader_ ? previous : -1;
}

VELO_NOINLINE void ListView::previewDrop() {
    if (slides_.empty()) slides_.resize(columns_.size());
    const int before = dropBefore(), room = columnWidth(draggedHeader_);
    // The columns between its place and where it would go make room, or close up
    bool pastDragged = false, pastDrop = before == draggedHeader_;
    const bool stays = pastDrop;
    bool changed     = false;
    for (const int i : order_) {
        if (i == before) pastDrop = true;
        const int to = stays || i == draggedHeader_ ? 0 : pastDragged && !pastDrop ? -room : !pastDragged && pastDrop ? room : 0;
        if (i == draggedHeader_) pastDragged = true;
        changed |= to != slides_[i].to;
        slides_[i].to = to;
    }
    if (changed) startSliding();
}

VELO_NOINLINE void ListView::startSliding() {
    Window* host = window();
    if (!host || !host->application().animations()) {
        if (draggedHeader_ < 0) {
            stopSliding();
            return;
        }
        for (Slide& slide : slides_) slide.at = static_cast<float>(slide.to);
        slideDue_ = 0;
    } else {
        if (!slideDue_) {
            slideDue_  = std::max<Uint64>(SDL_GetTicks(), 1);
            slideLast_ = 0;
        }
        startTicking();
    }
    invalidate(false);
}

void ListView::stopSliding() {
    if (slides_.empty() && lifted_ < 0) return;
    slides_.clear();
    slideDue_ = 0;
    lifted_   = -1;
    invalidate(false);
}

VELO_NOINLINE bool ListView::slide(Uint64 now) {
    const Uint64 stepMs  = detail::displayFrameMs(window());
    const float keep     = detail::slideKeep(detail::slideElapsed(now, slideLast_, stepMs));
    bool moving = false, moved = false;
    for (Slide& slide : slides_) {
        const float to = static_cast<float>(slide.to);
        if (slide.at == to) continue;
        const long before = std::lround(slide.at);
        moving |= detail::slideTowards(slide.at, to, keep);
        moved |= std::lround(slide.at) != before;
    }
    slideLast_ = now;
    slideDue_  = moving ? now + stepMs : 0; // Then the window sleeps again
    if (!moving && draggedHeader_ < 0) {
        stopSliding();
        return true;
    }
    return moved;
}

VELO_NOINLINE bool ListView::headerMotion(int x, int y) {
    if (x < kGone || y < kGone) return draggedHeader_ >= 0; // Told the pointer is nowhere
    if (draggedHeader_ < 0) { // Where a menu opened or the focus left since, it stays a press
        if (!headerArmed_ || !reorderable_ || std::abs(x - headerFrom_.x) <= detail::dragDistance().x) return false;
        draggedHeader_ = lifted_ = pressedHeader_;
        edgeScrollDue_ = 0;
    }
    pointer_ = headerPointer_ = {x, y};
    updateHot(); // Nothing is under the pointer meanwhile
    previewDrop();
    updateEdgeScroll();
    invalidate(false);
    return true;
}

VELO_NOINLINE void ListView::endHeaderDrag() {
    headerArmed_ = false;
    if (draggedHeader_ < 0) return;
    // Every column slides back to its place from where it shows
    const int column = draggedHeader_, left = rowsLeft() + columnLeft(column);
    for (Slide& slide : slides_) slide.to = 0;
    if (!slides_.empty()) slides_[column].at = static_cast<float>(drawnLeft(column, left) - left);
    draggedHeader_ = pressedHeader_ = -1; // The release does nothing
    edgeScrollDue_ = 0;
    startSliding();
    updateHot();
    invalidate(false);
}

VELO_NOINLINE void ListView::dropHeader() {
    const int column = draggedHeader_, before = dropBefore();
    endHeaderDrag();
    if (before == column) return;
    // Left of that column, or right of the last one shown: hidden ones after it stay last
    std::vector<int> order = order_;
    order.erase(std::find(order.begin(), order.end(), column));
    auto place = std::find(order.begin(), order.end(), before);
    if (before < 0) {
        while (place != order.begin() && !columns_[*(place - 1)]->visible_) --place;
    }
    const int position = static_cast<int>(place - order.begin());
    // Into their new places from where they show, rather than jumping there
    std::vector<Slide> slides = slides_;
    for (size_t i = 0; i < slides.size(); ++i) slides[i].at += static_cast<float>(columnLeft(static_cast<int>(i)));
    moveColumn(column, position);
    for (size_t i = 0; i < slides.size(); ++i) slides[i].at -= static_cast<float>(columnLeft(static_cast<int>(i)));
    if (!slides.empty()) {
        slides_ = std::move(slides);
        lifted_ = column;
        startSliding();
    }
    if (const auto callback = onColumnMoved) callback(column, position); // A copy: it may set another
}

void ListView::columnsChanged(bool widths) {
    if (!widths) forgetSlowClick(); // Its column's index may be another's
    // A header drag ends where it is, without sliding back: its column may be
    // gone, and the indexes and widths others
    if (draggedHeader_ >= 0) {
        draggedHeader_ = pressedHeader_ = -1;
        edgeScrollDue_ = 0;
    }
    headerArmed_ = false;
    stopSliding();
    if (!widths) {
        // Another set of columns: nothing held on to by index stays
        hotHeader_ = hotDivider_ = pressedHeader_ = resizing_ = -1;
        if (const PressTarget* waiting = presses_.waiting(); waiting && waiting->divider >= 0) presses_.forget();
    }
    tipPart_ = tipMiss_ = 0;
    whole_.row = kNone;
    listKnown_.clear(); // The List view's names may come from another column
    listShift_.clear();
    const size_t editedRow = editRow_;
    const int editedColumn = editColumn_;
    // In the details view its cell is gone; the other views edit the name
    const bool hidden = editedRow != kNone && !flows() && !columns_[editedColumn]->visible_;
    if (hidden) closeEdit();
    relayout();
    placeEditor(); // Also where relayout() had nothing to lay out yet
    invalidate(!(widths && resizing_ >= 0)); // Column drag already laid out the view; no full-window relayout
    updateHot();
    if (hidden) editCancelled(editedRow, editedColumn);
}

int ListView::firstShownColumn() const {
    for (int i = 0; i < columnCount(); ++i) {
        if (columns_[i]->visible_) return i;
    }
    return -1;
}

int ListView::leftmostColumn() const {
    for (const int i : order_) {
        if (columns_[i]->visible_) return i;
    }
    return -1;
}

int ListView::columnWidth(int column) const {
    const ListViewColumn& c = *columns_[column];
    return c.visible_ ? px(c.width_) : 0;
}

int ListView::columnLeft(int column) const {
    int left = 0;
    for (const int i : order_) {
        if (i == column) break;
        left += columnWidth(i);
    }
    return left;
}

int ListView::columnsWidth() const {
    int width = 0;
    for (int i = 0; i < columnCount(); ++i) width += columnWidth(i);
    return width;
}

int ListView::columnAt(int x) const {
    int left = rowsLeft();
    for (const int i : order_) {
        const int width = columnWidth(i);
        if (width > 0 && x >= left && x < left + width) return i;
        left += width;
    }
    return -1;
}

bool ListView::inHeader(int x, int y) const {
    return x >= bounds.x && x < bounds.x + bounds.w && y >= bounds.y && y < viewport().y;
}

int ListView::dividerAt(int x, int y) const {
    if (!inHeader(x, y)) return -1;
    // The border nearest to x, so a narrow column's borders both work
    const int grip = px(kDividerGrip);
    int found = -1, nearest = grip + 1;
    int right = rowsLeft();
    for (const int i : order_) {
        const ListViewColumn& c = *columns_[i];
        if (!c.visible_) continue;
        right += px(c.width_);
        const int distance = std::abs(x - right);
        if (c.resizable_ && distance < nearest) {
            found   = i;
            nearest = distance;
        }
    }
    return found;
}

int ListView::headerAt(int x, int y) const { return inHeader(x, y) ? columnAt(x) : -1; }

bool ListView::partMenuAt(int x, int y) const { return inHeader(x, y); }

SDL_Rect ListView::headerRect(int column) const {
    if (flows() || column < 0 || column >= columnCount() || !columns_[column]->visible_) return {0, 0, 0, 0};
    return {rowsLeft() + columnLeft(column), bounds.y, columnWidth(column), viewport().y - bounds.y};
}

int ListView::textRoom(int column, bool icon) const {
    return columnWidth(column) - 2 * px(sizes().cellPadding) - (icon ? px(kIconSize) + px(sizes().iconGap) : 0);
}

int ListView::fittingWidth(int column) {
    const Sizes& size = sizes();
    const bool icon   = rowIcon && column == firstShownColumn();
    const int before  = icon ? px(kIconSize) + px(size.iconGap) : 0;
    // The header with room for the sort arrow, sorted or not
    int widest      = textWidth(columns_[column]->header_, font_) + px(kArrowGap) + px(size.sortArrow);
    const auto rows = visibleRows();
    const int room  = textRoom(column, icon);
    if (rows) {
        ensureSlots(static_cast<size_t>(viewport().h / rowHeight()) + 2);
        for (size_t row = rows->first; row <= rows->last; ++row) {
            const int tree = rowNode && column == firstShownColumn() ? treeRoom(nodeOf(row)) : 0;
            widest = std::max(widest, prepareCell(*slotFor(row), column, room, font_).fullWidth + before + tree);
        }
    }
    const int pixels = widest + 2 * px(size.cellPadding);
    return static_cast<int>(std::ceil(pixels / itemScale()));
}

void ListView::autoSizeColumn(int column) {
    if (column < 0 || column >= columnCount()) return;
    columns_[column]->setWidth(fittingWidth(column));
}

void ListView::updateCursor() {
    if (hotDivider_ >= 0 || resizing_ >= 0) {
        if (!cursor_) {
            if (Window* host = window()) cursor_ = host->application().systemCursor(SDL_SYSTEM_CURSOR_EW_RESIZE);
        }
        if (cursor_) SDL_SetCursor(cursor_);
    } else if (cursor_ && SDL_GetCursor() == cursor_) { // Unless another widget set its own since
        SDL_SetCursor(SDL_GetDefaultCursor());
    }
}

// --- Rows ---

void ListView::setCompact(bool compact) {
    if (compact == compact_) return;
    compact_ = compact;
    if (editor_) {
        editor_->setTextStyle(textStyle());
        editor_->setPaddingX(sizes().editPadding);
    }
    listKnown_.clear(); // Another font: the List view measures its columns again
    listShift_.clear();
    relayout();
    invalidate();
}

void ListView::setDetailsInset(int pixels) {
    pixels = std::clamp(pixels, 0, kMaxDetailsInset);
    if (pixels == detailsInset_) return;
    detailsInset_ = pixels;
    if (flows()) return; // Kept for the details view
    relayout();     // The content's width, and the rows and a rectangle under the pointer
    placeEditor();  // Also where relayout() had nothing to lay out yet
    invalidate();   // Its desired width too
    updateHot();
}

// --- Zoom ---

void ListView::setZoom(double zoom) {
    if (!(zoom > 0)) return; // Nor NaN
    zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
    if (zoom == zoom_) return;
    forgetSlowClick();
    endRect(false, Tell::Now); // Its rows are elsewhere now
    endHeaderDrag();
    stopSliding();

    // The first row in view, or part of one, stays at the top
    const std::optional<RowRange> before = visibleRows();
    const SDL_Point at = offset();
    double top = zoomTop_, left = zoomLeft_;
    if (at.x != zoomOffset_.x || at.y != zoomOffset_.y) { // Scrolled since the last change
        top  = static_cast<double>(at.y) / std::max(rowHeight(), 1);
        left = at.x / static_cast<double>(itemScale());
    }
    zoom_ = zoom;
    if (hasMeasured_) {
        useFont(layoutCtx_); // The rows lie by its height
        if (editor_) editor_->measure(itemScale() == scale() ? layoutCtx_ : zoomedContext(layoutCtx_, font_));
    }
    for (RowSlot& slot : slots_) {
        if (slot.label) slot.label->room = -1;
    }
    relayout();
    if (placed_ && !flows()) {
        scrollTo(static_cast<int>(std::lround(left * itemScale())),
                 static_cast<int>(std::min<double>(std::round(top * rowHeight()), INT_MAX)));
        zoomTop_    = top;
        zoomLeft_   = left;
        zoomOffset_ = offset();
    } else if (placed_) {
        keepInView(kNone, before ? before->first : kNone);
    }
    placeEditor();
    invalidate();
    updateHot();

    // The icons at the new size once it stays; until then as they are, scaled
    iconsDue_ = std::max<Uint64>(SDL_GetTicks(), 1) + kZoomSettle;
    if (hasMeasured_ && startTicking()) return;
    iconsDue_ = 0;
    iconZoom_ = zoom_;
    if (hasMeasured_) updateIconPixels();
}

TTF_Font* ListView::zoomFontAt(float scale) {
    Window* host = window();
    if (!host) return nullptr;
    Application& app = host->application();
    if (zoomFont_ && (zoomStyle_ != textStyle() || zoomFonts_ != app.zoomFonts_)) giveBackZoomFont();
    if (!zoomFont_) {
        zoomStyle_ = textStyle();
        zoomFont_  = app.takeZoomFont(zoomStyle_);
        if (!zoomFont_) return nullptr;
        zoomFonts_ = app.zoomFonts_;
        zoomScale_ = 0.0f;
    }
    if (scale != zoomScale_) {
        TTF_SetFontSize(zoomFont_, Application::fontSize(zoomStyle_, scale));
        zoomScale_ = scale;
        forgetTexts();
    }
    return zoomFont_;
}

void ListView::giveBackZoomFont() {
    if (zoomFont_ && zoomFonts_) zoomFonts_->giveBack(zoomFont_);
    zoomFont_ = nullptr;
    zoomFonts_.reset();
}

// Everything kept with a font knows it by its address, which stays the same
// as it is resized
void ListView::forgetTexts() {
    for (Cell& cell : slotCells_) {
        cell.room = -1;
        cell.text = CachedText();
    }
    for (RowSlot& slot : slots_) slot.label.reset();
    for (const auto& column : columns_) {
        column->fittedRoom_ = -1;
        column->fittedFont_ = nullptr;
        column->text_       = CachedText();
    }
    whole_.row = kNone;
    whole_.texts.clear();
    if (editor_) editor_->forgetTexts();
}

// --- Views ---

void ListView::RowSlot::forget(Cell* cells, int cellCount) {
    asked = iconAsked = false;
    icon.reset();
    for (int i = 0; i < cellCount; ++i) cells[i].room = -1;
    if (label) label->room = -1;
}

int ListView::viewIconSize() const {
    switch (mode_) {
    case ListViewMode::Icons: return iconSize_;
    case ListViewMode::Tiles: return kTileIconSize;
    default:                  return kIconSize;
    }
}

int ListView::iconPixels() const { return scaled(viewIconSize(), itemScaleFor(scale(), windowZoom_, iconZoom_)); }

void ListView::forgetIcons() {
    for (RowSlot& slot : slots_) {
        slot.icon.reset();
        slot.iconAsked = false;
        slot.asked     = false; // The style too: whether it is a thumbnail may go with the size
    }
}

void ListView::updateIconPixels() {
    const int pixels = iconPixels();
    if (pixels == iconPixels_) return;
    const bool tell = iconPixels_ != 0; // Not at the first measure: the app asked for nothing yet
    iconPixels_     = pixels;
    forgetIcons();
    invalidate(false);
    if (!tell) return;
    notify([this, pixels] {
        if (const auto callback = onIconSizeChanged) callback(pixels); // A copy: it may set another
    });
}

// Called for every row drawn: what it asks for is kept out of it, as its
// temporaries would cost every call (SJLJ exceptions)
void ListView::askSlot(RowSlot& slot) {
    if (!slot.asked || !slot.iconAsked) fillSlot(slot);
}

VELO_NOINLINE void ListView::fillSlot(RowSlot& slot) {
    if (!slot.asked) {
        slot.style = rowStyle ? rowStyle(slot.row) : RowStyle{};
        slot.node  = nodeOf(slot.row);
        slot.asked = true;
    }
    if (!slot.iconAsked) {
        slot.icon      = rowIcon ? rowIcon(slot.row, iconPixels()) : nullptr;
        slot.iconAsked = true;
    }
}

// --- A tree in the first column ---

ListView::RowNode ListView::nodeOf(size_t row) const {
    if (!rowNode || flows() || row >= count_) return {};
    RowNode node = rowNode(row);
    node.level   = std::clamp(node.level, 0, kMaxLevel);
    if (!node.expandable) node.expanded = false;
    return node;
}

int ListView::treeRoom(const RowNode& node) const {
    return rowNode && !flows() ? node.level * px(sizes().indent) + px(sizes().chevronWidth) : 0;
}

SDL_Rect ListView::chevronRect(size_t row) const {
    const RowNode node = nodeOf(row);
    if (!node.expandable) return {0, 0, 0, 0};
    const SDL_Rect cell = cellRect(row, firstShownColumn());
    const int width = px(sizes().chevronWidth), left = px(sizes().cellPadding) + treeRoom(node) - width;
    if (left + width > cell.w) return {0, 0, 0, 0}; // Out of view, or the column is too narrow for it
    return {cell.x + left, cell.y, width, cell.h};
}

void ListView::requestExpand(size_t row, bool expand) {
    if (const auto callback = onExpandRequested) callback(row, expand); // A copy: it may set another
}

VELO_NOINLINE bool ListView::treeKey(const SDL_KeyboardEvent& key) {
    if (!rowNode || flows() || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT))) return false;
    const bool right = key.key == SDLK_RIGHT, left = key.key == SDLK_LEFT;
    const bool plus = key.key == SDLK_KP_PLUS, minus = key.key == SDLK_KP_MINUS;
    if (!right && !left && !plus && !minus) return false;
    if (plus || minus) keyTypes_ = false; // Not typed into type-ahead as well
    if (focused_ == kNone) {
        if (right || left) moveFocus(0, Move::Select);
        return true;
    }
    const size_t row   = focused_;
    const RowNode node = nodeOf(row);
    if (right || plus) {
        if (node.expandable && !node.expanded) {
            requestExpand(row, true);
        } else if (right && node.expanded && row + 1 < count_ && nodeOf(row + 1).level > node.level) {
            moveFocus(row + 1, Move::Select);
        }
    } else if (node.expanded) {
        requestExpand(row, false);
    } else if (left && node.level > 0) {
        size_t up = row; // To the item it is under
        while (up > 0 && nodeOf(up).level >= node.level) --up;
        if (nodeOf(up).level < node.level) moveFocus(up, Move::Select);
    }
    return true;
}

int ListView::nameColumn() const {
    const int shown = firstShownColumn();
    return shown >= 0 ? shown : 0;
}

void ListView::setTileColumns(std::vector<int> columns) {
    if (columns == tileColumns_) return;
    tileColumns_ = std::move(columns);
    if (mode_ == ListViewMode::Tiles) invalidate(false);
}

void ListView::setViewMode(ListViewMode mode) {
    if (mode == mode_) return;
    forgetSlowClick();
    endRect(false, Tell::Now); // Its cells are elsewhere now
    endHeaderDrag();
    stopSliding();
    const std::optional<RowRange> before = visibleRows();
    mode_ = mode;
    hotHeader_ = hotDivider_ = pressedHeader_ = resizing_ = -1; // No header but in details
    updateCursor();
    tipPart_ = tipMiss_ = 0;
    whole_.row = kNone;
    listKnown_.clear();
    listShift_.clear();
    if (editor_) editor_->setWrapping(mode_ == ListViewMode::Icons && !smallIcons());
    if (rowNode) forgetIcons(); // Only the details view has levels: ask again

    // An edit of a column the details view doesn't show can't go on there
    const size_t editedRow = editRow_;
    const int editedColumn = editColumn_;
    const bool lost = editedRow != kNone && !flows() &&
                      (editedColumn >= columnCount() || !columns_[editedColumn]->visible_);
    if (lost) closeEdit();
    relayout();
    keepInView(focused_, before ? before->first : kNone);
    placeEditor();
    invalidate();
    updateIconPixels();
    if (lost) editCancelled(editedRow, editedColumn);
}

void ListView::setIconSize(int logicalPixels) {
    const int size = std::clamp(logicalPixels, kMinIconSize, kMaxIconSize);
    if (size == iconSize_) return;
    const std::optional<RowRange> before = visibleRows();
    iconSize_ = size;
    if (mode_ != ListViewMode::Icons) return;
    whole_.row = kNone;
    for (RowSlot& slot : slots_) {
        if (slot.label) slot.label->room = -1;
    }
    if (editor_) editor_->setWrapping(!smallIcons());
    relayout();
    keepInView(focused_, before ? before->first : kNone);
    placeEditor();
    invalidate();
    updateIconPixels();
}

long long ListView::rowTop(size_t row) const {
    return viewport().y + static_cast<long long>(row) * rowHeight() - offset().y;
}

int ListView::pageRows() const { return std::max(viewport().h / rowHeight() - 1, 1); }

std::optional<RowRange> ListView::visibleRows() const {
    if (flows()) return flowVisible();
    const int height = rowHeight();
    if (count_ == 0 || viewport().h <= 0) return std::nullopt;
    const size_t first = static_cast<size_t>(offset().y / height);
    if (first >= count_) return std::nullopt;
    const size_t last = static_cast<size_t>((static_cast<long long>(offset().y) + viewport().h - 1) / height);
    return RowRange{first, std::min(last, count_ - 1)};
}

size_t ListView::rowIndexAt(int x, int y) const {
    if (!contains(viewport(), x, y)) return kNone;
    if (flows()) return flowItemAt(x, y);
    const long long row = (static_cast<long long>(y) - viewport().y + offset().y) / rowHeight();
    if (row < 0 || static_cast<size_t>(row) >= count_) return kNone;
    // A row ends with the last column: right of it is the background, and
    // so is the strip left of the first (setDetailsInset())
    const int across = x - rowsLeft();
    return across >= 0 && across < columnsWidth() ? static_cast<size_t>(row) : kNone;
}

std::optional<size_t> ListView::rowAt(int x, int y) const {
    const size_t row = rowIndexAt(x, y);
    return row == kNone ? std::nullopt : std::optional<size_t>(row);
}

SDL_Rect ListView::rowRect(size_t row) const {
    if (row >= count_) return {0, 0, 0, 0};
    if (flows()) {
        const SDL_Rect cell = toWindow(itemBox(row)), view = viewport();
        return SDL_HasRectIntersection(&cell, &view) ? cell : SDL_Rect{0, 0, 0, 0};
    }
    const long long top = rowTop(row);
    const int height    = rowHeight();
    if (top + height <= viewport().y || top >= viewport().y + viewport().h) return {0, 0, 0, 0};
    return {rowsLeft(), static_cast<int>(top), columnsWidth(), height};
}

SDL_Rect ListView::cellRect(size_t row, int column) const {
    if (flows()) return column >= 0 && column < std::max(columnCount(), 1) ? rowRect(row) : SDL_Rect{0, 0, 0, 0};
    const SDL_Rect inRow = rowRect(row), header = headerRect(column);
    if (inRow.h == 0 || header.w == 0) return {0, 0, 0, 0};
    return {header.x, inRow.y, header.w, inRow.h};
}

void ListView::setItemCount(size_t count) {
    // An edit is cancelled: its row number may mean another item now. The
    // app hears of it once the list view is as it will be.
    const size_t editedRow = editRow_;
    const int editedColumn = editColumn_;
    if (editedRow != kNone) closeEdit();
    const bool rect = closeRect(); // Its rows are others now
    count_ = std::min(count, kMaxItemCount);
    dataChanged();
    relayout(); // The bars, and the scroll position if the rows no longer reach it
    invalidate(false);
    if (editedRow != kNone) editCancelled(editedRow, editedColumn);
    if (rect) rectEnded(Tell::Now);
}

void ListView::refresh() {
    const size_t editedRow = editRow_;
    const int editedColumn = editColumn_;
    if (editedRow != kNone) closeEdit();
    const bool rect = closeRect();
    dataChanged();
    if (mode_ == ListViewMode::List) relayout(); // Its columns fit other names now
    invalidate(false);
    if (editedRow != kNone) editCancelled(editedRow, editedColumn);
    if (rect) rectEnded(Tell::Now);
}

void ListView::refreshRows(size_t first, size_t last) {
    if (!slots_.empty() && first <= last && last - first < slots_.size()) {
        for (size_t row = first; row <= last; ++row) {
            if (RowSlot* slot = slotOf(row)) forgetSlot(*slot); // Its icon goes too: the app may have another
        }
    } else {
        for (RowSlot& slot : slots_) {
            if (slot.row < first || slot.row > last) continue; // Also the empty ones
            forgetSlot(slot); // Its icon goes too: the app may have another
        }
    }
    if (whole_.row != kNone && whole_.row >= first && whole_.row <= last) whole_.row = kNone;
    tipPart_ = tipMiss_ = 0;
    boxStale(first, last);
    if (mode_ == ListViewMode::List && first <= last && first < count_) {
        forgetListWidths(first, std::min(last, count_ - 1)); // Their columns may fit other names
        relayout();
    }
    invalidate(false);
}

void ListView::dataChanged() {
    ++dataVersion_;
    forgetSlowClick();
    selection_.clear();
    anchor_ = pendingSelect_ = kNone;
    // A press on a row may still pair with the next one on the same row
    // number: on the item that has that number now, as in Explorer
    if (const PressTarget* waiting = presses_.waiting(); waiting && waiting->row != kNone && waiting->row >= count_) {
        presses_.forget();
    }
    dragArmed_ = false;
    dropRow_   = kNone; // Until the drag over it is asked again
    if (focused_ >= count_) focused_ = kNone;
    if (contextRow_ && *contextRow_ >= count_) contextRow_.reset();
    if (reveal_ != kNone && reveal_ >= count_) reveal_ = kNone;
    typed_.clear();
    tipPart_ = tipMiss_ = 0;
    for (RowSlot& slot : slots_) { // Each asks again when it next holds a row (slotFor())
        slot.row = kNone;
        if (slot.icon) slot.icon.reset(); // Let go of now: the app may free it
    }
    whole_.row = kNone;
    listKnown_.clear();
    listShift_.clear();
    if (hotRow_ != kNone && hotRow_ >= count_) hotRow_ = kNone;
    boxStale(0, kNone);
}

void ListView::relayout() {
    if (placed_ && bounds.w > 0 && bounds.h > 0) layout(bounds);
}

void ListView::ensureSlots(size_t rowsInView) {
    // Room for the rows in view and as many again, so rows that scroll out
    // and back keep their rendered text; rebuilt only when the view grew past
    // it or shrank to a quarter
    const size_t columns = std::max<size_t>(columns_.size(), 1); // The other views ask for column 0 without columns
    const size_t need    = rowsInView + 1;
    if (slots_.size() >= need && slots_.size() <= need * 4 && slotColumns_ == static_cast<int>(columns)) return;
    slots_.clear();
    slotCells_.clear();
    slotColumns_ = static_cast<int>(columns);
    slots_.resize(need * 2);
    slotCells_.resize(slots_.size() * columns);
}

ListView::RowSlot* ListView::slotFor(size_t row) {
    if (slots_.empty()) return nullptr;
    RowSlot& slot = slots_[row % slots_.size()];
    if (slot.row != row) {
        // Another row's: its texts are asked for again, its strings and
        // textures reused; its icon goes
        slot.row = row;
        forgetSlot(slot);
    }
    return &slot;
}

ListView::RowSlot* ListView::slotOf(size_t row) {
    if (slots_.empty()) return nullptr;
    RowSlot& slot = slots_[row % slots_.size()];
    return slot.row == row ? &slot : nullptr;
}

int ListView::textWidth(std::string_view text, TTF_Font* font) const {
    if (text.empty()) return 0;
    int width = 0;
    if (font) {
        TTF_GetStringSize(font, text.data(), text.size(), &width, nullptr);
        return width;
    }
    return measuredWidth(text);
}

// Tests' text metrics take a std::string: kept out of textWidth()
VELO_NOINLINE int ListView::measuredWidth(std::string_view text) const {
    return measureText_ ? measureText_(std::string(text)).x : 0;
}

void ListView::fitText(std::string& out, std::string_view text, int room, TTF_Font* font) const {
    // As ellipsize(), into a string that keeps its storage
    const int ellipsis = textWidth(kEllipsis, font);
    size_t length      = 0;
    if (room > ellipsis) {
        if (font) {
            TTF_MeasureString(font, text.data(), text.size(), room - ellipsis, nullptr, &length);
        } else {
            size_t lo = 0, hi = text.size(); // Fits up to lo
            while (lo < hi) {
                const size_t mid = lo + (hi - lo + 1) / 2;
                if (textWidth(text.substr(0, mid), font) <= room - ellipsis) {
                    lo = mid;
                } else {
                    hi = mid - 1;
                }
            }
            length = lo;
        }
    }
    while (length > 0 && (text[length - 1] == ' ' || (length < text.size() && isContinuationByte(text[length])))) {
        --length; // Not after a space, nor inside a character
    }
    out.assign(text.data(), length);
    out.append(kEllipsis, kEllipsisLen);
}

ListView::Cell& ListView::prepareCell(RowSlot& slot, int column, int room, TTF_Font* font) {
    Cell& cell = cellsOf(slot)[column];
    if (cell.room == room && cell.font == font) return cell; // As asked before
    if (cell.room >= 0 && cell.font == font && !cell.cut && (flows() ? cell.fullWidth <= room : room > cell.room)) {
        cell.room = room; // It all fits still: no need to re-measure or re-ellipsize
        return cell;
    }
    const std::string_view text = cellText ? cellText(slot.row, column) : std::string_view();
    cell.room      = room;
    cell.font      = font;
    cell.fullWidth = textWidth(text, font);
    cell.cut       = cell.fullWidth > room;
    if (cell.cut) {
        fitText(cell.shown, text, room, font);
    } else {
        cell.shown.assign(text.data(), text.size());
    }
    return cell;
}

// --- Selection ---

std::optional<size_t> ListView::focusedRow() const {
    return focused_ == kNone ? std::nullopt : std::optional<size_t>(focused_);
}

void ListView::setFocusedRow(std::optional<size_t> row) {
    const size_t to = row && *row < count_ ? *row : kNone;
    if (rectActive_) rectFocused_ = rectAnchorRow_ = to; // Where it is while the rectangle touches no row
    if (to == focused_) return;
    focused_ = anchor_ = to;
    invalidate(false);
}

void ListView::setSelection(const std::vector<RowRange>& ranges) {
    selection_.clear();
    for (RowRange range : ranges) {
        if (range.first > range.last) std::swap(range.first, range.last);
        if (range.first >= count_) continue;
        range.last = std::min(range.last, count_ - 1);
        if (single_) {
            selection_.set({range.first, range.first});
            break;
        }
        selection_.add(range);
    }
    pendingSelect_ = kNone;
    rebaseRect();
    invalidate(false);
}

void ListView::selectRow(size_t row) {
    if (row >= count_) return;
    selection_.set({row, row});
    focused_ = anchor_ = row;
    pendingSelect_     = kNone;
    if (rectActive_) rectFocused_ = rectAnchorRow_ = row;
    rebaseRect();
    scrollToRow(row);
    invalidate(false);
}

void ListView::selectRange(size_t first, size_t last, bool add) {
    if (first > last) std::swap(first, last);
    if (first >= count_) return;
    last = std::min(last, count_ - 1);
    if (single_) {
        selection_.set({first, first});
    } else if (add) {
        selection_.add({first, last});
    } else {
        selection_.set({first, last});
    }
    pendingSelect_ = kNone;
    rebaseRect();
    invalidate(false);
}

void ListView::selectAll() {
    if (count_ > 0) selectRange(0, count_ - 1);
}

void ListView::clearSelection() {
    pendingSelect_ = kNone;
    if (selection_.clear()) invalidate(false);
    rebaseRect();
}

void ListView::setSingleSelect(bool single) {
    if (single == single_) return;
    if (single) endRect(false, Tell::Now); // No rectangles in it
    single_ = single;
    if (single && selection_.count() > 1) {
        const size_t first = selection_.ranges().front().first;
        selection_.set({first, first});
        invalidate(false);
    }
}

size_t ListView::anchor() const {
    if (anchor_ != kNone && anchor_ < count_) return anchor_;
    return focused_ != kNone ? focused_ : 0;
}

size_t ListView::caret() const {
    if (count_ == 0) return kNone;
    return focused_ != kNone ? focused_ : 0;
}

void ListView::selectionChanged() {
    invalidate(false);
    if (onSelectionChanged) onSelectionChanged();
}

void ListView::moveFocus(size_t row, Move how) {
    if (single_ && how == Move::Extend) how = Move::Select;
    bool changed = false;
    switch (how) {
    case Move::Select:
        changed = selection_.set({row, row});
        anchor_ = row;
        break;
    case Move::Extend: {
        const size_t from = anchor();
        anchor_           = from;
        changed           = selection_.set({std::min(from, row), std::max(from, row)});
        break;
    }
    case Move::FocusOnly:
        if (anchor_ == kNone) anchor_ = anchor(); // Where Shift selects from stays put
        break;
    }
    focused_       = row;
    pendingSelect_ = kNone;
    scrollToRow(row, Scroll::Smooth);
    invalidate(false);
    if (changed) selectionChanged();
}

void ListView::pressRow(size_t row, bool ctrl, bool shift) {
    bool changed   = false;
    pendingSelect_ = kNone;
    if (shift && !single_) {
        const size_t from    = anchor();
        const RowRange range = {std::min(from, row), std::max(from, row)};
        anchor_              = from;
        changed              = ctrl ? selection_.add(range) : selection_.set(range);
    } else if (ctrl) {
        if (onDragStarting && selection_.contains(row)) {
            // It stays selected for now, to be dragged with the rest; the
            // release unselects it
            pendingSelect_ = row;
            pendingToggle_ = true;
        } else if (single_) {
            changed = selection_.contains(row) ? selection_.clear() : selection_.set({row, row});
        } else {
            changed = selection_.toggle(row);
        }
        anchor_ = row;
    } else {
        if (selection_.contains(row)) {
            // The selection stays for now, so that a drag could take all of
            // it; the release selects only this row
            if (selection_.count() > 1) pendingSelect_ = row;
            pendingToggle_ = false;
        } else {
            changed = selection_.set({row, row});
        }
        anchor_ = row;
    }
    focused_ = row;
    invalidate(false);
    if (changed) selectionChanged();
}

// --- Scrolling ---

void ListView::scrollToRow(size_t row, Scroll how) {
    if (row >= count_) return;
    if (!placed_ || bounds.w <= 0 || bounds.h <= 0) {
        reveal_ = row; // Once it has a place: the viewport isn't known yet
        return;
    }
    if (flows()) {
        scrollToItem(row, how);
        return;
    }
    // Where the row will be once a glide on its way has arrived
    const SDL_Point from = how == Scroll::Smooth ? targetOffset() : offset();
    const long long top  = static_cast<long long>(row) * rowHeight();
    const int height     = rowHeight();
    long long to         = from.y;
    if (top < to || height >= viewport().h) {
        to = top;
    } else if (top + height > to + viewport().h) {
        to = top + height - viewport().h;
    }
    if (to != from.y) scrollTo(from.x, static_cast<int>(to), how);
}

void ListView::offsetChanged() {
    // The List view's columns that came into view fit their names: wider or
    // narrower, the content changes size, so it lays out again (unless this
    // is a layout, which goes on from here)
    if (mode_ == ListViewMode::List && !flowing_ && !listMeasuring_ && measureListColumns()) relayout();
    shownRows_ = visibleRows(); // onScrolled follows
    placeEditor(); // It scrolls with its row
    updateHot();
    if (draggedHeader_ >= 0) previewDrop(); // Other columns are under the pointer
    if (rectActive_) updateRect(); // Rows scrolled into the rectangle, or out of it
}

void ListView::keepInView(size_t item, size_t top) {
    if (!placed_ || bounds.w <= 0 || bounds.h <= 0) {
        if (item != kNone) reveal_ = item;
        return;
    }
    // The item that was first in view at the start, as near as it goes, then
    // the focused one into view from there
    if (top != kNone && top < count_) {
        if (!flows()) {
            scrollTo(offset().x, static_cast<int>(std::min<long long>(static_cast<long long>(top) * rowHeight(), INT_MAX)));
        } else {
            const size_t line     = top / flow_.perLine;
            const long long start = line == 0 ? 0 : lineStart(line); // The first with the margin before it
            const int at          = static_cast<int>(std::clamp<long long>(start, 0, INT_MAX));
            if (mode_ == ListViewMode::List) {
                scrollTo(at, 0);
            } else {
                scrollTo(0, at);
            }
        }
    } else {
        scrollTo(0, 0);
    }
    if (item != kNone && item < count_) scrollToRow(item);
}

// --- Selecting by a rectangle ---

VELO_NOINLINE void ListView::armRect(int x, int y, bool ctrl, bool shift) {
    if (single_) return;
    rectArmed_   = true;
    rectFromRow_ = false;
    rectMode_    = shift ? RectMode::Add : ctrl ? RectMode::Toggle : RectMode::Replace;
    rectFrom_    = {x, y};
    rectAnchorX_ = x - rowsLeft(); // Below 0 in the strip left of the columns
    rectAnchorY_ = static_cast<long long>(y) - viewport().y + offset().y;
}

VELO_NOINLINE bool ListView::rectMotion(int x, int y) {
    if (x < kGone || y < kGone) return rectActive_; // Told the pointer is nowhere: the rectangle stays as it is
    if (!rectActive_) {
        const SDL_Point distance = detail::dragDistance();
        if (std::abs(x - rectFrom_.x) <= distance.x && std::abs(y - rectFrom_.y) <= distance.y) return false;
        startRect();
        if (!rectActive_) return false;
    }
    pointer_ = rectPointer_ = {x, y};
    updateRect();
    return true;
}

VELO_NOINLINE void ListView::startRect() {
    rectArmed_ = false;
    if (single_ || isEditing()) return;
    if (rectFromRow_) {
        // From a press on an unselected row: it starts from what a press on
        // the background would have left, and takes the row in itself.
        // rectPrior_ holds what shows now until its first move is applied.
        std::swap(selection_, rectPrior_);
        focused_ = rectPriorFocused_ < count_ ? rectPriorFocused_ : kNone;
        anchor_  = rectPriorAnchor_ < count_ ? rectPriorAnchor_ : kNone;
    }
    rectActive_    = true;
    rectBase_      = selection_; // As the press left it
    rectFocused_   = focused_;
    rectAnchorRow_ = anchor_;
    rectFirst_ = rectLast_ = kNone;
    rectBlock_     = Block();
    edgeScrollDue_ = edgeScrollLast_ = 0;
    edgeCarry_     = {0, 0};
    pendingSelect_ = kNone;
    dragArmed_     = false;
    updateHot(); // No row is under the pointer while it is drawn
    invalidate(false);
}

SDL_Rect ListView::rectInWindow() const {
    const SDL_Rect& view = viewport();
    if (view.w <= 0 || view.h <= 0) return {view.x, view.y, 0, 0};
    // The corner at the press is where its row and column are now, and the
    // other one where the pointer is; either just outside the viewport if it
    // is further out, the one scrolled there, the other held past the edge:
    // that edge of the rectangle isn't drawn
    const int past    = px(2);
    const auto inView = [past](long long at, int start, int length) {
        return static_cast<int>(std::clamp<long long>(at, start - past, start + length - 1 + past));
    };
    const int ax = inView(static_cast<long long>(rowsLeft()) + rectAnchorX_, view.x, view.w);
    const int ay = inView(view.y + rectAnchorY_ - offset().y, view.y, view.h);
    const int bx = inView(rectPointer_.x, view.x, view.w);
    const int by = inView(rectPointer_.y, view.y, view.h);
    return {std::min(ax, bx), std::min(ay, by), std::abs(ax - bx) + 1, std::abs(ay - by) + 1};
}

std::optional<SDL_Rect> ListView::selectionRect() const {
    if (!rectActive_) return std::nullopt;
    const SDL_Rect rect = rectInWindow();
    SDL_Rect shown;
    if (!SDL_GetRectIntersection(&rect, &viewport(), &shown)) return SDL_Rect{viewport().x, viewport().y, 0, 0};
    return shown;
}

// Only called while one is drawn: its callers check, as it is too heavy to
// enter for nothing at every layout and scroll
VELO_NOINLINE void ListView::updateRect() {
    if (!rectActive_) return;
    const SDL_Rect& view = viewport();

    // The rows it touches: those between its top and bottom, if it reaches
    // into the columns. Its far corner is the pointer, no further than the
    // viewport's edge: rows past that are taken in as they scroll into view.
    size_t first = kNone, last = kNone, under = kNone;
    Block block; // In the other views: the cells it touches
    if (count_ > 0 && view.w > 0 && view.h > 0) {
        const int x        = std::clamp(rectPointer_.x, view.x, view.x + view.w - 1) - rowsLeft();
        const long long y  = static_cast<long long>(std::clamp(rectPointer_.y, view.y, view.y + view.h - 1)) - view.y + offset().y;
        const long long top = std::min(rectAnchorY_, y), bottom = std::max(rectAnchorY_, y);
        if (flows()) {
            block = blockTouching(std::min<long long>(rectAnchorX_, x), top, std::max<long long>(rectAnchorX_, x), bottom);
            if (!block.empty()) {
                under = nearestInBlock(x, y, block);
                if (block.from == 0 && block.to == flow_.perLine - 1) { // Whole lines: one range
                    first = block.first * flow_.perLine;
                    last  = std::min((block.last + 1) * flow_.perLine, count_) - 1;
                }
            }
        } else {
            const int height    = rowHeight();
            const size_t topRow = static_cast<size_t>(std::max<long long>(top, 0) / height);
            if (std::min(rectAnchorX_, x) < columnsWidth() && std::max(rectAnchorX_, x) >= 0 && topRow < count_) {
                first = topRow;
                last  = std::min(static_cast<size_t>(std::max<long long>(bottom, 0) / height), count_ - 1);
                under = std::clamp(static_cast<size_t>(std::max<long long>(y, 0) / height), first, last);
            }
        }
    }

    // Applied to the selection it started with. Outside the rows it touched
    // at the last move, the selection is that one still, so only the rows
    // that came in or left since change: adding or toggling a rectangle of a
    // million rows is one range. In the other views, cells of some lines
    // only are a range per line, which takes as long as there are lines.
    bool changed = false;
    const auto whole = [this](const Block& b) { return b.empty() || (b.from == 0 && b.to == flow_.perLine - 1); };
    if (flows() && (!whole(block) || !whole(rectBlock_))) {
        if (!(block == rectBlock_)) changed = applyBlock(block);
    } else if (rectMode_ == RectMode::Replace) {
        changed = first == kNone ? selection_.clear() : selection_.set({first, last});
    } else if (first != rectFirst_ || last != rectLast_) {
        const RowRange now = {first, last}, was = {rectFirst_, rectLast_};
        const RowRange* in  = first != kNone ? &now : nullptr;
        const RowRange* out = rectFirst_ != kNone ? &was : nullptr;
        RowRange parts[2];
        for (int i = 0, n = rowsOutside(out, in, parts); i < n; ++i) { // Left it: back to what they were
            changed |= copyRows(selection_, rectBase_, parts[i], false);
        }
        for (int i = 0, n = rowsOutside(in, out, parts); i < n; ++i) { // Came in
            changed |= rectMode_ == RectMode::Add ? selection_.add(parts[i]) : copyRows(selection_, rectBase_, parts[i], true);
        }
    }
    rectFirst_ = first;
    rectLast_  = last;
    rectBlock_ = block;
    if (rectFromRow_) {
        // Its first move: what changed is against what the press had selected
        changed      = selection_.ranges() != rectPrior_.ranges();
        rectFromRow_ = false;
        rectPrior_.clear();
    }

    // The focused row goes with the pointer's end of it, and Shift goes on from there
    focused_ = under != kNone ? under : rectFocused_;
    anchor_  = under != kNone ? under : rectAnchorRow_;

    updateEdgeScroll();
    invalidate(false);
    if (changed) {
        // Last: it may end the rectangle. After a layout, if this is one.
        notify([this] {
            if (onSelectionChanged) onSelectionChanged();
        });
    }
}

void ListView::updateEdgeScroll() {
    const SDL_FPoint speed = edgeScrollSpeed();
    if (speed.x == 0.0f && speed.y == 0.0f) {
        edgeScrollDue_ = 0;
    } else {
        if (!edgeScrollDue_) {
            edgeScrollDue_  = std::max<Uint64>(SDL_GetTicks(), 1); // At once: it is past the edge to scroll
            edgeScrollLast_ = 0;
            edgeCarry_      = {0, 0};
        }
        startTicking();
    }
}

SDL_FPoint ListView::edgeScrollSpeed() const {
    // A dragged header scrolls sideways only
    const SDL_Point pointer = draggedHeader_ >= 0 ? SDL_Point{headerPointer_.x, viewport().y} : rectPointer_;
    const SDL_Rect& view = viewport();
    const SDL_Point most = maxOffset(), at = offset();
    const float reach    = static_cast<float>(Widget::px(kRectScrollReach));
    const float ratio    = scale();
    // How far the pointer is past the rows' edge on one axis, where they can still scroll that way
    const auto speed = [reach, ratio](int pointer, int start, int length, int offset, int end) {
        const int past = pointer < start ? pointer - start : pointer >= start + length ? pointer - (start + length) + 1 : 0;
        if (past == 0 || (past < 0 ? offset <= 0 : offset >= end)) return 0.0f;
        const float share = std::min(static_cast<float>(std::abs(past)) / reach, 1.0f);
        const float fast  = (kRectScrollSlowest + (kRectScrollFastest - kRectScrollSlowest) * share) * ratio;
        return past < 0 ? -fast : fast;
    };
    if (view.w <= 0 || view.h <= 0) return {0.0f, 0.0f};
    return {speed(pointer.x, view.x, view.w, at.x, most.x), speed(pointer.y, view.y, view.h, at.y, most.y)};
}

void ListView::rebaseRect() {
    rectFromRow_ = false; // One armed on a row starts from what the app set, too
    if (!rectActive_) return;
    rectBase_  = selection_;
    rectFirst_ = rectLast_ = kNone; // Applied again at the next move
    rectBlock_ = Block();
}

// The other views' rectangle over cells of some lines only, or that was
// over them: from rectBlock_ to block, line by line
VELO_NOINLINE bool ListView::applyBlock(const Block& block) {
    const size_t perLine = flow_.perLine;
    const auto onLine    = [this, perLine](const Block& b, size_t line, RowRange& out) {
        if (b.empty() || line < b.first || line > b.last) return false;
        const size_t from = line * perLine + b.from;
        if (from >= count_) return false;
        out = {from, std::min(line * perLine + b.to, count_ - 1)};
        return true;
    };
    if (rectMode_ == RectMode::Replace) {
        RowSelection next;
        for (size_t line = block.first; !block.empty() && line <= block.last; ++line) {
            RowRange range;
            if (onLine(block, line, range)) next.add(range);
        }
        if (next.ranges() == selection_.ranges()) return false;
        selection_ = next;
        return true;
    }
    bool changed      = false;
    const auto update = [&](size_t firstLine, size_t lastLine) {
        for (size_t line = firstLine; line <= lastLine; ++line) {
            RowRange was, now, parts[2];
            const bool had = onLine(rectBlock_, line, was), has = onLine(block, line, now);
            for (int i = 0, n = rowsOutside(had ? &was : nullptr, has ? &now : nullptr, parts); i < n; ++i) {
                changed |= copyRows(selection_, rectBase_, parts[i], false); // Left it: back to what they were
            }
            for (int i = 0, n = rowsOutside(has ? &now : nullptr, had ? &was : nullptr, parts); i < n; ++i) {
                changed |= rectMode_ == RectMode::Add ? selection_.add(parts[i]) : copyRows(selection_, rectBase_, parts[i], true);
            }
        }
    };
    const RowRange before = {rectBlock_.first, rectBlock_.last}, after = {block.first, block.last};
    if (!rectBlock_.empty() && !block.empty() && rectBlock_.from == block.from && rectBlock_.to == block.to) {
        // The same cells across: only the lines that came in or left
        RowRange parts[2];
        for (int i = 0, n = rowsOutside(&before, &after, parts); i < n; ++i) update(parts[i].first, parts[i].last);
        for (int i = 0, n = rowsOutside(&after, &before, parts); i < n; ++i) update(parts[i].first, parts[i].last);
    } else {
        if (!rectBlock_.empty()) update(before.first, before.last);
        RowRange parts[2]; // The lines of block not looked at yet
        for (int i = 0, n = rowsOutside(block.empty() ? nullptr : &after, rectBlock_.empty() ? nullptr : &before, parts); i < n; ++i) {
            update(parts[i].first, parts[i].last);
        }
    }
    return changed;
}

bool ListView::closeRect() {
    rectArmed_ = rectFromRow_ = false;
    if (!rectActive_) return false;
    rectActive_    = false;
    edgeScrollDue_ = 0;
    rectBase_.clear();
    updateHot(); // The pointer is over a row again
    invalidate(false);
    return true;
}

VELO_NOINLINE void ListView::endRect(bool restore, Tell when) {
    rectArmed_ = false;
    if (!rectActive_) return;
    bool changed = false;
    if (restore) {
        changed = selection_.ranges() != rectBase_.ranges();
        if (changed) selection_ = rectBase_;
        focused_ = rectFocused_ < count_ ? rectFocused_ : kNone;
        anchor_  = rectAnchorRow_ < count_ ? rectAnchorRow_ : kNone;
    }
    closeRect();
    if (changed) selectionChanged();
    rectEnded(when);
}

VELO_NOINLINE void ListView::rectEnded(Tell when) {
    if (when == Tell::Now) {
        if (const auto callback = onSelectionRectEnded) callback(); // A copy: it may set another
        return;
    }
    notifyLater([this] {
        if (const auto callback = onSelectionRectEnded) callback();
    });
}

VELO_NOINLINE bool ListView::rectKey(const SDL_KeyboardEvent& key) {
    if (!key.down) return false;
    contextRow_ = focusedRow();
    if (key.key == SDLK_ESCAPE && !(key.mod & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
        endRect(true, Tell::Now);
        return true;
    }
    // The list view's own keys wait: they select too. Shortcuts work, and the
    // scroll keys scroll, the rectangle growing as with the wheel.
    return false;
}

// --- Editing ---

std::optional<size_t> ListView::editingRow() const {
    return editRow_ == kNone ? std::nullopt : std::optional<size_t>(editRow_);
}

bool ListView::beginEdit(size_t row, int column) { return beginEdit(row, column, EditOptions()); }

bool ListView::beginEdit(size_t row, int column, const EditOptions& options) {
    if (column == kFirstColumn) column = flows() ? nameColumn() : firstShownColumn();
    if (flows()) {
        // The box goes over the name, whatever column it edits
        if (row >= count_ || column < 0 || column >= std::max(columnCount(), 1)) return false;
    } else if (row >= count_ || column < 0 || column >= columnCount() || !columns_[column]->visible_) {
        return false;
    }
    Window* host = window();
    if (!host || !host->setFocus(this)) return false;
    if (row == editRow_ && column == editColumn_) return true;

    // Another cell's edit is committed. The app hears of it once the new edit
    // is under way, so that a beginEdit() of its own, for a text it refuses,
    // is the one that stays.
    const size_t oldRow   = editRow_;
    const int oldColumn   = editColumn_;
    const bool hadChanged = isEditing() && editor_ && editor_->getText() != editInitial_;
    std::string oldText;
    if (hadChanged) oldText = editor_->getText();
    const bool wasEditing = isEditing();
    closeEdit();
    forgetSlowClick();
    const bool rect = closeRect(); // A rectangle being drawn goes: the mouse is the box's now
    endHeaderDrag();
    stopSliding();

    TextBox& editor = ensureEditor();
    editRow_        = row;
    editColumn_     = column;
    if (cellPressable) trackBox(); // Not while editing
    if (options.text) {
        editor.setText(*options.text);
    } else {
        editor.setText(cellText ? cellText(row, column) : std::string_view());
    }
    editInitial_      = editor.getText(); // As the box keeps it: one line
    const size_t size = editInitial_.size();
    editor.select(std::min(options.selection.first, size), std::min(options.selection.last, size));
    setFocusOf(editor, isFocused());
    scrollToRow(row);
    placeEditor();
    revealEditor();
    invalidate(false);

    if (hadChanged) {
        editCommitted(oldRow, oldColumn, std::move(oldText), Tell::Now);
    } else if (wasEditing) {
        editUnchanged(oldRow, oldColumn, Tell::Now);
    }
    if (rect) rectEnded(Tell::Now);
    return true;
}

void ListView::commitEdit() { endEdit(true, Tell::Now); }

void ListView::cancelEdit() { endEdit(false, Tell::Now); }

VELO_NOINLINE void ListView::closeEdit() {
    if (!isEditing()) return;
    editRow_     = kNone;
    editColumn_  = -1;
    editPressed_ = false;
    if (editor_) {
        editor_->closeMenu(); // Its commands would edit a box that is gone
        setFocusOf(*editor_, false);
        editor_->handleEvent(pointerFarAway()); // Gives back the I-beam pointer
    }
    updateHot();
    invalidate(false);
}

VELO_NOINLINE void ListView::endEdit(bool commit, Tell when) {
    if (!isEditing()) return;
    const size_t row = editRow_;
    const int column = editColumn_;
    closeEdit();
    if (!commit) {
        editCancelled(row, column);
    } else if (editor_ && editor_->getText() != editInitial_) {
        editCommitted(row, column, editor_->getText(), when);
    } else {
        editUnchanged(row, column, when);
    }
}

VELO_NOINLINE void ListView::editCommitted(size_t row, int column, std::string text, Tell when) {
    if (when == Tell::Now) {
        // A copy: the callback may set another
        if (const auto callback = onEditCommitted) callback(row, column, text);
        return;
    }
    // If the rows are others by then, the text is nobody's any more
    notifyLater([this, row, column, text = std::move(text), version = dataVersion_] {
        if (version != dataVersion_) {
            editCancelled(row, column);
        } else if (const auto callback = onEditCommitted) {
            callback(row, column, text);
        }
    });
}

VELO_NOINLINE void ListView::editCancelled(size_t row, int column) {
    if (const auto callback = onEditCancelled) callback(row, column);
}

VELO_NOINLINE void ListView::editUnchanged(size_t row, int column, Tell when) {
    if (!onEditUnchanged) return;
    if (when == Tell::Now) {
        if (const auto callback = onEditUnchanged) callback(row, column);
        return;
    }
    notifyLater([this, row, column, version = dataVersion_] {
        if (version != dataVersion_) {
            editCancelled(row, column); // As a text would be
        } else if (const auto callback = onEditUnchanged) {
            callback(row, column);
        }
    });
}

// --- The slow second click that asks for an edit ---

VELO_NOINLINE bool ListView::asksForEdit(const SDL_MouseButtonEvent& button, size_t row, SDL_Keymod mods) const {
    // clicks goes on counting through a fast run, wherever it was: only a
    // press that starts one is slow
    if (!onEditRequested || button.clicks > 1 || isEditing() || !onlySelected(row) ||
        (mods & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
        return false;
    }
    // The click that brought the focus, or activated the window, did just
    // that. The window hands both on one after the other; what runs between
    // them (Window::onActivated) may take long, but the press came before it.
    const Uint64 pressed = button.timestamp ? button.timestamp : SDL_GetTicksNS();
    if (!isFocused() || pressed < focusedAt_ + kFocusingNs) return false;
    const int x = toPixel(button.x), y = toPixel(button.y);
    return contains(textRect(row, flows() ? nameColumn() : columnAt(x)), x, y);
}

VELO_NOINLINE SDL_Rect ListView::textRect(size_t row, int column) const {
    const SDL_Rect cell = cellRect(row, column);
    if (cell.w <= 0 || column < 0 || !cellText) return {0, 0, 0, 0};
    if (flows()) return flowTextRect(row, cell);
    const std::string_view text = cellText(row, column);
    if (text.empty()) return {0, 0, 0, 0};
    // As renderRows() lays it out; the whole height of the row counts
    const Sizes& size = sizes();
    const int padding = px(size.cellPadding);
    int before        = 0;
    if (column == firstShownColumn()) {
        before = treeRoom(nodeOf(row)) + (rowIcon ? px(kIconSize) + px(size.iconGap) : 0);
    }
    const int room = cell.w - 2 * padding - before;
    if (room <= 0) return {0, 0, 0, 0};
    const int width = std::min(textWidth(text, font_), room);
    int x           = cell.x + padding + before;
    switch (columns_[column]->alignment_) {
    case ListViewColumn::Alignment::Right:  x += room - width; break;
    case ListViewColumn::Alignment::Center: x += (room - width) / 2; break;
    default: break;
    }
    return {x - px(kTextGrip), cell.y, width + 2 * px(kTextGrip), cell.h};
}

VELO_NOINLINE void ListView::requestEdit() {
    const size_t row = slowRow_;
    const int column = slowColumn_;
    forgetSlowClick();
    // The app may have selected something else meanwhile
    if (row >= count_ || !onlySelected(row) || !isFocused() || !isEnabled() || isEditing() || held_) return;
    if (const auto callback = onEditRequested) callback(row, column); // A copy: it may set another
}

SDL_Rect ListView::editorRect() const {
    SDL_Rect shown;
    if (!isEditing() || !editor_ || !SDL_GetRectIntersection(&editor_->bounds, &viewport(), &shown)) return {0, 0, 0, 0};
    return shown;
}

VELO_NOINLINE void ListView::placeEditor() {
    if (!isEditing() || !editor_) return;
    arrangeEditor();
    // It may have come under the pointer, or left it, without the pointer
    // moving: the I-beam shows, or goes, at once
    if (editPressed_) return; // Its own until the release
    SDL_Event motion = pointerFarAway();
    if (overEditor(pointer_.x, pointer_.y)) {
        motion.motion.x = static_cast<float>(pointer_.x);
        motion.motion.y = static_cast<float>(pointer_.y);
    }
    editor_->handleEvent(motion);
}

void ListView::arrangeEditor() {
    if (flows()) {
        placeFlowEditor();
        return;
    }
    const SDL_Rect cell = cellRect(editRow_, editColumn_);
    if (cell.w <= 0 || cell.h <= 0) {
        editor_->arrange({0, 0, 0, 0}); // Its row is out of view
        return;
    }
    const Sizes& size   = sizes();
    const SDL_Rect view = viewport();
    const bool icon     = rowIcon && editColumn_ == firstShownColumn();
    const int insetX = px(size.shadeInsetX), insetY = px(size.shadeInsetY);
    const int padding = px(size.editPadding);

    // Its text where the cell's is: after the icon, and on the same line
    const int tree  = editColumn_ == firstShownColumn() ? treeRoom(nodeOf(editRow_)) : 0;
    const int textX = cell.x + px(size.cellPadding) + tree + (icon ? px(kIconSize) + px(size.iconGap) : 0);
    const int x     = textX - padding;
    int y = cell.y + insetY, h = std::max(cell.h - 2 * insetY, 1);
    if (const int line = editor_->lineHeight(); line > 0) {
        // The box centers its line of text, so it reaches as far above the
        // cell's text as below it: inside the row's shading, or where that
        // leaves the text less than the box's border and a pixel, the row
        const int textY = cell.y + cell.h / 2 - line / 2;
        auto margin     = [&](int inset) {
            return std::min(textY - (cell.y + inset), cell.y + cell.h - inset - (textY + line));
        };
        int around = margin(insetY);
        if (around < px(2)) around = std::max(around, margin(0));
        y = textY - around;
        h = std::max(line + 2 * around, 1);
    }

    // As wide as the cell, or as its text needs, inside the viewport
    const int needs = textWidth(editor_->getText(), font_) + 2 * padding + hairline() + px(kEditSlack);
    int right       = std::max(cell.x + cell.w - insetX, x + needs);
    right           = std::min(right, view.x + view.w - insetX);
    editor_->arrange({x, y, std::max(right - x, px(kEditMinWidth)), h});
}

VELO_NOINLINE void ListView::revealEditor() {
    if (!isEditing() || !editor_ || !placed_) return;
    scrollToRow(editRow_);
    if (flows()) { // Its cell is in view: so is the box, but for a name that grew past the view
        if (editor_->bounds.h > 0) bringIntoView(editor_->bounds);
        return;
    }
    // Sideways, as little as it takes to show its cell, from the left if it
    // is wider than the view; the leftmost column's with the strip before it
    SDL_Rect cell = headerRect(editColumn_);
    if (editColumn_ == leftmostColumn()) {
        cell.x -= insetPixels();
        cell.w += insetPixels();
    }
    const SDL_Rect view = viewport();
    int dx              = 0;
    if (cell.x < view.x) {
        dx = cell.x - view.x;
    } else if (cell.x + cell.w > view.x + view.w) {
        dx = std::min(cell.x + cell.w - (view.x + view.w), cell.x - view.x);
    }
    if (dx != 0) scrollBy(dx, 0);
}

VELO_NOINLINE bool ListView::editKey(const SDL_KeyboardEvent& key) {
    if (!editor_) return false;
    if (!key.down) return editor_->handleKey(key);
    if (!(key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
        switch (key.key) {
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            if (!key.repeat) endEdit(true, Tell::Now);
            return true;
        case SDLK_ESCAPE:
            endEdit(false, Tell::Now);
            return true;
        case SDLK_TAB:
            if (!onEditTabbed) break; // The window's, which moves the focus
            if (const auto callback = onEditTabbed; !key.repeat) {
                callback(editRow_, editColumn_, key.mod & SDL_KMOD_SHIFT ? -1 : 1);
            }
            return true;
        default:
            break;
        }
    }
    switch (key.key) {
    case SDLK_UP:
    case SDLK_DOWN:
    case SDLK_PAGEUP:
    case SDLK_PAGEDOWN:
        // Not the list view's while editing, nor a scroll viewer's around it
        if (!(key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI))) return true;
        break;
    default:
        break;
    }
    if (!editor_->handleKey(key)) return false; // Tab, menu keys and shortcuts work as usual
    revealEditor(); // The caret moved or the text changed: where the user can see it
    return true;
}

bool ListView::handleTextInput(std::string_view input) {
    if (isEditing()) {
        if (!editor_ || !editor_->handleTextInput(input)) return false;
        revealEditor();
        return true;
    }
    // Type-ahead, unless its key types nothing or a rectangle is drawn. It
    // goes by the time of the key press the text follows; text with none,
    // as more from an input method, by the time it comes.
    if (rectActive_ || !keyTypes_) return false;
    const Uint64 now = keyAt_ ? std::exchange(keyAt_, 0) : SDL_GetTicksNS();
    return typeAhead(input, now);
}

SDL_Rect ListView::textInputArea() const {
    if (const SDL_Rect box = editorRect(); box.w > 0) return box;
    // Where an input method shows what is being typed: the focused row, or
    // the top left
    SDL_Rect row = focused_ != kNone ? rowRect(focused_) : SDL_Rect{0, 0, 0, 0}, shown;
    if (row.h > 0 && SDL_GetRectIntersection(&row, &viewport(), &shown)) return shown;
    const SDL_Rect view = viewport().h > 0 ? viewport() : bounds;
    return {view.x, view.y, 0, 0};
}

Uint64 ListView::nextTick() const {
    const Uint64 glide = ScrollViewer::nextTick();
    // The edit box's caret, or a rectangle or header held past an edge; 0 is never
    const Uint64 other = isEditing() && editor_ ? editor_->nextTick() : edgeScrolls() ? edgeScrollDue_ : 0;
    Uint64 next = 0; // The soonest
    for (const Uint64 due : {glide, other, slideDue_, slowDue_, iconsDue_}) {
        if (due && (!next || due < next)) next = due;
    }
    return next;
}

bool ListView::tick(Uint64 now) {
    bool dirty = ScrollViewer::tick(now);
    if (isEditing() && editor_) dirty |= editor_->tick(now);
    if (slideDue_ && now >= slideDue_) dirty |= slide(now);
    if (edgeScrolls() && edgeScrollDue_ && now >= edgeScrollDue_) {
        const SDL_FPoint speed = edgeScrollSpeed();
        if (speed.x == 0.0f && speed.y == 0.0f) {
            edgeScrollDue_ = 0; // As far as it goes; a move starts it again
        } else {
            const Uint64 stepMs  = detail::displayFrameMs(window());
            const Uint64 elapsed = edgeScrollLast_ ? std::min<Uint64>(now - edgeScrollLast_, 100) : stepMs;
            edgeCarry_.x += speed.x * static_cast<float>(elapsed) / 1000.0f;
            edgeCarry_.y += speed.y * static_cast<float>(elapsed) / 1000.0f;
            const int dx = static_cast<int>(edgeCarry_.x), dy = static_cast<int>(edgeCarry_.y);
            edgeCarry_.x -= static_cast<float>(dx);
            edgeCarry_.y -= static_cast<float>(dy);
            edgeScrollLast_ = now;
            edgeScrollDue_  = now + stepMs;
            // Last: the rows that scroll in are selected (offsetChanged()), and
            // onSelectionChanged may end the rectangle
            if (dx || dy) dirty |= scrollBy(dx, dy);
        }
    }
    if (iconsDue_ && now >= iconsDue_) {
        iconsDue_ = 0;
        iconZoom_ = zoom_;
        updateIconPixels();
        dirty = true;
    }
    if (slowDue_ && now >= slowDue_) requestEdit(); // Last: the app may do anything
    return dirty;
}

void ListView::focusChanged(bool focused) {
    invalidate(false);
    if (focused) focusedAt_ = SDL_GetTicksNS();
    forgetSlowClick();
    if (!focused && held_) {
        const Window* host = window();
        if (!host || !host->isActive()) held_ = 0; // Deactivated: the release may go elsewhere
        if (cellPressable) trackBox();
    }
    // The window is deactivated or the focus moved on: the release may never come
    if (!focused && (rectArmed_ || rectActive_)) endRect(false, Tell::Later);
    if (!focused) endHeaderDrag();
    if (!isEditing()) return;
    if (focused) {
        if (editor_) setFocusOf(*editor_, true); // The window is active again, with an edit begun meanwhile
    } else {
        endEdit(true, Tell::Later); // The window is in the middle of moving the focus
    }
}

void ListView::closePopup() {
    forgetSlowClick();
    // A menu or a dialog opens, unless it is the box's own menu
    if (isEditing() && (!editor_ || !editor_->isMenuOpen())) endEdit(true, Tell::Later);
    if (rectArmed_ || rectActive_) endRect(false, Tell::Later);
    endHeaderDrag();
}

Widget* ListView::contextTargetAt(int x, int y) {
    return overEditor(x, y) && editor_ ? static_cast<Widget*>(editor_.get()) : this;
}

VELO_NOINLINE bool ListView::pressedEditing(const SDL_MouseButtonEvent& button) {
    const int x = toPixel(button.x), y = toPixel(button.y);
    const bool left = button.button == SDL_BUTTON_LEFT;
    if (overEditor(x, y) && editor_) {
        presses_.forget(); // Not a press on a row
        SDL_Event press;
        press.button = button;
        editor_->handleEvent(press);
        if (left) editPressed_ = true;
        return true;
    }
    // The bars scroll, the box with its row
    if (left && contains(bounds, x, y) && overBar(x, y)) return pressed(button);
    // Anywhere else commits, and the press does what it does: here, select a row
    endEdit(true, Tell::Later);
    pressed(button);
    return true;
}

// --- Type-ahead ---

std::optional<size_t> ListView::findPrefix(std::string_view text, size_t startRow) {
    if (count_ == 0) return std::nullopt;
    startRow %= count_;
    if (onFindPrefix) {
        const std::optional<size_t> found = onFindPrefix(text, startRow);
        return found && *found < count_ ? found : std::nullopt;
    }
    const int column = flows() ? nameColumn() : firstShownColumn();
    if (column < 0 || !cellText) return std::nullopt;
    for (size_t i = 0; i < count_; ++i) {
        const size_t row = startRow + i < count_ ? startRow + i : startRow + i - count_;
        if (startsWith(cellText(row, column), text)) return row;
    }
    return std::nullopt;
}

bool ListView::typing(Uint64 now) const {
    return !typed_.empty() && now - typedAt_ <= static_cast<Uint64>(kTypeAheadTime) * 1000000;
}

VELO_NOINLINE bool ListView::typeAhead(std::string_view input, Uint64 now) {
    // ASCII letters in lowercase, the rest as typed; no control characters
    std::string text;
    for (const char c : input) {
        if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7F) text += lowerAscii(c);
    }
    if (text.empty()) return false;
    const bool fresh = !typing(now);
    typedAt_         = now;
    if (fresh) {
        typed_ = std::move(text);
    } else {
        typed_ += text;
    }
    // A new search goes on from the row after the focused one; more of the
    // same search may still be the focused row
    const size_t next           = focused_ == kNone ? 0 : focused_ + 1;
    std::optional<size_t> found = findPrefix(typed_, fresh || focused_ == kNone ? next : focused_);
    // Failing that, a character typed again goes on to the next row that
    // starts with it
    if (!found && oneCharOver(typed_)) {
        const std::string once = typed_.substr(0, charLength(typed_));
        found                  = findPrefix(once, next);
    }
    if (found) moveFocus(*found, Move::Select);
    return true;
}

// --- Keys ---

bool ListView::handleKey(const SDL_KeyboardEvent& key) {
    if (key.down) forgetSlowClick();
    if (key.down) { // For the text input that follows
        keyAt_    = key.timestamp ? key.timestamp : SDL_GetTicksNS();
        keyTypes_ = keyTypes(key);
    }
    if (rectActive_) return rectKey(key); // Esc gives up the rectangle
    if (draggedHeader_ >= 0 && key.down && key.key == SDLK_ESCAPE) {
        endHeaderDrag();
        return true;
    }
    if (isEditing()) {
        if (key.down) contextRow_ = focusedRow();
        return editKey(key);
    }
    if (!key.down) return false;
    // A context menu opened by this key, or a shortcut of it, is for the focused row
    contextRow_ = focusedRow();
    if ((key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI)) || count_ == 0) return false;

    const bool ctrl = (key.mod & SDL_KMOD_CTRL) != 0, shift = (key.mod & SDL_KMOD_SHIFT) != 0;
    const Move how  = shift ? Move::Extend : ctrl ? Move::FocusOnly : Move::Select;
    const size_t at = caret(), last = count_ - 1;
    const size_t page = static_cast<size_t>(pageRows());
    auto go = [&](size_t row) {
        moveFocus(row, how);
        return true; // Also at either end: nothing around scrolls instead
    };
    if (flows()) { // In two dimensions
        // With no focused item yet, the arrows and pages go to the first one
        const size_t to   = flowMove(key.key, at);
        const bool toEnds = key.key == SDLK_HOME || key.key == SDLK_END;
        if (to != kNone) return go(focused_ == kNone && !toEnds ? 0 : to);
    }
    if (treeKey(key)) return true;
    switch (key.key) {
    case SDLK_UP:       return go(focused_ == kNone ? 0 : at > 0 ? at - 1 : 0);
    case SDLK_DOWN:     return go(focused_ == kNone ? 0 : std::min(at + 1, last));
    case SDLK_HOME:     return go(0);
    case SDLK_END:      return go(last);
    case SDLK_PAGEUP:   return go(at > page ? at - page : 0);
    case SDLK_PAGEDOWN: return go(std::min(at + page, last));
    case SDLK_LEFT:
    case SDLK_RIGHT:
        return !ctrl && !shift && ScrollViewer::scrollByKey(key);
    case SDLK_A:
        if (!ctrl) break;
        if (shift || single_) return false;
        if (selection_.set({0, last})) selectionChanged();
        if (focused_ != kNone) scrollToRow(focused_, Scroll::Smooth);
        return true;
    case SDLK_SPACE: {
        if (!ctrl && typing(keyAt_)) return true; // Part of a name being typed: its text follows
        keyTypes_      = false;                   // It selects instead: its text isn't typed
        focused_       = at;
        pendingSelect_ = kNone;
        bool changed   = false;
        if (!ctrl) {
            changed = selection_.set({at, at});
        } else if (single_) {
            changed = selection_.contains(at) ? selection_.clear() : selection_.set({at, at});
        } else {
            changed = selection_.toggle(at);
        }
        anchor_ = at;
        scrollToRow(at, Scroll::Smooth);
        invalidate(false);
        if (changed) selectionChanged();
        return true;
    }
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (ctrl || shift || focused_ == kNone || !onItemInvoked) return false; // Left for the default button
        if (!key.repeat) onItemInvoked(focused_);
        return true;
    default:
        break;
    }
    return !ctrl && typesText(key); // Its text follows, for type-ahead
}

// --- Mouse ---

bool ListView::updateHot() {
    const bool free    = resizing_ < 0 && !edgeScrolls() && !overBar(pointer_.x, pointer_.y) && !draggingBar();
    const int divider  = free ? dividerAt(pointer_.x, pointer_.y) : -1;
    const int header   = free && divider < 0 ? headerAt(pointer_.x, pointer_.y) : -1;
    const size_t row   = free ? rowIndexAt(pointer_.x, pointer_.y) : kNone;
    bool changed       = row != hotRow_ || header != hotHeader_;
    hotRow_            = row;
    hotHeader_         = header;
    if (divider != hotDivider_) {
        hotDivider_ = divider;
        updateCursor();
    }
    if (cellPressable) changed |= trackBox();
    return changed;
}

// --- The outline of a cell a press would be taken on ---

ListView::BoxTarget ListView::boxTarget() const {
    if (!cellPressable || held_ || dragArmed_ || rectArmed_ || rectActive_ || resizing_ >= 0 || pressedHeader_ >= 0 ||
        isEditing() || draggingBar() || !isEnabled()) {
        return {};
    }
    const Window* host = window();
    if (!host || !host->isActive() || overBar(pointer_.x, pointer_.y)) return {};
    const size_t row = rowIndexAt(pointer_.x, pointer_.y);
    if (row == kNone || overChevron(row, pointer_.x, pointer_.y)) return {};
    BoxTarget target;
    target.row    = row;
    target.column = flows() ? -1 : columnAt(pointer_.x);
    target.mods   = SDL_GetModState();
    return target;
}

VELO_NOINLINE bool ListView::trackBox() {
    const BoxTarget now = boxTarget();
    if (now == boxTarget_) return false;
    boxTarget_ = now;
    invalidate(false);
    return true;
}

bool ListView::boxShown() const {
    if (!cellPressable || boxTarget_.row == kNone || boxTarget_.row >= count_) return false;
    if (!boxFresh_ || boxAsked_ != boxTarget_) {
        boxAsked_ = boxTarget_;
        boxFresh_ = true;
        CellAt cell;
        cell.row    = boxTarget_.row;
        cell.column = boxTarget_.column;
        cell.mods   = boxTarget_.mods;
        boxAnswer_  = cellPressable(cell);
    }
    return boxAnswer_;
}

void ListView::boxStale(size_t first, size_t last) {
    if (!boxFresh_ || boxAsked_.row < first || boxAsked_.row > last) return;
    boxFresh_ = false; // Asked again: the answer may go with the row's data
    if (boxTarget_.row != kNone) invalidate(false);
}

std::optional<std::pair<size_t, int>> ListView::pressableCell() const {
    if (!boxShown()) return std::nullopt;
    return std::make_pair(boxTarget_.row, boxTarget_.column);
}

void ListView::drawBox(RenderContext& ctx, SDL_Rect text, const SDL_Rect& cell) const {
    // A little room round the text, inside the cell
    const int padX = px(4), padY = px(2), line = hairline();
    const SDL_Rect around = {text.x - padX, text.y - padY, text.w + 2 * padX, text.h + 2 * padY};
    SDL_Rect box;
    if (!SDL_GetRectIntersection(&around, &cell, &box) || box.w <= 2 * line || box.h <= 2 * line) return;
    const int radius = std::min(px(ctx.theme.cornerRadius), box.h / 2);
    strokeRoundedRect(ctx.renderer, box, radius, ctx.theme.accentNormal, line);
}

void ListView::resizeColumn(int column, int width) { columns_[column]->setWidth(width); }

bool ListView::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        if (x < kGone || y < kGone) { // Let go of (Widget::letGo()): no release comes
            held_ = 0;
            if (!slowDue_) forgetSlowClick();
        }
        if (dragArmed_) {
            const SDL_Point distance = detail::dragDistance();
            if ((std::abs(x - dragFrom_.x) > distance.x || std::abs(y - dragFrom_.y) > distance.y) && startDrag()) {
                return true; // The drag has the pointer from here on
            }
        }
        if ((rectArmed_ || rectActive_) && rectMotion(x, y)) return true; // The rectangle has it
        if (pressedHeader_ >= 0 && headerMotion(x, y)) return true;
        pointer_ = {x, y};
        if (isEditing() && editor_) {
            // The I-beam over the box, and a selection being dragged
            const bool dragged = editPressed_ && editor_->handleEvent(e);
            if (!editPressed_) editor_->handleEvent(overEditor(x, y) ? e : pointerFarAway());
            if (editPressed_) return dragged;
        }
        if (resizing_ >= 0) {
            resizeColumn(resizing_, resizeWidth_ + static_cast<int>(std::lround((x - resizeFrom_) / itemScale())));
            return true;
        }
        const bool dirty = ScrollViewer::handleEvent(e); // The bars
        return updateHot() || dirty;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        // Another press ends a rectangle, as it is drawn, and does what it does
        if (rectActive_ && (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT)) {
            endRect(false, Tell::Now);
        }
        endHeaderDrag();
        forgetSlowClick(); // It was the first of a double-click, or the user does something else
        if (contains(bounds, toPixel(e.button.x), toPixel(e.button.y))) held_ |= SDL_BUTTON_MASK(e.button.button);
        const bool dirty = isEditing() ? pressedEditing(e.button) : pressed(e.button);
        return (cellPressable && trackBox()) || dirty;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (e.button.button == (dragRight_ ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT)) dragArmed_ = false;
        if (held_ & SDL_BUTTON_MASK(e.button.button)) {
            held_ &= ~SDL_BUTTON_MASK(e.button.button);
            if (cellPressable) trackBox(); // Once the release is dealt with, at the next repaint
        }
        if (e.button.button != SDL_BUTTON_LEFT) return false;
        if (slowRow_ != kNone && !slowDue_) {
            // Released where it was pressed: it waits for the press that would make it a double-click
            const SDL_Point reach = detail::dragDistance();
            if (std::abs(toPixel(e.button.x) - slowFrom_.x) <= reach.x &&
                std::abs(toPixel(e.button.y) - slowFrom_.y) <= reach.y) {
                slowDue_ = std::max<Uint64>(SDL_GetTicks() + detail::doubleClickTime(), 1);
            } else {
                forgetSlowClick();
            }
        }
        rectArmed_ = false;
        if (rectActive_) {
            endRect(false, Tell::Now); // Wherever it is released: the selection stays as drawn
            return true;
        }
        if (editPressed_) {
            editPressed_ = false;
            if (editor_) editor_->handleEvent(e); // Ends its drag
            return updateHot();
        }
        if (draggingBar()) {
            const bool dirty = ScrollViewer::handleEvent(e);
            return updateHot() || dirty;
        }
        return released(toPixel(e.button.x), toPixel(e.button.y));
    }
    case SDL_EVENT_MOUSE_WHEEL:
        forgetSlowClick();
        if (mode_ == ListViewMode::List && e.wheel.x == 0.0f && !(SDL_GetModState() & SDL_KMOD_CTRL)) {
            // The List view scrolls sideways only: the wheel turned down goes right
            SDL_Event sideways = e;
            sideways.wheel.x   = -e.wheel.y;
            sideways.wheel.y   = 0.0f;
            return ScrollViewer::handleEvent(sideways);
        }
        return ScrollViewer::handleEvent(e);
    default:
        return ScrollViewer::handleEvent(e);
    }
}

VELO_NOINLINE bool ListView::pressed(const SDL_MouseButtonEvent& button) {
    const int x = toPixel(button.x), y = toPixel(button.y);
    if (!contains(bounds, x, y)) return false;
    const bool left = button.button == SDL_BUTTON_LEFT;
    // Only a left press on a row or a column's border pairs with the next one
    // into a double-click; any other press breaks the run
    if (!left) presses_.forget();
    if (left && overBar(x, y)) {
        presses_.forget();
        SDL_Event event;
        event.button = button;
        return ScrollViewer::handleEvent(event);
    }
    if (!left && button.button != SDL_BUTTON_RIGHT) return false;
    rectArmed_ = false;
    const bool header = inHeader(x, y);
    if (!left && header && headerMenu_) {
        // The header's menu opens on release, for this column, and the rows stay as they are
        const int divider = dividerAt(x, y);
        const int column  = divider >= 0 ? divider : columnAt(x);
        contextColumn_    = column >= 0 ? std::optional<int>(column) : std::nullopt;
        return false;
    }
    if (!left) contextRow_.reset(); // Unless it is on a row: the menu is for none

    if (header) {
        if (!left) return false;
        if (const int divider = dividerAt(x, y); divider >= 0) {
            if (presses_.press(button.clicks, {kNone, divider})) {
                resizing_ = -1;
                const int before = columns_[divider]->width_;
                autoSizeColumn(divider);
                const int width = columns_[divider]->width_;
                if (width != before && onColumnResized) onColumnResized(divider, width);
                return true;
            }
            resizing_    = divider;
            resizeFrom_  = x;
            resizeWidth_ = columns_[divider]->width_;
            updateHot();
            updateCursor();
            return true;
        }
        presses_.forget();
        pressedHeader_ = headerAt(x, y);
        headerArmed_   = pressedHeader_ >= 0;
        headerFrom_    = {x, y};
        headerGrab_    = pressedHeader_ >= 0 ? x - headerRect(pressedHeader_).x : 0;
        return pressedHeader_ >= 0;
    }
    if (!contains(viewport(), x, y)) { // The corner between the bars
        presses_.forget();
        return false;
    }

    const SDL_Keymod mods = SDL_GetModState();
    const bool ctrl = (mods & SDL_KMOD_CTRL) != 0, shift = (mods & SDL_KMOD_SHIFT) != 0;
    const size_t row = rowIndexAt(x, y);
    dragArmed_       = false;
    if (!left) {
        // The context menu opens on release: for this row, among the selected
        // rows or alone, or for none
        contextRow_    = row == kNone ? std::nullopt : std::optional<size_t>(row);
        pendingSelect_ = kNone;
        bool changed   = false;
        if (row == kNone) {
            changed = selection_.clear();
        } else {
            if (!selection_.contains(row)) {
                changed = selection_.set({row, row});
                anchor_ = row;
            }
            focused_ = row;
        }
        invalidate(false);
        if (changed) selectionChanged();
        if (onDragStarting && row < count_ && selection_.contains(row)) { // Unless a callback changed the rows
            dragArmed_ = dragRight_ = true;
            dragFrom_  = {x, y};
            dragRow_   = row;
        }
        return true;
    }
    if (row == kNone) {
        // The background, below the last row or right of the last column
        pendingSelect_ = kNone;
        presses_.forget();
        if (!ctrl && !shift && selection_.clear()) selectionChanged();
        armRect(x, y, ctrl, shift); // Dragged from here, it draws a rectangle
        return true;
    }
    if (overChevron(row, x, y)) {
        // Expands or collapses the row, and leaves the selection as it is
        pendingSelect_ = kNone;
        presses_.forget();
        requestExpand(row, !nodeOf(row).expanded);
        return true;
    }
    const bool again       = presses_.press(button.clicks, {row, -1}); // The second press of a double-click
    const unsigned version = dataVersion_;
    const bool slow        = asksForEdit(button, row, mods); // Before the press selects the row
    if (onItemPressed) {
        // The app may take it: then nothing more happens until the release,
        // which does nothing either
        ItemPress press;
        press.row    = row;
        press.column = flows() ? -1 : columnAt(x);
        press.mods   = mods;
        press.clicks = again ? 2 : 1;
        press.at     = {x, y};
        if (const auto callback = onItemPressed; callback(press)) { // A copy: it may set another
            pendingSelect_ = kNone;
            dragArmed_ = rectArmed_ = rectFromRow_ = false;
            invalidate(false);
            return true;
        }
        if (row >= count_) return true; // The callback took the row away
    }
    // setRectFromUnselected(): dragged from a row that isn't selected, it
    // draws a rectangle, from what a press on the background would have left
    const bool fromRow = rectFromUnselected_ && !single_ && !again && !selection_.contains(row);
    if (fromRow) {
        if (ctrl || shift) {
            rectPrior_ = selection_;
        } else {
            rectPrior_.clear();
        }
        rectPriorFocused_ = focused_;
        rectPriorAnchor_  = anchor_;
        rectFromRow_      = true; // Until the app sets the selection itself (rebaseRect())
    }
    pressRow(row, ctrl, shift);
    if (fromRow) {
        // Unless a callback changed the rows or began an edit: then it is a press as ever
        const bool prior = std::exchange(rectFromRow_, false);
        if (version == dataVersion_ && row < count_ && !isEditing()) {
            armRect(x, y, ctrl, shift);
            rectFromRow_ = prior && rectArmed_;
            if (rectArmed_) return true; // No drag from it
        }
    }
    // Unless a callback changed the rows meanwhile
    if (again && !ctrl && !shift && rowNode && row < count_ && focused_ == row) {
        if (const RowNode node = nodeOf(row); node.expandable) requestExpand(row, !node.expanded);
    }
    if (again && !ctrl && row < count_ && focused_ == row && onItemInvoked) onItemInvoked(row);
    // A press on a row that is selected now may become a drag of the selection
    if (!again && onDragStarting && row < count_ && selection_.contains(row)) {
        dragArmed_ = true;
        dragRight_ = false;
        dragFrom_  = {x, y};
        dragRow_   = row;
    }
    if (slow && version == dataVersion_) { // The release starts its wait
        slowRow_    = row;
        slowColumn_ = flows() ? nameColumn() : columnAt(x);
        slowFrom_   = {x, y};
    }
    return true;
}

// The pointer moved further than the system's drag distance from where a
// press on a row went down
VELO_NOINLINE bool ListView::startDrag() {
    dragArmed_ = false;
    if (!onDragStarting || !window()) return false;
    const bool right       = dragRight_;
    const unsigned version = dataVersion_;
    std::optional<DragData> data = onDragStarting(right);
    if (!data) return false; // Refused: the press goes on as a press

    // What follows the pointer: the pressed row as it is drawn, and how many rows go with it
    detail::DragImageSpec image;
    std::shared_ptr<const Image> icon; // Alive while the image is made
    const size_t row = version == dataVersion_ && dragRow_ < count_ ? dragRow_ : kNone;
    if (row != kNone) {
        const int column = flows() ? nameColumn() : firstShownColumn();
        const RowSlot* slot = slotOf(row);
        icon       = slot && slot->iconAsked ? slot->icon : rowIcon ? rowIcon(row, iconPixels()) : nullptr;
        image.icon = icon.get();
        if (cellText && column >= 0) {
            const std::string_view text = cellText(row, column);
            image.text.assign(text.data(), text.size());
        }
    }
    image.count = std::max<size_t>(selection_.count(), 1);
    image.font  = font_;
    if (!detail::DragSession::begin(*this, std::move(*data), right, dragFrom_, image)) return false;
    forgetSlowClick();
    pendingSelect_ = kNone; // The release belongs to the drag: the selection stays
    return true;
}

// --- The drop target ---

std::optional<size_t> ListView::dropRow() const {
    return dropRow_ == kNone ? std::nullopt : std::optional<size_t>(dropRow_);
}

void ListView::setDropRow(size_t row) {
    if (row == dropRow_) return;
    dropRow_ = row;
    invalidate(false);
}

velo::DropFeedback ListView::dragOver(const DragOver& drag) {
    DropFeedback feedback;
    if (onDragOver) feedback = onDragOver(drag);
    const bool refused = detail::single(feedback.effect, drag.allowed) == DropEffect::None; // Shows no target
    setDropRow(!refused && feedback.row && *feedback.row < count_ ? *feedback.row : kNone);
    return feedback; // Without the row
}

void ListView::dragLeave() {
    setDropRow(kNone);
    if (onDragLeave) onDragLeave();
}

DropResult ListView::drop(const DragOver& drag, DropEffect effect) {
    DropResult result;
    if (onDrop) result = onDrop(drag, effect);
    setDropRow(kNone);
    return result;
}

void ListView::dragFinished(const DropResult& result) {
    if (onDragFinished) onDragFinished(result);
}

VELO_NOINLINE bool ListView::released(int x, int y) {
    bool dirty = false;
    if (resizing_ >= 0) {
        const int column = std::exchange(resizing_, -1);
        updateHot();
        updateCursor();
        const int width = columns_[column]->width_;
        if (width != resizeWidth_ && onColumnResized) onColumnResized(column, width);
        return true;
    }
    if (draggedHeader_ >= 0) {
        if (x < kGone || y < kGone) { // Let go of (Widget::letGo()), not dropped
            endHeaderDrag();
        } else {
            headerPointer_ = {x, y};
            dropHeader();
        }
        return true;
    }
    if (pressedHeader_ >= 0) {
        const int column = std::exchange(pressedHeader_, -1);
        if (headerAt(x, y) == column && dividerAt(x, y) < 0 && onHeaderClicked) onHeaderClicked(column);
        return true;
    }
    if (pendingSelect_ != kNone) {
        const size_t row = std::exchange(pendingSelect_, kNone);
        if (rowIndexAt(x, y) == row) {
            const bool changed = !pendingToggle_ ? selection_.set({row, row})
                                 : single_       ? selection_.clear()
                                                 : selection_.toggle(row);
            if (changed) selectionChanged();
        }
        dirty = true;
    }
    return dirty;
}

// --- Context menus and tooltips ---

SDL_Rect ListView::contextAnchor() const {
    if (const SDL_Rect box = editorRect(); box.w > 0) return box; // Shift+F10 opens the box's menu
    SDL_Rect row = focused_ != kNone ? rowRect(focused_) : SDL_Rect{0, 0, 0, 0}, shown;
    if (row.h > 0 && SDL_GetRectIntersection(&row, &viewport(), &shown)) return shown;
    return viewport().h > 0 ? viewport() : bounds;
}

const std::string& ListView::toolTipAt(int x, int y, Uint64& part) {
    // Parts: 1 + column for a header, and from 1024 on a row, plus 1 + column
    // for one of its cells
    part = 0;
    if (edgeScrolls()) {
        static const std::string none; // Nothing shows while a rectangle is drawn or a header dragged
        return none;
    }
    if (overEditor(x, y)) return toolTip(); // Not the cell's under it
    if (flows()) {
        // The item's own, or its whole name where it is cut short; a part per item
        const size_t row = rowIndexAt(x, y);
        if (row == kNone || (row == focused_ && showsWholeName())) return toolTip(); // Its name shows whole
        const Uint64 rowPart = (static_cast<Uint64>(row) + 1) * 1024;
        if (tipPart_ != rowPart && tipMiss_ != rowPart) findToolTip(row, -1, rowPart, rowPart);
        if (tipPart_ != rowPart) return toolTip();
        part = tipPart_;
        return tip_;
    }
    if (inHeader(x, y)) {
        const int column = dividerAt(x, y) < 0 ? columnAt(x) : -1;
        if (column < 0 || !columns_[column]->headerCut_) return toolTip();
        part = static_cast<Uint64>(column) + 1;
        return columns_[column]->header_;
    }
    const size_t row = rowIndexAt(x, y);
    if (row == kNone) return toolTip();
    const int column      = columnAt(x);
    const Uint64 rowPart  = (static_cast<Uint64>(row) + 1) * 1024;
    const Uint64 cellPart = rowPart + static_cast<Uint64>(column + 1);
    // As found before: the pointer moved within it. Not a row's, over another
    // cell, which can have its own.
    if (tipPart_ == cellPart || (tipPart_ == rowPart && (!cellToolTip || column == tipColumn_))) {
        part = tipPart_;
        return tip_;
    }
    if (tipMiss_ != cellPart) {
        findToolTip(row, column, rowPart, cellPart);
        tipColumn_ = column;
    }
    if (tipPart_ == rowPart || tipPart_ == cellPart) {
        part = tipPart_;
        return tip_;
    }
    return toolTip();
}

// Sets tip_ and tipPart_ for a cell, or tipMiss_ if it has no tooltip
VELO_NOINLINE void ListView::findToolTip(size_t row, int column, Uint64 rowPart, Uint64 cellPart) {
    tipPart_ = 0;
    tipMiss_ = cellPart;
    if (cellToolTip && column >= 0) { // None in the views without columns
        const std::string_view text = cellToolTip(row, column);
        if (!text.empty()) {
            tip_.assign(text.data(), text.size());
            tipPart_ = cellPart;
            return;
        }
    }
    if (rowToolTip) {
        const std::string_view text = rowToolTip(row);
        if (!text.empty()) {
            tip_.assign(text.data(), text.size());
            tipPart_ = rowPart;
            return;
        }
    }
    if (flows()) {
        // The whole name, where it was drawn cut short and doesn't show whole now
        const RowSlot* slot = slotOf(row);
        const int name      = nameColumn();
        bool cut            = false;
        if (slot && flow_.under) {
            cut = slot->label && slot->label->room >= 0 && slot->label->cut && !(row == focused_ && showsWholeName());
        } else if (slot && name < slotColumns_) {
            const Cell& cell = cellsOf(*slot)[name];
            cut              = cell.room >= 0 && cell.cut;
        }
        if (!cut || !cellText) return;
        const std::string_view text = cellText(row, name);
        tip_.assign(text.data(), text.size());
        tipPart_ = rowPart;
        return;
    }
    // The whole text of a cell that was drawn cut short
    RowSlot* slot = column >= 0 ? slotOf(row) : nullptr;
    if (!slot || !cellText || column >= slotColumns_) return;
    const Cell& cell = cellsOf(*slot)[column];
    if (cell.room < 0 || !cell.cut) return;
    const std::string_view text = cellText(row, column);
    tip_.assign(text.data(), text.size());
    tipPart_ = cellPart;
}

// --- Layout and drawing ---

void ListView::useFont(const LayoutContext& ctx) {
    const detail::FontKey before = font_;
    font_ = ctx.measureText ? nullptr : rowsFont(ctx);
    if (ctx.measureText || measureText_) measureText_ = ctx.measureText;
    lineSkip_ = ctx.lineSkip(ctx.measureText ? nullptr : font_);
    if (font_ == before && itemScale() == measuredScale_) return;
    measuredScale_ = itemScale();
    listKnown_.clear(); // Another font or scale: the List view's columns are measured again
    listShift_.clear();
    whole_.row = kNone;
}

SDL_Point ListView::measureContent(const LayoutContext& ctx, SDL_Point) {
    windowZoom_ = ctx.zoom;
    useFont(ctx);
    updateIconPixels(); // At another scale, another size
    layoutCtx_   = ctx;
    hasMeasured_ = true;
    if (editor_) editor_->measure(itemScale() == scale() ? ctx : zoomedContext(ctx, font_)); // Its font and scale: it is placed over a cell, whatever size it wants
    const Sizes& size = sizes();
    SDL_Point wants   = {insetPixels() + columnsWidth(), px(size.headerHeight) + kDefaultRows * px(size.rowHeight)};
    if (verticalScrollBar() == ScrollBar::Visible) wants.x += Widget::px(kBarSize);
    if (horizontalScrollBar() == ScrollBar::Visible) wants.y += Widget::px(kBarSize);
    return wants;
}

SDL_Point ListView::contentSize() const {
    if (flows()) {
        if (flow_.lines == 0) return {0, 0};
        const size_t last  = flow_.lines - 1;
        const long long to = lineStart(last) + lineLength(last) + flow_.margin;
        const int length   = static_cast<int>(std::min<long long>(to, INT_MAX - 65536));
        // Across the lines, no more than the viewport they flowed for, so no bar shows that way
        if (mode_ == ListViewMode::List) return {length, flow_.margin * 2 + static_cast<int>(flow_.perLine) * flow_.cellH};
        return {0, length};
    }
    const long long height = static_cast<long long>(count_) * rowHeight();
    return {insetPixels() + columnsWidth(), static_cast<int>(std::min<long long>(height, INT_MAX - 65536))};
}

int ListView::topInset() const { return flows() ? 0 : px(sizes().headerHeight); }

void ListView::layout(const SDL_Rect& rect) {
    if (flows()) {
        layoutFlow(rect);
    } else {
        ScrollViewer::layout(rect);
    }
    placed_ = true;
    if (reveal_ != kNone && bounds.w > 0 && bounds.h > 0) {
        const size_t row = std::exchange(reveal_, kNone);
        scrollToRow(row);
    }
    placeEditor();
    updateHot();  // The rows may have moved under the pointer
    if (rectActive_) updateRect(); // And under a rectangle being drawn

    // Other rows in view without scrolling: a taller view, other items, or
    // the items flowed anew
    if (const std::optional<RowRange> rows = visibleRows(); rows != shownRows_) shownRowsChanged(rows);
}

void ListView::offsetBounds(int dx, int dy) {
    ScrollViewer::offsetBounds(dx, dy);
    if (isEditing() && editor_) editor_->offsetBounds(dx, dy);
    if (rectActive_) {
        rectFrom_.x += dx;
        rectFrom_.y += dy;
        updateRect();
    }
    updateHot();
}

// Kept out of layout(), which runs for every change of the count
VELO_NOINLINE void ListView::shownRowsChanged(std::optional<RowRange> rows) {
    shownRows_ = rows;
    if (!onScrolled) return;
    notify([this] {
        if (onScrolled) onScrolled();
    });
}

void ListView::render(RenderContext& ctx) {
    SDL_Renderer* renderer = ctx.renderer;
    const Theme& theme     = ctx.theme;
    ClipScope scope(renderer, bounds);
    if (scope.empty()) return;

    TTF_Font* font = rowsFont(ctx);
    font_          = font; // What autoSizeColumn() measures with from now on
    const Sizes& size   = sizes();
    const bool enabled  = isEnabled();
    const SDL_Rect view = viewport();
    const int iconSize = px(kIconSize), iconGap = px(size.iconGap);
    const int originX     = rowsLeft(); // After the strip left of the columns
    const int firstColumn = firstShownColumn();
    const int iconRoom    = rowIcon ? iconSize + iconGap : 0; // Kept for every row, so the texts line up

    // The outline of the cell a press would be taken on, as things are now:
    // asked of the app if it was for another cell, or the rows changed
    boxDrawn_ = kNone;
    if (cellPressable) {
        boxTarget_ = boxTarget();
        if (boxShown()) boxDrawn_ = boxTarget_.row;
    }
    if (flows()) {
        renderFlow(ctx, font);
    } else {
        renderRows(ctx, font, originX, firstColumn, iconRoom);
    }
    if (isEditing() && editor_ && editor_->bounds.w > 0) {
        ClipScope clip(renderer, view); // Under the header and the bars, as its row
        if (!clip.empty() && itemScale() == scale()) {
            editor_->render(ctx);
        } else if (!clip.empty()) {
            RenderContext zoomed = zoomedContext(ctx, font);
            editor_->render(zoomed);
        }
    }
    if (rectActive_) {
        // The rectangle being drawn, over the rows and under the header and
        // the bars: the selection color, outlined in the accent color
        ClipScope clip(renderer, view);
        const SDL_Rect rect = rectInWindow();
        if (!clip.empty() && rect.w > 0 && rect.h > 0) {
            const int line = std::min(hairline(), std::min(rect.w, rect.h));
            SDL_Color fill = theme.selectionBg; // Opaque in some themes, where it is drawn behind text
            fill.a         = std::min(fill.a, kRectAlpha);
            setColor(renderer, fill);
            fillRect(renderer, rect);
            setColor(renderer, enabled ? theme.accentNormal : theme.accentDisabled);
            fillRect(renderer, {rect.x, rect.y, rect.w, line});
            fillRect(renderer, {rect.x, rect.y + rect.h - line, rect.w, line});
            fillRect(renderer, {rect.x, rect.y + line, line, rect.h - 2 * line});
            fillRect(renderer, {rect.x + rect.w - line, rect.y + line, line, rect.h - 2 * line});
        }
    }

    // The header, over whatever the rows left at its place
    const SDL_Rect header = {bounds.x, bounds.y, bounds.w, view.y - bounds.y};
    if (header.h > 0) {
        ClipScope clip(renderer, header);
        if (!clip.empty()) {
            int left = originX, liftedX = 0;
            for (const int i : order_) {
                const int width = columnWidth(i);
                if (width <= 0) continue;
                const int x = drawnLeft(i, left);
                left += width;
                if (i == lifted_) {
                    liftedX = x; // Over the others, last
                    continue;
                }
                if (x + width <= header.x || x >= header.x + header.w) continue;
                renderHeader(ctx, i, x, header, font);
            }
            setColor(renderer, theme.divider);
            fillRect(renderer, {header.x, header.y + header.h - hairline(), header.w, hairline()});
            if (lifted_ >= 0) renderLiftedHeader(ctx, liftedX, header, font);
        }
    }
    renderBars(ctx);
}

// One column's header, with its left edge at window x
void ListView::renderHeader(RenderContext& ctx, int i, int x, const SDL_Rect& header, TTF_Font* font) {
    SDL_Renderer* renderer = ctx.renderer;
    const Theme& theme     = ctx.theme;
    const Sizes& size      = sizes();
    ListViewColumn& column = *columns_[i];
    const bool enabled = isEnabled();
    const int width    = columnWidth(i);
    const int padding = px(size.cellPadding), arrow = px(size.sortArrow), radius = px(theme.cornerRadius);
    const int insetX = px(size.shadeInsetX), insetY = px(size.shadeInsetY), lineInset = px(kDividerInset);
    if (enabled && (i == hotHeader_ || i == pressedHeader_)) {
        fillRoundedRect(renderer, {x + insetX, header.y + insetY, width - 2 * insetX, header.h - 2 * insetY - hairline()},
                        radius, theme.menuHighlight);
    }
    const bool sorted = i == sortColumn_;
    const int room    = width - 2 * padding - (sorted ? arrow + px(kArrowGap) : 0);
    if (column.fittedRoom_ != room || column.fittedFont_ != font) {
        column.headerWidth_ = textWidth(column.header_, font);
        column.headerCut_   = column.headerWidth_ > room;
        if (column.headerCut_) {
            fitText(column.fitted_, column.header_, room, font);
        } else {
            column.fitted_ = column.header_;
        }
        column.fittedRoom_ = room;
        column.fittedFont_ = font;
    }
    const bool right = column.alignment_ == ListViewColumn::Alignment::Right;
    const int cy     = header.y + header.h / 2;
    int textX        = x + padding;
    if (room > 0) {
        column.text_.update(ctx, column.fitted_, enabled ? theme.textSecondary : theme.textDisabled, font);
        const int textWidth = column.text_.texture ? column.text_.width : 0;
        if (right) {
            textX = x + width - padding - textWidth;
        } else if (column.alignment_ == ListViewColumn::Alignment::Center) {
            textX = x + padding + (sorted ? arrow + px(kArrowGap) : 0) / 2 + (room - textWidth) / 2;
        }
        if (column.text_.texture) {
            drawTexture(renderer, column.text_.texture,
                        {textX, cy - column.text_.height / 2, column.text_.width, column.text_.height});
        }
        if (sorted) {
            // After the text, or before the text of a right-aligned column
            const int arrowX = right ? textX - px(kArrowGap) - arrow : textX + textWidth + px(kArrowGap);
            drawGlyph(renderer, sortAscending_ ? Glyph::ChevronUp : Glyph::ChevronDown,
                      {arrowX, cy - arrow / 2, arrow, arrow}, enabled ? theme.textSecondary : theme.textDisabled);
        }
    }
    setColor(renderer, theme.divider);
    fillRect(renderer, {x + width - hairline(), header.y + lineInset, hairline(), header.h - 2 * lineInset});
}

// The header of the column being dragged, or on its way into place
VELO_NOINLINE void ListView::renderLiftedHeader(RenderContext& ctx, int x, const SDL_Rect& header, TTF_Font* font) {
    const SDL_Rect face = {x, header.y, columnWidth(lifted_), header.h};
    setColor(ctx.renderer, ctx.theme.menuBg);
    fillRect(ctx.renderer, face);
    renderHeader(ctx, lifted_, x, header, font);
    // Its sides go on down its cells (renderRows())
    const int line = hairline();
    setColor(ctx.renderer, ctx.theme.menuBorder);
    fillRect(ctx.renderer, {face.x, face.y, face.w, line});
    fillRect(ctx.renderer, {face.x, face.y + face.h - line, face.w, line});
    fillRect(ctx.renderer, {face.x, face.y, line, face.h});
    fillRect(ctx.renderer, {face.x + face.w - line, face.y, line, face.h});
}

void ListView::renderRows(RenderContext& ctx, TTF_Font* font, int originX, int firstColumn, int iconRoom) {
    SDL_Renderer* renderer = ctx.renderer;
    const Theme& theme     = ctx.theme;
    const SDL_Rect view    = viewport();
    ClipScope clip(renderer, view);
    if (clip.empty() || count_ == 0) return;

    // Only the rows in view, inside whatever clips the list view
    SDL_Rect visible;
    SDL_GetRenderClipRect(renderer, &visible);
    const Sizes& size      = sizes();
    const int rowH         = rowHeight();
    const long long scroll = static_cast<long long>(offset().y) - view.y; // From window y to the rows' y
    const size_t first     = static_cast<size_t>(std::max<long long>((visible.y + scroll) / rowH, 0));
    const size_t last      = std::min(static_cast<size_t>(std::max<long long>((visible.y + visible.h - 1 + scroll) / rowH, 0)),
                                      count_ - 1);
    if (first > last) return;
    ensureSlots(static_cast<size_t>(view.h / rowH) + 2);

    const bool enabled   = isEnabled();
    const size_t ring    = isFocused() && ctx.focusVisible ? caret() : kNone;
    const int padding = px(size.cellPadding), iconSize = px(kIconSize);
    const int radius = px(theme.cornerRadius), barHeight = px(size.barHeight);
    const int insetX = px(size.shadeInsetX), insetY = px(size.shadeInsetY);
    const int rowsWidth = columnsWidth(); // A row ends with its last column, as in Explorer
    const bool shaded   = rowsWidth > 2 * insetX; // There is a row to shade
    const SDL_Color shade = selectedShade(ctx);
    for (size_t row = first; row <= last; ++row) {
        RowSlot& slot = *slotFor(row);
        askSlot(slot);
        const int top = static_cast<int>(static_cast<long long>(row) * rowH - scroll), cy = top + rowH / 2;
        const SDL_Rect face = {originX + insetX, top + insetY, rowsWidth - 2 * insetX, rowH - 2 * insetY};

        // A selected row is shaded, as the other views' cells are, and marked
        // with an accent bar, the hovered one shaded on top
        const bool selected = shaded && selection_.contains(row);
        const bool hovered  = row == hotRow_ && enabled && shaded;
        if (selected) fillRoundedRect(renderer, face, radius, shade);
        if (hovered) fillRoundedRect(renderer, face, radius, theme.menuHighlight);
        if (selected) {
            fillRoundedRect(renderer, {face.x, cy - barHeight / 2, px(3), barHeight}, hairline(),
                            !enabled ? theme.accentDisabled : ctx.windowActive ? theme.accentNormal : theme.accentInactive);
        }
        if (row == ring && shaded) strokeRoundedRect(renderer, face, radius, theme.focusRing, hairline());
        if (row == dropRow_ && shaded) {
            // Where a drag would drop: shaded and outlined in the accent color, selected or not
            fillRoundedRect(renderer, face, radius, theme.toolChecked);
            strokeRoundedRect(renderer, face, radius, theme.accentNormal, hairline());
        }

        const bool dimmed   = !enabled || slot.style.dimmed;
        const SDL_Color ink = dimmed ? theme.textDisabled : slot.style.color ? *slot.style.color : theme.textPrimary;
        int left = originX, liftedX = 0;
        // The lifted column comes last, over the others
        const size_t shown = order_.size(), cells = lifted_ >= 0 ? shown + 1 : shown;
        for (size_t at = 0; at < cells; ++at) {
            const bool lifted = at == shown;
            const int i       = lifted ? lifted_ : order_[at];
            const int width   = columnWidth(i);
            if (width <= 0) continue;
            const int x = lifted ? liftedX : drawnLeft(i, left);
            left += width;
            if (i == lifted_ && !lifted) {
                liftedX = x;
                continue;
            }
            if (x + width <= visible.x || x >= visible.x + visible.w) continue; // Scrolled out sideways

            const SDL_Rect cellBounds = {x, top, width, rowH};
            if (lifted) {
                setColor(renderer, theme.menuBg);
                fillRect(renderer, cellBounds);
                const SDL_Rect inRow = {x, top + insetY, width, rowH - 2 * insetY};
                if (selected) {
                    setColor(renderer, shade);
                    fillRect(renderer, inRow);
                }
                if (hovered) {
                    setColor(renderer, theme.menuHighlight);
                    fillRect(renderer, inRow);
                }
            }
            const CellStyle cStyle    = cellStyle ? cellStyle(row, i) : CellStyle{};
            if (cStyle.background && cStyle.background->a > 0) {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer, cStyle.background->r, cStyle.background->g, cStyle.background->b,
                                       cStyle.background->a);
                fillRect(renderer, cellBounds);
            }

            const int tree = i == firstColumn ? treeRoom(slot.node) : 0;
            const bool customDrawn =
                cellRender && cellRender(CellDraw{ctx, row, i, cellBounds, hovered, selected, enabled, tree});
            if (tree > 0 && slot.node.expandable && padding + tree <= width) {
                const int glyph = px(size.chevronSize), cx = x + padding + tree - px(size.chevronWidth) / 2;
                drawGlyph(renderer, slot.node.expanded ? Glyph::ChevronDown : Glyph::ChevronRight,
                          {cx - glyph / 2, cy - glyph / 2, glyph, glyph},
                          enabled ? theme.textSecondary : theme.textDisabled);
            }
            if (!customDrawn) {
                const bool cellDimmed = dimmed || cStyle.dimmed;
                const SDL_Color cellInk =
                    cellDimmed         ? theme.textDisabled
                    : cStyle.textColor ? *cStyle.textColor
                    : columns_[static_cast<size_t>(i)]->secondary_ && !slot.style.color ? theme.textSecondary
                                                                                        : ink;
                const int before = i == firstColumn ? tree + iconRoom : 0;
                if (before && slot.icon && width >= padding + tree + iconSize) {
                    slot.icon->draw(renderer, {x + padding + tree, cy - iconSize / 2, iconSize, iconSize},
                                    cellDimmed ? kDimmedAlpha : 255);
                }
                const int room = width - 2 * padding - before;
                if (room > 0 && !(row == editRow_ && i == editColumn_)) {
                    Cell& cell = prepareCell(slot, i, room, font);
                    cell.text.prepare(ctx, cell.shown, cellInk, font);
                    const bool boxed = row == boxDrawn_ && i == boxTarget_.column;
                    if (cell.text.ready() || boxed) {
                        const int textW = cell.text.ready() ? cell.text.width : 0;
                        const int textH = cell.text.ready() ? cell.text.height : textSkip();
                        int textX       = x + padding + before;
                        switch (columns_[i]->alignment_) {
                        case ListViewColumn::Alignment::Right:  textX += room - textW; break;
                        case ListViewColumn::Alignment::Center: textX += (room - textW) / 2; break;
                        default: break;
                        }
                        const SDL_Rect text = {textX, cy - textH / 2, textW, textH};
                        if (cell.text.ready()) cell.text.draw(ctx, text.x, text.y);
                        if (boxed) drawBox(ctx, text, {x + px(2), top, width - px(4), rowH});
                    }
                }
            }

            if (gridLines_) {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer, theme.divider.r, theme.divider.g, theme.divider.b, theme.divider.a);
                drawLine(renderer, x + width - 1, top, x + width - 1, top + rowH - 1);
            }
            if (lifted) {
                setColor(renderer, theme.menuBorder);
                fillRect(renderer, {x, top, hairline(), rowH});
                fillRect(renderer, {x + width - hairline(), top, hairline(), rowH});
            }
        }
        if (gridLines_) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, theme.divider.r, theme.divider.g, theme.divider.b, theme.divider.a);
            drawLine(renderer, originX, top + rowH - 1, originX + rowsWidth - 1, top + rowH - 1);
        }
    }
}

} // namespace velo
