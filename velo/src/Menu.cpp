#include "velo/Menu.h"

#include "NoInline.h"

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
constexpr int kIconFramePadding = 3;   // Around a checked item's icon, inside its frame
constexpr Uint8 kDisabledIconAlpha = 100; // Of an icon in its own colors, while disabled (as IconButton's)
constexpr int kArrowSize        = 12;  // An item's submenu arrow, in the shortcut column
constexpr int kSubmenuOverlap   = 2;   // A submenu covers this much of its menu's edge
constexpr int kShortcutGap      = 32;  // Minimum gap between item text and shortcut
constexpr int kRightPadding     = 16;
constexpr int kMinDropdownWidth = 160;
constexpr int kScrollGlyph      = 10;  // The chevron of a scroll arrow
constexpr int kMinScrollHeight  = 120; // A dropdown cut to less room than this covers what it drops from instead
constexpr int kMaxScrollSpeedUp = 6;   // A held arrow's step doubles this many times at most

char lowerAscii(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// The character a key types, in lowercase, for type-ahead; 0 for other keys
char typedChar(SDL_Keycode key) {
    if (key <= 32 || key >= 127) return 0;
    return lowerAscii(static_cast<char>(key));
}

// Whether text starts with prefix, which is lowercase, whatever text's ASCII case
bool startsWith(std::string_view text, std::string_view prefix) {
    if (text.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (lowerAscii(text[i]) != prefix[i]) return false;
    }
    return true;
}

// The heavier font of bold items; the chrome font where there is none
template <typename Context>
TTF_Font* strongFont(const Context& ctx, TTF_Font* chrome) {
    TTF_Font* font = ctx.styleFonts ? ctx.styleFonts(TextStyle::CaptionStrong) : nullptr;
    return font ? font : chrome;
}

// Holds the items a menu had, while its window lets go of them all at once
struct ItemBin : Widget {
    using Widget::adopt;
};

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

// Notches the wheel turned away from the user
int wheelNotches(const SDL_MouseWheelEvent& wheel) {
    return wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -wheel.integer_y : wheel.integer_y;
}

void fillRect(SDL_Renderer* renderer, const SDL_Rect& rect, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    velo::fillRect(renderer, rect);
}

uint64_t nextMenuMeasurePass() {
    static uint64_t pass = 0;
    return ++pass;
}

} // namespace

using MenuItems = std::vector<std::unique_ptr<MenuItem>>;

// What menu bar dropdowns and context menus share: measuring, placing, hit
// testing, highlighting and drawing a dropdown's items. Sizes are for scale.
struct MenuDropdown {
    // The item's text size and the place of its access key underline
    static void measureLabel(const LayoutContext& ctx, MenuItem& item, TTF_Font* font) {
        if (!ctx.measureText && item.measuredTextFont_ == font && font) return;
        auto measureSpan = [&](std::string_view sv) -> SDL_Point {
            if (ctx.measureText) return ctx.measureText(std::string(sv));
            SDL_Point size = {0, 0};
            if (font && !sv.empty()) TTF_GetStringSize(font, sv.data(), sv.size(), &size.x, &size.y);
            return size;
        };
        item.textSize_ = measureSpan(item.text_);
        if (item.accessIndex_ >= 0) {
            const std::string_view text = item.text_;
            item.accessX_               = measureSpan(text.substr(0, item.accessIndex_)).x;
            item.accessW_               = measureSpan(text.substr(item.accessIndex_, 1)).x;
        }
        item.measuredTextFont_ = ctx.measureText ? nullptr : font;
    }

    // A dropdown's size, into box.size: the widest text and widest shortcut
    // (or submenu arrow), plus a 1 px border all round. Items with submenus
    // get their submenu's size in their box_.
    //
    // Measuring text is what takes time (some 6 us for a long file name), so
    // of a long list only the first items are measured: kMeasureFirst, or as
    // many as were measured before or are asked for now (box.wanted), which
    // MenuLevels raises batch by batch while the dropdown is open. The
    // height needs no text.
    static SDL_Point measure(const LayoutContext& ctx, const MenuItems& items, detail::MenuBox& box, float scale,
                             uint64_t pass = 0) {
        if (pass && box.measurePass == pass) return box.size;
        box.measurePass      = pass;
        TTF_Font* font       = ctx.chromeFont();
        TTF_Font* strong     = nullptr; // Looked up for the first bold item
        const size_t count   = items.size();
        const size_t measure = std::min(count, std::max({box.measured, box.wanted, MenuLevels::kMeasureFirst}));
        const bool resume    = std::exchange(box.incremental, false) && box.measured > 0 && box.measured <= count &&
                               box.measuredScale == scale && box.measuredFont == font;
        const size_t start   = resume ? box.measured : 0;
        int textW            = resume ? box.maxTextW : 0;
        int shortcutW        = resume ? box.maxShortcutW : 0;
        for (size_t i = start; i < measure; ++i) {
            MenuItem* item = items[i].get();
            if (item->separator_) continue;
            if (item->bold_ && !strong) strong = strongFont(ctx, font);
            measureLabel(ctx, *item, item->bold_ ? strong : font);
            if (item->shortcutText_.empty()) {
                item->shortcutSize_ = {0, 0};
            } else if (ctx.measureText || item->measuredShortcutFont_ != font || !font) {
                if (ctx.measureText) {
                    item->shortcutSize_         = ctx.measureText(item->shortcutText_);
                    item->measuredShortcutFont_ = nullptr;
                } else {
                    SDL_Point sz = {0, 0};
                    if (font) TTF_GetStringSize(font, item->shortcutText_.data(), item->shortcutText_.size(), &sz.x, &sz.y);
                    item->shortcutSize_         = sz;
                    item->measuredShortcutFont_ = font;
                }
            }
            textW     = std::max(textW, item->textSize_.x);
            shortcutW = std::max(shortcutW, item->shortcutSize_.x);
            if (item->hasSubmenu()) {
                shortcutW = std::max(shortcutW, scaled(kArrowSize, scale));
                MenuDropdown::measure(ctx, item->items_, item->submenuBox(), scale, pass);
            }
        }
        box.measured      = measure;
        box.maxTextW      = textW;
        box.maxShortcutW  = shortcutW;
        box.measuredScale = scale;
        box.measuredFont  = font;

        size_t separators = box.separators;
        if (!resume) {
            separators = 0;
            for (const auto& item : items) separators += item->separator_;
            box.separators = separators;
        }
        const int h = scaled(kDropdownPadding, scale) * 2 + scaled(1, scale) * 2 +
                      static_cast<int>(separators) * scaled(kSeparatorHeight, scale) +
                      static_cast<int>(count - separators) * scaled(kItemHeight, scale);
        const int w = scaled(kGutter, scale) + textW + (shortcutW > 0 ? scaled(kShortcutGap, scale) + shortcutW : 0) +
                      scaled(kRightPadding, scale) + scaled(1, scale) * 2;
        box.size = {std::max(w, scaled(kMinDropdownWidth, scale)), h};
        return box.size;
    }

    // Lays the items out in the dropdown at box.rect, scrolled by box.scroll
    static void place(const MenuItems& items, const detail::MenuBox& box, float scale) {
        const int border = scaled(1, scale);
        const int itemH = scaled(kItemHeight, scale), separatorH = scaled(kSeparatorHeight, scale);
        const int x = box.rect.x + border, w = box.rect.w - border * 2;
        int y       = box.rect.y + border + scaled(kDropdownPadding, scale) - box.scroll;
        for (const auto& item : items) {
            const int h  = item->separator_ ? separatorH : itemH;
            item->bounds = {x, y, w, h};
            y += h;
        }
    }

