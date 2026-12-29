#include "velo/TabControl.h"

#include "Slide.h"
#include "TabDrag.h"
#include "velo/Application.h"
#include "velo/Menu.h"
#include "velo/TitleBar.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace velo {

namespace {

constexpr int kInset              = 2;  // Between a tab's slot and its shading
constexpr int kIndicatorThickness = 2;  // The selected tab's accent bar
constexpr int kIndicatorMinInset  = 4;  // Between the ends of the bar and the ends of the tab's shading
constexpr int kFolderFocusInset   = 3;  // Folder and joined styles: the focus ring inside the selected tab
constexpr int kJoinedRounding     = 3;  // Joined style: added to the theme's corner radius, unless that is 0
constexpr int kJoinedHoverGap     = 4;  // Joined style: between a hovered tab's shading and the page
constexpr int kJoinedDividerInset = 6;  // Joined style: either end of the line between two tabs

// Far outside any content: where a hidden page is told the pointer is
constexpr float kFarAway = -1.0e9f;

SDL_Event pointerFarAway() {
    SDL_Event e{};
    e.type     = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = e.motion.y = kFarAway;
    return e;
}

// Keys pressed on their own on the way to a character or shortcut
bool isModifierKey(SDL_Keycode key) {
    switch (key) {
    case SDLK_LSHIFT: case SDLK_RSHIFT:
    case SDLK_LCTRL:  case SDLK_RCTRL:
    case SDLK_LALT:   case SDLK_RALT:
    case SDLK_LGUI:   case SDLK_RGUI:
    case SDLK_MODE:   case SDLK_CAPSLOCK:
    case SDLK_NUMLOCKCLEAR: case SDLK_SCROLLLOCK:
        return true;
    default:
        return false;
    }
}

void setDrawColor(SDL_Renderer* renderer, const SDL_Color& c) {
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
}

// from moved towards to by amount (past it above 1), opaque
SDL_Color mix(SDL_Color from, SDL_Color to, float amount) {
    auto channel = [amount](Uint8 a, Uint8 b) {
        return static_cast<Uint8>(std::clamp(a + (b - a) * amount + 0.5f, 0.0f, 255.0f));
    };
    return {channel(from.r, to.r), channel(from.g, to.g), channel(from.b, to.b), 255};
}

// overlay drawn over the opaque base
SDL_Color over(SDL_Color base, SDL_Color overlay) {
    return mix(base, {overlay.r, overlay.g, overlay.b, 255}, overlay.a / 255.0f);
}

} // namespace

// --- Tabs ---
TabItem& TabControl::addTab(std::string header, std::unique_ptr<Widget> content) {
    auto tab = std::make_unique<TabItem>(std::move(header));
    if (content) tab->addChild(std::move(content));
    TabItem& added = *tab;
    addChild(std::move(tab));
    if (selected_ < 0) selected_ = 0;
    return added;
}

TabItem* TabControl::tab(int index) const {
    return index >= 0 && index < tabCount() ? &item(index) : nullptr;
}

int TabControl::indexOf(const Widget& item) const {
    for (int i = 0; i < tabCount(); ++i) {
        if (children[i].get() == &item) return i;
    }
    return -1;
}

void TabControl::setSelectedIndex(int index) {
    if (tabCount() == 0) return;
    select(std::clamp(index, 0, tabCount() - 1), false);
}

TabControl::~TabControl() {
    if (stripWidget_) stripWidget_->control_ = nullptr;
}

void TabControl::attachStrip(TabStrip* strip) {
    if (strip == stripWidget_) return;
    // Nothing goes on with tabs that move elsewhere
    endDrag(true);
    endRename(true);
    pressed_ = hot_ = closeHot_ = closePressed_ = middlePressed_ = -1;
    if (TabStrip* old = std::exchange(stripWidget_, strip)) {
        old->control_ = nullptr;
        old->invalidate();
    }
    invalidate(); // The strip takes room in the control, or no longer does
}

SDL_Rect TabControl::stripBox() const {
    if (!stripWidget_) return strip_;
    if (!isStripShown() || !isVisible()) return {0, 0, 0, 0};
    return stripWidget_->bounds; // Empty while it is hidden
}

bool TabControl::stripFocused() const {
    return stripWidget_ ? stripWidget_->isFocused() : isFocused();
}

bool TabControl::isStripShown() const {
    switch (stripVisibility_) {
    case StripVisibility::Always:   return true;
    case StripVisibility::Multiple: return tabCount() >= 2;
    case StripVisibility::Never:    return false;
    }
    return true;
}

void TabControl::setStripVisibility(StripVisibility visibility) {
    if (visibility == stripVisibility_) return;
    stripVisibility_ = visibility;
    if (!isStripShown()) {
        // Nothing goes on with tabs that aren't there
        endDrag(true);
        endRename(true);
        pressed_ = hot_ = closeHot_ = closePressed_ = middlePressed_ = -1;
    }
    invalidate();
}

void TabControl::select(int index, bool byUser) {
    if (index == selected_ || !tab(index)) return;
    endRename(true);
    if (TabItem* old = tab(selected_)) old->handleEvent(pointerFarAway()); // Nothing on it stays hovered or pressed
    selected_ = index;
    settling_ = false;
    if (laidOut_) {
        arrangePages();
        scrollToTab(index);
    }
    invalidate(false); // Every page is measured already
    if (byUser && onSelectionChanged) onSelectionChanged();
}

void TabControl::moveTab(int from, int to) {
    const int count = tabCount();
    if (count == 0) return;
    endDrag(true);
    endRename(true);
    movePage(std::clamp(from, 0, count - 1), std::clamp(to, 0, count - 1));
    if (laidOut_) scrollToTab(selected_);
    invalidate(false);
}

std::unique_ptr<TabItem> TabControl::removeTab(int index) {
    TabItem* removed = tab(index);
    if (!removed) return nullptr;
    endDrag(true);
    endRename(index != renaming_); // Its own edit is dropped
    pressed_ = hot_ = closeHot_ = closePressed_ = middlePressed_ = -1; // Indices after it move
    if (index == selected_) settling_ = false;
    std::unique_ptr<Widget> child = removeChild(*removed);
    removed->slide_ = 0.0f;
    if (index < selected_ || selected_ >= tabCount()) --selected_; // The next tab, else the one before; -1 if none
    placeTabs();
    if (laidOut_) {
        scrollStrip(offset_); // Clamped to the shorter strip
        scrollToTab(selected_);
        arrangePages();
    }
    return std::unique_ptr<TabItem>(static_cast<TabItem*>(child.release()));
}

