#include "velo/Menu.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace velo {

namespace {

constexpr int kBarPadding       = 4;   // Before the first header
constexpr int kHeaderPadding    = 10;  // Each side of a header's text
constexpr int kHeaderInset      = 3;   // Top and bottom gap of the header highlight
constexpr int kDropdownPadding  = 4;   // Above the first and below the last item
constexpr int kItemHeight       = 28;
constexpr int kSeparatorHeight  = 9;
constexpr int kGutter           = 32;  // Left of the item text; holds the check mark
constexpr int kRadioDot         = 6;   // A group's checked item: the dot's diameter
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

using MenuItems = std::vector<std::unique_ptr<MenuItem>>;

// What menu bar dropdowns and context menus share: measuring, placing, hit
// testing, highlighting and drawing a dropdown's items. Sizes are for scale.
struct MenuDropdown {
    // The item's text size and the place of its access key underline
    static void measureLabel(const LayoutContext& ctx, MenuItem& item, TTF_Font* font) {
        item.textSize_ = item.measuredText_.measure(ctx, item.text_, font);
        if (item.accessIndex_ >= 0) {
            item.accessX_ = item.measuredPrefix_.measure(ctx, item.text_.substr(0, item.accessIndex_), font).x;
            item.accessW_ = item.measuredKey_.measure(ctx, item.text_.substr(item.accessIndex_, 1), font).x;
        }
    }

    // A dropdown's size: the widest text and widest shortcut, plus a 1 px border all round
    static SDL_Point measure(const LayoutContext& ctx, const MenuItems& items, float scale) {
        TTF_Font* font = ctx.chromeFont();
        int textW = 0, shortcutW = 0;
        int h     = scaled(kDropdownPadding, scale) * 2 + scaled(1, scale) * 2;
        for (const auto& item : items) {
            if (item->separator_) {
                h += scaled(kSeparatorHeight, scale);
                continue;
            }
            measureLabel(ctx, *item, font);
            item->shortcutSize_ = item->shortcutText_.empty()
                                      ? SDL_Point{0, 0}
                                      : item->measuredShortcut_.measure(ctx, item->shortcutText_, font);
            textW     = std::max(textW, item->textSize_.x);
            shortcutW = std::max(shortcutW, item->shortcutSize_.x);
            h += scaled(kItemHeight, scale);
        }
        const int w = scaled(kGutter, scale) + textW + (shortcutW > 0 ? scaled(kShortcutGap, scale) + shortcutW : 0) +
                      scaled(kRightPadding, scale) + scaled(1, scale) * 2;
        return {std::max(w, scaled(kMinDropdownWidth, scale)), h};
    }

    // Lays the items out in a dropdown at box
    static void place(const MenuItems& items, const SDL_Rect& box, float scale) {
        const int border = scaled(1, scale);
        int y            = box.y + border + scaled(kDropdownPadding, scale);
        for (const auto& item : items) {
            const int h  = scaled(item->separator_ ? kSeparatorHeight : kItemHeight, scale);
            item->bounds = {box.x + border, y, box.w - border * 2, h};
            y += h;
        }
    }

    static int itemAt(const MenuItems& items, const SDL_Rect& box, int x, int y) {
        if (!contains(box, x, y)) return -1;
        for (size_t i = 0; i < items.size(); ++i) {
            if (contains(items[i]->bounds, x, y)) return static_cast<int>(i);
        }
        return -1;
    }

    // The item under the pointer that can be highlighted; -1 if none
    static int selectableAt(const MenuItems& items, const SDL_Rect& box, int x, int y) {
        const int item = itemAt(items, box, x, y);
        return item >= 0 && items[item]->selectable() ? item : -1;
    }