    // box.rect's top and height for its items (box.size): below the anchor
    // (from anchorTop to anchorBottom), else above it, within area. Where it
    // fits neither, as low as it fits, covering the anchor, or, taller than
    // the area, cut to the area. With beside, or taller than the area with an
    // anchor that has a height, it is instead cut to the room below or above
    // the anchor, whichever is more, unless that shows next to nothing. A cut
    // box scrolls.
    static void placeVertically(detail::MenuBox& box, int anchorTop, int anchorBottom, const SDL_Rect& area, float scale,
                                bool beside) {
        SDL_Rect& rect   = box.rect;
        const int top = area.y, bottom = area.y + area.h, h = box.size.y;
        const int below = bottom - anchorBottom, above = anchorTop - top;
        rect.h          = h;
        if (h <= below || area.h <= 0) {
            rect.y = anchorBottom;
        } else if (h <= above) {
            rect.y = anchorTop - h;
        } else if ((beside || (h > area.h && anchorBottom > anchorTop)) &&
                   std::max(below, above) >= std::min(scaled(kMinScrollHeight, scale), h)) {
            rect.h = std::max(below, above);
            rect.y = below >= above ? anchorBottom : top;
        } else {
            rect.h = std::min(h, area.h);
            rect.y = std::max(top, bottom - rect.h);
        }
        box.scroll = std::clamp(box.scroll, 0, box.maxScroll());
    }

    // A submenu's box for its item, in the menu at box: beside the menu,
    // overlapping its edge, with its first item level with the item; to the
    // left when there's no room on the right; within area (constrainY: its
    // height too, cut to it if taller, else only its width)
    static void placeSubmenu(MenuItem& item, const SDL_Rect& box, const SDL_Rect& area, bool constrainY,
                             float scale) {
        detail::MenuBox& itemBox = item.submenuBox();
        SDL_Rect& sub            = itemBox.rect;
        const int overlap        = scaled(kSubmenuOverlap, scale);
        const int right          = area.x + area.w;
        sub.w                    = constrainY && area.w > 0 ? std::min(itemBox.size.x, area.w) : itemBox.size.x;
        sub.h                    = itemBox.size.y;
        sub.x                    = box.x + box.w - overlap;
        if (sub.x + sub.w > right) sub.x = box.x - sub.w + overlap;
        if (sub.x < area.x) sub.x = std::max(area.x, right - sub.w);
        sub.y = item.bounds.y - scaled(1, scale) - scaled(kDropdownPadding, scale);
        if (constrainY) {
            if (area.h > 0) sub.h = std::min(sub.h, area.h);
            sub.y = std::max(area.y, std::min(sub.y, area.y + area.h - sub.h));
        }
        itemBox.scroll = std::clamp(itemBox.scroll, 0, itemBox.maxScroll());
        place(item.items_, itemBox, scale);
    }

    // Which scroll arrow of the dropdown x, y is on: -1 for the one at its
    // top, 1 for the one at its bottom, 0 for neither. An arrow shows only
    // where there is more to scroll to.
    static int arrowAt(const detail::MenuBox& box, int x, int y, float scale) {
        const int most = box.maxScroll();
        if (most == 0 || !contains(box.rect, x, y)) return 0;
        const int border = scaled(1, scale), arrow = scaled(MenuLevels::kScrollArrowHeight, scale);
        if (box.scroll > 0 && y < box.rect.y + border + arrow) return -1;
        if (box.scroll < most && y >= box.rect.y + box.rect.h - border - arrow) return 1;
        return 0;
    }

    // The first item that ends below y (window coordinates): items are in order
    static size_t firstBelow(const MenuItems& items, int y) {
        const auto it = std::partition_point(items.begin(), items.end(), [y](const std::unique_ptr<MenuItem>& item) {
            return item->bounds.y + item->bounds.h <= y;
        });
        return static_cast<size_t>(it - items.begin());
    }

    static void releaseTextures(MenuItem& item) {
        item.textCache_.destroy();
        item.shortcutCache_.destroy();
    }

    // The first enabled item whose shortcut matches, also in submenus of
    // enabled items (isEnabled() covers the items around it); null if none.
    // Items with submenus have no shortcut. Runs for every key press while
    // the menus are closed, so the cheap match comes before isEnabled().
    static MenuItem* findShortcut(const MenuItems& items, const SDL_KeyboardEvent& key) {
        for (const auto& item : items) {
            if (item->hasSubmenu()) {
                if (MenuItem* found = findShortcut(item->items_, key)) return found;
            } else if (item->shortcut_.matches(key) && item->selectable()) {
                return item.get();
            }
        }
        return nullptr;
    }

    // Whether an item, enabled or not, has the shortcut, also in submenus
    static bool hasShortcut(const MenuItems& items, const SDL_KeyboardEvent& key) {
        for (const auto& item : items) {
            if (item->hasSubmenu() ? hasShortcut(item->items_, key) : item->shortcut_.matches(key)) return true;
        }
        return false;
    }

    static int itemAt(const MenuItems& items, const SDL_Rect& box, int x, int y) {
        if (!contains(box, x, y)) return -1;
        const size_t i = firstBelow(items, y);
        return i < items.size() && contains(items[i]->bounds, x, y) ? static_cast<int>(i) : -1;
    }