TabItem& TabControl::insertTab(std::unique_ptr<TabItem> item, int index) {
    endDrag(true);
    endRename(true);
    pressed_ = hot_ = closeHot_ = closePressed_ = middlePressed_ = -1; // Indices after it move
    TabItem& inserted = *item;
    addChild(std::move(item));
    const int last = tabCount() - 1;
    movePage(last, index < 0 ? last : std::min(index, last)); // Keeps the selection on its tab
    if (selected_ < 0) selected_ = 0;
    if (laidOut_) {
        scrollToTab(selected_);
        arrangePages();
    }
    return inserted;
}

bool TabControl::closeTab(int index) {
    TabItem* closing = tab(index);
    if (!closing) return false;
    if (onTabCloseRequested && !onTabCloseRequested(index)) return false;
    const int at = indexOf(*closing); // The handler may have moved or removed tabs
    if (at >= 0) removeTab(at);       // Unless it removed this one itself
    return true;
}

bool TabControl::closeByUser(int index) {
    const TabItem* before = selectedTab();
    if (!closeTab(index)) return false;
    if (selectedTab() != before && onSelectionChanged) onSelectionChanged(); // Also to none
    return true;
}

void TabControl::movePage(int from, int to) {
    if (from == to) return;
    const auto first = children.begin();
    if (from < to) {
        std::rotate(first + from, first + from + 1, first + to + 1);
    } else {
        std::rotate(first + to, first + from, first + from + 1);
    }
    // The selection stays on the same tab
    if (selected_ == from) {
        selected_ = to;
    } else if (from < selected_ && selected_ <= to) {
        --selected_;
    } else if (to <= selected_ && selected_ < from) {
        ++selected_;
    }
    hot_ = -1;
    placeTabs();
}

int TabControl::nextUsable(int from, int step, bool wrap) const {
    const int count = tabCount();
    for (int i = 1; i <= count; ++i) {
        int index = from + step * i;
        if (wrap) {
            index = (index % count + count) % count;
        } else if (index < 0 || index >= count) {
            break;
        }
        if (usable(index)) return index;
    }
    return -1;
}

// --- Measuring and layout ---
void TabControl::measureHeader(TabItem& tab, const LayoutContext& ctx) {
    const Sizes& s = sizes();
    const float at = ctx.scale;
    tab.textRoom_  = kUnbounded;
    if (maxTabWidth_ > 0) {
        // What the limit leaves for the header: the padding, icon and close button keep their room
        const int limit = std::max(scaled(maxTabWidth_, at), scaled(vertical() ? s.minStripWidth : s.minTabWidth, at));
        const int ends  = scaled(vertical() ? s.verticalInset : s.paddingX, at) * 2;
        tab.textRoom_   = std::max(limit - ends - iconRoom(tab, at) - closeRoom(tab, at), 0);
    }
    tab.textWidth_ = std::min(tab.measured_.measure(ctx, tab.header_, headerFont(ctx)).x, tab.textRoom_);
    tab.least_     = vertical() ? scaled(s.tabHeight, at)
                                : std::max(iconRoom(tab, at) + tab.textWidth_ + scaled(s.paddingX, at) * 2 + closeRoom(tab, at),
                                           scaled(s.minTabWidth, at));
}

int TabControl::minTab() const {
    const float at  = metrics_.scale;
    const int least = scaled(vertical() ? sizes().minStripWidth : sizes().minTabWidth, at);
    const int limit = maxTabWidth_ > 0 ? std::min(minTabWidth_, maxTabWidth_) : minTabWidth_;
    return std::max(scaled(limit, at), least);
}

int TabControl::fitTabs(int room) {
    const int count = tabCount();
    const auto sum  = [&](int least) {
        int length = 0;
        for (int i = 0; i < count; ++i) length += item(i).size_ = std::max(item(i).least_, least);
        return length;
    };
    if (vertical()) return sum(0);
    const int length = sum(minTab());
    if (length <= room) return length;
    // Too long: the tabs that need more than an even share of the room keep
    // what they need, and the others share the rest
    int share = 0, spare = 0;
    for (int before = -1; share != before;) {
        before   = share;
        int rest = room, sharing = 0;
        for (int i = 0; i < count; ++i) {
            if (before > 0 && item(i).least_ > before) rest -= item(i).least_;
            else ++sharing;
        }
        if (sharing == 0 || rest <= 0) return sum(0); // They need more than there is: the strip scrolls
        share = rest / sharing;
        spare = rest % sharing;
    }
    int fitted = sum(share);
    for (int i = 0; i < count && spare > 0; ++i) { // The pixels left over, so that the strip is full
        if (item(i).least_ > share) continue;
        ++item(i).size_;
        ++fitted;
        --spare;
    }
    return fitted;
}

SDL_Point TabControl::measureStrip(const LayoutContext& ctx, int room) {
    // In ctx's scale throughout: a TabStrip can be measured before the control
    metrics_     = ctx;
    hasMeasured_ = true;
    if (editor_) editor_->measure(ctx);
    const int count = tabCount();
    if (selected_ >= count) selected_ = count - 1;
    if (selected_ < 0 && count > 0) selected_ = 0; // Tabs added with addChild()

    int widest = 0;
    for (int i = 0; i < count; ++i) {
        measureHeader(item(i), ctx);
        widest = std::max(widest, iconRoom(item(i), ctx.scale) + item(i).textWidth_ + closeRoom(item(i), ctx.scale));
    }
    const Sizes& s = sizes();
    const float at = ctx.scale;
    thickness_     = vertical() ? std::max(widest + scaled(s.verticalInset, at) * 2, minTab())
                                : std::max(ctx.textSize("Ag", headerFont(ctx)).y + scaled(s.textGap, at),
                                           scaled(s.tabHeight, at));
    return {fitTabs(room), thickness_};
}

SDL_Point TabControl::measureContent(const LayoutContext& ctx, SDL_Point available) {
    // The strip first: the pages get the space beside it
    const int count  = tabCount();
    // In a TabStrip, the tabs are as long as they fit in there, whichever is measured first
    const int room   = stripWidget_ ? stripView() : vertical() ? available.y : available.x;
    const int length = measureStrip(ctx, room).x;
    // With the line between strip and page, the folder pane's border; joined tabs have none
    const int strip  = thickness_ + (joined() ? 0 : px(1));
    // The folder style's pane also has a border on the other three sides, and
    // padding all round. A hidden strip takes no room, nor does the pane then,
    // nor do they with the strip in a TabStrip.
    const bool shown      = stripInside();
    const int frame       = shown && folder() ? px(1) + px(kPanePadding) : 0;
    const int across      = !shown ? 0 : folder() ? strip + px(kPanePadding) * 2 + px(1) : strip;
    const SDL_Point space = vertical() ? SDL_Point{shrink(available.x, across), shrink(available.y, frame * 2)}
                                       : SDL_Point{shrink(available.x, frame * 2), shrink(available.y, across)};

    // Every page is measured: the control is as large as the largest one
    SDL_Point page = {0, 0};
    for (int i = 0; i < count; ++i) {
        const SDL_Point size = item(i).measure(ctx, space);
        page                 = {std::max(page.x, size.x), std::max(page.y, size.y)};
    }
    if (!shown) return page;
    if (vertical()) return {across + page.x, std::max(length, page.y + frame * 2)};
    return {std::max(length, page.x + frame * 2), across + page.y};
}