    // The next selectable item from from by step (1 or -1), wrapping round;
    // from -1, the first (or last). Returns from if there is none.
    static int next(const MenuItems& items, int from, int step) {
        const int count = static_cast<int>(items.size());
        int i           = from;
        for (int tries = 0; tries < count; ++tries) {
            i = i < 0 ? (step > 0 ? 0 : count - 1) : (i + step + count) % count;
            if (items[i]->selectable()) return i;
        }
        return from;
    }

    // The selectable items with access key after from, wrapping round: the
    // first of them, and how many there are
    static int withAccessKey(const MenuItems& items, int from, char key, int& matches) {
        const int count = static_cast<int>(items.size());
        int first       = -1;
        matches         = 0;
        for (int step = 1; step <= count; ++step) {
            const int i = (from + step + count) % count;
            if (items[i]->selectable() && items[i]->accessKey_ == key) {
                if (first < 0) first = i;
                ++matches;
            }
        }
        return first;
    }

    // Draws a dropdown at box (window coordinates) with origin, in window
    // coordinates, at the target's top-left; shadow draws a soft shadow
    // around it, for one drawn inside the window
    static void render(RenderContext& ctx, const MenuItems& items, const SDL_Rect& dropdown, SDL_Point origin,
                       int highlighted, bool cues, bool shadow) {
        const Theme& theme     = ctx.theme;
        SDL_Renderer* renderer = ctx.renderer;
        TTF_Font* font         = ctx.captionFont ? ctx.captionFont : ctx.font;
        const float scale      = ctx.scale;
        auto px                = [scale](int logical) { return scaled(logical, scale); };

        // Window coordinates to target coordinates
        auto toTarget = [&origin](SDL_Rect r) {
            r.x -= origin.x;
            r.y -= origin.y;
            return r;
        };
        const SDL_Rect box = toTarget(dropdown);

        // Soft shadow: overlapping translucent rects, darkest next to the dropdown.
        // A popup window can't draw outside itself; the system gives it a shadow.
        const int line = px(1);
        if (shadow) {
            for (int offset = 3; offset >= 1; --offset) {
                fillRect(renderer, {box.x + px(offset), box.y + px(offset), box.w, box.h}, {0, 0, 0, 30});
            }
        }
        fillRect(renderer, box, theme.menuBg);
        strokeRoundedRect(renderer, box, 0, theme.menuBorder, line);

        for (size_t i = 0; i < items.size(); ++i) {
            MenuItem& item      = *items[i];
            const SDL_Rect slot = toTarget(item.bounds);
            const int cy        = slot.y + slot.h / 2;

            if (item.separator_) {
                const int inset = px(8);
                fillRect(renderer, {slot.x + inset, cy, slot.w - inset * 2, line}, theme.menuSeparator);
                continue;
            }

            if (static_cast<int>(i) == highlighted) {
                fillRect(renderer, {slot.x + px(3), slot.y + line, slot.w - px(6), slot.h - line * 2}, theme.menuHighlight);
            }

            const SDL_Color color = item.isEnabled() ? theme.menuText : theme.menuTextDisabled;
            if (item.checked_) {
                // Check mark, or a group's dot, centered in the gutter
                const int cx = box.x + px(kGutter) / 2;
                if (!item.group.empty()) {
                    const int dot = px(kRadioDot);
                    fillRoundedRect(renderer, {cx - dot / 2, cy - dot / 2, dot, dot}, dot / 2, color);
                } else if (line == 1) {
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

            renderText(ctx, item, box.x + px(kGutter), cy, color, font, cues);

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

    // Draws the item's text vertically centered on cy, underlining its access key with cues
    static void renderText(RenderContext& ctx, MenuItem& item, int x, int cy, SDL_Color color, TTF_Font* font,
                           bool cues) {
        item.textCache_.update(ctx, item.text_, color, font);
        const CachedText& text = item.textCache_;
        if (!text.texture) return;

        const int top = cy - text.height / 2;
        drawTexture(ctx.renderer, text.texture, {x, top, text.width, text.height});

        if (cues && item.accessIndex_ >= 0 && font) {
            const int underlineY = top + TTF_GetFontAscent(font) + scaled(2, ctx.scale);
            fillRect(ctx.renderer, {x + item.accessX_, underlineY, item.accessW_, scaled(1, ctx.scale)}, color);
        }
    }
};

// Activates the commands queued in pending that are still enabled; true if any ran
static bool runCommands(std::vector<MenuItem*>& pending) {
    if (pending.empty()) return false;
    std::vector<MenuItem*> commands;
    commands.swap(pending); // Commands may queue more, e.g. by sending key events
    bool ran = false;
    for (MenuItem* item : commands) {
        if (!item->isEnabled()) continue; // Disabled since it was chosen, e.g. by an earlier command
        item->activate();
        ran = true;
    }
    return ran;
}

// --- MenuLevels ---
inline void MenuLevels::open(const Items& items, const SDL_Rect& box, bool highlightFirst) {
    levels_.assign(1, Level{&items, &box, highlightFirst ? MenuDropdown::next(items, -1, 1) : -1});
}

inline bool MenuLevels::contains(int x, int y) const {
    for (const Level& level : levels_) {
        if (velo::contains(*level.box, x, y)) return true;
    }
    return false;
}

inline bool MenuLevels::hover(int x, int y) {
    if (levels_.empty()) return false;
    Level& top     = levels_.back();
    const int next = MenuDropdown::selectableAt(*top.items, *top.box, x, y);
    if (next == top.highlighted) return false;
    top.highlighted = next;
    return true;
}

inline MenuItem* MenuLevels::selectableAt(int x, int y) const {
    if (levels_.empty()) return nullptr;
    const Level& top = levels_.back();
    const int item   = MenuDropdown::selectableAt(*top.items, *top.box, x, y);
    return item >= 0 ? (*top.items)[item].get() : nullptr;
}

bool MenuLevels::handleKey(const SDL_KeyboardEvent& key, SDL_Keycode sym, MenuItem*& chosen) {
    if (levels_.empty()) return false;
    Level& top         = levels_.back();
    const Items& items = *top.items;
    switch (sym) {
    case SDLK_UP:
    case SDLK_DOWN:
        top.highlighted = MenuDropdown::next(items, top.highlighted, sym == SDLK_DOWN ? 1 : -1);
        return true;
    case SDLK_HOME:
    case SDLK_END:
        top.highlighted = MenuDropdown::next(items, -1, sym == SDLK_HOME ? 1 : -1);
        return true;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        if (top.highlighted >= 0 && !key.repeat) chosen = items[top.highlighted].get();
        return true;
    default:
        break;
    }

    // A unique access key chooses its item; a shared one cycles the highlight through them
    const char accessKey = accessKeyOf(sym);
    if (!accessKey || key.repeat || (key.mod & SDL_KMOD_CTRL)) return false;
    int matches     = 0;
    const int first = MenuDropdown::withAccessKey(items, top.highlighted, accessKey, matches);
    if (matches == 1) {
        chosen = items[first].get();
    } else if (matches > 1) {
        top.highlighted = first;
    }
    return true;
}

inline bool MenuLevels::clearDisabledHighlight() {
    bool cleared = false;
    for (Level& level : levels_) {
        if (level.highlighted >= 0 && !(*level.items)[level.highlighted]->selectable()) {
            level.highlighted = -1; // Down or Up highlights an enabled item again
            cleared           = true;
        }
    }
    return cleared;
}

void MenuLevels::render(RenderContext& ctx, SDL_Point origin, bool cues, bool shadow) const {
    for (const Level& level : levels_) {
        MenuDropdown::render(ctx, *level.items, *level.box, origin, level.highlighted, cues, shadow);
    }
}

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
    if (checked && !group.empty()) uncheckGroup();
    invalidate(false); // Repaints the menu, the others of the group with it
}

void MenuItem::uncheckGroup() {
    // Its menu: a dropdown's items belong to the top-level MenuItem, a context menu's to the ContextMenu
    const MenuItems* items = nullptr;
    if (auto* menu = dynamic_cast<MenuItem*>(parent())) {
        items = &menu->items_;
    } else if (auto* context = dynamic_cast<ContextMenu*>(parent())) {
        items = &context->items();
    }
    if (!items) return;
    for (const auto& item : *items) {
        if (item.get() != this && item->checked_ && item->group == group) item->checked_ = false;
    }
}

MenuItem* MenuItem::addItem(std::unique_ptr<MenuItem> item) {
    adopt(*item);
    items_.push_back(std::move(item));
    invalidate();
    return items_.back().get();
}

void MenuItem::activate() {
    if (!group.empty()) {
        if (checked_) return; // Choosing a group's checked item changes nothing
        setChecked(true);
    } else if (checkable) {
        setChecked(!checked_);
    }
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

std::unique_ptr<Widget> MenuBar::setTrailing(std::unique_ptr<Widget> widget) {
    std::unique_ptr<Widget> old = trailing() ? removeChild(*trailing()) : nullptr;
    if (widget) addChild(std::move(widget));
    invalidate();
    return old;
}

SDL_Rect MenuBar::trailingSlot() const {
    const int x = menus_.empty() ? bounds.x + px(kBarPadding) : menus_.back()->bounds.x + menus_.back()->bounds.w;
    const int h = bounds.h - (bottomLine_ ? std::min(px(1), bounds.h) : 0); // Above the line
    return {x, bounds.y, std::max(bounds.x + bounds.w - x, 0), h};
}

SDL_Rect MenuBar::bottomLineRect() const {
    if (!bottomLine_) return {0, 0, 0, 0};
    const int line = std::min(px(1), bounds.h);
    return {bounds.x, bounds.y + bounds.h - line, bounds.w, line};
}

void MenuBar::close() {
    closeMenus();
    altHeld_ = altTap_ = false;
    invalidate(false);
}

void MenuBar::closeMenus() {
    openIndex_ = hotIndex_ = -1;
    levels_.close();
    focused_ = keyboardCues_ = false;
}

bool MenuBar::closeDisabled() {
    if (!isEnabled() || !isVisible()) {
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
    return levels_.clearDisabledHighlight();
}

bool MenuBar::runPendingCommands() {
    return runCommands(pending_);
}

bool MenuBar::handleEvent(const SDL_Event& e) {
    const bool closed = closeDisabled(); // Code may have disabled or hidden something since the last event
    if (!isEnabled()) return closed;
    if (!isVisible()) {
        // Hidden: only item shortcuts work; Alt, F10 and access keys don't bring the bar back
        if (e.type == SDL_EVENT_KEY_DOWN) {
            if (MenuItem* item = findShortcut(e.key)) pending_.push_back(item);
        }
        return closed;
    }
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
        if (!isOpen()) open(hotIndex_, false); // Then the dropdown moves to its first item, or for Up its last
        if (!isOpen()) return true;
        break;
    case SDLK_HOME:
    case SDLK_END:
        if (!isOpen()) return true;
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        if (!isOpen()) {
            open(hotIndex_, true);
            return true;
        }
        break;
    default:
        break;
    }

    if (!isOpen()) {
        // On the focused bar a letter opens the menu with that access key
        const char accessKey = accessKeyOf(sym);
        if (!accessKey || key.repeat || (mod & SDL_KMOD_CTRL)) return false;
        const int menu = menuWithAccessKey(accessKey);
        if (menu >= 0) open(menu, true);
        return true;
    }
    MenuItem* chosen   = nullptr;
    const bool handled = levels_.handleKey(key, sym, chosen);
    if (chosen) choose(*chosen);
    return handled;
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
        return levels_.hover(x, y); // Leaving the dropdown clears the highlight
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
    if (isOpen() && levels_.contains(x, y)) return false; // Items act on release
    closeMenus(); // A click anywhere else only dismisses the menu
    hotIndex_ = menu;
    return true;
}

bool MenuBar::handleMouseUp(int x, int y, Uint8 button) {
    if (!isOpen() || button != SDL_BUTTON_LEFT) return false;
    MenuItem* item = levels_.selectableAt(x, y);
    if (!item) return false; // Disabled items and separators keep the menu open
    choose(*item);
    return true;
}

bool MenuBar::canOpen(int index) const {
    return index >= 0 && index < static_cast<int>(menus_.size()) &&
           menus_[index]->isEnabled() && !menus_[index]->items_.empty();
}

void MenuBar::open(int index, bool highlightFirst) {
    if (!canOpen(index)) return;
    openIndex_ = hotIndex_ = index;
    focused_   = false;
    levels_.open(menus_[index]->items_, menus_[index]->dropdown_, highlightFirst);
}

void MenuBar::focusBar(int index) {
    if (!canOpen(index)) return;
    openIndex_ = -1;
    levels_.close();
    hotIndex_ = index;
    focused_  = true;
}

void MenuBar::choose(MenuItem& item) {
    pending_.push_back(&item);
    closeMenus();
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

SDL_Point MenuBar::measureContent(const LayoutContext& ctx, SDL_Point available) {
    TTF_Font* font = ctx.chromeFont();
    int barWidth   = px(kBarPadding);
    for (auto& menu : menus_) {
        MenuDropdown::measureLabel(ctx, *menu, font);
        barWidth += menu->textSize_.x + px(kHeaderPadding) * 2;
        const SDL_Point size = MenuDropdown::measure(ctx, menu->items_, scale());
        menu->dropdown_.w    = size.x;
        menu->dropdown_.h    = size.y;
    }
    // The trailing widget gets the rest of the row
    if (Widget* widget = trailing()) {
        const int row = px(kHeight) - (bottomLine_ ? px(1) : 0); // Above the line
        barWidth += widget->measure(ctx, {shrink(available.x, barWidth), row}).x;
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
    if (Widget* widget = trailing()) widget->arrange(trailingSlot());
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
        MenuDropdown::place(menu->items_, dropdown, scale());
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
        MenuDropdown::renderText(ctx, menu, box.x + px(kHeaderPadding), box.y + box.h / 2,
                                 menu.isEnabled() ? theme.menuText : theme.menuTextDisabled, font, accessKeysVisible());
    }

    // Before the trailing widget: a folder-style TabStrip's selected tab covers it
    if (bottomLine_) fillRect(ctx.renderer, bottomLineRect(), theme.menuBarLine);

    if (Widget* widget = trailing(); widget && widget->isVisible()) {
        ClipScope clip(ctx.renderer, bounds); // A focus ring stays in the row
        if (!clip.empty()) widget->render(ctx);
    }

    if (dropdownInWindow) renderDropdown(ctx, {0, 0});
}

void MenuBar::renderDropdown(RenderContext& ctx, SDL_Point origin) {
    levels_.render(ctx, origin, accessKeysVisible(), dropdownInWindow);
}

// --- ContextMenu ---
MenuItem* ContextMenu::addItem(std::unique_ptr<MenuItem> item) {
    adopt(*item);
    items_.push_back(std::move(item));
    invalidate(false); // Measured when it opens
    return items_.back().get();
}

bool ContextMenu::open(Widget& target, const SDL_Rect& anchor, const SDL_Rect& area, const LayoutContext& ctx,
                       bool byKeyboard) {
    close();
    target_ = &target;
    if (onOpening) onOpening(target);
    if (items_.empty() || !isEnabled()) return false;
    levels_.open(items_, box_, byKeyboard);
    keyboardCues_ = byKeyboard;
    anchor_       = anchor;
    area_         = area;
    relayout(ctx);
    return true;
}

void ContextMenu::close() {
    levels_.close();
    keyboardCues_ = false;
}

void ContextMenu::relayout(const LayoutContext& ctx) {
    if (!isOpen()) return;
    measure(ctx); // Takes the scale; measureContent() sizes box_
    place();
}

SDL_Point ContextMenu::measureContent(const LayoutContext& ctx, SDL_Point) {
    const SDL_Point size = MenuDropdown::measure(ctx, items_, scale());
    box_.w               = size.x;
    box_.h               = size.y;
    return size;
}

void ContextMenu::place() {
    // Below the anchor, else above it, else as low as it fits; from its left
    // edge, else ending at its right edge, else as far right as it fits
    const int right = area_.x + area_.w, bottom = area_.y + area_.h;
    box_.x = anchor_.x;
    if (box_.x + box_.w > right) box_.x = anchor_.x + anchor_.w - box_.w;
    box_.x = std::max(area_.x, std::min(box_.x, right - box_.w));
    box_.y = anchor_.y + anchor_.h;
    if (box_.y + box_.h > bottom) {
        box_.y = anchor_.y - box_.h >= area_.y ? anchor_.y - box_.h : std::max(area_.y, bottom - box_.h);
    }
    bounds = box_;
    MenuDropdown::place(items_, box_, scale());
}

bool ContextMenu::closeDisabled() {
    if (!isOpen()) return false;
    if (!isEnabled()) {
        close();
        return true;
    }
    return levels_.clearDisabledHighlight();
}

bool ContextMenu::runPendingCommands() {
    return runCommands(pending_);
}

bool ContextMenu::activateShortcut(Widget& target, const SDL_KeyboardEvent& key) {
    if (isOpen() || !isEnabled()) return false;
    // onOpening only runs for a key that some item has, maybe disabled until then
    bool any = false;
    for (const auto& item : items_) any |= item->shortcut_.matches(key);
    if (!any) return false;
    Widget* previous = std::exchange(target_, &target);
    if (onOpening) onOpening(target);
    if (isEnabled()) {
        for (const auto& item : items_) {
            if (item->selectable() && item->shortcut_.matches(key)) {
                pending_.push_back(item.get());
                return true;
            }
        }
    }
    target_ = previous;
    return false;
}

void ContextMenu::choose(MenuItem& item) {
    pending_.push_back(&item);
    close();
}

bool ContextMenu::handleEvent(const SDL_Event& e) {
    if (!isOpen()) return false;
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION:
        return levels_.hover(toPixel(e.motion.x), toPixel(e.motion.y)); // Leaving the menu clears the highlight
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (levels_.contains(toPixel(e.button.x), toPixel(e.button.y))) return false; // Items act on release
        close(); // A press anywhere else only closes the menu
        return true;
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (e.button.button != SDL_BUTTON_LEFT && e.button.button != SDL_BUTTON_RIGHT) return false;
        MenuItem* item = levels_.selectableAt(toPixel(e.button.x), toPixel(e.button.y));
        if (!item) return false; // Disabled items and separators keep the menu open
        choose(*item);
        return true;
    }
    default:
        return false;
    }
}

bool ContextMenu::handleKey(const SDL_KeyboardEvent& key) {
    if (!isOpen() || !key.down) return true;
    const SDL_Keycode sym = unshiftedKey(key);
    if (sym == SDLK_ESCAPE) {
        close();
    } else if (sym == SDLK_LALT) {
        if (!key.repeat) close(); // As the menu bar's Alt dismisses its menu
    } else {
        MenuItem* chosen = nullptr;
        levels_.handleKey(key, sym, chosen); // The menu takes every key, handled or not
        if (chosen) choose(*chosen);
    }
    return true;
}

void ContextMenu::renderMenu(RenderContext& ctx, SDL_Point origin, bool inWindow) {
    levels_.render(ctx, origin, keyboardCues_, inWindow);
}

} // namespace velo
