#include "velo/Menu.h"

#include <algorithm>
#include <cctype>

namespace velo {

namespace {

constexpr int kBarPadding       = 4;   // Before the first header
constexpr int kHeaderPadding    = 10;  // Each side of a header's text
constexpr int kHeaderInset      = 3;   // Top and bottom gap of the header highlight
constexpr int kDropdownPadding  = 4;   // Above the first and below the last item
constexpr int kItemHeight       = 28;
constexpr int kSeparatorHeight  = 9;
constexpr int kGutter           = 32;  // Left of the item text; holds the check mark
constexpr int kShortcutGap      = 32;  // Minimum gap between item text and shortcut
constexpr int kRightPadding     = 16;
constexpr int kMinDropdownWidth = 160;

std::string toLower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

// name must be lowercase
SDL_Keycode keyFromName(std::string_view name) {
    if (name.size() == 1) return static_cast<unsigned char>(name[0]);

    if (name.size() >= 2 && name[0] == 'f' &&
        std::all_of(name.begin() + 1, name.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
        int n = parseInt(name.substr(1));
        if (n >= 1 && n <= 12) return SDLK_F1 + (n - 1);
        if (n >= 13 && n <= 24) return SDLK_F13 + (n - 13);
        return SDLK_UNKNOWN;
    }

    static constexpr struct {
        std::string_view name;
        SDL_Keycode key;
    } kNamedKeys[] = {
        {"enter", SDLK_RETURN},  {"return", SDLK_RETURN},   {"esc", SDLK_ESCAPE},       {"escape", SDLK_ESCAPE},
        {"space", SDLK_SPACE},   {"tab", SDLK_TAB},         {"backspace", SDLK_BACKSPACE},
        {"del", SDLK_DELETE},    {"delete", SDLK_DELETE},   {"ins", SDLK_INSERT},       {"insert", SDLK_INSERT},
        {"home", SDLK_HOME},     {"end", SDLK_END},         {"pgup", SDLK_PAGEUP},      {"pageup", SDLK_PAGEUP},
        {"pgdn", SDLK_PAGEDOWN}, {"pagedown", SDLK_PAGEDOWN}, {"up", SDLK_UP},          {"down", SDLK_DOWN},
        {"left", SDLK_LEFT},     {"right", SDLK_RIGHT},
    };
    for (const auto& named : kNamedKeys) {
        if (named.name == name) return named.key;
    }
    return SDLK_UNKNOWN;
}

// The key without Shift or Caps Lock applied. SDL3 key events carry the keycode
// for the current modifiers ('S' for Shift+S, '!' for Shift+1), but shortcuts and
// access keys name the unshifted key. Events without a scancode (e.g. synthetic
// ones) are taken as they are.
SDL_Keycode unshiftedKey(const SDL_KeyboardEvent& e) {
    if (e.scancode == SDL_SCANCODE_UNKNOWN) return e.key;
    return SDL_GetKeyFromScancode(e.scancode, SDL_KMOD_NONE, true);
}

// Letters and digits, which can be access keys; 0 for anything else
char accessKeyOf(SDL_Keycode key) {
    if ((key >= SDLK_A && key <= SDLK_Z) || (key >= SDLK_0 && key <= SDLK_9)) return static_cast<char>(key);
    return 0;
}

void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    velo::fillRect(renderer, rect);
}

} // namespace

// --- Shortcut ---
bool Shortcut::matches(const SDL_KeyboardEvent& e) const {
    const SDL_Keymod mod = e.mod;
    return valid() && unshiftedKey(e) == key &&
           ctrl == ((mod & SDL_KMOD_CTRL) != 0) &&
           shift == ((mod & SDL_KMOD_SHIFT) != 0) &&
           alt == ((mod & SDL_KMOD_ALT) != 0);
}

Shortcut parseShortcut(std::string_view text) {
    const std::string lower = toLower(text);
    std::string_view rest   = lower;
    Shortcut shortcut;

    for (size_t plus; (plus = rest.find('+')) != std::string_view::npos; rest.remove_prefix(plus + 1)) {
        std::string_view modifier = trim(rest.substr(0, plus));
        if (modifier == "ctrl" || modifier == "control") {
            shortcut.ctrl = true;
        } else if (modifier == "shift") {
            shortcut.shift = true;
        } else if (modifier == "alt") {
            shortcut.alt = true;
        } else {
            return {};
        }
    }
    shortcut.key = keyFromName(trim(rest));
    return shortcut.valid() ? shortcut : Shortcut{};
}

// --- MenuItem ---
MenuItem::MenuItem(std::string_view header) { setHeader(header); }

std::unique_ptr<MenuItem> MenuItem::separator() {
    auto item        = std::make_unique<MenuItem>("");
    item->separator_ = true;
    return item;
}

void MenuItem::setHeader(std::string_view header) {
    std::string text;
    char accessKey  = 0;
    int accessIndex = -1;
    for (size_t i = 0; i < header.size(); ++i) {
        if (header[i] == '_' && i + 1 < header.size()) {
            const char next = header[++i];
            if (next == '_') {
                text += '_'; // "__" is a literal underscore
                continue;
            }
            // The first marker before a letter or digit sets the access key; the marker itself is hidden
            if (accessIndex < 0 && std::isalnum(static_cast<unsigned char>(next))) {
                accessIndex = static_cast<int>(text.size());
                accessKey   = static_cast<char>(std::tolower(static_cast<unsigned char>(next)));
            }
            text += next;
            continue;
        }
        text += header[i];
    }
    if (text == text_ && accessIndex == accessIndex_) return;
    text_        = std::move(text);
    accessKey_   = accessKey;
    accessIndex_ = accessIndex;
    invalidate(); // Sizes the menu bar or the dropdown
}

void MenuItem::setShortcut(std::string text) {
    if (text == shortcutText_) return;
    shortcut_     = parseShortcut(text);
    shortcutText_ = std::move(text);
    invalidate(); // Sizes the dropdown
}

void MenuItem::setChecked(bool checked) {
    if (checked == checked_) return;
    checked_ = checked;
    invalidate(false);
}

MenuItem* MenuItem::addItem(std::unique_ptr<MenuItem> item) {
    adopt(*item);
    items_.push_back(std::move(item));
    invalidate();
    return items_.back().get();
}

void MenuItem::activate() {
    if (checkable) setChecked(!checked_);
    if (onClick) onClick();
}

// --- MenuBar ---
MenuBar::MenuBar() { setHeight(kHeight); }

MenuItem* MenuBar::addMenu(std::unique_ptr<MenuItem> menu) {
    adopt(*menu);
    menus_.push_back(std::move(menu));
    invalidate();
    return menus_.back().get();
}

void MenuBar::close() {
    closeMenus();
    altHeld_ = altTap_ = false;
    invalidate(false);
}

void MenuBar::closeMenus() {
    openIndex_ = hotIndex_ = itemIndex_ = -1;
    focused_ = keyboardCues_ = false;
}

bool MenuBar::closeDisabled() {
    if (!isEnabled()) {
        if (!capturesInput() && hotIndex_ < 0 && !altHeld_ && !keyboardCues_) return false;
        close();
        return true;
    }
    if (isOpen() && !canOpen(openIndex_)) {
        closeMenus();
        return true;
    }
    if (focused_ && !canOpen(hotIndex_)) {
        const int next = adjacentMenu(hotIndex_, 1); // The next header that can open, if any
        if (canOpen(next)) {
            hotIndex_ = next;
        } else {
            closeMenus();
        }
        return true;
    }
    if (isOpen() && itemIndex_ >= 0 && !openMenu()->items_[itemIndex_]->selectable()) {
        itemIndex_ = -1; // Down or Up highlights an enabled item again
        return true;
    }
    return false;
}

bool MenuBar::runPendingCommands() {
    if (pending_.empty()) return false;
    std::vector<MenuItem*> commands;
    commands.swap(pending_); // Commands may queue more, e.g. by sending key events
    bool ran = false;
    for (MenuItem* item : commands) {
        if (!item->isEnabled()) continue; // Disabled since it was chosen, e.g. by an earlier command
        item->activate();
        ran = true;
    }
    return ran;
}

bool MenuBar::handleEvent(const SDL_Event& e) {
    const bool closed = closeDisabled(); // Code may have disabled something since the last event
    if (!isEnabled()) return closed;
    bool changed = false;
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:          changed = handleKeyDown(e.key); break;
    case SDL_EVENT_KEY_UP:            changed = handleKeyUp(e.key); break;
    case SDL_EVENT_MOUSE_MOTION:      changed = handleMouseMotion(toPixel(e.motion.x), toPixel(e.motion.y)); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        changed = handleMouseDown(toPixel(e.button.x), toPixel(e.button.y), e.button.button);
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        changed = handleMouseUp(toPixel(e.button.x), toPixel(e.button.y), e.button.button);
        break;
    default: break;
    }
    return closed || changed;
}

