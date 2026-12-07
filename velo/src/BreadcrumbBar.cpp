#include "velo/BreadcrumbBar.h"

#include "velo/Image.h"
#include "velo/Menu.h"
#include "velo/TextBox.h"
#include "velo/Window.h"

#include <algorithm>
#include <utility>

namespace velo {

namespace {

constexpr int kPaddingY       = 6;  // Above and below a line of text, as in a text box
constexpr int kInset          = 2;  // Between the border and the first button
constexpr int kShadeInset     = 3;  // Above and below a button's shading
constexpr int kChevronSize    = 8;
constexpr Uint8 kDisabledAlpha = 100; // Of an icon in its own colors, while disabled

} // namespace

// --- The text box ---
class BreadcrumbBar::EditBox : public TextBox {
public:
    explicit EditBox(BreadcrumbBar& owner) : owner_(owner) {}

    bool handleKey(const SDL_KeyboardEvent& key) override {
        if (key.down && !(key.mod & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
            switch (key.key) {
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                // The open suggestion list first: Enter chooses its highlighted row
                if (handleSuggestionKey(key)) return true;
                if (!key.repeat) owner_.submitEdit(getText());
                return true;
            case SDLK_ESCAPE:
                if (handleSuggestionKey(key)) return true; // Only closes the list
                owner_.cancelEdit(true, true);
                return true;
            default:
                break;
            }
        }
        return TextBox::handleKey(key);
    }

protected:
    void focusLeft() override { owner_.editorLostFocus(); }

    // The list is as wide as the bar, below it
    SDL_Rect suggestionAnchor() const override { return owner_.bounds; }

    // Choosing a row submits it, as Enter would
    void suggestionChosen(size_t, const std::string& text) override {
        if (owner_.isEditing()) owner_.submitEdit(text);
    }

private:
    BreadcrumbBar& owner_;
};

BreadcrumbBar::BreadcrumbBar() : menu_(std::make_unique<ContextMenu>()) {
    auto editor = std::make_unique<EditBox>(*this);
    editor_     = editor.get();
    editor_->setVisible(false);
    addChild(std::move(editor));

    adopt(*menu_);
    menu_->onOpening        = [this](Widget&) { fillMenu(); };
    menu_->onPointerOutside = [this](int x, int y) { return menuHover(x, y); };
    menu_->onUnusedKey      = [this](const SDL_KeyboardEvent& key) { return menuKey(key); };
    setPartToolTips(true); // A cut crumb's whole text
}

BreadcrumbBar::~BreadcrumbBar() = default;

TextBox* BreadcrumbBar::editBox() const { return editor_; }

// --- Crumbs ---
void BreadcrumbBar::setCrumbs(std::vector<Crumb> crumbs) {
    closeMenu();
    crumbs_ = std::move(crumbs);
    views_.clear();
    for (size_t i = 0; i < crumbs_.size(); ++i) views_.push_back(std::make_unique<View>());
    firstShown_   = 0;
    overflow_     = {0, 0, 0, 0};
    hot_ = pressed_ = Part{};
    pressedEmpty_   = false;
    contextCrumb_.reset();
    focusPart_ = crumbs_.empty() ? Part{} : Part{PartKind::Crumb, crumbs_.size() - 1};
    invalidate();
}

bool BreadcrumbBar::hasChevron(size_t index) const {
    return index < crumbs_.size() && (crumbs_[index].hasMenu || index + 1 < crumbs_.size());
}

std::optional<SDL_Rect> BreadcrumbBar::crumbRect(size_t index) const {
    if (index >= views_.size() || index < firstShown_ || views_[index]->rect.w <= 0) return std::nullopt;
    return views_[index]->rect;
}

std::optional<SDL_Rect> BreadcrumbBar::chevronRect(size_t index) const {
    if (!crumbRect(index) || !crumbs_[index].hasMenu || views_[index]->chevron.w <= 0) return std::nullopt;
    return views_[index]->chevron;
}

std::optional<SDL_Rect> BreadcrumbBar::overflowRect() const {
    if (firstShown_ == 0 || overflow_.w <= 0) return std::nullopt;
    return overflow_;
}

bool BreadcrumbBar::isCrumbCut(size_t index) const { return index < views_.size() && views_[index]->cut; }

std::optional<size_t> BreadcrumbBar::crumbAt(int x, int y) const {
    const Part part = editing_ ? Part{} : partAt(x, y);
    return part.kind == PartKind::Crumb ? std::optional<size_t>(part.index) : std::nullopt;
}

std::optional<size_t> BreadcrumbBar::crumbOf(const Part& part) const {
    const bool crumb = part.kind == PartKind::Crumb || part.kind == PartKind::Chevron || part.kind == PartKind::Separator;
    return crumb && part.index < crumbs_.size() ? std::optional<size_t>(part.index) : std::nullopt;
}

BreadcrumbBar::Part BreadcrumbBar::partAt(int x, int y) const {
    if (!contains(bounds, x, y)) return {};
    if (firstShown_ > 0 && contains(overflow_, x, y)) return {PartKind::Overflow, 0};
    for (size_t i = firstShown_; i < views_.size(); ++i) {
        if (contains(views_[i]->rect, x, y)) return {PartKind::Crumb, i};
        if (contains(views_[i]->chevron, x, y)) {
            return {crumbs_[i].hasMenu ? PartKind::Chevron : PartKind::Separator, i};
        }
    }
    return {};
}

SDL_Rect BreadcrumbBar::partRect(const Part& part) const {
    switch (part.kind) {
    case PartKind::Overflow: return overflow_;
    case PartKind::Crumb:    return part.index < views_.size() ? views_[part.index]->rect : SDL_Rect{0, 0, 0, 0};
    case PartKind::Chevron:
    case PartKind::Separator: return part.index < views_.size() ? views_[part.index]->chevron : SDL_Rect{0, 0, 0, 0};
    default:                 return {0, 0, 0, 0};
    }
}

bool BreadcrumbBar::showing(const Part& part) const {
    switch (part.kind) {
    case PartKind::Overflow: return overflowRect().has_value();
    case PartKind::Crumb:    return crumbRect(part.index).has_value();
    case PartKind::Chevron:  return chevronRect(part.index).has_value();
    default:                 return false;
    }
}

std::vector<BreadcrumbBar::Part> BreadcrumbBar::focusOrder() const {
    std::vector<Part> parts;
    if (overflowRect()) parts.push_back({PartKind::Overflow, 0});
    for (size_t i = firstShown_; i < crumbs_.size(); ++i) {
        if (crumbRect(i)) parts.push_back({PartKind::Crumb, i});
        if (chevronRect(i)) parts.push_back({PartKind::Chevron, i});
    }
    return parts;
}

BreadcrumbBar::Part BreadcrumbBar::menuPartOf(const Part& part) const {
    if (part.kind == PartKind::Overflow) return showing(part) ? part : Part{};
    if (part.kind != PartKind::Crumb && part.kind != PartKind::Chevron) return {};
    const Part chevron = {PartKind::Chevron, part.index};
    return showing(chevron) ? chevron : Part{};
}

void BreadcrumbBar::checkFocusPart() {
    if (showing(focusPart_)) return;
    // A crumb that went into the overflow menu is behind its button; else the last crumb
    const std::optional<size_t> crumb = crumbOf(focusPart_);
    if (crumb && *crumb < firstShown_ && overflowRect()) {
        focusPart_ = {PartKind::Overflow, 0};
    } else if (crumb && crumbRect(*crumb)) {
        focusPart_ = {PartKind::Crumb, *crumb}; // Its chevron went
    } else {
        focusPart_ = crumbs_.empty() ? Part{} : Part{PartKind::Crumb, crumbs_.size() - 1};
    }
}

// --- Layout ---
SDL_Point BreadcrumbBar::measureContent(const LayoutContext& ctx, SDL_Point available) {
    font_ = ctx.font;
    for (size_t i = 0; i < crumbs_.size(); ++i) {
        views_[i]->textWidth = views_[i]->measured.measure(ctx, crumbs_[i].text).x;
    }
    editor_->measure(ctx, available);
    // As tall as a text box, which the edit box is
    return {px(kDefaultWidth), std::max(ctx.textSize("Ag").y + px(kPaddingY) * 2, px(kMinHeight))};
}

void BreadcrumbBar::layout(const SDL_Rect& rect) {
    bounds = rect;
    editor_->arrange(rect); // In place of the crumbs; no bounds while hidden
    placeCrumbs();
}

void BreadcrumbBar::offsetBounds(int dx, int dy) {
    if (bounds.w > 0 || bounds.h > 0) {
        bounds.x += dx;
        bounds.y += dy;
    }
    if (overflow_.w > 0 || overflow_.h > 0) {
        overflow_.x += dx;
        overflow_.y += dy;
    }
    for (auto& view : views_) {
        if (view->rect.w > 0 || view->rect.h > 0) {
            view->rect.x += dx;
            view->rect.y += dy;
        }
        if (view->chevron.w > 0 || view->chevron.h > 0) {
            view->chevron.x += dx;
            view->chevron.y += dy;
        }
    }
    editor_->offsetBounds(dx, dy);
}

void BreadcrumbBar::placeCrumbs() {
    const size_t count = crumbs_.size();
    const int border = px(1), padding = px(kCrumbPadding), overflowW = px(kOverflowWidth);
    const int top = bounds.y + border, height = std::max(bounds.h - border * 2, 0);
    const int left = bounds.x + border + px(kInset);
    const int room = bounds.w - border * 2 - px(kInset) - px(kEmptyRoom); // For the buttons

    const auto iconWidth  = [&](size_t i) { return crumbs_[i].icon ? px(kIconSize) + px(kIconGap) : 0; };
    const auto crumbWidth = [&](size_t i) { return padding * 2 + iconWidth(i) + views_[i]->textWidth; };
    const auto chevronWidth = [&](size_t i) { return hasChevron(i) ? px(kChevronWidth) : 0; };

    // The crumbs from the left go into the overflow menu until the rest fit
    // beside its button; the last one always shows (reverse scan, zero heap allocations)
    firstShown_ = count > 0 ? count - 1 : 0;
    int tailWidth = 0;
    for (size_t i = count; i-- > 0;) {
        tailWidth += crumbWidth(i) + chevronWidth(i);
        if (tailWidth + (i > 0 ? overflowW : 0) <= room) {
            firstShown_ = i;
        } else {
            break;
        }
    }

    int x     = left;
    overflow_ = {0, 0, 0, 0};
    if (firstShown_ > 0) {
        overflow_ = {x, top, overflowW, height};
        x += overflowW;
    }
    for (size_t i = 0; i < count; ++i) {
        View& view   = *views_[i];
        view.rect    = {0, 0, 0, 0};
        view.chevron = {0, 0, 0, 0};
        view.cut     = false;
        view.shown   = crumbs_[i].text;
        if (i < firstShown_) continue;

        int width = crumbWidth(i);
        if (i + 1 == count) {
            // Alone and still too wide: its text is cut
            const int most = left + room - x - chevronWidth(i);
            if (width > most) {
                width          = std::max(most, std::min(width, px(kMinCrumbWidth)));
                view.cut       = true;
                const int text = std::max(width - padding * 2 - iconWidth(i), 0);
                view.shown     = ellipsize(font_, crumbs_[i].text, text);
            }
        }
        view.rect = {x, top, width, height};
        x += width;
        if (hasChevron(i)) {
            view.chevron = {x, top, px(kChevronWidth), height};
            x += px(kChevronWidth);
        }
    }
    checkFocusPart();
    if (!showing(hot_)) hot_ = Part{};
    if (!showing(pressed_)) pressed_ = Part{};
}

// --- Mouse ---
bool BreadcrumbBar::handleEvent(const SDL_Event& e) {
    if (editing_) {
        bool dirty = editor_->handleEvent(e);
        // A press anywhere else gives up the edit, as in Explorer; one that
        // focuses another widget has done so already
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !contains(bounds, toPixel(e.button.x), toPixel(e.button.y))) {
            cancelEdit(true, false);
            dirty = true;
        }
        return dirty;
    }

    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        Part at = partAt(toPixel(e.motion.x), toPixel(e.motion.y));
        if (at.kind == PartKind::Separator) at = Part{};
        if (at == hot_) return false;
        hot_ = at;
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        if (!contains(bounds, x, y)) return false;
        const Part at = partAt(x, y);
        if (e.button.button == SDL_BUTTON_RIGHT) {
            contextCrumb_ = crumbOf(at); // For the context menu that opens on the release
            return false;
        }
        if (e.button.button != SDL_BUTTON_LEFT) return false;
        if (showing(at)) focusPart_ = at;
        if (at.kind == PartKind::Chevron || at.kind == PartKind::Overflow) {
            openMenu(at); // On the press, so that releasing over an item picks it
            return true;
        }
        pressed_      = at.kind == PartKind::Crumb ? at : Part{};
        pressedEmpty_ = at.kind == PartKind::None;
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (e.button.button != SDL_BUTTON_LEFT) return false;
        const Part pressed = std::exchange(pressed_, Part{});
        const bool empty   = std::exchange(pressedEmpty_, false);
        if (pressed.kind == PartKind::None && !empty) return false;
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        const Part at = partAt(x, y);
        if (pressed.kind == PartKind::Crumb) {
            if (at == pressed) clickCrumb(pressed.index);
        } else if (contains(bounds, x, y) && at.kind == PartKind::None) {
            beginEdit(); // A click on the empty room
        }
        return true;
    }
    default:
        return false;
    }
}