    // The item under the pointer that can be highlighted; -1 if none, also
    // on a scroll arrow
    static int selectableAt(const MenuItems& items, const detail::MenuBox& box, int x, int y, float scale) {
        const int item = itemAt(items, box.rect, x, y);
        if (item < 0 || !items[item]->selectable()) return -1;
        return box.size.y > box.rect.h && arrowAt(box, x, y, scale) != 0 ? -1 : item;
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

    // Draws the dropdown at menu.rect (window coordinates) with origin, in
    // window coordinates, at the target's top-left; shadow draws a soft
    // shadow around it, for one drawn inside the window. Only the items in
    // view are drawn; in a dropdown that scrolls, those that left it give up
    // their textures. hotArrow shades a scroll arrow the pointer is on.
    static void render(RenderContext& ctx, const MenuItems& items, detail::MenuBox& menu, SDL_Point origin,
                       int highlighted, bool cues, bool shadow, int hotArrow) {
        const Theme& theme     = ctx.theme;
        SDL_Renderer* renderer = ctx.renderer;
        TTF_Font* font         = ctx.captionFont ? ctx.captionFont : ctx.font;
        TTF_Font* strong       = nullptr; // Looked up for the first bold item
        const float scale      = ctx.scale;
        auto px                = [scale](int logical) { return scaled(logical, scale); };

        // Window coordinates to target coordinates
        auto toTarget = [&origin](SDL_Rect r) {
            r.x -= origin.x;
            r.y -= origin.y;
            return r;
        };
        const SDL_Rect box = toTarget(menu.rect);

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

        // The items between the borders
        const bool scrolls = menu.maxScroll() > 0;
        const size_t first = scrolls ? firstBelow(items, menu.rect.y + line) : 0;
        size_t last        = first;
        const int bottom   = menu.rect.y + menu.rect.h - line;
        const ClipScope clip(renderer, {box.x + line, box.y + line, box.w - line * 2, box.h - line * 2});
        for (size_t i = first; i < items.size() && !clip.empty(); ++i) {
            MenuItem& item = *items[i];
            if (scrolls && item.bounds.y >= bottom) break;
            last                = i + 1;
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
            if (item.icon_) {
                renderIcon(ctx, item, box.x + px(kGutter) / 2, cy, color);
            } else if (item.checked_) {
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

            if (item.bold_ && !strong) strong = strongFont(ctx, font);
            renderText(ctx, item, box.x + px(kGutter), cy, color, item.bold_ ? strong : font, cues);

            if (item.hasSubmenu()) {
                // The arrow, right-aligned where a shortcut would end
                const int size = px(kArrowSize);
                drawGlyph(renderer, Glyph::ChevronRight,
                          {box.x + box.w - line - px(kRightPadding) - size, cy - size / 2, size, size},
                          item.isEnabled() ? theme.menuShortcutText : theme.menuTextDisabled);
            } else if (!item.shortcutText_.empty()) {
                item.shortcutCache_.update(ctx, item.shortcutText_, item.isEnabled() ? theme.menuShortcutText : theme.menuTextDisabled, font);
                const CachedText& text = item.shortcutCache_;
                if (text.texture) {
                    drawTexture(renderer, text.texture, {box.x + box.w - line - px(kRightPadding) - text.width,
                                                         cy - text.height / 2, text.width, text.height});
                }
            }
        }
        if (!scrolls) return; // Every item shows, and keeps its textures

        // An arrow over each end that has more
        const int arrowH = px(MenuLevels::kScrollArrowHeight), glyph = px(kScrollGlyph);
        const auto arrow = [&](int y, int direction) {
            const SDL_Rect strip = {box.x + line, y, box.w - line * 2, arrowH};
            fillRect(renderer, strip, theme.menuBg);
            if (hotArrow == direction) fillRect(renderer, strip, theme.menuHighlight);
            drawGlyph(renderer, direction < 0 ? Glyph::ChevronUp : Glyph::ChevronDown,
                      {strip.x + (strip.w - glyph) / 2, strip.y + (strip.h - glyph) / 2, glyph, glyph},
                      theme.menuShortcutText);
        };
        if (menu.scroll > 0) arrow(box.y + line, -1);
        if (menu.scroll < menu.maxScroll()) arrow(box.y + box.h - line - arrowH, 1);

        // Thousands of items may have been in view by now: only these keep textures
        if (std::exchange(menu.sweep, false)) {
            for (size_t i = 0; i < items.size(); ++i) {
                if (i < first || i >= last) releaseTextures(*items[i]);
            }
        } else {
            for (size_t i = menu.shownFirst; i < std::min(menu.shownLast, items.size()); ++i) {
                if (i < first || i >= last) releaseTextures(*items[i]);
            }
        }
        menu.shownFirst = first;
        menu.shownLast  = last;
    }

    // Draws the item's icon centered on cx, cy in color (monochrome) or its
    // own colors, dimmed while disabled; checked, in a frame as a checked
    // tool button has
    static void renderIcon(RenderContext& ctx, const MenuItem& item, int cx, int cy, SDL_Color color) {
        const Theme& theme = ctx.theme;
        const bool enabled = item.isEnabled();
        const int size     = scaled(MenuItem::kIconSize, ctx.scale);
        const SDL_Rect dst = {cx - size / 2, cy - size / 2, size, size};
        if (item.checked_) {
            const int pad      = scaled(kIconFramePadding, ctx.scale);
            const SDL_Rect frame = {dst.x - pad, dst.y - pad, size + pad * 2, size + pad * 2};
            const int radius   = scaled(theme.cornerRadius, ctx.scale);
            fillRoundedRect(ctx.renderer, frame, radius, enabled ? theme.toolChecked : theme.controlDisabled);
            strokeRoundedRect(ctx.renderer, frame, radius, enabled ? theme.toolCheckedBorder : theme.borderDisabled,
                              scaled(1, ctx.scale));
        }
        if (item.iconMonochrome_) {
            item.icon_->drawMask(ctx.renderer, dst, color);
        } else {
            item.icon_->draw(ctx.renderer, dst, enabled ? 255 : kDisabledIconAlpha);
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

// --- MenuCommands ---
VELO_NOINLINE bool MenuCommands::runQueued() {
    std::vector<MenuItem*> commands;
    commands.swap(pending_);       // Commands may queue more, e.g. by sending key events
    running_.push_back(&commands); // A command may remove a later one: forget() nulls it
    bool ran = false;
    for (MenuItem* item : commands) {
        if (!item || !item->isEnabled()) continue; // Removed or disabled since it was chosen, e.g. by an earlier command
        item->activate();
        ran = true;
    }
    running_.pop_back();
    return ran;
}

void MenuCommands::forget(const Widget& removed) {
    const auto inside = [&removed](const MenuItem* item) {
        for (const Widget* widget = item; widget; widget = widget->parent()) {
            if (widget == &removed) return true;
        }
        return false;
    };
    pending_.erase(std::remove_if(pending_.begin(), pending_.end(), inside), pending_.end());
    for (std::vector<MenuItem*>* running : running_) {
        for (MenuItem*& item : *running) {
            if (item && inside(item)) item = nullptr;
        }
    }
}

// --- MenuLevels ---
// The small ones run for every event while a menu is open: inline, as only
// this file uses them
inline void MenuLevels::open(const Items& items, detail::MenuBox& box, bool highlightFirst) {
    box.scroll = 0;
    box.wanted = 0;
    box.sweep  = true; // Its items may be others than when it last showed
    levels_.assign(1, Level{&items, &box, highlightFirst ? MenuDropdown::next(items, -1, 1) : -1, -1});
    due_ = scrollDue_ = 0;
    scrollLevel_      = -1;
    hasPointer_       = false;
    typed_.clear();
}

void MenuLevels::setArea(const SDL_Rect& area, bool constrainY, float scale) {
    area_       = area;
    constrainY_ = constrainY;
    scale_      = scale;
}

void MenuLevels::placeSubmenus() {
    for (int level = 1; level < count(); ++level) placeSubmenu(level);
}

void MenuLevels::placeSubmenu(int level) {
    const Level& below = levels_[level - 1];
    MenuDropdown::placeSubmenu(*(*below.items)[levels_[level].parent], below.box->rect, area_, constrainY_, scale_);
}

int MenuLevels::highlighted(int level) const {
    return level >= 0 && level < count() ? levels_[level].highlighted : -1;
}

int MenuLevels::scrollOffset(int level) const {
    return level >= 0 && level < count() ? levels_[level].box->scroll : 0;
}

int MenuLevels::maxScrollOffset(int level) const {
    return level >= 0 && level < count() ? levels_[level].box->maxScroll() : 0;
}

inline int MenuLevels::levelAt(int x, int y) const {
    for (int level = count() - 1; level >= 0; --level) {
        if (velo::contains(levels_[level].box->rect, x, y)) return level;
    }
    return -1;
}

inline bool MenuLevels::contains(int x, int y) const {
    return levelAt(x, y) >= 0;
}

inline int MenuLevels::selectableAt(int level, int x, int y) const {
    return MenuDropdown::selectableAt(*levels_[level].items, *levels_[level].box, x, y, scale_);
}

int MenuLevels::arrowAt(int level, int x, int y) const {
    return level >= 0 && level < count() ? MenuDropdown::arrowAt(*levels_[level].box, x, y, scale_) : 0;
}

bool MenuLevels::opensSubmenu(int level, int item) const {
    const Items& items = *levels_[level].items;
    return item >= 0 && item < static_cast<int>(items.size()) && items[item]->hasSubmenu() &&
           items[item]->selectable();
}

VELO_NOINLINE void MenuLevels::openSubmenu(int level, int item, bool highlightFirst) {
    levels_.resize(level + 1);
    levels_[level].highlighted = item;
    MenuItem& parent         = *(*levels_[level].items)[item];
    const int first          = highlightFirst ? MenuDropdown::next(parent.items_, -1, 1) : -1;
    detail::MenuBox& subBox  = parent.submenuBox();
    subBox.scroll            = 0;
    subBox.wanted            = 0;
    subBox.sweep             = true;
    levels_.push_back(Level{&parent.items_, &subBox, first, item});
    placeSubmenu(level + 1);
    typed_.clear();
}

VELO_NOINLINE void MenuLevels::switchTo(int level, int item, bool highlightFirst) {
    if (level + 1 < count() && levels_[level + 1].parent == item) {
        levels_.resize(level + 2); // Its submenu is open already: only those beyond it close
        levels_[level].highlighted = item;
        return;
    }
    levels_.resize(level + 1);
    levels_[level].highlighted = item;
    if (opensSubmenu(level, item)) openSubmenu(level, item, highlightFirst);
}

VELO_NOINLINE void MenuLevels::chooseItem(int level, int item, MenuItem*& chosen) {
    if (opensSubmenu(level, item)) {
        openSubmenu(level, item, true);
    } else {
        chosen = (*levels_[level].items)[item].get();
    }
}

bool MenuLevels::restorePath(int below) {
    bool changed = false;
    for (int level = 0; level < below && level + 1 < count(); ++level) {
        if (levels_[level].highlighted != levels_[level + 1].parent) {
            levels_[level].highlighted = levels_[level + 1].parent;
            changed                    = true;
        }
    }
    if (due_ && dueLevel_ < below) due_ = 0; // A switch there is off
    return changed;
}

void MenuLevels::schedule(int level, int item) {
    if (level == count() - 1 && !opensSubmenu(level, item)) {
        due_ = 0; // Nothing to open, nothing above to close
        return;
    }
    if (due_ && dueLevel_ == level && dueItem_ == item) return; // Waiting for it already
    due_      = SDL_GetTicks() + kHoverDelay;
    dueLevel_ = level;
    dueItem_  = item;
}

// --- Scrolling ---
VELO_NOINLINE bool MenuLevels::scrollTo(int level, int offset) {
    detail::MenuBox& box = *levels_[level].box;
    offset               = std::clamp(offset, 0, box.maxScroll());
    if (offset == box.scroll) return false;
    box.scroll = offset;
    MenuDropdown::place(*levels_[level].items, box, scale_);
    if (level + 1 < count()) {
        levels_.resize(level + 1); // A submenu was beside an item that moved
        if (due_ && dueLevel_ > level) due_ = 0;
    }
    return true;
}

// Runs for every key that moves the highlight: a menu that doesn't scroll, as
// nearly all, needs no more than this
inline void MenuLevels::reveal(int level, int item) {
    if (levels_[level].box->size.y > levels_[level].box->rect.h) scrollIntoView(level, item);
}

VELO_NOINLINE void MenuLevels::scrollIntoView(int level, int item) {
    const detail::MenuBox& box = *levels_[level].box;
    if (item < 0 || box.maxScroll() == 0) return;

    const int border = scaled(1, scale_), arrow = scaled(kScrollArrowHeight, scale_);
    const SDL_Rect& at = (*levels_[level].items)[item]->bounds;

    // In pixels from the top of the items, of which those from scroll show.
    // An end that has more is under its arrow; scrolled all the way, the
    // first and last items need none.
    const int view = box.rect.h - border * 2;
    const int top  = at.y - (box.rect.y + border) + box.scroll, bottom = top + at.h;
    int scroll     = box.scroll;
    if (top - scroll < (scroll > 0 ? arrow : 0)) scroll = std::max(top - arrow, 0);
    if (bottom - scroll > view - (scroll < box.maxScroll() ? arrow : 0)) scroll = bottom - view + arrow;
    scrollTo(level, scroll);
}

void MenuLevels::holdArrow(int level, int arrow) {
    if (arrow == 0) {
        scrollDue_   = 0;
        scrollLevel_ = -1;
        scrollArrow_ = 0;
        return;
    }
    if (scrollDue_ && scrollLevel_ == level && scrollArrow_ == arrow) return; // Held already
    scrollLevel_ = level;
    scrollArrow_ = arrow;
    scrollSince_ = SDL_GetTicks();
    scrollDue_   = scrollSince_ + kScrollInterval;
}

bool MenuLevels::wheel(int x, int y, int notches) {
    if (levels_.empty() || notches == 0) return false;
    int level = levelAt(x, y);
    if (level < 0) level = count() - 1;
    if (!scrollTo(level, levels_[level].box->scroll - notches * kWheelItems * scaled(kItemHeight, scale_))) return false;
    if (levelAt(x, y) >= 0) hoverLevels(x, y); // The item now under the pointer; away from the menu, the highlight stays
    return true;
}

int MenuLevels::pageItem(int level, int direction) const {
    const Level& open  = levels_[level];
    const Items& items = *open.items;
    const int count    = static_cast<int>(items.size());
    const int from     = open.highlighted;
    if (open.box->maxScroll() == 0) return MenuDropdown::next(items, -1, -direction); // All in view: its last, or first
    if (from < 0 || from >= count) return MenuDropdown::next(items, -1, direction);

    // What shows between the arrows, less an item, so one stays in view
    const int itemH = scaled(kItemHeight, scale_);
    const int page  = std::max(open.box->rect.h - scaled(1, scale_) * 2 - scaled(kScrollArrowHeight, scale_) * 2 - itemH,
                               itemH);
    const int y     = items[from]->bounds.y + direction * page;
    const int at    = std::min(static_cast<int>(MenuDropdown::firstBelow(items, y)), count - 1);
    // The selectable item nearest to there on this side of it, else the next beyond; none wraps round
    for (int i = at; direction > 0 ? i > from : i < from; i -= direction) {
        if (items[i]->selectable()) return i;
    }
    for (int i = (direction > 0 ? std::max(at, from) : std::min(at, from)) + direction; i >= 0 && i < count;
         i += direction) {
        if (items[i]->selectable()) return i;
    }
    return from;
}

// --- Type-ahead ---
VELO_NOINLINE bool MenuLevels::typeAhead(int level, char c, Uint64 now) {
    Level& open        = levels_[level];
    const Items& items = *open.items;
    const int count    = static_cast<int>(items.size());
    const auto find    = [&](std::string_view prefix, int from) {
        for (int i = 0; i < count; ++i) {
            const int item = ((from + i) % count + count) % count;
            if (items[item]->selectable() && startsWith(items[item]->text_, prefix)) return item;
        }
        return -1;
    };
    const bool fresh = !typing(now);
    typedAt_         = now;
    const int at     = std::max(open.highlighted, -1);
    int found        = -1;
    if (fresh) {
        typed_.assign(1, c); // A new search goes on from the item after the highlighted one
        found = find(typed_, at + 1);
    } else {
        // More of the same search: the highlighted item may still be the one;
        // failing that, a letter typed again goes on to the next item that
        // starts with it
        typed_ += c;
        found = find(typed_, std::max(at, 0));
        if (found < 0 && typed_.find_first_not_of(c) == std::string::npos) found = find(std::string_view(&c, 1), at + 1);
    }
    if (found >= 0) {
        open.highlighted = found;
        reveal(level, found);
    }
    return true;
}

// Runs for every mouse motion: with only the dropdown open, as nearly always,
// there are no submenus to keep track of
inline bool MenuLevels::hover(int x, int y) {
    if (levels_.size() != 1 || levels_.front().box->size.y > levels_.front().box->rect.h) return hoverLevels(x, y);
    Level& dropdown = levels_.front();
    const int item  = selectableAt(0, x, y);
    if (item == dropdown.highlighted) return false;
    dropdown.highlighted = item;
    if (due_ || (item >= 0 && (*dropdown.items)[item]->hasSubmenu())) schedule(0, item);
    return true;
}

VELO_NOINLINE bool MenuLevels::hoverLevels(int x, int y) {
    if (levels_.empty()) return false;
    pointer_    = {x, y}; // For when an arrow it is held on goes
    hasPointer_ = true;
    const int top   = count() - 1;
    const int level = levelAt(x, y);

    // Over a scroll arrow: it scrolls from the next tick on
    const int arrow    = arrowAt(level, x, y);
    const bool wasHeld = scrollDue_ != 0;
    holdArrow(level, arrow);
    bool changed = wasHeld != (scrollDue_ != 0);

    if (level < 0 || level == top) {
        // In the top level, or away from the levels: the open submenus stay
        changed |= restorePath(top);
        const int item = level < 0 ? -1 : selectableAt(top, x, y);
        if (item != levels_[top].highlighted) {
            levels_[top].highlighted = item;
            schedule(top, item);
            changed = true;
        }
        return changed;
    }

    // A level under an open submenu
    const int item = selectableAt(level, x, y);
    if (item < 0) return restorePath(top) || changed; // A separator or a disabled item there changes nothing
    changed |= restorePath(level);
    if (item != levels_[level].highlighted) {
        levels_[level].highlighted = item;
        changed                    = true;
    }
    if (item != levels_[level + 1].parent || top > level + 1) {
        // After the delay its submenu, or none, replaces the open one; back on
        // the open submenu's item, the ones beyond that close
        schedule(level, item);
    } else {
        due_ = 0; // Back on the item of the open submenu: it stays
    }
    return changed;
}

bool MenuLevels::press(int x, int y) {
    const int level = levelAt(x, y);
    if (level < 0) return false;
    if (const int arrow = arrowAt(level, x, y)) {
        const detail::MenuBox& box = *levels_[level].box;
        const int page = box.rect.h - scaled(1, scale_) * 2 - scaled(kScrollArrowHeight, scale_) * 2;
        if (!scrollTo(level, box.scroll + arrow * std::max(page, scaled(kItemHeight, scale_)))) return false;
        hoverLevels(x, y); // At its end the arrow goes: the item under the pointer shows
        return true;
    }
    const int item = selectableAt(level, x, y);
    if (!opensSubmenu(level, item)) return false;
    due_ = 0;
    switchTo(level, item, false);
    return true;
}

MenuItem* MenuLevels::commandAt(int x, int y) const {
    const int level = levelAt(x, y);
    if (level < 0) return nullptr;
    const int item = selectableAt(level, x, y);
    if (item < 0) return nullptr;
    MenuItem* command = (*levels_[level].items)[item].get();
    return command->hasSubmenu() ? nullptr : command;
}

Uint64 MenuLevels::nextTick() const {
    Uint64 due = due_;
    if (scrollDue_ && (!due || scrollDue_ < due)) due = scrollDue_;
    for (const Level& level : levels_) {
        // At once, unless a batch asked for is still to come with a layout
        const detail::MenuBox& box = *level.box;
        if (box.measured < level.items->size() && box.wanted <= box.measured) return std::max<Uint64>(SDL_GetTicks(), 1);
    }
    return due;

}

bool MenuLevels::measureMore() {
    bool more = false;
    for (const Level& level : levels_) {
        if (level.box->measured >= level.items->size()) continue;
        level.box->wanted      = level.box->measured + kMeasureBatch;
        level.box->incremental = true;
        more                   = true;
    }
    return more;
}

void MenuLevels::measureSubmenus(const LayoutContext& ctx, float scale, uint64_t pass) {
    for (int level = 1; level < count(); ++level) {
        MenuDropdown::measure(ctx, *levels_[level].items, *levels_[level].box, scale, pass);
    }
}

bool MenuLevels::tick(Uint64 now) {
    bool changed = false;
    if (scrollDue_ && now >= scrollDue_) {
        if (scrollLevel_ < 0 || scrollLevel_ >= count()) {
            holdArrow(-1, 0);
        } else {
            // An item a step; the longer the arrow is held, the more of them
            const int doublings = static_cast<int>(std::min<Uint64>((now - scrollSince_) / kScrollSpeedUp, kMaxScrollSpeedUp));
            const int step      = scrollArrow_ * (scaled(kItemHeight, scale_) << doublings);
            changed             = scrollTo(scrollLevel_, levels_[scrollLevel_].box->scroll + step);
            scrollDue_          = now + kScrollInterval;
            // At its end the arrow goes, and the item under the pointer shows
            if (hasPointer_ && arrowAt(scrollLevel_, pointer_.x, pointer_.y) == 0) hoverLevels(pointer_.x, pointer_.y);
        }
    }
    if (!due_ || now < due_) return changed;
    due_ = 0;
    if (dueLevel_ >= count()) return changed;
    switchTo(dueLevel_, dueItem_, false);
    return true;
}

bool MenuLevels::handleKey(const SDL_KeyboardEvent& key, SDL_Keycode sym, MenuItem*& chosen) {
    if (levels_.empty()) return false;
    const int top = count() - 1;
    if (due_) {
        due_ = 0; // The keyboard takes over from a hover's delay
        restorePath(top);
    }
    Level& current     = levels_[top];
    const Items& items = *current.items;
    switch (sym) {
    case SDLK_UP:
    case SDLK_DOWN:
        current.highlighted = MenuDropdown::next(items, current.highlighted, sym == SDLK_DOWN ? 1 : -1);
        reveal(top, current.highlighted);
        return true;
    case SDLK_HOME:
    case SDLK_END:
        current.highlighted = MenuDropdown::next(items, -1, sym == SDLK_HOME ? 1 : -1);
        reveal(top, current.highlighted);
        return true;
    case SDLK_PAGEUP:
    case SDLK_PAGEDOWN:
        current.highlighted = pageItem(top, sym == SDLK_PAGEDOWN ? 1 : -1);
        reveal(top, current.highlighted);
        return true;
    case SDLK_SPACE:
        if (!typed_.empty()) { // Part of a name being typed
            const Uint64 now = key.timestamp ? key.timestamp : SDL_GetTicksNS();
            if (typing(now)) return typeAhead(top, ' ', now);
        }
        [[fallthrough]];
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (current.highlighted >= 0 && !key.repeat) chooseItem(top, current.highlighted, chosen);
        return true;
    case SDLK_RIGHT:
        if (!opensSubmenu(top, current.highlighted)) return false;
        openSubmenu(top, current.highlighted, true);
        return true;
    case SDLK_LEFT:
    case SDLK_ESCAPE:
        if (top == 0) return false;
        levels_.pop_back(); // Its item stays highlighted
        typed_.clear();
        return true;
    default:
        break;
    }
    if (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) return false;

    // Without access keys, as in a menu of names, typing finds an item
    const auto hasAccessKey = [](const std::unique_ptr<MenuItem>& item) { return item->accessKey_ != 0; };
    if (std::none_of(items.begin(), items.end(), hasAccessKey)) {
        const char typed = typedChar(sym);
        return typed && typeAhead(top, typed, key.timestamp ? key.timestamp : SDL_GetTicksNS());
    }

    // A unique access key chooses its item; a shared one cycles the highlight through them
    const char accessKey = accessKeyOf(sym);
    if (!accessKey || key.repeat) return false;
    int matches     = 0;
    const int first = MenuDropdown::withAccessKey(items, current.highlighted, accessKey, matches);
    if (matches == 1) {
        chooseItem(top, first, chosen);
    } else if (matches > 1) {
        current.highlighted = first;
        reveal(top, first);
    }
    return true;
}

bool MenuLevels::closeDisabledSubmenus() {
    for (int level = 1; level < count(); ++level) {
        if (!(*levels_[level - 1].items)[levels_[level].parent]->selectable()) {
            levels_.resize(level); // Its item was disabled: the submenu closes, with any beyond it
            if (due_ && dueLevel_ >= count()) due_ = 0;
            return true;
        }
    }
    return false;
}

// Runs for every event: the submenus, rarely open, are a call away
inline bool MenuLevels::clearDisabledHighlight() {
    bool changed = levels_.size() > 1 && closeDisabledSubmenus();
    for (Level& level : levels_) {
        if (level.highlighted >= 0 && !(*level.items)[level.highlighted]->selectable()) {
            level.highlighted = -1; // Down or Up highlights an enabled item again
            changed           = true;
        }
    }
    return changed;
}

void MenuLevels::itemsChanged(const Items& items, int index, bool inserted) {
    // An item index at or after index moves along; the removed item's becomes -1
    const auto follow = [index, inserted](int& item) {
        if (item < index) return;
        if (inserted) {
            ++item;
        } else {
            item = item == index ? -1 : item - 1;
        }
    };
    for (int level = 0; level < count(); ++level) {
        Level& open = levels_[level];
        if (open.items != &items) continue; // A list of items shows in one level at most
        open.box->sweep = true;             // The items that hold textures are elsewhere in the list now
        follow(open.highlighted);
        if (due_ && dueLevel_ == level && dueItem_ >= 0) {
            follow(dueItem_);
            if (dueItem_ < 0) due_ = 0; // The item a hover was going to switch to is gone
        }
        if (level + 1 < count()) {
            follow(levels_[level + 1].parent);
            if (levels_[level + 1].parent < 0) levels_.resize(level + 1); // Its item is gone: its submenu closes
        }
        if (items.empty() && level > 0) levels_.resize(level); // Its item has no submenu any more
        if (due_ && dueLevel_ >= count()) due_ = 0;
        return;
    }
}

void MenuLevels::itemsReplaced(const Items& items) {
    for (int level = 0; level < count(); ++level) {
        Level& open = levels_[level];
        if (open.items != &items) continue;
        open.highlighted = -1;
        open.box->scroll = 0;
        open.box->wanted = 0;
        open.box->sweep  = true;
        levels_.resize(items.empty() && level > 0 ? level : level + 1); // Its submenu closes; left empty, it does too
        if (due_ && dueLevel_ >= level) due_ = 0;
        if (scrollLevel_ >= level) holdArrow(-1, 0);
        typed_.clear();
        return;
    }
}

void MenuLevels::render(RenderContext& ctx, SDL_Point origin, bool cues, bool shadow, int level) const {
    for (int i = 0; i < count(); ++i) {
        if (level >= 0 && i != level) continue;
        const Level& open = levels_[i];
        MenuDropdown::render(ctx, *open.items, *open.box, origin, open.highlighted, cues, shadow,
                             scrollDue_ && scrollLevel_ == i ? scrollArrow_ : 0);
    }
}

// --- Shortcut ---
bool Shortcut::matches(const SDL_KeyboardEvent& e) const {
    if (!valid()) return false;
    const SDL_Keymod mod = e.mod;
    if (ctrl != ((mod & SDL_KMOD_CTRL) != 0) ||
        shift != ((mod & SDL_KMOD_SHIFT) != 0) ||
        alt != ((mod & SDL_KMOD_ALT) != 0)) {
        return false;
    }
    return unshiftedKey(e) == key;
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
    text_             = std::move(text);
    accessKey_        = accessKey;
    accessIndex_      = accessIndex;
    measuredTextFont_ = nullptr;
    invalidate(); // Sizes the menu bar or the dropdown
}

void MenuItem::setText(std::string_view text) {
    if (text == text_ && accessIndex_ < 0) return;
    text_.assign(text);
    accessKey_        = 0;
    accessIndex_      = -1;
    measuredTextFont_ = nullptr;
    invalidate(); // Sizes the menu bar or the dropdown
}

void MenuItem::setBold(bool bold) {
    if (bold == bold_) return;
    bold_             = bold;
    measuredTextFont_ = nullptr;
    invalidate();
}

void MenuItem::setShortcut(std::string text) {
    if (text == shortcutText_) return;
    shortcut_             = parseShortcut(text);
    shortcutText_         = std::move(text);
    measuredShortcutFont_ = nullptr;
    invalidate(); // Sizes the dropdown
}

detail::MenuBox& MenuItem::submenuBox() {
    if (!box_) box_ = std::make_unique<detail::MenuBox>();
    return *box_;
}

void MenuItem::setIcon(std::shared_ptr<const Image> icon) {
    if (icon == icon_) return;
    icon_ = std::move(icon);
    invalidate(false); // Takes no room: repaints the menu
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
    return insertItem(items_.size(), std::move(item));
}

MenuItem* MenuItem::insertItem(size_t index, std::unique_ptr<MenuItem> item) {
    index = std::min(index, items_.size());
    adopt(*item);
    MenuItem* inserted = items_.insert(items_.begin() + static_cast<std::ptrdiff_t>(index), std::move(item))->get();
    if (box_) box_->incremental = false;
    itemsChanged(*this, items_, static_cast<int>(index), true, nullptr);
    invalidate();
    return inserted;
}

std::unique_ptr<MenuItem> MenuItem::removeItem(size_t index) {
    if (index >= items_.size()) return nullptr;
    MenuItem* item = items_[index].get();
    disown(*item); // Letting go of it can run callbacks: find it again
    const auto it = std::find_if(items_.begin(), items_.end(), [item](const auto& i) { return i.get() == item; });
    if (it == items_.end()) return nullptr;
    const int at                      = static_cast<int>(it - items_.begin());
    std::unique_ptr<MenuItem> removed = std::move(*it);
    items_.erase(it);
    if (box_) {
        if (static_cast<size_t>(at) < box_->measured) --box_->measured;
        box_->incremental = false;
    }
    itemsChanged(*this, items_, at, false, removed.get());
    invalidate();
    return removed;
}

void MenuItem::setItems(MenuItems items) {
    // The window lets go of the old items in one pass, as of one widget that
    // holds them all: one by one, it would look through its widgets for each
    ItemBin old;
    for (const auto& item : items_) old.adopt(*item);
    adopt(old);
    disown(old);
    for (const auto& item : items) adopt(*item);
    items_.swap(items);
    if (box_) {
        box_->measured    = 0;
        box_->incremental = false;
    }
    itemsChanged(*this, items_, -1, false, &old);
    invalidate();
    items.clear(); // The old items, before what holds them
}

void MenuItem::clearItems() { setItems({}); }

void MenuItem::itemsChanged(Widget& owner, const MenuItems& items, int index, bool inserted,
                            const Widget* removed) {
    // The menu bar or context menu the items belong to, through the items around them
    for (Widget* widget = &owner; widget; widget = widget->parent()) {
        if (auto* bar = dynamic_cast<MenuBar*>(widget)) {
            bar->itemsChanged(items, index, inserted, removed);
            return;
        }
        if (auto* context = dynamic_cast<ContextMenu*>(widget)) {
            context->itemsChanged(items, index, inserted, removed);
            return;
        }
    }
}

void MenuItem::activate() {
    if (!group.empty()) {
        if (checked_) return; // Choosing a group's checked item changes nothing
        setChecked(true);
    } else if (checkable) {
        setChecked(!checked_);
    }
    if (!onClick) return;
    const std::function<void()> callback = onClick; // onClick may remove, and so destroy, the item
    callback();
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

void MenuBar::setMenusVisible(bool visible) {
    if (visible == menusVisible_) return;
    menusVisible_ = visible;
    if (!visible) close();
    invalidate();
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
    if (!isEnabled() || !isVisible() || !menusVisible_) {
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
    return commands_.run();
}

void MenuBar::itemsChanged(const MenuItems& items, int index, bool inserted, const Widget* removed) {
    if (removed) commands_.forget(*removed);
    if (!isOpen()) return;
    if (index < 0) {
        levels_.itemsReplaced(items);
    } else {
        levels_.itemsChanged(items, index, inserted);
    }
    if (!canOpen(openIndex_)) closeMenus(); // Left without items
    invalidate(false);
}

bool MenuBar::tick(Uint64 now) {
    bool changed = levels_.tick(now);
    if (levels_.measureMore()) {
        invalidate(); // The next layout measures them
        changed = true;
    }
    return changed;
}

bool MenuBar::tick(Uint64 now, const LayoutContext& ctx) {
    bool changed = levels_.tick(now);
    if (levels_.measureMore() && isOpen()) {
        // Measure the next progressive batch of open menu items in-place without
        // invalidating or re-laying out the main window.
        const uint64_t pass = nextMenuMeasurePass();
        MenuItem& menu      = *menus_[openIndex_];
        MenuDropdown::measure(ctx, menu.items_, menu.submenuBox(), scale(), pass);
        levels_.measureSubmenus(ctx, scale(), pass);
        placeDropdown(menu);
        levels_.placeSubmenus();
        changed = true;
    }
    return changed;
}

bool MenuBar::handleEvent(const SDL_Event& e) {
    const bool closed = closeDisabled(); // Code may have disabled or hidden something since the last event
    if (!isEnabled()) return closed;
    if (!isVisible() || !menusVisible_) {
        // Hidden, or just its menus: only item shortcuts work; Alt, F10 and access keys don't bring them back
        if (e.type == SDL_EVENT_KEY_DOWN) {
            if (MenuItem* item = findShortcut(e.key)) commands_.queue(*item);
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
    case SDL_EVENT_MOUSE_WHEEL:
        changed = isOpen() && levels_.wheel(toPixel(e.wheel.mouse_x), toPixel(e.wheel.mouse_y), wheelNotches(e.wheel));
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
            commands_.queue(*item);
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

    // The menu owns the keyboard while it has focus. An open dropdown takes
    // keys first: there Left, Right and Esc may open or close a submenu.
    if (isOpen()) {
        MenuItem* chosen = nullptr;
        if (levels_.handleKey(key, sym, chosen)) {
            if (chosen) choose(*chosen);
            return true;
        }
    }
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
    // An open dropdown took these; on the focused bar they open its menu
    case SDLK_UP:
    case SDLK_DOWN:
        if (!isOpen()) {
            open(hotIndex_, false);
            MenuItem* none = nullptr;
            levels_.handleKey(key, sym, none); // Highlights the first item, or for Up the last
        }
        return true;
    case SDLK_HOME:
    case SDLK_END:
        return true;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        if (!isOpen()) open(hotIndex_, true);
        return true;
    default:
        break;
    }
    if (isOpen()) return false; // A key the dropdown doesn't take

    // On the focused bar a letter opens the menu with that access key
    const char accessKey = accessKeyOf(sym);
    if (!accessKey || key.repeat || (mod & SDL_KMOD_CTRL)) return false;
    const int menu = menuWithAccessKey(accessKey);
    if (menu >= 0) open(menu, true);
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
        if (menu >= 0 && !levels_.contains(x, y)) { // A submenu may cover the bar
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
    altTap_ = false;
    // Over the menus, which may cover the bar: items act on release, but a
    // press on an item with a submenu opens it at once
    if (isOpen() && levels_.contains(x, y)) return button == SDL_BUTTON_LEFT && levels_.press(x, y);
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
    closeMenus(); // A click anywhere else only dismisses the menu
    hotIndex_ = menu;
    return true;
}

bool MenuBar::handleMouseUp(int x, int y, Uint8 button) {
    if (!isOpen() || button != SDL_BUTTON_LEFT) return false;
    MenuItem* item = levels_.commandAt(x, y);
    if (!item) return false; // Disabled items, separators and items with submenus keep the menu open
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
    detail::MenuBox& box = menus_[index]->submenuBox();
    const bool scrolled  = box.scroll != 0;
    levels_.open(menus_[index]->items_, box, highlightFirst);
    if (scrolled) MenuDropdown::place(menus_[index]->items_, box, scale());
}

void MenuBar::focusBar(int index) {
    if (!canOpen(index)) return;
    openIndex_ = -1;
    levels_.close();
    hotIndex_ = index;
    focused_  = true;
}

void MenuBar::choose(MenuItem& item) {
    commands_.queue(item);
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
        if (MenuItem* item = MenuDropdown::findShortcut(menu->items_, key)) return item; // Not in a disabled menu
    }
    return nullptr;
}

SDL_Point MenuBar::measureContent(const LayoutContext& ctx, SDL_Point available) {
    TTF_Font* font      = ctx.chromeFont();
    const uint64_t pass = nextMenuMeasurePass();
    int barWidth        = px(kBarPadding);
    for (auto& menu : menus_) {
        if (!menusVisible_) break; // No headers; showing them again measures them
        MenuDropdown::measureLabel(ctx, *menu, font);
        barWidth += menu->textSize_.x + px(kHeaderPadding) * 2;
        MenuDropdown::measure(ctx, menu->items_, menu->submenuBox(), scale(), pass);
    }
    levels_.measureSubmenus(ctx, scale(), pass); // Also one whose item was past those measured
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
        const int w  = menusVisible_ ? menu->textSize_.x + px(kHeaderPadding) * 2 : 0; // Hidden: empty
        menu->bounds = {x, rect.y, w, rect.h};
        x += w;
    }
    if (Widget* widget = trailing()) widget->arrange(trailingSlot());
    placeDropdowns();
}

void MenuBar::setDropdownArea(const SDL_Rect& area) {
    if (hasDropdownArea_ && area.x == dropdownArea_.x && area.y == dropdownArea_.y && area.w == dropdownArea_.w &&
        area.h == dropdownArea_.h) {
        return;
    }
    dropdownArea_    = area;
    hasDropdownArea_ = true;
    placeDropdowns();
}

void MenuBar::placeDropdown(MenuItem& menu) {
    const SDL_Rect& area = hasDropdownArea_ ? dropdownArea_ : bounds;
    detail::MenuBox& box = menu.submenuBox();
    // Drops down below its header, shifted left if it would run past the right edge
    SDL_Rect& dropdown = box.rect;
    dropdown.w         = hasDropdownArea_ ? std::min(box.size.x, area.w) : box.size.x;
    dropdown.x         = std::max(area.x, std::min(menu.bounds.x, area.x + area.w - dropdown.w));

    // Without room below, it opens upwards if that fits, else as low as
    // it fits; taller than the area, it is cut to fit and scrolls
    if (hasDropdownArea_) {
        MenuDropdown::placeVertically(box, bounds.y, bounds.y + bounds.h, area, scale(), false);
    } else {
        dropdown.y = bounds.y + bounds.h;
        dropdown.h = box.size.y;
        box.scroll = 0;
    }
    MenuDropdown::place(menu.items_, box, scale());
}

void MenuBar::placeDropdowns() {
    const SDL_Rect& area = hasDropdownArea_ ? dropdownArea_ : bounds;
    for (auto& menu : menus_) placeDropdown(*menu);
    // Submenus beside them, within the area; in the window, only its width holds them
    levels_.setArea(area, hasDropdownArea_, scale());
    levels_.placeSubmenus();
}

void MenuBar::render(RenderContext& ctx) {
    const Theme& theme = ctx.theme;
    TTF_Font* font     = ctx.captionFont ? ctx.captionFont : ctx.font;

    if (theme.menuBarBg.a > 0) fillRect(ctx.renderer, bounds, theme.menuBarBg);

    for (size_t i = 0; menusVisible_ && i < menus_.size(); ++i) {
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
    // In a popup only the dropdown: Window shows each submenu in one of its own
    levels_.render(ctx, origin, accessKeysVisible(), dropdownInWindow, dropdownInWindow ? -1 : 0);
}

void MenuBar::renderLevel(RenderContext& ctx, int level, SDL_Point origin) {
    if (level < levels_.count()) levels_.render(ctx, origin, accessKeysVisible(), dropdownInWindow, level);
}

// --- ContextMenu ---
MenuItem* ContextMenu::addItem(std::unique_ptr<MenuItem> item) {
    return insertItem(items_.size(), std::move(item));
}

MenuItem* ContextMenu::insertItem(size_t index, std::unique_ptr<MenuItem> item) {
    index = std::min(index, items_.size());
    adopt(*item);
    MenuItem* inserted = items_.insert(items_.begin() + static_cast<std::ptrdiff_t>(index), std::move(item))->get();
    box_.incremental   = false;
    itemsChanged(items_, static_cast<int>(index), true, nullptr);
    invalidate(isOpen()); // Measured when it opens; while open, laid out again
    return inserted;
}

std::unique_ptr<MenuItem> ContextMenu::removeItem(size_t index) {
    if (index >= items_.size()) return nullptr;
    MenuItem* item = items_[index].get();
    disown(*item); // Letting go of it can run callbacks: find it again
    const auto it = std::find_if(items_.begin(), items_.end(), [item](const auto& i) { return i.get() == item; });
    if (it == items_.end()) return nullptr;
    const int at                      = static_cast<int>(it - items_.begin());
    std::unique_ptr<MenuItem> removed = std::move(*it);
    items_.erase(it);
    if (static_cast<size_t>(at) < box_.measured) --box_.measured;
    box_.incremental = false;
    itemsChanged(items_, at, false, removed.get());
    invalidate(isOpen());
    return removed;
}

void ContextMenu::setItems(MenuItems items) {
    // As MenuItem::setItems(): the window lets go of the old items in one pass
    ItemBin old;
    for (const auto& item : items_) old.adopt(*item);
    adopt(old);
    disown(old);
    for (const auto& item : items) adopt(*item);
    items_.swap(items);
    box_.measured    = 0;
    box_.incremental = false;
    itemsChanged(items_, -1, false, &old);
    invalidate(isOpen());
    items.clear(); // The old items, before what holds them
}

void ContextMenu::clearItems() { setItems({}); }

void ContextMenu::itemsChanged(const MenuItems& items, int index, bool inserted, const Widget* removed) {
    if (removed) commands_.forget(*removed);
    if (!isOpen()) return;
    if (index < 0) {
        levels_.itemsReplaced(items);
    } else {
        levels_.itemsChanged(items, index, inserted);
    }
    if (items_.empty()) close(); // Left without items
    invalidate(false);
}

bool ContextMenu::tick(Uint64 now) {
    bool changed = levels_.tick(now);
    if (levels_.measureMore()) {
        invalidate(); // The next layout measures them
        changed = true;
    }
    return changed;
}

bool ContextMenu::tick(Uint64 now, const LayoutContext& ctx) {
    bool changed = levels_.tick(now);
    if (levels_.measureMore() && isOpen()) {
        relayout(ctx);
        changed = true;
    }
    return changed;
}

bool ContextMenu::open(Widget& target, const SDL_Rect& anchor, const SDL_Rect& area, const LayoutContext& ctx,
                       bool byKeyboard, bool dropdown) {
    close();
    target_     = &target;
    invocation_ = byKeyboard ? MenuInvocation::Keyboard : MenuInvocation::Pointer;
    if (onOpening) onOpening(target);
    if (items_.empty() || !isEnabled()) return false;
    levels_.open(items_, box_, byKeyboard);
    keyboardCues_ = byKeyboard;
    anchor_       = anchor;
    area_         = area;
    dropdown_     = dropdown;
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
    const uint64_t pass  = nextMenuMeasurePass();
    const SDL_Point size = MenuDropdown::measure(ctx, items_, box_, scale(), pass);
    levels_.measureSubmenus(ctx, scale(), pass); // Also one whose item was past those measured
    return size;
}

void ContextMenu::place() {
    // Below the anchor, else above it, else as low as it fits, or cut to fit
    // (see open()); from its left edge, else ending at its right edge, else
    // as far right as it fits
    SDL_Rect& box   = box_.rect;
    const int right = area_.x + area_.w;
    box.w           = area_.w > 0 ? std::min(box_.size.x, area_.w) : box_.size.x;
    box.x           = anchor_.x;
    if (box.x + box.w > right) box.x = anchor_.x + anchor_.w - box.w;
    box.x = std::max(area_.x, std::min(box.x, right - box.w));
    MenuDropdown::placeVertically(box_, anchor_.y, anchor_.y + anchor_.h, area_, scale(), dropdown_ && anchor_.h > 0);
    bounds = box;
    MenuDropdown::place(items_, box_, scale());
    levels_.setArea(area_, true, scale()); // Submenus beside it, within the area
    levels_.placeSubmenus();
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
    return commands_.run();
}

bool ContextMenu::activateShortcut(Widget& target, const SDL_KeyboardEvent& key) {
    if (isOpen() || !isEnabled()) return false;
    // onOpening only runs for a key that some item has, maybe disabled until then
    if (!MenuDropdown::hasShortcut(items_, key)) return false;
    Widget* previous              = std::exchange(target_, &target);
    const MenuInvocation previousInvocation = std::exchange(invocation_, MenuInvocation::Shortcut);
    if (onOpening) onOpening(target);
    if (isEnabled()) {
        if (MenuItem* item = MenuDropdown::findShortcut(items_, key)) {
            commands_.queue(*item);
            return true;
        }
    }
    target_     = previous;
    invocation_ = previousInvocation;
    return false;
}

void ContextMenu::choose(MenuItem& item) {
    commands_.queue(item);
    close();
}

bool ContextMenu::handleEvent(const SDL_Event& e) {
    if (!isOpen()) return false;
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        if (onPointerOutside && !levels_.contains(x, y)) return pointerOutside(x, y);
        return levels_.hover(x, y); // Leaving the menu clears the highlight
    }
    case SDL_EVENT_MOUSE_WHEEL:
        return levels_.wheel(toPixel(e.wheel.mouse_x), toPixel(e.wheel.mouse_y), wheelNotches(e.wheel));
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        if (levels_.contains(x, y)) {
            // Items act on release, but a press on an item with a submenu opens it at once
            return (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT) && levels_.press(x, y);
        }
        close(); // A press anywhere else only closes the menu
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (e.button.button != SDL_BUTTON_LEFT && e.button.button != SDL_BUTTON_RIGHT) return false;
        MenuItem* item = levels_.commandAt(toPixel(e.button.x), toPixel(e.button.y));
        if (!item) return false; // Disabled items, separators and items with submenus keep the menu open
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
    if (sym == SDLK_LALT) {
        if (!key.repeat) close(); // As the menu bar's Alt dismisses its menu
        return true;
    }
    // The menu takes every key, handled or not. Esc closes a submenu, or in the menu itself, the menu.
    MenuItem* chosen = nullptr;
    if (levels_.handleKey(key, sym, chosen)) {
        if (chosen) choose(*chosen);
    } else if (sym == SDLK_ESCAPE) {
        close();
    } else if (onUnusedKey) {
        unusedKey(key);
    }
    return true;
}

// The callbacks stay out of handleEvent() and handleKey(), which run for every
// event while the menu is open: holding a std::function there would cost each call
VELO_NOINLINE bool ContextMenu::pointerOutside(int x, int y) {
    const auto callback = onPointerOutside; // A copy: it may open the menu elsewhere, or set another
    if (callback(x, y) || !isOpen()) return true;
    return levels_.hover(x, y);
}

VELO_NOINLINE void ContextMenu::unusedKey(const SDL_KeyboardEvent& key) {
    const auto callback = onUnusedKey;
    callback(key);
}


void ContextMenu::renderMenu(RenderContext& ctx, SDL_Point origin, bool inWindow) {
    // In a popup only the menu itself: Window shows each submenu in one of its own
    levels_.render(ctx, origin, keyboardCues_, inWindow, inWindow ? -1 : 0);
}

void ContextMenu::renderLevel(RenderContext& ctx, int level, SDL_Point origin) {
    if (level < levels_.count()) levels_.render(ctx, origin, keyboardCues_, false, level);
}

} // namespace velo