bool MenuBar::handleKeyDown(const SDL_KeyboardEvent& key) {
    const SDL_Keycode sym = unshiftedKey(key);
    const SDL_Keymod mod  = key.mod;

    // Only the left Alt key drives the menu: SDL3 reports AltGr, which types characters
    // on many keyboard layouts, as a plain right Alt
    if (sym == SDLK_LALT) {
        if (key.repeat || (mod & SDL_KMOD_CTRL)) return false; // Ctrl+Alt is a shortcut chord, not a tap
        altHeld_ = true;
        altTap_  = !capturesInput();
        if (capturesInput()) closeMenus(); // Alt dismisses an open menu
        return true;                       // Access keys are underlined while Alt is held
    }
    altTap_ = false;

    if (!capturesInput()) {
        if (MenuItem* item = findShortcut(key)) {
            pending_.push_back(item);
            return false;
        }
        if (key.repeat) return false;
        if (sym == SDLK_F10 && !(mod & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT))) {
            focusBar(adjacentMenu(-1, 1));
            return focused_;
        }
        if ((mod & SDL_KMOD_LALT) && !(mod & SDL_KMOD_CTRL)) {
            const int menu = menuWithAccessKey(accessKeyOf(sym));
            if (menu >= 0) {
                keyboardCues_ = true;
                open(menu, true);
                return true;
            }
        }
        return false;
    }

    // The menu owns the keyboard while it has focus
    switch (sym) {
    case SDLK_ESCAPE:
        if (isOpen()) {
            focusBar(openIndex_); // Back to the bar, with the header still highlighted
        } else {
            closeMenus();
        }
        return true;
    case SDLK_F10:
        closeMenus();
        return true;
    case SDLK_LEFT:
    case SDLK_RIGHT: {
        const int step = sym == SDLK_RIGHT ? 1 : -1;
        if (isOpen()) {
            open(adjacentMenu(openIndex_, step), true);
        } else {
            hotIndex_ = adjacentMenu(hotIndex_, step);
        }
        return true;
    }
    case SDLK_UP:
    case SDLK_DOWN:
        if (!isOpen()) open(hotIndex_, false); // Down opens on the first item, Up on the last
        moveHighlight(sym == SDLK_DOWN ? 1 : -1);
        return true;
    case SDLK_HOME:
    case SDLK_END:
        if (isOpen()) {
            itemIndex_ = -1;
            moveHighlight(sym == SDLK_HOME ? 1 : -1);
        }
        return true;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        if (!isOpen()) {
            open(hotIndex_, true);
        } else if (itemIndex_ >= 0) {
            choose(*openMenu()->items_[itemIndex_]);
        }
        return true;
    default:
        break;
    }

    const char accessKey = accessKeyOf(sym);
    if (!accessKey || key.repeat || (mod & SDL_KMOD_CTRL)) return false;
    if (!isOpen()) {
        const int menu = menuWithAccessKey(accessKey);
        if (menu >= 0) open(menu, true);
        return true;
    }

    // A unique access key activates its item; a shared one cycles the highlight through them
    const auto& items = openMenu()->items_;
    const int count   = static_cast<int>(items.size());
    int first = -1, matches = 0;
    for (int step = 1; step <= count; ++step) {
        const int i = (itemIndex_ + step + count) % count;
        if (items[i]->selectable() && items[i]->accessKey_ == accessKey) {
            if (first < 0) first = i;
            ++matches;
        }
    }
    if (matches == 1) {
        choose(*items[first]);
    } else if (matches > 1) {
        itemIndex_ = first;
    }
    return true;
}