void BreadcrumbBar::clickCrumb(size_t index) {
    if (index >= crumbs_.size()) return;
    if (const auto callback = onCrumbClicked) callback(index); // A copy: it may set another, and other crumbs
}

// --- Menus ---
std::optional<size_t> BreadcrumbBar::openMenuCrumb() const {
    return menu_->isOpen() && menuPart_.kind == PartKind::Chevron ? std::optional<size_t>(menuPart_.index)
                                                                 : std::nullopt;
}

bool BreadcrumbBar::isOverflowMenuOpen() const { return menu_->isOpen() && menuPart_.kind == PartKind::Overflow; }

bool BreadcrumbBar::openCrumbMenu(size_t index) { return openMenu({PartKind::Chevron, index}); }

bool BreadcrumbBar::openOverflowMenu() { return openMenu({PartKind::Overflow, 0}); }

void BreadcrumbBar::closeMenu() {
    if (!menu_->isOpen()) return;
    menu_->close();
    invalidate(false);
}

bool BreadcrumbBar::openMenu(const Part& part) {
    Window* host = window();
    if (!host || editing_) return false;
    host->updateLayout(); // The crumbs may be new
    if (!showing(part)) return false;

    // Below the bar, from the button's left edge
    const SDL_Rect button = partRect(part);
    menuPart_             = part;
    focusPart_            = part;
    invalidate(false);
    return host->showDropdownMenu(*this, {button.x, bounds.y, button.w, bounds.h});
}