void TabControl::layout(const SDL_Rect& rect) {
    bounds   = rect;
    laidOut_ = true;
    if (!stripInside()) {
        // The page takes the whole control (a TabStrip places its tabs itself)
        strip_   = {0, 0, 0, 0};
        pane_    = {rect.x, rect.y, std::max(rect.w, 0), std::max(rect.h, 0)};
        content_ = pane_;
        placeTabs();
        arrangePages();
        return;
    }
    const int t = thickness_, line = px(1);
    const int x = rect.x, y = rect.y, w = rect.w, h = rect.h;
    switch (placement_) {
    case Placement::Top:
        strip_ = {x, y, w, std::min(t, h)};
        pane_  = {x, y + t, w, h - t};
        break;
    case Placement::Bottom:
        strip_ = {x, std::max(y + h - t, y), w, std::min(t, h)};
        pane_  = {x, y, w, h - t};
        break;
    case Placement::Left:
        strip_ = {x, y, std::min(t, w), h};
        pane_  = {x + t, y, w - t, h};
        break;
    case Placement::Right:
        strip_ = {std::max(x + w - t, x), y, std::min(t, w), h};
        pane_  = {x, y, w - t, h};
        break;
    }
    if (folder()) {
        // Inside the pane's border and padding
        const int frame = line + px(kPanePadding);
        content_        = {pane_.x + frame, pane_.y + frame, pane_.w - frame * 2, pane_.h - frame * 2};
    } else {
        content_ = joined() ? pane_ : growAcross(pane_, -line, 0); // Past the line
    }
    pane_.w    = std::max(pane_.w, 0);
    pane_.h    = std::max(pane_.h, 0);
    content_.w = std::max(content_.w, 0);
    content_.h = std::max(content_.h, 0);

    placeStrip();
    arrangePages();
}

void TabControl::offsetBounds(int dx, int dy) {
    bounds.x += dx;
    bounds.y += dy;
    strip_.x += dx;
    strip_.y += dy;
    pane_.x += dx;
    pane_.y += dy;
    content_.x += dx;
    content_.y += dy;
    if (TabItem* page = selectedTab()) page->offsetBounds(dx, dy);
    if (isRenaming() && !stripWidget_ && editor_) editor_->offsetBounds(dx, dy);
}

void TabControl::placeStrip() {
    fitTabs(stripView()); // Maybe not as long as when it was measured
    placeTabs();
    scrollStrip(offset_); // Clamped: the strip may have grown, or its tabs shrunk
    scrollToTab(selected_);
}

void TabControl::placeTabs() {
    int pos = 0;
    for (int i = 0; i < tabCount(); ++i) {
        item(i).pos_ = pos;
        pos += item(i).size_;
    }
    placeEditor();
}

void TabControl::arrangePages() {
    for (int i = 0; i < tabCount(); ++i) {
        TabItem& page = item(i);
        if (i == selected_) {
            page.arrange(content_);
        } else if (page.bounds.w > 0 || page.bounds.h > 0) {
            page.arrange({content_.x, content_.y, 0, 0});
        }
    }
}

SDL_Rect TabControl::growAcross(SDL_Rect r, int stripSide, int pageSide) const {
    switch (placement_) {
    case Placement::Top:    r.y -= stripSide; r.h += stripSide + pageSide; break;
    case Placement::Bottom: r.y -= pageSide; r.h += stripSide + pageSide; break;
    case Placement::Left:   r.x -= stripSide; r.w += stripSide + pageSide; break;
    case Placement::Right:  r.x -= pageSide; r.w += stripSide + pageSide; break;
    }
    return r;
}

int TabControl::stripLength() const {
    const int count = tabCount();
    return count > 0 ? item(count - 1).pos_ + item(count - 1).size_ : 0;
}

int TabControl::stripView() const {
    const SDL_Rect strip = stripBox();
    return vertical() ? strip.h : strip.w;
}

bool TabControl::scrollStrip(int to) {
    to = std::clamp(to, 0, std::max(stripLength() - stripView(), 0));
    if (to == offset_) return false;
    offset_ = to;
    placeEditor();
    return true;
}

void TabControl::scrollToTab(int index) {
    const TabItem* tab = this->tab(index);
    if (!tab || !isStripShown()) return;
    // The least movement that shows the tab; its start if it is longer than the strip
    const int past = tab->pos_ + tab->size_ - (offset_ + stripView());
    if (tab->pos_ < offset_) {
        scrollStrip(tab->pos_);
    } else if (past > 0) {
        scrollStrip(offset_ + std::min(past, tab->pos_ - offset_));
    }
}

SDL_Rect TabControl::tabRect(int index) const {
    const TabItem* tab = this->tab(index);
    if (!tab || !isStripShown()) return {0, 0, 0, 0};
    const SDL_Rect strip = stripBox();
    if (stripWidget_ && SDL_RectEmpty(&strip)) return {0, 0, 0, 0}; // The TabStrip or the control is hidden
    const int pos        = dragging_ && index == selected_ ? dragStart_
                                                             : tab->pos_ + static_cast<int>(std::lround(tab->slide_));
    const int start      = (vertical() ? strip.y : strip.x) + pos - offset_;
    return vertical() ? SDL_Rect{strip.x, start, strip.w, tab->size_} : SDL_Rect{start, strip.y, tab->size_, strip.h};
}

int TabControl::tabAt(int x, int y) const {
    if (!contains(stripBox(), x, y)) return -1;
    if ((dragging_ || settling_) && contains(tabRect(selected_), x, y)) return selected_; // Drawn on top
    for (int i = 0; i < tabCount(); ++i) {
        if (contains(tabRect(i), x, y)) return i;
    }
    return -1;
}

SDL_Rect TabControl::tabFace(int index) const {
    const SDL_Rect slot = tabRect(index);
    if (joined()) return growAcross(slot, -px(kJoinedInset), 0);
    return folder() && index != selected_ ? growAcross(slot, -px(sizes().folderDrop), 0) : slot;
}

SDL_Rect TabControl::closeButtonRect(int index) const {
    const TabItem* tab = this->tab(index);
    if (!tab || !hasCloseButton(*tab) || !isStripShown()) return {0, 0, 0, 0};
    // At the tab's end, half its header's padding from it
    const SDL_Rect face = tabFace(index);
    const int size      = px(sizes().closeButton);
    const int end       = px(vertical() ? sizes().verticalInset : sizes().paddingX) / 2;
    return {face.x + face.w - end - size, face.y + (face.h - size) / 2, size, size};
}