bool MenuBar::handleKeyUp(const SDL_KeyboardEvent& key) {
    if (key.key != SDLK_LALT || !altHeld_) return false;
    altHeld_ = false;
    if (altTap_) {
        // Alt pressed and released on its own focuses the bar
        altTap_ = false;
        focusBar(adjacentMenu(-1, 1));
        keyboardCues_ = focused_;
    }
    return true;
}

bool MenuBar::handleMouseMotion(int x, int y) {
    const int menu = menuAt(x, y);
    if (isOpen()) {
        if (menu >= 0) {
            if (menu == openIndex_ || !canOpen(menu)) return false;
            open(menu, false); // Hovering another header switches menus
            return true;
        }
        // Only selectable items highlight; leaving the dropdown clears the highlight
        const int item = itemAt(x, y);
        const int next = item >= 0 && openMenu()->items_[item]->selectable() ? item : -1;
        if (next == itemIndex_) return false;
        itemIndex_ = next;
        return true;
    }
    if (focused_ && menu < 0) return false; // Keyboard focus stays when the mouse leaves the bar
    if (menu == hotIndex_) return false;
    hotIndex_ = menu;
    return true;
}

bool MenuBar::handleMouseDown(int x, int y, Uint8 button) {
    altTap_        = false;
    const int menu = menuAt(x, y);
    if (button == SDL_BUTTON_LEFT && menu >= 0) {
        // Headers toggle on press, like native menus
        if (menu == openIndex_) {
            closeMenus();
            hotIndex_ = menu;
        } else {
            open(menu, false);
        }
        return true;
    }
    if (!capturesInput()) return false;
    if (isOpen() && contains(openMenu()->dropdown_, x, y)) return false; // Items act on release
    closeMenus(); // A click anywhere else only dismisses the menu
    hotIndex_ = menu;
    return true;
}