void BreadcrumbBar::fillMenu() {
    menu_->clearItems();
    if (menuPart_.kind == PartKind::Overflow) {
        // The crumbs that don't show, the nearest first
        for (size_t i = std::min(firstShown_, crumbs_.size()); i-- > 0;) {
            auto item = std::make_unique<MenuItem>("");
            item->setText(crumbs_[i].text); // A name: no access key
            item->onClick = [this, i] { clickCrumb(i); };
            menu_->addItem(std::move(item));
        }
    } else if (menuPart_.kind == PartKind::Chevron && menuPart_.index < crumbs_.size()) {
        if (const auto callback = onCrumbMenuOpening) callback(menuPart_.index, *menu_);
    }
}

bool BreadcrumbBar::menuHover(int x, int y) {
    // Over another button with a menu: that one's opens instead, as in a menu bar
    const Part at = partAt(x, y);
    if ((at.kind != PartKind::Chevron && at.kind != PartKind::Overflow) || at == menuPart_) return false;
    openMenu(at);
    return true;
}

bool BreadcrumbBar::menuKey(const SDL_KeyboardEvent& key) {
    if ((key.key != SDLK_LEFT && key.key != SDLK_RIGHT) ||
        (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
        return false;
    }
    // The previous or next button with a menu, round the ends
    std::vector<Part> menus;
    for (const Part& part : focusOrder()) {
        if (part.kind != PartKind::Crumb) menus.push_back(part);
    }
    const auto open = std::find(menus.begin(), menus.end(), menuPart_);
    if (open == menus.end() || menus.size() < 2) return false;
    const size_t count = menus.size(), index = static_cast<size_t>(open - menus.begin());
    openMenu(menus[key.key == SDLK_RIGHT ? (index + 1) % count : (index + count - 1) % count]);
    return true;
}

// --- Keys ---
bool BreadcrumbBar::handleKey(const SDL_KeyboardEvent& key) {
    if (!key.down || editing_) return false;
    checkFocusPart();
    contextCrumb_ = crumbOf(focusPart_); // A context menu this key opens is for the focused crumb
    if (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_SHIFT)) return false;
    const Part menu = menuPartOf(focusPart_);
    if (key.mod & SDL_KMOD_ALT) {
        // Alt+Down drops a menu down, as from a combo box; other keys with Alt are the menu bar's
        if (key.key != SDLK_DOWN || menu.kind == PartKind::None) return false;
        if (!key.repeat) openMenu(menu);
        return true;
    }

    switch (key.key) {
    case SDLK_LEFT:
    case SDLK_RIGHT:
    case SDLK_HOME:
    case SDLK_END:
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
    case SDLK_DOWN:
        break;
    default:
        return false;
    }

    const std::vector<Part> parts = focusOrder();
    if (parts.empty()) return false;
    const auto current = std::find(parts.begin(), parts.end(), focusPart_);
    const size_t index = current == parts.end() ? parts.size() - 1 : static_cast<size_t>(current - parts.begin());
    const auto moveTo  = [&](size_t to) {
        focusPart_ = parts[to];
        passFocus(*this); // Shows the focus ring, as moving with the keys does
        return true;
    };
    switch (key.key) {
    case SDLK_LEFT:  return moveTo(index > 0 ? index - 1 : 0);
    case SDLK_RIGHT: return moveTo(std::min(index + 1, parts.size() - 1));
    case SDLK_HOME:  return moveTo(0);
    case SDLK_END:   return moveTo(parts.size() - 1);
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        if (key.repeat) return true;
        if (focusPart_.kind == PartKind::Crumb) {
            clickCrumb(focusPart_.index);
        } else {
            openMenu(focusPart_);
        }
        return true;
    case SDLK_DOWN:
        if (menu.kind == PartKind::None) return false;
        if (!key.repeat) openMenu(menu);
        return true;
    default:
        return false;
    }
}