int TabControl::closeButtonAt(int x, int y) const {
    if (!contains(stripBox(), x, y) || dragging_) return -1;
    const int index = usableTabAt(x, y);
    return index >= 0 && contains(closeButtonRect(index), x, y) ? index : -1;
}

Widget* TabControl::contextTargetAt(int x, int y) {
    TabItem* item = tab(tabAt(x, y));
    return item ? static_cast<Widget*>(item) : this;
}

SDL_Rect TabControl::contextAnchor() const {
    const SDL_Rect selected = tabRect(selected_);
    const SDL_Rect strip    = stripBox();
    SDL_Rect visible;
    return SDL_GetRectIntersection(&selected, &strip, &visible) ? visible : bounds;
}

// --- Renaming ---
TextBox& TabControl::ensureEditor() {
    if (!editor_) {
        editor_ = std::make_unique<TextBox>();
        adopt(*editor_);
        editor_->setCaptionFont(compact_);
        if (hasMeasured_) editor_->measure(metrics_);
    }
    return *editor_;
}

bool TabControl::startRename(int index) {
    if (!allowRename || !stripFocused() || !usable(index) || dragging_ || !isStripShown()) return false;
    if (index == renaming_) return true;
    endRename(true);
    select(index, false);
    stopSliding(); // The box goes where the tab stays
    pressed_      = -1;
    renaming_     = index;
    renameClicks_ = 0;
    TextBox& ed   = ensureEditor();
    ed.setText(item(index).header_);
    ed.selectAll();
    setFocusOf(ed, true);
    placeEditor();
    invalidate(false);
    return true;
}

void TabControl::endRename(bool keep) {
    if (renaming_ < 0) return;
    const int index = std::exchange(renaming_, -1);
    if (!editor_) {
        invalidate(false);
        return;
    }
    setFocusOf(*editor_, false);
    editor_->handleEvent(pointerFarAway()); // Gives back the I-beam pointer

    TabItem& tab            = item(index);
    const std::string& name = editor_->getText();
    if (!keep || name.empty() || name == tab.header_) {
        invalidate(false); // The box goes
        return;
    }
    tab.header_      = name;
    tab.fittedWidth_ = -1;
    measureHeader(tab, metrics_);
    fitTabs(stripView());
    placeTabs();
    if (laidOut_) scrollToTab(index);
    invalidate(); // The control or a vertical strip may grow to fit the header
    if (onTabRenamed) onTabRenamed(index);
}

void TabControl::placeEditor() {
    if (renaming_ < 0 || !editor_) return;
    const SDL_Rect tab   = joined() ? tabFace(renaming_) : tabRect(renaming_);
    const SDL_Rect strip = stripBox();
    const int inset      = px(kInset), minWidth = px(kMinRenameWidth);
    const int h          = std::min(std::max(editor_->desiredSize().y, 1), std::max(tab.h - inset * 2, 1));
    SDL_Rect box         = {tab.x + inset, tab.y + (tab.h - h) / 2, std::max(tab.w - inset * 2, 1), h};
    if (!vertical() && box.w < minWidth) {
        // Wider than a short tab, over its neighbours, but inside the strip where it can be
        box.w = std::min(minWidth, std::max(strip.w - inset * 2, 1));
        box.x = std::max(std::min(box.x, strip.x + strip.w - inset - box.w), strip.x + inset);
    }
    editor_->arrange(box);
}

// --- Dragging ---
void TabControl::beginDrag() {
    dragging_  = true;
    dragFrom_  = selected_;
    dragStart_ = item(selected_).pos_;
    hot_       = -1;
    settling_  = false;
}

void TabControl::dragTo(int pointer) {
    const TabItem& tab = item(selected_);
    dragStart_ = std::clamp(pointer - stripStart() + offset_ - grab_, 0, std::max(stripLength() - tab.size_, 0));

    // Past the middle of a neighbour, the dragged tab takes its place
    while (selected_ + 1 < tabCount()) {
        const TabItem& next = item(selected_ + 1);
        if (dragStart_ + tab.size_ <= next.pos_ + next.size_ / 2) break;
        slideTabs([this] { movePage(selected_, selected_ + 1); });
    }
    while (selected_ > 0) {
        const TabItem& prev = item(selected_ - 1);
        if (dragStart_ >= prev.pos_ + prev.size_ / 2) break;
        slideTabs([this] { movePage(selected_, selected_ - 1); });
    }
}

void TabControl::endDrag(bool keep) {
    if (!dragging_) return;
    const int at = selected_;
    settleDrag(keep ? at : dragFrom_);
    if (!keep) {
        scrollToTab(selected_);
    } else if (at != dragFrom_ && onTabMoved) {
        onTabMoved(dragFrom_, at);
    }
}

void TabControl::settleDrag(int to) {
    dragging_    = false;
    pressed_     = -1;
    settling_    = true;
    TabItem& tab = item(selected_);
    tab.slide_   = static_cast<float>(dragStart_ - tab.pos_); // From where it was let go of
    slideTabs([this, to] { movePage(selected_, to); });
}

void TabControl::startSliding() {
    Window* host = window();
    if (!host || !host->application().animations()) {
        stopSliding();
        return;
    }
    if (!slideDue_) {
        slideDue_  = std::max<Uint64>(SDL_GetTicks(), 1);
        slideLast_ = 0;
    }
    startTicking();
}

void TabControl::stopSliding() {
    for (int i = 0; i < tabCount(); ++i) item(i).slide_ = 0.0f;
    slideDue_ = 0;
    settling_ = false;
}

bool TabControl::slide(Uint64 now) {
    const Uint64 frameMs = detail::displayFrameMs(window());
    const float keep     = detail::slideKeep(detail::slideElapsed(now, slideLast_, frameMs));
    bool moving = false, moved = false;
    for (int i = 0; i < tabCount(); ++i) {
        TabItem& tab = item(i);
        if (tab.slide_ == 0.0f || (dragging_ && i == selected_)) continue;
        const long before = std::lround(tab.slide_);
        moving |= detail::slideTowards(tab.slide_, 0.0f, keep);
        moved |= std::lround(tab.slide_) != before;
    }
    slideLast_ = now;
    slideDue_  = moving ? now + frameMs : 0; // Then the window sleeps again
    if (!moving) {
        moved |= settling_; // Drawn as any other tab from now on
        settling_ = false;
        if (!dragging_) updateHot(); // Another tab may be under the pointer now
    }
    if (moved && stripWidget_) stripWidget_->invalidate(false); // Maybe in another window
    return moved || !moving;
}

void TabControl::updateHot() {
    hot_      = usableTabAt(pointer_.x, pointer_.y);
    closeHot_ = closeButtonIn(hot_, pointer_.x, pointer_.y);
}