bool MenuBar::handleMouseUp(int x, int y, Uint8 button) {
    if (!isOpen() || button != SDL_BUTTON_LEFT) return false;
    const int item = itemAt(x, y);
    if (item < 0 || !openMenu()->items_[item]->selectable()) return false; // Disabled items keep the menu open
    choose(*openMenu()->items_[item]);
    return true;
}

bool MenuBar::canOpen(int index) const {
    return index >= 0 && index < static_cast<int>(menus_.size()) &&
           menus_[index]->isEnabled() && !menus_[index]->items_.empty();
}

void MenuBar::open(int index, bool highlightFirst) {
    if (!canOpen(index)) return;
    openIndex_ = hotIndex_ = index;
    itemIndex_ = -1;
    focused_   = false;
    if (highlightFirst) moveHighlight(1);
}

void MenuBar::focusBar(int index) {
    if (!canOpen(index)) return;
    openIndex_ = itemIndex_ = -1;
    hotIndex_  = index;
    focused_   = true;
}

void MenuBar::choose(MenuItem& item) {
    pending_.push_back(&item);
    closeMenus();
}

void MenuBar::moveHighlight(int step) {
    MenuItem* menu = openMenu();
    if (!menu) return;
    const auto& items = menu->items_;
    const int count   = static_cast<int>(items.size());
    int i             = itemIndex_;
    for (int tries = 0; tries < count; ++tries) {
        i = i < 0 ? (step > 0 ? 0 : count - 1) : (i + step + count) % count;
        if (items[i]->selectable()) {
            itemIndex_ = i;
            return;
        }
    }
}

int MenuBar::adjacentMenu(int from, int step) const {
    const int count = static_cast<int>(menus_.size());
    for (int i = 1; i <= count; ++i) {
        const int index = ((from + step * i) % count + count) % count;
        if (canOpen(index)) return index;
    }
    return from;
}

int MenuBar::menuAt(int x, int y) const {
    if (!contains(bounds, x, y)) return -1;
    for (size_t i = 0; i < menus_.size(); ++i) {
        if (contains(menus_[i]->bounds, x, y)) return static_cast<int>(i);
    }
    return -1;
}

int MenuBar::itemAt(int x, int y) const {
    MenuItem* menu = openMenu();
    if (!menu || !contains(menu->dropdown_, x, y)) return -1;
    for (size_t i = 0; i < menu->items_.size(); ++i) {
        if (contains(menu->items_[i]->bounds, x, y)) return static_cast<int>(i);
    }
    return -1;
}

int MenuBar::menuWithAccessKey(char key) const {
    if (!key) return -1;
    for (size_t i = 0; i < menus_.size(); ++i) {
        if (menus_[i]->accessKey_ == key && canOpen(static_cast<int>(i))) return static_cast<int>(i);
    }
    return -1;
}