void BreadcrumbBar::focusChanged(bool) {
    checkFocusPart();
    invalidate(false); // The focus ring
}

SDL_Rect BreadcrumbBar::contextAnchor() const {
    return !editing_ && showing(focusPart_) ? partRect(focusPart_) : bounds;
}

const std::string& BreadcrumbBar::toolTipAt(int x, int y, Uint64& part) {
    part = 0;
    if (!editing_) {
        const Part at = partAt(x, y);
        if (at.kind == PartKind::Crumb && views_[at.index]->cut) {
            part = at.index + 1;
            return crumbs_[at.index].text;
        }
    }
    return toolTip();
}

// --- Editing ---
void BreadcrumbBar::beginEdit() {
    if (!editing_) {
        closeMenu();
        editing_ = true;
        hot_ = pressed_ = Part{};
        pressedEmpty_   = false;
        editor_->setVisible(true);
        editor_->setText(editText_);
        invalidate();
    }
    editor_->selectAll();
    Window* host = window();
    if (host && host->focusedWidget() != editor_ && !host->setFocus(editor_)) closeEdit(false); // Disabled or hidden
}

void BreadcrumbBar::endEdit() { closeEdit(true); }

void BreadcrumbBar::closeEdit(bool takeFocus) {
    if (!editing_) return;
    editing_ = false; // First: the box losing the focus below is no cancel
    editor_->closeMenu();
    editor_->closeSuggestions();
    Window* host = window();
    if (takeFocus && host && host->focusedWidget() == editor_) host->setFocus(this);
    editor_->setVisible(false);
    invalidate();
}