Uint64 TabControl::nextTick() const {
    const Uint64 caret = isRenaming() && !stripWidget_ && editor_ ? editor_->nextTick() : 0;
    return !slideDue_ || (caret && caret < slideDue_) ? caret : slideDue_;
}

bool TabControl::tick(Uint64 now) {
    bool dirty = isRenaming() && !stripWidget_ && editor_ && editor_->tick(now);
    if (slideDue_ && now >= slideDue_) dirty |= slide(now);
    return dirty;
}

bool TabControl::movesWindow() const {
    return tabCount() == 1 && allowTearOff && !dragGroup.empty() && stripWidget_ && stripWidget_->inTitleBar();
}

bool TabControl::tearsOff(int x, int y) const {
    if (!allowTearOff || dragGroup.empty() || tearOffRefused_) return false;
    if (movesWindow()) return true; // As the bar around it does
    const SDL_Rect strip = stripBox();
    const int distance   = px(kTearOffDistance);
    return vertical() ? x < strip.x - distance || x >= strip.x + strip.w + distance
                      : y < strip.y - distance || y >= strip.y + strip.h + distance;
}

// --- Input ---
void TabControl::focusChanged(bool focused) {
    if (!stripWidget_) stripFocusChanged(focused); // Else the strip's focus counts
}

void TabControl::stripFocusChanged(bool focused) {
    if (focused) return;
    endDrag(false); // Moving the focus away (e.g. to another window) cancels a drag
    pressed_ = -1;
    endRename(true);
}

bool TabControl::handleEvent(const SDL_Event& e) {
    bool dirty = false;
    if (!stripWidget_ && handleStripEvent(e, dirty)) return dirty;
    if (TabItem* page = selectedTab(); page && page->isEnabled() && page->isVisible()) dirty |= page->handleEvent(e);
    return dirty;
}

bool TabControl::handleStripEvent(const SDL_Event& e, bool& dirty) {
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        pointer_    = {x, y};
        if (isRenaming() && editor_) dirty |= editor_->handleEvent(e);
        if (pressed_ >= 0 && allowReorder) {
            const int at = along(x, y);
            const int moved = std::max(std::abs(at - pressAt_), movesWindow() ? std::abs(across(x, y) - pressAcross_) : 0);
            if (!dragging_ && moved >= px(kDragThreshold)) beginDrag();
            if (dragging_ && tearsOff(x, y) && detail::TabDrag::begin(*this, {x, y})) {
                dirty = true; // The Application has the drag now
                return true;
            }
            if (dragging_) {
                dragTo(at);
                dirty = true;
                return true;
            }
        }
        const int hot = usableTabAt(x, y);
        if (hot != hot_) {
            hot_  = hot;
            dirty = true;
        }
        const int closeHot = closeButtonIn(hot, x, y);
        if (closeHot != closeHot_) {
            closeHot_ = closeHot;
            dirty     = true;
        }
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        if (isRenaming() && editor_) {
            if (contains(editor_->bounds, x, y)) {
                // SDL counts on from the double-click on the tab: a click right after it
                // places the caret rather than being a triple-click that selects everything
                SDL_Event press = e;
                if (press.button.clicks > renameClicks_) {
                    press.button.clicks -= static_cast<Uint8>(renameClicks_);
                } else {
                    renameClicks_ = 0; // A new run of clicks
                }
                dirty |= editor_->handleEvent(press);
                return true;
            }
            endRename(true); // A press anywhere else keeps the new name
            dirty = true;
        }
        // A close button acts on release over it, without selecting its tab; a
        // middle-click closes a tab with a close button
        const int hit = usableTabAt(x, y);
        if (e.button.button == SDL_BUTTON_LEFT) {
            const int closeHit = closeButtonIn(hit, x, y);
            if (closeHit >= 0) {
                closePressed_ = closeHit;
                dirty         = true;
                return true;
            }
        }
        if (e.button.button == SDL_BUTTON_MIDDLE) {
            if (hit >= 0 && hasCloseButton(item(hit))) {
                middlePressed_ = hit;
                dirty          = true;
                return true;
            }
        }
        const int index = e.button.button == SDL_BUTTON_LEFT ? hit : -1;
        if (index >= 0) {
            dirty = true;
            if (e.button.clicks >= 2 && index == selected_ && startRename(index)) {
                renameClicks_ = e.button.clicks;
                return true;
            }
            select(index, true);
            pressed_        = index;
            tearOffRefused_ = false;
            pressAt_     = along(x, y);
            pressAcross_ = across(x, y);
            grab_        = pressAt_ - (stripStart() + item(index).pos_ - offset_);
            return true;
        }
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        const int closing = e.button.button == SDL_BUTTON_LEFT     ? std::exchange(closePressed_, -1)
                            : e.button.button == SDL_BUTTON_MIDDLE ? std::exchange(middlePressed_, -1)
                                                                   : -1;
        if (closing >= 0) {
            const int hit   = usableTabAt(x, y);
            const bool over = e.button.button == SDL_BUTTON_LEFT ? closeButtonIn(hit, x, y) == closing : hit == closing;
            if (over) closeByUser(closing);
            hot_      = usableTabAt(x, y); // Another tab may be there now
            closeHot_ = closeButtonIn(hot_, x, y);
            dirty     = true;
            return true;
        }
        if (isRenaming() && editor_) dirty |= editor_->handleEvent(e);
        if (e.button.button == SDL_BUTTON_LEFT && pressed_ >= 0) {
            endDrag(true);
            pressed_  = -1;
            hot_      = usableTabAt(x, y);
            closeHot_ = closeButtonIn(hot_, x, y);
            dirty     = true;
        }
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
        const int x = toPixel(e.wheel.mouse_x), y = toPixel(e.wheel.mouse_y);
        if (!contains(stripBox(), x, y)) break;
        // Down or right scrolls towards the last tab
        wheelRest_ += (e.wheel.y != 0.0f ? -e.wheel.y : e.wheel.x) * px(kWheelStep);
        const int by = static_cast<int>(wheelRest_);
        wheelRest_ -= static_cast<float>(by);
        if (!scrollStrip(offset_ + by)) {
            if (by) wheelRest_ = 0; // At the end: don't save up movement past it
            return true;
        }
        hot_      = usableTabAt(x, y);
        closeHot_ = closeButtonIn(hot_, x, y);
        dirty     = true;
        return true;
    }
    default:
        break;
    }
    return false;
}

bool TabControl::handleKey(const SDL_KeyboardEvent& key) {
    // With a TabStrip, the keys for the strip are the strip's; focused from a
    // hidden page, the control still takes Ctrl+Tab and the like
    if (stripWidget_) return handleTabKey(key);
    return handleStripKey(key);
}