MenuItem* MenuBar::findShortcut(const SDL_KeyboardEvent& key) const {
    for (const auto& menu : menus_) {
        if (!menu->isEnabled()) continue;
        for (const auto& item : menu->items_) {
            if (item->selectable() && item->shortcut_.matches(key)) return item.get();
        }
    }
    return nullptr;
}

SDL_Point MenuBar::measureContent(const LayoutContext& ctx, SDL_Point) {
    TTF_Font* font    = ctx.chromeFont();
    auto measureLabel = [&](MenuItem& item) {
        item.textSize_ = item.measuredText_.measure(ctx, item.text_, font);
        if (item.accessIndex_ >= 0) {
            item.accessX_ = item.measuredPrefix_.measure(ctx, item.text_.substr(0, item.accessIndex_), font).x;
            item.accessW_ = item.measuredKey_.measure(ctx, item.text_.substr(item.accessIndex_, 1), font).x;
        }
    };

    int barWidth = px(kBarPadding);
    for (auto& menu : menus_) {
        measureLabel(*menu);
        barWidth += menu->textSize_.x + px(kHeaderPadding) * 2;

        // Dropdown size: widest text and widest shortcut, plus a 1 px border all round
        int textW = 0, shortcutW = 0;
        int dropdownH = px(kDropdownPadding) * 2 + px(1) * 2;
        for (auto& item : menu->items_) {
            if (item->separator_) {
                dropdownH += px(kSeparatorHeight);
                continue;
            }
            measureLabel(*item);
            item->shortcutSize_ = item->shortcutText_.empty()
                                      ? SDL_Point{0, 0}
                                      : item->measuredShortcut_.measure(ctx, item->shortcutText_, font);
            textW     = std::max(textW, item->textSize_.x);
            shortcutW = std::max(shortcutW, item->shortcutSize_.x);
            dropdownH += px(kItemHeight);
        }
        const int dropdownW = px(kGutter) + textW + (shortcutW > 0 ? px(kShortcutGap) + shortcutW : 0) +
                              px(kRightPadding) + px(1) * 2;
        menu->dropdown_.w   = std::max(dropdownW, px(kMinDropdownWidth));
        menu->dropdown_.h   = dropdownH;
    }
    return {barWidth, px(kHeight)};
}

void MenuBar::layout(const SDL_Rect& rect) {
    bounds = rect;
    int x  = rect.x + px(kBarPadding);
    for (auto& menu : menus_) {
        const int w  = menu->textSize_.x + px(kHeaderPadding) * 2;
        menu->bounds = {x, rect.y, w, rect.h};
        x += w;
    }
    placeDropdowns();
}

void MenuBar::setDropdownArea(const SDL_Rect& area) {
    dropdownArea_    = area;
    hasDropdownArea_ = true;
    placeDropdowns();
}

void MenuBar::placeDropdowns() {
    const SDL_Rect& area = hasDropdownArea_ ? dropdownArea_ : bounds;
    for (auto& menu : menus_) {
        // Drops down below its header, shifted left if it would run past the right edge
        SDL_Rect& dropdown = menu->dropdown_;
        dropdown.x         = std::max(area.x, std::min(menu->bounds.x, area.x + area.w - dropdown.w));
        dropdown.y         = bounds.y + bounds.h;

        // Without room below, it opens upwards if that fits, else as low as it fits
        if (hasDropdownArea_ && dropdown.y + dropdown.h > area.y + area.h) {
            dropdown.y = bounds.y - dropdown.h >= area.y ? bounds.y - dropdown.h
                                                         : std::max(area.y, area.y + area.h - dropdown.h);
        }

        const int border = px(1);
        int y            = dropdown.y + border + px(kDropdownPadding);
        for (auto& item : menu->items_) {
            const int h  = px(item->separator_ ? kSeparatorHeight : kItemHeight);
            item->bounds = {dropdown.x + border, y, dropdown.w - border * 2, h};
            y += h;
        }
    }
}