void BreadcrumbBar::cancelEdit(bool takeFocus, bool byKey) {
    if (!editing_) return;
    closeEdit(takeFocus);
    if (byKey) passFocus(*this); // The window shows the focus ring on the bar
    notifyLater([this] {
        if (const auto callback = onEditCancelled) callback();
    });
}

void BreadcrumbBar::submitEdit(const std::string& text) {
    if (const auto callback = onEditSubmitted) callback(text);
}

void BreadcrumbBar::editorLostFocus() { cancelEdit(false, false); }

// --- Rendering ---
void BreadcrumbBar::render(RenderContext& ctx) {
    if (editing_) {
        editor_->render(ctx);
        return;
    }
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;
    const bool enabled     = isEnabled();
    const int radius = px(theme.cornerRadius), border = px(1);

    // A text box's background and border
    fillRoundedRectWithBorder(renderer, bounds, radius, enabled ? theme.inputBg : theme.controlDisabled,
                              enabled ? theme.inputBorder : theme.borderDisabled, border);
    const ClipScope clip(renderer, {bounds.x + border, bounds.y + border, bounds.w - border * 2, bounds.h - border * 2});
    if (clip.empty()) return;

    const bool menuOpen = menu_->isOpen();
    const bool ring     = isFocused() && ctx.focusVisible;
    const auto inset    = [&](const SDL_Rect& r) {
        return SDL_Rect{r.x, r.y + px(kShadeInset), r.w, std::max(r.h - px(kShadeInset) * 2, 0)};
    };
    // A button's shading, as an icon button's, and its focus ring
    const auto button = [&](const Part& part) {
        const SDL_Rect area = inset(partRect(part));
        const bool down     = pressed_ == part || (menuOpen && menuPart_ == part);
        if (enabled && (down || hot_ == part)) {
            fillRoundedRect(renderer, area, radius, down ? theme.toolPressed : theme.toolHover);
        }
        if (ring && focusPart_ == part) strokeRoundedRect(renderer, area, radius, theme.focusRing, border);
    };
    const SDL_Color textColor  = enabled ? theme.textPrimary : theme.textDisabled;
    const SDL_Color glyphColor = enabled ? theme.textSecondary : theme.textDisabled;
    const int glyph            = px(kChevronSize);
    const int cy               = bounds.y + bounds.h / 2;

    if (firstShown_ > 0) {
        // The overflow button: a chevron twice
        button({PartKind::Overflow, 0});
        const int cx = overflow_.x + overflow_.w / 2;
        for (const int dx : {-px(5), -px(1)}) {
            drawGlyph(renderer, Glyph::ChevronLeft, {cx + dx - px(1), cy - glyph / 2, glyph, glyph}, glyphColor);
        }
    }

    for (size_t i = firstShown_; i < views_.size(); ++i) {
        View& view = *views_[i];
        if (view.rect.w <= 0) continue;
        button({PartKind::Crumb, i});
        int x = view.rect.x + px(kCrumbPadding);
        if (const Image* icon = crumbs_[i].icon.get()) {
            const int size     = px(kIconSize);
            const SDL_Rect dst = {x, cy - size / 2, size, size};
            if (monochrome_) {
                icon->drawMask(renderer, dst, textColor);
            } else {
                icon->draw(renderer, dst, enabled ? 255 : kDisabledAlpha);
            }
            x += size + px(kIconGap);
        }
        view.text.update(ctx, view.shown, textColor);
        if (view.text.texture) {
            const SDL_Rect dst = {x, cy - view.text.height / 2, view.text.width, view.text.height};
            if (x + view.text.width > view.rect.x + view.rect.w || view.text.height > view.rect.h) {
                const ClipScope inside(renderer, view.rect);
                drawTexture(renderer, view.text.texture, dst);
            } else {
                drawTexture(renderer, view.text.texture, dst);
            }
        }

        if (view.chevron.w <= 0) continue;
        const Part chevron = {PartKind::Chevron, i};
        if (crumbs_[i].hasMenu) button(chevron);
        // Points down while its menu is open
        drawGlyph(renderer, menuOpen && menuPart_ == chevron ? Glyph::ChevronDown : Glyph::ChevronRight,
                  {view.chevron.x + (view.chevron.w - glyph) / 2, cy - glyph / 2, glyph, glyph}, glyphColor);
    }
}

} // namespace velo