bool TabControl::handleStripKey(const SDL_KeyboardEvent& key) {
    if (dragging_) {
        if (key.down && key.key == SDLK_ESCAPE) {
            endDrag(false);
            return true;
        }
        return false;
    }

    if (isRenaming() && editor_) {
        if (!key.down) return editor_->handleKey(key);
        if (!(key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
            switch (key.key) {
            case SDLK_RETURN:
            case SDLK_KP_ENTER: endRename(true); return true;
            case SDLK_ESCAPE:   endRename(false); return true;
            case SDLK_UP:
            case SDLK_DOWN:     return true;
            default:            break;
            }
        }
        if (editor_->handleKey(key)) return true;
        if (isModifierKey(key.key)) return false; // Shift for a capital, Ctrl for a shortcut
        endRename(true); // Keys the box doesn't use (Tab, Ctrl+Tab, menu keys) end the edit and work as usual
    }

    if (!key.down) return false;
    if (handleTabKey(key)) return true;
    if (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) return false;
    const int count = tabCount();
    if (count == 0 || !isStripShown()) return false; // The keys for the strip
    int to = -1; // Disabled tabs are skipped; with none left that way, the selection stays
    if (key.key == (vertical() ? SDLK_UP : SDLK_LEFT)) {
        to = nextUsable(selected_, -1, false);
    } else if (key.key == (vertical() ? SDLK_DOWN : SDLK_RIGHT)) {
        to = nextUsable(selected_, 1, false);
    } else if (key.key == SDLK_HOME) {
        to = nextUsable(-1, 1, false);
    } else if (key.key == SDLK_END) {
        to = nextUsable(count, -1, false);
    } else {
        return key.key == SDLK_F2 && startRename(selected_);
    }
    if (to >= 0) select(to, true);
    return true;
}

bool TabControl::handleTabKey(const SDL_KeyboardEvent& key) {
    const int count = tabCount();
    if (!key.down || count == 0 || !(key.mod & SDL_KMOD_CTRL) || (key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI))) {
        return false;
    }
    const bool shift = (key.mod & SDL_KMOD_SHIFT) != 0;
    int step         = 0;
    bool move        = false;
    switch (key.key) {
    case SDLK_TAB:      step = shift ? -1 : 1; break;
    case SDLK_PAGEDOWN: step = 1; move = shift; break;
    case SDLK_PAGEUP:   step = -1; move = shift; break;
    default:            return false;
    }
    if (dragging_) return true;

    if (move) {
        if (!allowReorder) return false;
        const int from = selected_, to = selected_ + step;
        if (to < 0 || to >= count) return true; // Already at that end
        slideTabs([this, from, to] { moveTab(from, to); });
        if (onTabMoved) onTabMoved(from, to);
        return true;
    }
    if (const int to = nextUsable(selected_, step, true); to >= 0) select(to, true);
    return true;
}

bool TabControl::handleTextInput(std::string_view input) {
    return isRenaming() && !stripWidget_ && editor_ && editor_->handleTextInput(input);
}

// --- Rendering ---
void TabControl::render(RenderContext& ctx) {
    if (!stripInside()) {
        if (TabItem* page = selectedTab(); page && page->isVisible()) page->render(ctx);
        return;
    }
    if (folder()) renderPane(ctx);
    if (TabItem* page = selectedTab(); page && page->isVisible()) page->render(ctx);

    // A line between the strip and the page; the folder pane has its own border,
    // and joined tabs run into the page
    SDL_Renderer* renderer = ctx.renderer;
    const int line         = px(1);
    if (!folder() && !joined()) {
        setDrawColor(renderer, ctx.theme.menuSeparator);
        switch (placement_) {
        case Placement::Top:    fillRect(renderer, {bounds.x, strip_.y + strip_.h, bounds.w, line}); break;
        case Placement::Bottom: fillRect(renderer, {bounds.x, strip_.y - line, bounds.w, line}); break;
        case Placement::Left:   fillRect(renderer, {strip_.x + strip_.w, bounds.y, line, bounds.h}); break;
        case Placement::Right:  fillRect(renderer, {strip_.x - line, bounds.y, line, bounds.h}); break;
        }
    }
    renderStrip(ctx);
}

void TabControl::renderStrip(RenderContext& ctx) {
    // The folder style's selected tab is drawn last, over the pane's border,
    // joining it. A TabStrip has no pane, but on a menu bar's bottom line the
    // tab covers that line the same way.
    const SDL_Rect strip = stripBox();
    const bool join      = (folder() && !stripWidget_) || (stripWidget_ && stripWidget_->drawsOverLine());
    if (joined() && !(stripWidget_ && stripWidget_->inTitleBar())) { // A title bar is in this color all over
        setDrawColor(ctx.renderer, ctx.theme.tabStripBg);
        fillRect(ctx.renderer, strip);
    }
    ClipScope clip(ctx.renderer, join ? growAcross(strip, 0, px(1)) : strip);
    if (clip.empty()) return;
    const bool onTop = dragging_ || settling_ || folder();
    const int pad    = folder() ? px(1) : 0; // Folder tabs share a 1 px border into the next slot
    for (int i = 0; i < tabCount(); ++i) {
        if (onTop && i == selected_) continue;
        const SDL_Rect slot = tabRect(i);
        if (slot.x + slot.w + pad <= strip.x || slot.x >= strip.x + strip.w ||
            slot.y + slot.h + pad <= strip.y || slot.y >= strip.y + strip.h) {
            continue;
        }
        renderTab(ctx, i);
    }
    if (onTop && tab(selected_)) renderTab(ctx, selected_); // Over the others; none without tabs
    if (isRenaming() && editor_) editor_->render(ctx);
}

void TabControl::renderPane(RenderContext& ctx) {
    const Theme& theme = ctx.theme;
    const int radius   = px(theme.cornerRadius), line = px(1);
    fillRoundedRectWithBorder(ctx.renderer, pane_, radius, theme.inputBg, theme.dialogBorder, line);

    // Square at the strip's start, under the first tab's straight side
    const int r = std::min({radius, pane_.w, pane_.h});
    if (r <= 0) return;
    SDL_Rect corner = {pane_.x, pane_.y, r, r};
    if (placement_ == Placement::Bottom) corner.y = pane_.y + pane_.h - r;
    if (placement_ == Placement::Right) corner.x = pane_.x + pane_.w - r;
    ClipScope clip(ctx.renderer, corner);
    if (!clip.empty()) fillRoundedRectWithBorder(ctx.renderer, pane_, 0, theme.inputBg, theme.dialogBorder, line);
}