void MenuBar::render(RenderContext& ctx) {
    const Theme& theme = ctx.theme;
    TTF_Font* font     = ctx.captionFont ? ctx.captionFont : ctx.font;

    if (theme.menuBarBg.a > 0) fillRect(ctx.renderer, bounds, theme.menuBarBg);

    for (size_t i = 0; i < menus_.size(); ++i) {
        MenuItem& menu      = *menus_[i];
        const SDL_Rect& box = menu.bounds;
        if (static_cast<int>(i) == hotIndex_) {
            const int inset = px(kHeaderInset);
            fillRect(ctx.renderer, {box.x, box.y + inset, box.w, box.h - inset * 2}, theme.menuHighlight);
        }
        renderText(ctx, menu, box.x + px(kHeaderPadding), box.y + box.h / 2,
                   menu.isEnabled() ? theme.menuText : theme.menuTextDisabled, font);
    }

    if (dropdownInWindow) renderDropdown(ctx, {0, 0});
}

void MenuBar::renderDropdown(RenderContext& ctx, SDL_Point origin) {
    MenuItem* open = openMenu();
    if (!open) return;
    MenuItem& menu         = *open;
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;
    TTF_Font* font         = ctx.captionFont ? ctx.captionFont : ctx.font;

    // Window coordinates to target coordinates
    auto place = [&origin](SDL_Rect r) {
        r.x -= origin.x;
        r.y -= origin.y;
        return r;
    };
    const SDL_Rect box = place(menu.dropdown_);

    // Soft shadow: overlapping translucent rects, darkest next to the dropdown.
    // A popup window can't draw outside itself; the system gives it a shadow.
    const int line = px(1);
    if (dropdownInWindow) {
        for (int offset = 3; offset >= 1; --offset) {
            fillRect(renderer, {box.x + px(offset), box.y + px(offset), box.w, box.h}, {0, 0, 0, 30});
        }
    }
    fillRect(renderer, box, theme.menuBg);
    strokeRoundedRect(renderer, box, 0, theme.menuBorder, line);

    for (size_t i = 0; i < menu.items_.size(); ++i) {
        MenuItem& item      = *menu.items_[i];
        const SDL_Rect slot = place(item.bounds);
        const int cy        = slot.y + slot.h / 2;

        if (item.separator_) {
            const int inset = px(8);
            fillRect(renderer, {slot.x + inset, cy, slot.w - inset * 2, line}, theme.menuSeparator);
            continue;
        }

        if (static_cast<int>(i) == itemIndex_) {
            fillRect(renderer, {slot.x + px(3), slot.y + line, slot.w - px(6), slot.h - line * 2}, theme.menuHighlight);
        }

        const SDL_Color color = item.isEnabled() ? theme.menuText : theme.menuTextDisabled;
        if (item.checked_) {
            // Check mark centered in the gutter
            const int cx = box.x + px(kGutter) / 2;
            if (line == 1) {
                // Drawn twice for a crisp 2 px stroke
                SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
                for (int dy = 0; dy <= 1; ++dy) {
                    drawLine(renderer, cx - 5, cy + dy - 1, cx - 2, cy + dy + 2);
                    drawLine(renderer, cx - 2, cy + dy + 2, cx + 4, cy + dy - 4);
                }
            } else {
                const int size = px(14);
                drawGlyph(renderer, Glyph::CheckMark, {cx - size / 2, cy - size / 2, size, size}, color);
            }
        }

        renderText(ctx, item, box.x + px(kGutter), cy, color, font);

        if (!item.shortcutText_.empty()) {
            item.shortcutCache_.update(ctx, item.shortcutText_, item.isEnabled() ? theme.menuShortcutText : theme.menuTextDisabled, font);
            const CachedText& text = item.shortcutCache_;
            if (text.texture) {
                drawTexture(renderer, text.texture, {box.x + box.w - line - px(kRightPadding) - text.width,
                                                     cy - text.height / 2, text.width, text.height});
            }
        }
    }
}

// Draws the item's text vertically centered on cy, underlining its access key when cues are on
void MenuBar::renderText(RenderContext& ctx, MenuItem& item, int x, int cy, SDL_Color color, TTF_Font* font) {
    item.textCache_.update(ctx, item.text_, color, font);
    const CachedText& text = item.textCache_;
    if (!text.texture) return;

    const int top = cy - text.height / 2;
    drawTexture(ctx.renderer, text.texture, {x, top, text.width, text.height});

    if (accessKeysVisible() && item.accessIndex_ >= 0 && font) {
        const int underlineY = top + TTF_GetFontAscent(font) + px(2);
        fillRect(ctx.renderer, {x + item.accessX_, underlineY, item.accessW_, px(1)}, color);
    }
}

} // namespace velo