void TabControl::renderTab(RenderContext& ctx, int index) {
    if (folder()) {
        renderFolderTab(ctx, index);
        return;
    }
    if (joined()) {
        renderJoinedTab(ctx, index);
        return;
    }
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;
    TabItem& tab           = item(index);
    const SDL_Rect slot    = tabRect(index);
    const int inset        = px(kInset);
    const SDL_Rect shade   = {slot.x + inset, slot.y + inset, slot.w - inset * 2, slot.h - inset * 2};
    const bool selected    = index == selected_;
    const bool enabled     = tabEnabled(tab);
    const int radius       = px(theme.cornerRadius);

    // Like the items of a combo box list: the selected tab is shaded and marked
    // with an accent bar, the hovered one shaded. A dragged tab is lifted.
    if ((dragging_ || settling_) && selected) {
        fillRoundedRectWithBorder(renderer, shade, radius, theme.menuBg, theme.menuBorder, px(1));
    }
    if (selected) fillRoundedRect(renderer, shade, radius, theme.menuHighlight);
    if (index == hot_ && !dragging_) fillRoundedRect(renderer, shade, radius, theme.menuHighlight);
    if (selected) {
        // On the page's side of horizontal tabs, the outer side of vertical ones, along
        // the whole tab but clear of the shading's rounded corners
        const int ends = std::max(radius, px(kIndicatorMinInset)), thick = px(kIndicatorThickness);
        const int x = shade.x + ends, w = std::max(shade.w - ends * 2, 1);
        const int y = shade.y + ends, h = std::max(shade.h - ends * 2, 1);
        SDL_Rect bar;
        switch (placement_) {
        case Placement::Top:    bar = {x, shade.y + shade.h - thick, w, thick}; break;
        case Placement::Bottom: bar = {x, shade.y, w, thick}; break;
        case Placement::Left:   bar = {shade.x, y, thick, h}; break;
        case Placement::Right:  bar = {shade.x + shade.w - thick, y, thick, h}; break;
        }
        fillRoundedRect(renderer, bar, px(1), enabled ? theme.accentNormal : theme.accentDisabled);
    }
    if (selected && stripFocused() && ctx.focusVisible && !isRenaming()) {
        strokeRoundedRect(renderer, shade, radius, theme.focusRing, px(1));
    }

    if (index == renaming_) return; // The rename box covers the header
    const SDL_Color color = !enabled ? theme.textDisabled : (selected ? theme.textPrimary : theme.textSecondary);
    renderHeader(ctx, index, slot, color);
    renderCloseButton(ctx, index, color);
}

void TabControl::renderHeader(RenderContext& ctx, int index, const SDL_Rect& face, SDL_Color color) {
    // The icon and the header, centered on a horizontal tab, at the start of a
    // vertical or joined one, either way clear of the close button
    TabItem& tab = item(index);
    TTF_Font* font = headerFont(ctx) ? headerFont(ctx) : ctx.font;
    if (maxTabWidth_ <= 0) tab.fittedWidth_ = -1;
    const std::string& shown = maxTabWidth_ > 0 ? tab.fitHeader(font, tab.textRoom_) : tab.header_;
    tab.cache_.update(ctx, shown, color, font);
    if (!tab.cache_.texture && !tab.icon_) return;
    const int textWidth = tab.cache_.texture ? tab.cache_.width : 0, icon = iconRoom(tab, scale());
    const int textInset = px(sizes().verticalInset), close = closeRoom(tab);
    const int startX    = vertical() ? face.x + textInset
                          : joined() ? face.x + px(sizes().paddingX)
                                     : face.x + (face.w - close - icon - textWidth) / 2;
    const SDL_Rect text = {startX + icon, face.y + (face.h - tab.cache_.height) / 2, tab.cache_.width, tab.cache_.height};
    const int closeEnd  = close ? close + px(sizes().paddingX) / 2 : 0; // The button and the gap before it
    const SDL_Rect room = vertical() ? SDL_Rect{face.x + textInset, face.y, face.w - textInset * 2 - close, face.h}
                                     : SDL_Rect{face.x, face.y, face.w - closeEnd, face.h};
    ClipScope scope(ctx.renderer, room);
    if (scope.empty()) return;
    if (tab.icon_) {
        const int side     = px(tab.iconSize_);
        const SDL_Rect dst = {startX, face.y + (face.h - side) / 2, side, side};
        if (tab.monochromeIcon_) tab.icon_->drawMask(ctx.renderer, dst, color);
        else tab.icon_->draw(ctx.renderer, dst, tabEnabled(tab) ? 255 : 100);
    }
    if (tab.cache_.texture) drawTexture(ctx.renderer, tab.cache_.texture, text);
}

void TabControl::renderCloseButton(RenderContext& ctx, int index, SDL_Color color) {
    const SDL_Rect button = closeButtonRect(index);
    if (button.w <= 0) return;
    // Shaded while the pointer is over it, more while it is pressed there
    const Theme& theme = ctx.theme;
    const int radius   = px(theme.cornerRadius);
    if (index == closeHot_) {
        fillRoundedRect(ctx.renderer, button, radius, theme.menuHighlight);
        if (index == closePressed_) fillRoundedRect(ctx.renderer, button, radius, theme.menuHighlight);
    }
    const int glyph = px(kCloseGlyph);
    drawGlyph(ctx.renderer, Glyph::Cross,
              {button.x + (button.w - glyph) / 2, button.y + (button.h - glyph) / 2, glyph, glyph}, color);
}

void TabControl::renderFolderTab(RenderContext& ctx, int index) {
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;
    TabItem& tab           = item(index);
    const bool selected    = index == selected_;
    const bool enabled     = tabEnabled(tab);
    const int radius       = px(theme.cornerRadius), line = px(1);

    // Like Qt's Fusion tabs: the selected tab has the pane's color and stands out,
    // the others sit lower in a darker shade, lighter while hovered. Neighbours
    // share a border: each is drawn a line longer, under the next one.
    const SDL_Rect face = tabFace(index);
    SDL_Rect shape      = face;
    (vertical() ? shape.h : shape.w) += line;
    // As far below the window background as the pane is above it: darker in light and dark themes
    SDL_Color fill = selected ? theme.inputBg : mix(theme.inputBg, theme.windowBg, 2.0f);
    if (index == hot_ && !selected) fill = over(fill, theme.menuHighlight);
    {
        // Rounded on the strip's outer side only: drawn longer towards the page and
        // cut off at the strip's edge, or for the selected tab past the pane's border
        ClipScope clip(renderer, growAcross(shape, 0, selected ? line : 0));
        if (!clip.empty()) {
            fillRoundedRectWithBorder(renderer, growAcross(shape, 0, radius + line * 2), radius, fill,
                                      theme.dialogBorder, line);
        }
    }
    if (selected && stripFocused() && ctx.focusVisible && !isRenaming()) {
        const int inset = px(kFolderFocusInset);
        strokeRoundedRect(renderer, {face.x + inset, face.y + inset, face.w - inset * 2, face.h - inset * 2},
                          std::max(radius - line, 0), theme.focusRing, line);
    }

    if (index == renaming_) return; // The rename box covers the header
    const SDL_Color color = enabled ? theme.textPrimary : theme.textDisabled;
    renderHeader(ctx, index, face, color);
    renderCloseButton(ctx, index, color);
}

void TabControl::renderJoinedTab(RenderContext& ctx, int index) {
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;
    TabItem& tab           = item(index);
    const bool selected    = index == selected_;
    const bool enabled     = tabEnabled(tab);
    const int radius       = theme.cornerRadius > 0 ? px(theme.cornerRadius + kJoinedRounding) : 0;
    const int line         = px(1);

    // Like a browser's tabs: the selected one is a piece of the window below
    // it, the others only their headers on the strip, shaded while hovered
    const SDL_Rect face = tabFace(index);
    if (selected) {
        // Rounded on the strip's outer side only, and over a menu bar's line
        const int past = stripWidget_ && stripWidget_->drawsOverLine() ? line : 0;
        ClipScope clip(renderer, growAcross(face, 0, past));
        if (!clip.empty()) fillRoundedRect(renderer, growAcross(face, 0, radius + line * 2), radius, theme.windowBg);
        if (stripFocused() && ctx.focusVisible && !isRenaming()) {
            const int inset = px(kFolderFocusInset);
            strokeRoundedRect(renderer, {face.x + inset, face.y + inset, face.w - inset * 2, face.h - inset * 2},
                              std::max(radius - inset, 0), theme.focusRing, line);
        }
    } else {
        if (index == hot_) {
            const SDL_Rect shade = growAcross(face, 0, -px(kJoinedHoverGap));
            fillRoundedRect(renderer, shade, px(theme.cornerRadius), theme.menuHighlight);
        }
        // A line after it, but not beside the selected tab or a shaded one
        if (index != hot_ && index + 1 != hot_ && index + 1 != selected_) {
            const int inset = px(kJoinedDividerInset);
            setDrawColor(renderer, theme.divider);
            fillRect(renderer, vertical() ? SDL_Rect{face.x + inset, face.y + face.h - line, face.w - inset * 2, line}
                                          : SDL_Rect{face.x + face.w - line, face.y + inset, line, face.h - inset * 2});
        }
    }

    if (index == renaming_) return; // The rename box covers the header
    const SDL_Color color = !enabled ? theme.textDisabled : (selected ? theme.textPrimary : theme.textSecondary);
    renderHeader(ctx, index, face, color);
    renderCloseButton(ctx, index, color);
}

bool TabControl::tabEnabled(const TabItem& tab) const {
    return tab.isEnabled() && (!stripWidget_ || stripWidget_->isEnabled());
}

// --- TabStrip ---
TabStrip::~TabStrip() {
    if (!control_) return;
    // A drag or rename in progress ends without callbacks: the strip is going
    TabControl& control   = *std::exchange(control_, nullptr);
    control.endDrag(false);
    control.endRename(false);
    control.pressed_      = control.hot_ = control.closeHot_ = -1;
    control.closePressed_ = control.middlePressed_ = -1;
    control.stripWidget_  = nullptr;
}

void TabStrip::setTabControl(TabControl* control) {
    if (control == control_) return;
    if (control_) control_->attachStrip(nullptr); // Its tabs go back into it
    if (control) control->attachStrip(this);      // Unbinds the strip it had
    control_ = control;
    invalidate();
}

bool TabStrip::takesFocusAt(int x, int y) const {
    return control_ && control_->usable(control_->tabAt(x, y)) && control_->closeButtonAt(x, y) < 0;
}

Widget* TabStrip::contextTargetAt(int x, int y) {
    TabItem* item = control_ ? control_->tab(control_->tabAt(x, y)) : nullptr;
    return item ? static_cast<Widget*>(item) : this;
}

SDL_Rect TabStrip::contextAnchor() const {
    if (!control_) return bounds;
    const SDL_Rect selected = control_->tabRect(control_->selectedIndex());
    const SDL_Rect strip    = control_->stripBox();
    SDL_Rect visible;
    return SDL_GetRectIntersection(&selected, &strip, &visible) ? visible : bounds;
}

bool TabStrip::handleEvent(const SDL_Event& e) {
    if (!control_ || !control_->isEnabled()) return false;
    bool dirty = false;
    control_->handleStripEvent(e, dirty);
    return dirty;
}

bool TabStrip::handleKey(const SDL_KeyboardEvent& key) {
    return control_ && control_->handleStripKey(key);
}

bool TabStrip::handleTextInput(std::string_view input) {
    return control_ && control_->isRenaming() && control_->editor_ && control_->editor_->handleTextInput(input);
}

SDL_Rect TabStrip::textInputArea() const {
    return control_ && control_->isRenaming() && control_->editor_ ? control_->editor_->bounds : bounds;
}

Uint64 TabStrip::nextTick() const {
    return control_ && control_->isRenaming() && control_->editor_ ? control_->editor_->nextTick() : 0;
}

bool TabStrip::tick(Uint64 now) {
    return control_ && control_->isRenaming() && control_->editor_ && control_->editor_->tick(now);
}

SDL_Point TabStrip::measureContent(const LayoutContext& ctx, SDL_Point available) {
    if (!control_ || !control_->isStripShown()) return {0, 0};
    const bool vertical   = control_->vertical();
    const SDL_Point strip = control_->measureStrip(ctx, vertical ? available.y : available.x); // {length, thickness}
    return vertical ? SDL_Point{strip.y, strip.x} : strip;
}

void TabStrip::layout(const SDL_Rect& rect) {
    bounds = rect;
    if (control_) control_->placeStrip();
}

void TabStrip::offsetBounds(int dx, int dy) {
    bounds.x += dx;
    bounds.y += dy;
    if (control_ && control_->isRenaming() && control_->editor_) control_->editor_->offsetBounds(dx, dy);
}

bool TabStrip::drawsOverLine() const {
    if (!openOntoLine_ || !control_ || control_->placement() != TabControl::Placement::Top) return false;
    if (!control_->folder() && !control_->joined()) return false;
    // In the menu bar's row, maybe inside a panel there, right above its line
    for (const Widget* widget = parent(); widget; widget = widget->parent()) {
        if (const auto* bar = dynamic_cast<const MenuBar*>(widget)) {
            const SDL_Rect line = bar->bottomLineRect();
            return line.h > 0 && bounds.y + bounds.h == line.y;
        }
    }
    return false;
}

bool TabStrip::inTitleBar() const {
    for (const Widget* widget = parent(); widget; widget = widget->parent()) {
        if (dynamic_cast<const TitleBar*>(widget)) return true;
    }
    return false;
}

void TabStrip::render(RenderContext& ctx) {
    if (control_ && control_->isStripShown()) control_->renderStrip(ctx);
}

void TabStrip::focusChanged(bool focused) {
    if (control_) control_->stripFocusChanged(focused);
}

} // namespace velo
