// Menu bar: markup, shortcuts, layout, and mouse and keyboard behavior.
// Text is measured with a fake font (8 px per character, 20 px tall).
#include <velo/Document.h>
#include <velo/Menu.h>
#include <velo/Widgets.h>

#include <check.h>

#include <string>

using velo::MenuBar;
using velo::MenuItem;
using velo::parseShortcut;

namespace {

constexpr const char* kMarkup = R"xaml(
    <Window title="Menus" width="440" height="300">
        <Menu>
            <MenuItem header="_File">
                <MenuItem id="mnuOpen" header="_Open..." shortcut="Ctrl+O" />
                <MenuItem id="mnuSave" header="_Save" shortcut="Ctrl+S" enabled="false" />
                <Separator />
                <MenuItem id="mnuWrap" header="_Word Wrap" checked="true" />
                <MenuItem id="mnuExit" header="E_xit" />
            </MenuItem>
            <MenuItem id="mnuEdit" header="_Edit" enabled="false">
                <MenuItem id="mnuUndo" header="_Undo" shortcut="Ctrl+Z" />
            </MenuItem>
            <MenuItem header="_Help">
                <MenuItem id="mnuAbout" header="_About" shortcut="F1" />
            </MenuItem>
        </Menu>
        <StackPanel id="content" />
    </Window>
)xaml";

// Indices into the File menu
constexpr int kOpen = 0, kSave = 1, kSeparator = 2, kWrap = 3, kExit = 4;
constexpr int kFile = 0, kHelp = 2;

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

SDL_Event motion(int x, int y) {
    SDL_Event e{};
    e.type     = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = static_cast<float>(x);
    e.motion.y = static_cast<float>(y);
    return e;
}

SDL_Event mouseButton(Uint32 type, int x, int y) {
    SDL_Event e{};
    e.type          = type;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x      = static_cast<float>(x);
    e.button.y      = static_cast<float>(y);
    return e;
}

// No scancode, so the menu takes key as the unshifted key
SDL_Event key(Uint32 type, SDL_Keycode sym, SDL_Keymod mod = SDL_KMOD_NONE) {
    SDL_Event e{};
    e.type    = type;
    e.key.key = sym;
    e.key.mod = mod;
    return e;
}

// Menu bar of kMarkup laid out at y = 32 in a 440 px wide window. Headers:
// File 4-56, Edit 56-108, Help 108-160. The File dropdown is at (4, 60);
// its items are centered at y = 79 (Open), 107 (Save), 144 (Word Wrap), 172 (Exit).
struct MenuFixture {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(kMarkup);
    MenuBar& bar         = *doc.menu;
    int opened = 0, exited = 0, abouts = 0;

    explicit MenuFixture(int width = 440) {
        velo::LayoutContext ctx;
        ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
        velo::layoutTree(bar, {0, 32, width, MenuBar::kHeight}, ctx);
        item("mnuOpen")->onClick  = [this]() { ++opened; };
        item("mnuExit")->onClick  = [this]() { ++exited; };
        item("mnuAbout")->onClick = [this]() { ++abouts; };
    }

    MenuItem* item(const char* id) const { return doc.getById<MenuItem>(id); }

    bool send(const SDL_Event& e) { return bar.handleEvent(e); }
    void click(int x, int y) {
        send(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y));
        send(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, x, y));
    }
    void press(SDL_Keycode sym, SDL_Keymod mod = SDL_KMOD_NONE) {
        send(key(SDL_EVENT_KEY_DOWN, sym, mod));
        send(key(SDL_EVENT_KEY_UP, sym, mod));
    }
    void altTap() { press(SDLK_LALT, SDL_KMOD_LALT); }
    void altPress(SDL_Keycode sym) { // Alt+key, releasing both
        send(key(SDL_EVENT_KEY_DOWN, SDLK_LALT, SDL_KMOD_LALT));
        press(sym, SDL_KMOD_LALT);
        send(key(SDL_EVENT_KEY_UP, SDLK_LALT));
    }
};

} // namespace

TEST_CASE(menu_header_access_keys) {
    MenuItem file("_File");
    CHECK_EQ(file.getText(), std::string("File"));
    CHECK_EQ(file.accessKey(), 'f');

    MenuItem exit("E_xit");
    CHECK_EQ(exit.getText(), std::string("Exit"));
    CHECK_EQ(exit.accessKey(), 'x');

    MenuItem literal("Save __As");
    CHECK_EQ(literal.getText(), std::string("Save _As"));
    CHECK_EQ(int(literal.accessKey()), 0);

    MenuItem first("_A_b"); // Only the first marker counts
    CHECK_EQ(first.getText(), std::string("Ab"));
    CHECK_EQ(first.accessKey(), 'a');

    MenuItem digit("_1 Recent");
    CHECK_EQ(digit.accessKey(), '1');
    CHECK_EQ(int(MenuItem("Plain").accessKey()), 0);
}

TEST_CASE(parse_shortcuts) {
    auto ctrlO = parseShortcut("Ctrl+O");
    CHECK(ctrlO.valid());
    CHECK_EQ(ctrlO.key, SDL_Keycode('o'));
    CHECK(ctrlO.ctrl && !ctrlO.shift && !ctrlO.alt);

    auto saveAs = parseShortcut("ctrl + shift + S");
    CHECK_EQ(saveAs.key, SDL_Keycode('s'));
    CHECK(saveAs.ctrl && saveAs.shift && !saveAs.alt);

    CHECK_EQ(parseShortcut("F5").key, SDL_Keycode(SDLK_F5));
    CHECK_EQ(parseShortcut("F12").key, SDL_Keycode(SDLK_F12));
    CHECK_EQ(parseShortcut("F13").key, SDL_Keycode(SDLK_F13));
    CHECK_EQ(parseShortcut("Del").key, SDL_Keycode(SDLK_DELETE));
    CHECK_EQ(parseShortcut("PgDn").key, SDL_Keycode(SDLK_PAGEDOWN));

    auto altEnter = parseShortcut("Alt+Enter");
    CHECK_EQ(altEnter.key, SDL_Keycode(SDLK_RETURN));
    CHECK(altEnter.alt);

    CHECK(!parseShortcut("").valid());
    CHECK(!parseShortcut("Ctrl+").valid());
    CHECK(!parseShortcut("Ctrl+Bogus").valid());
    CHECK(!parseShortcut("Hyper+O").valid());
    CHECK(!parseShortcut("F25").valid());
}

TEST_CASE(shortcut_requires_exact_modifiers) {
    auto ctrlO = parseShortcut("Ctrl+O");
    CHECK(ctrlO.matches(key(SDL_EVENT_KEY_DOWN, 'o', SDL_KMOD_LCTRL).key));
    CHECK(ctrlO.matches(key(SDL_EVENT_KEY_DOWN, 'o', SDL_KMOD_RCTRL | SDL_KMOD_NUM).key)); // Lock keys don't matter
    CHECK(!ctrlO.matches(key(SDL_EVENT_KEY_DOWN, 'o', SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT).key));
    CHECK(!ctrlO.matches(key(SDL_EVENT_KEY_DOWN, 'o').key));
    CHECK(!ctrlO.matches(key(SDL_EVENT_KEY_DOWN, 'p', SDL_KMOD_LCTRL).key));
}

TEST_CASE(shortcut_matches_keys_reported_shifted) {
    // SDL3 reports Shift+S and Caps Lock+S as 'S'; real events carry the scancode
    auto shifted = [](SDL_Keymod mod) {
        SDL_Event e    = key(SDL_EVENT_KEY_DOWN, 'S', mod);
        e.key.scancode = SDL_SCANCODE_S;
        return e.key;
    };
    CHECK(parseShortcut("Ctrl+Shift+S").matches(shifted(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT)));
    CHECK(parseShortcut("Ctrl+S").matches(shifted(SDL_KMOD_LCTRL | SDL_KMOD_CAPS)));
    CHECK(!parseShortcut("Ctrl+S").matches(shifted(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT)));
}

TEST_CASE(menu_markup_builds_menus_and_registers_ids) {
    MenuFixture f;
    CHECK_EQ(f.bar.menus().size(), size_t(3));
    const auto& file = *f.bar.menus()[kFile];
    CHECK_EQ(file.getText(), std::string("File"));
    CHECK_EQ(file.items().size(), size_t(5));
    CHECK(file.items()[kSeparator]->isSeparator());

    CHECK_EQ(f.item("mnuOpen")->getShortcutText(), std::string("Ctrl+O"));
    CHECK(f.item("mnuOpen")->getShortcut().valid());
    CHECK(!f.item("mnuSave")->isEnabled());
    CHECK(f.item("mnuWrap")->isChecked());
    CHECK(f.item("mnuWrap")->checkable); // checked implies checkable
    CHECK(!f.item("mnuExit")->checkable);
    CHECK(!f.item("mnuEdit")->isEnabled());

    // The menu doesn't take the content's place
    CHECK(f.doc.getById<velo::StackPanel>("content") == f.doc.root.get());

    auto after = velo::UIFactory::loadFromMarkup(R"(<Window><Label id="l" /><Menu><MenuItem header="A" /></Menu></Window>)");
    CHECK(after.menu != nullptr);
    CHECK(after.getById<velo::Label>("l") == after.root.get());

    auto none = velo::UIFactory::loadFromMarkup(R"(<Window><StackPanel /></Window>)");
    CHECK(none.menu == nullptr);
}

TEST_CASE(menu_layout_places_headers_and_dropdowns) {
    MenuFixture f;
    CHECK_EQ(str(f.bar.bounds), std::string("0,32 440x28"));
    CHECK_EQ(str(f.bar.menus()[0]->bounds), std::string("4,32 52x28"));
    CHECK_EQ(str(f.bar.menus()[1]->bounds), std::string("56,32 52x28"));
    CHECK_EQ(str(f.bar.menus()[2]->bounds), std::string("108,32 52x28"));
    CHECK_EQ(str(f.item("mnuOpen")->bounds), std::string("5,65 200x28"));
    CHECK_EQ(str(f.item("mnuWrap")->bounds), std::string("5,130 200x28")); // Below the 9 px separator
    CHECK_EQ(str(f.item("mnuAbout")->bounds), std::string("109,65 158x28")); // Minimum width 160
}

TEST_CASE(menu_dropdown_stays_inside_window) {
    MenuFixture f(200);
    CHECK_EQ(f.item("mnuAbout")->bounds.x, 41); // 160 px dropdown shifted left to end at 200
}

// Dropdown areas are in window coordinates; the window sits inside the area
TEST_CASE(menu_dropdown_area_lets_dropdowns_leave_the_window) {
    MenuFixture f(200);
    f.bar.setDropdownArea({-500, -300, 2000, 1000});
    CHECK_EQ(f.item("mnuAbout")->bounds.x, 109); // Under its header, past the 200 px window
    CHECK(f.bar.openDropdown() == nullptr);
    f.click(20, 40);
    CHECK(f.bar.openDropdown() != nullptr);
    if (f.bar.openDropdown()) CHECK_EQ(str(*f.bar.openDropdown()), std::string("4,60 202x131"));
}

TEST_CASE(menu_dropdown_opens_upwards_without_room_below) {
    MenuFixture f;
    f.bar.setDropdownArea({-1000, -800, 3000, 900}); // Work area ends at y = 100
    f.click(20, 40);
    if (f.bar.openDropdown()) CHECK_EQ(str(*f.bar.openDropdown()), std::string("4,-99 202x131")); // Ends at the bar
    CHECK_EQ(f.item("mnuOpen")->bounds.y, -94);

    f.bar.setDropdownArea({0, 0, 440, 150}); // No room above or below: as low as fits
    if (f.bar.openDropdown()) CHECK_EQ(f.bar.openDropdown()->y, 19);

    f.bar.setDropdownArea({-1000, -800, 1150, 2000}); // Right edge at x = 150
    CHECK_EQ(f.item("mnuAbout")->bounds.x, -9); // 160 px shifted left to end at 150
}

namespace {

SDL_Color pixelColor(SDL_Surface* surface, int x, int y) {
    Uint32 pixel = reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + y * surface->pitch)[x];
    SDL_Color c;
    SDL_GetRGBA(pixel, SDL_GetPixelFormatDetails(surface->format), nullptr, &c.r, &c.g, &c.b, &c.a);
    return c;
}

bool sameColor(SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

} // namespace

TEST_CASE(menu_dropdown_renders_at_given_origin) {
    MenuFixture f;
    f.click(20, 40); // File dropdown: 202x131 at (4, 60)
    SDL_Surface* surface   = SDL_CreateSurface(440, 300, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    CHECK(renderer != nullptr);
    if (!renderer) return;
    velo::RenderContext ctx;
    ctx.renderer = renderer;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // As Window does for a popup window: no in-window drawing, the dropdown's own top-left at (0, 0)
    f.bar.dropdownInWindow = false;
    f.bar.renderDropdown(ctx, {4, 60});
    SDL_FlushRenderer(renderer);
    CHECK(sameColor(pixelColor(surface, 0, 0), ctx.theme.menuBorder));
    CHECK(sameColor(pixelColor(surface, 201, 130), ctx.theme.menuBorder));
    CHECK(sameColor(pixelColor(surface, 10, 3), ctx.theme.menuBg));
    CHECK(pixelColor(surface, 202, 10).a == 0); // Not even the in-window shadow

    // With the dropdown in a popup, render() draws only the bar
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
    SDL_RenderClear(renderer);
    f.bar.render(ctx);
    SDL_FlushRenderer(renderer);
    CHECK(pixelColor(surface, 50, 100).a == 0);

    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
}

TEST_CASE(menu_header_hover_highlight) {
    MenuFixture f;
    CHECK(f.send(motion(20, 40)));
    CHECK_EQ(f.bar.hotIndex(), kFile);
    CHECK(!f.send(motion(21, 41))); // Same header: no repaint
    CHECK(f.send(motion(300, 40)));
    CHECK_EQ(f.bar.hotIndex(), -1);
    CHECK(!f.bar.capturesInput());
}

TEST_CASE(menu_header_click_toggles_dropdown) {
    MenuFixture f;
    f.click(20, 40);
    CHECK_EQ(f.bar.openIndex(), kFile);
    CHECK(f.bar.capturesInput());
    CHECK_EQ(f.bar.highlightedItem(), -1); // Mouse opening doesn't preselect
    f.click(20, 40);
    CHECK(!f.bar.isOpen());
    CHECK(!f.bar.capturesInput());
    CHECK_EQ(f.bar.hotIndex(), kFile); // Still under the mouse
}

TEST_CASE(menu_hover_switches_open_menu_but_skips_disabled) {
    MenuFixture f;
    f.click(20, 40);
    f.send(motion(80, 40)); // Edit is disabled
    CHECK_EQ(f.bar.openIndex(), kFile);
    f.send(motion(130, 40));
    CHECK_EQ(f.bar.openIndex(), kHelp);
}

TEST_CASE(menu_item_click_runs_command_after_closing) {
    MenuFixture f;
    f.click(20, 40);
    f.send(motion(50, 79));
    CHECK_EQ(f.bar.highlightedItem(), kOpen);
    f.click(50, 79);
    CHECK(!f.bar.isOpen());
    CHECK_EQ(f.opened, 0); // Queued until the closed menu has been painted
    CHECK(f.bar.runPendingCommands());
    CHECK_EQ(f.opened, 1);
    CHECK(!f.bar.runPendingCommands());
    CHECK_EQ(f.opened, 1);
}

TEST_CASE(menu_press_drag_release_activates) {
    MenuFixture f;
    f.send(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 40));
    f.send(motion(50, 172));
    f.send(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, 50, 172));
    f.bar.runPendingCommands();
    CHECK_EQ(f.exited, 1);
}

TEST_CASE(menu_disabled_items_and_separators_keep_menu_open) {
    MenuFixture f;
    f.click(20, 40);
    f.send(motion(50, 107));
    CHECK_EQ(f.bar.highlightedItem(), -1); // Disabled items don't highlight
    f.click(50, 107);
    f.click(50, 125); // Separator
    CHECK_EQ(f.bar.openIndex(), kFile);
    CHECK(!f.bar.runPendingCommands());
}

TEST_CASE(menu_click_outside_only_closes) {
    MenuFixture f;
    f.click(20, 40);
    CHECK(f.send(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, 300, 250)));
    CHECK(!f.bar.isOpen());
    CHECK(!f.bar.capturesInput());
    CHECK(!f.bar.runPendingCommands());
}

TEST_CASE(menu_checkable_item_toggles_before_its_handler) {
    MenuFixture f;
    MenuItem* wrap      = f.item("mnuWrap");
    bool seenInHandler  = true;
    wrap->onClick       = [&]() { seenInHandler = wrap->isChecked(); };
    f.click(20, 40);
    f.click(50, 144);
    f.bar.runPendingCommands();
    CHECK(!wrap->isChecked());
    CHECK(!seenInHandler);
}

TEST_CASE(menu_shortcuts_activate_enabled_items_while_closed) {
    MenuFixture f;
    f.press('o', SDL_KMOD_LCTRL);
    f.press(SDLK_F1);
    f.press('s', SDL_KMOD_LCTRL); // Disabled item
    f.press('z', SDL_KMOD_LCTRL); // Item in a disabled menu
    f.press('o');             // Missing modifier
    CHECK(!f.bar.isOpen());
    f.bar.runPendingCommands();
    CHECK_EQ(f.opened, 1);
    CHECK_EQ(f.abouts, 1);

    // While a menu is open the keyboard belongs to it
    f.click(20, 40);
    f.press('o', SDL_KMOD_LCTRL);
    CHECK(f.bar.isOpen());
    CHECK(!f.bar.runPendingCommands());
}

TEST_CASE(menu_alt_tap_focuses_bar_for_arrow_keys) {
    MenuFixture f;
    f.send(key(SDL_EVENT_KEY_DOWN, SDLK_LALT, SDL_KMOD_LALT));
    CHECK(f.bar.accessKeysVisible()); // Underlined while Alt is held
    CHECK(!f.bar.capturesInput());
    f.send(key(SDL_EVENT_KEY_UP, SDLK_LALT));
    CHECK(f.bar.capturesInput());
    CHECK(!f.bar.isOpen());
    CHECK_EQ(f.bar.hotIndex(), kFile);
    CHECK(f.bar.accessKeysVisible());

    f.press(SDLK_RIGHT);
    CHECK_EQ(f.bar.hotIndex(), kHelp); // Skips the disabled Edit menu
    f.press(SDLK_RIGHT);
    CHECK_EQ(f.bar.hotIndex(), kFile); // Wraps
    f.press(SDLK_LEFT);
    CHECK_EQ(f.bar.hotIndex(), kHelp);

    f.press(SDLK_DOWN);
    CHECK_EQ(f.bar.openIndex(), kHelp);
    CHECK_EQ(f.bar.highlightedItem(), 0);

    f.press(SDLK_ESCAPE); // Back to the bar
    CHECK(!f.bar.isOpen());
    CHECK(f.bar.capturesInput());
    CHECK_EQ(f.bar.hotIndex(), kHelp);
    f.press(SDLK_ESCAPE); // Out of the menu
    CHECK(!f.bar.capturesInput());
    CHECK(!f.bar.accessKeysVisible());
}

TEST_CASE(menu_alt_letter_opens_menu_and_arrows_skip_unselectable_items) {
    MenuFixture f;
    f.altPress('f');
    CHECK_EQ(f.bar.openIndex(), kFile);
    CHECK_EQ(f.bar.highlightedItem(), kOpen);
    CHECK(f.bar.accessKeysVisible());

    f.press(SDLK_DOWN);
    CHECK_EQ(f.bar.highlightedItem(), kWrap); // Skips disabled Save and the separator
    f.press(SDLK_DOWN);
    CHECK_EQ(f.bar.highlightedItem(), kExit);
    f.press(SDLK_DOWN);
    CHECK_EQ(f.bar.highlightedItem(), kOpen); // Wraps
    f.press(SDLK_UP);
    CHECK_EQ(f.bar.highlightedItem(), kExit);
    f.press(SDLK_HOME);
    CHECK_EQ(f.bar.highlightedItem(), kOpen);
    f.press(SDLK_END);
    CHECK_EQ(f.bar.highlightedItem(), kExit);

    f.press(SDLK_RETURN);
    CHECK(!f.bar.capturesInput());
    f.bar.runPendingCommands();
    CHECK_EQ(f.exited, 1);
}

TEST_CASE(menu_access_key_in_dropdown_activates_item) {
    MenuFixture f;
    f.altPress('e'); // Edit is disabled
    CHECK(!f.bar.isOpen());
    f.altPress('f');
    f.press('x');
    CHECK(!f.bar.isOpen());
    f.bar.runPendingCommands();
    CHECK_EQ(f.exited, 1);

    f.altPress('f');
    f.press('s'); // Save is disabled
    CHECK(f.bar.isOpen());
}

TEST_CASE(menu_left_right_switch_open_menus) {
    MenuFixture f;
    f.altPress('f');
    f.press(SDLK_RIGHT);
    CHECK_EQ(f.bar.openIndex(), kHelp);
    CHECK_EQ(f.bar.highlightedItem(), 0);
    f.press(SDLK_LEFT);
    CHECK_EQ(f.bar.openIndex(), kFile);
}

TEST_CASE(menu_alt_closes_open_menu_without_refocusing) {
    MenuFixture f;
    f.click(20, 40);
    f.altTap();
    CHECK(!f.bar.capturesInput());

    f.altTap(); // Enter keyboard mode, then Alt again leaves it
    CHECK(f.bar.capturesInput());
    f.altTap();
    CHECK(!f.bar.capturesInput());
}

TEST_CASE(menu_alt_combinations_and_altgr_do_not_focus_bar) {
    MenuFixture f;
    f.altPress('q'); // No menu with that access key
    CHECK(!f.bar.capturesInput());

    f.send(key(SDL_EVENT_KEY_DOWN, SDLK_LALT, SDL_KMOD_LALT));
    f.send(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, 300, 250));
    f.send(key(SDL_EVENT_KEY_UP, SDLK_LALT));
    CHECK(!f.bar.capturesInput());

    // Right Alt is AltGr on many layouts, which SDL3 reports without Ctrl
    f.send(key(SDL_EVENT_KEY_DOWN, SDLK_RALT, SDL_KMOD_RALT));
    CHECK(!f.bar.accessKeysVisible());
    f.send(key(SDL_EVENT_KEY_UP, SDLK_RALT));
    CHECK(!f.bar.capturesInput());
    f.send(key(SDL_EVENT_KEY_DOWN, SDLK_RALT, SDL_KMOD_RALT));
    f.press('f', SDL_KMOD_RALT); // AltGr+F types a character; it doesn't open File
    f.send(key(SDL_EVENT_KEY_UP, SDLK_RALT));
    CHECK(!f.bar.isOpen());
}

TEST_CASE(menu_f10_toggles_keyboard_focus) {
    MenuFixture f;
    f.press(SDLK_F10);
    CHECK(f.bar.capturesInput());
    CHECK_EQ(f.bar.hotIndex(), kFile);
    f.press(SDLK_RETURN);
    CHECK_EQ(f.bar.openIndex(), kFile);
    f.press(SDLK_F10);
    CHECK(!f.bar.capturesInput());
}

TEST_CASE(menu_close_resets_everything) {
    MenuFixture f;
    f.send(key(SDL_EVENT_KEY_DOWN, SDLK_LALT, SDL_KMOD_LALT));
    f.send(key(SDL_EVENT_KEY_DOWN, 'f', SDL_KMOD_LALT));
    CHECK(f.bar.isOpen());
    f.bar.close(); // e.g. the window lost focus
    CHECK(!f.bar.capturesInput());
    CHECK(!f.bar.accessKeysVisible());
    CHECK_EQ(f.bar.hotIndex(), -1);
    f.send(key(SDL_EVENT_KEY_UP, SDLK_LALT)); // Release arrives later: not a tap
    CHECK(!f.bar.capturesInput());
}

TEST_CASE(menu_disabling_the_highlighted_item_clears_the_highlight) {
    MenuFixture f;
    f.altPress('f');
    CHECK_EQ(f.bar.highlightedItem(), kOpen);
    f.item("mnuOpen")->setEnabled(false);
    f.press(SDLK_RETURN); // Nothing is highlighted any more, so nothing runs
    CHECK(f.bar.isOpen());
    CHECK_EQ(f.bar.highlightedItem(), -1);
    CHECK(!f.bar.runPendingCommands());
    CHECK_EQ(f.opened, 0);
    f.press(SDLK_DOWN);
    CHECK_EQ(f.bar.highlightedItem(), kWrap); // Skips the disabled Open and Save
}

TEST_CASE(menu_disabling_the_open_menu_closes_it) {
    MenuFixture f;
    MenuItem& file = *f.bar.menus()[kFile];
    MenuItem& help = *f.bar.menus()[kHelp];
    f.altPress('h');
    CHECK_EQ(f.bar.openIndex(), kHelp);
    help.setEnabled(false);
    CHECK(f.bar.closeDisabled());
    CHECK(!f.bar.capturesInput());
    CHECK(!f.bar.closeDisabled()); // Nothing left to close
    f.press(SDLK_RETURN);
    CHECK(!f.bar.runPendingCommands());
    CHECK_EQ(f.abouts, 0);

    // Keyboard mode on the bar moves on from a header that is disabled, and
    // ends when no menu can open
    help.setEnabled(true);
    f.altTap();
    CHECK_EQ(f.bar.hotIndex(), kFile);
    file.setEnabled(false);
    CHECK(f.bar.closeDisabled());
    CHECK(f.bar.capturesInput());
    CHECK_EQ(f.bar.hotIndex(), kHelp); // Skips the disabled Edit menu
    help.setEnabled(false);
    CHECK(f.bar.closeDisabled());
    CHECK(!f.bar.capturesInput());
}

TEST_CASE(menu_disabled_bar_closes_and_takes_no_input) {
    MenuFixture f;
    f.altPress('f');
    CHECK(f.bar.isOpen());
    f.bar.setEnabled(false);
    f.press(SDLK_RETURN);
    CHECK(!f.bar.capturesInput());
    CHECK(!f.bar.runPendingCommands());
    CHECK_EQ(f.opened, 0);

    f.click(20, 40); // The File header
    CHECK(!f.bar.isOpen());
    f.altTap();
    CHECK(!f.bar.capturesInput());
    f.press('o', SDL_KMOD_LCTRL);
    CHECK(!f.bar.runPendingCommands());

    // Access keys stop showing when the bar is disabled while Alt is held
    f.bar.setEnabled(true);
    f.send(key(SDL_EVENT_KEY_DOWN, SDLK_LALT, SDL_KMOD_LALT));
    CHECK(f.bar.accessKeysVisible());
    f.bar.setEnabled(false);
    CHECK(f.bar.closeDisabled());
    CHECK(!f.bar.accessKeysVisible());
    f.send(key(SDL_EVENT_KEY_UP, SDLK_LALT));

    f.bar.setEnabled(true);
    f.click(20, 40);
    CHECK_EQ(f.bar.openIndex(), kFile);
}

TEST_CASE(menu_commands_disabled_before_their_turn_dont_run) {
    MenuFixture f;
    f.item("mnuOpen")->onClick = [&f]() {
        ++f.opened;
        f.item("mnuAbout")->setEnabled(false);
    };
    f.press('o', SDL_KMOD_LCTRL);
    f.press(SDLK_F1);
    CHECK(f.bar.runPendingCommands());
    CHECK_EQ(f.opened, 1);
    CHECK_EQ(f.abouts, 0);

    f.item("mnuAbout")->setEnabled(true);
    f.press(SDLK_F1);
    f.item("mnuAbout")->setEnabled(false);
    CHECK(!f.bar.runPendingCommands()); // Nothing ran
    CHECK_EQ(f.abouts, 0);
}

namespace {

// Two menus with a "theme" group each, and an item without a group between
constexpr const char* kGroupMarkup = R"xaml(
    <Window title="Groups" width="440" height="300">
        <Menu>
            <MenuItem header="_View">
                <MenuItem id="system" header="Follow _System" group="theme" />
                <MenuItem id="light" header="_Light" group="theme" checked="true" />
                <MenuItem id="dark" header="_Dark" group="theme" />
                <Separator />
                <MenuItem id="wrap" header="_Word Wrap" checked="true" />
                <MenuItem id="small" header="S_mall" group="size" checked="true" />
            </MenuItem>
            <MenuItem header="_Tools">
                <MenuItem id="other" header="_Other" group="theme" checked="true" />
            </MenuItem>
        </Menu>
    </Window>
)xaml";

std::string menuMarkupError(const std::string& markup) {
    try {
        velo::UIFactory::loadFromMarkup(markup);
    } catch (const velo::MarkupError& e) {
        return e.what();
    }
    return "none";
}

} // namespace

TEST_CASE(menu_group_items_are_exclusive_within_their_menu) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(kGroupMarkup);
    auto item            = [&doc](const char* id) { return doc.getById<MenuItem>(id); };
    MenuItem* light      = item("light");
    MenuItem* dark       = item("dark");
    CHECK_EQ(dark->group, std::string("theme"));
    CHECK(dark->isCheckable()); // Implied by the group
    CHECK(!dark->checkable);
    CHECK(light->isChecked());
    CHECK(item("other")->isChecked()); // Another menu's group of the same name

    dark->setChecked(true);
    CHECK(dark->isChecked());
    CHECK(!light->isChecked());
    CHECK(!item("system")->isChecked());
    CHECK(item("wrap")->isChecked());  // No group
    CHECK(item("small")->isChecked()); // Another group
    CHECK(item("other")->isChecked()); // Another menu

    dark->setChecked(false); // Code may leave none checked
    CHECK(!dark->isChecked());
    CHECK(!light->isChecked());
}

TEST_CASE(menu_group_item_activation_checks_it_once) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(kGroupMarkup);
    MenuItem* light      = doc.getById<MenuItem>("light");
    MenuItem* dark       = doc.getById<MenuItem>("dark");
    int clicks           = 0;
    bool seenInHandler   = false;
    dark->onClick        = [&]() {
        ++clicks;
        seenInHandler = dark->isChecked() && !light->isChecked();
    };
    dark->activate();
    CHECK_EQ(clicks, 1);
    CHECK(seenInHandler); // Checked, and the other unchecked, before the handler runs

    dark->activate(); // The checked one: nothing changes, no handler
    CHECK_EQ(clicks, 1);
    CHECK(dark->isChecked());
}

TEST_CASE(menu_group_item_chosen_from_the_bar) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(kGroupMarkup);
    MenuBar& bar         = *doc.menu;
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    velo::layoutTree(bar, {0, 32, 440, MenuBar::kHeight}, ctx);
    auto press = [&bar](SDL_Keycode sym, SDL_Keymod mod) {
        bar.handleEvent(key(SDL_EVENT_KEY_DOWN, sym, mod));
        bar.handleEvent(key(SDL_EVENT_KEY_UP, sym, mod));
    };
    bar.handleEvent(key(SDL_EVENT_KEY_DOWN, SDLK_LALT, SDL_KMOD_LALT));
    press('v', SDL_KMOD_LALT);
    bar.handleEvent(key(SDL_EVENT_KEY_UP, SDLK_LALT));
    CHECK(bar.isOpen());
    press('d', SDL_KMOD_NONE);
    CHECK(!bar.isOpen());
    CHECK(bar.runPendingCommands());
    CHECK(doc.getById<MenuItem>("dark")->isChecked());
    CHECK(!doc.getById<MenuItem>("light")->isChecked());
}

TEST_CASE(menu_group_in_a_context_menu) {
    velo::ContextMenu menu;
    MenuItem* a = menu.addItem(std::make_unique<MenuItem>("_A"));
    MenuItem* b = menu.addItem(std::make_unique<MenuItem>("_B"));
    a->group = b->group = "g";
    a->setChecked(true);
    b->activate();
    CHECK(b->isChecked());
    CHECK(!a->isChecked());

    MenuItem loose("_Loose"); // In no menu: nothing else to uncheck
    loose.group = "g";
    loose.setChecked(true);
    CHECK(loose.isChecked());
    CHECK(b->isChecked());
}

TEST_CASE(menu_group_markup_errors) {
    CHECK_EQ(menuMarkupError(R"(<Window><Menu><MenuItem header="V"><MenuItem group="g" checked="true" /><Separator />)"
                             R"(<MenuItem group="g" checked="true" /></MenuItem></Menu></Window>)"),
             std::string("line 1, column 86: only one <MenuItem> of group 'g' in a menu can be checked"));
    CHECK_EQ(menuMarkupError(R"(<Window><Label><ContextMenu><MenuItem group="g" checked="true" />)"
                             R"(<MenuItem group="g" checked="true" /></ContextMenu></Label></Window>)"),
             std::string("line 1, column 66: only one <MenuItem> of group 'g' in a menu can be checked"));
    CHECK_EQ(menuMarkupError(R"(<Window><Menu><MenuItem header="V" group="g" /></Menu></Window>)"),
             std::string("line 1, column 15: a top-level <MenuItem> can't be in a group, only the items inside a menu"));
}

TEST_CASE(menu_held_enter_doesnt_choose_for_what_opened_the_menu) {
    MenuFixture f;
    f.altTap(); // Focuses the bar on File
    f.send(key(SDL_EVENT_KEY_DOWN, SDLK_RETURN));
    CHECK_EQ(f.bar.openIndex(), kFile);
    CHECK_EQ(f.bar.highlightedItem(), kOpen);
    SDL_Event repeat = key(SDL_EVENT_KEY_DOWN, SDLK_RETURN);
    repeat.key.repeat = true;
    CHECK(f.send(repeat)); // Taken, but chooses nothing
    CHECK(f.bar.isOpen());
    f.send(key(SDL_EVENT_KEY_UP, SDLK_RETURN));
    f.press(SDLK_RETURN);
    CHECK(!f.bar.isOpen());
    f.bar.runPendingCommands();
    CHECK_EQ(f.opened, 1);
}

// --- Submenus ---

namespace {

// View: Zoom In, Theme > (Follow System, Light, Dark, -, More > (Nord)), Status Bar.
// Help: About.
constexpr const char* kSubmenuMarkup = R"xaml(
    <Window title="Submenus" width="440" height="300">
        <Menu>
            <MenuItem header="_View">
                <MenuItem id="zoom" header="_Zoom In" />
                <MenuItem id="theme" header="_Theme">
                    <MenuItem id="system" header="Follow _System" group="theme" checked="true" />
                    <MenuItem id="light" header="_Light" group="theme" shortcut="Ctrl+L" />
                    <MenuItem id="dark" header="_Dark" group="theme" />
                    <Separator />
                    <MenuItem id="more" header="_More">
                        <MenuItem id="nord" header="_Nord" />
                    </MenuItem>
                </MenuItem>
                <MenuItem id="status" header="_Status Bar" checked="true" />
            </MenuItem>
            <MenuItem header="_Help">
                <MenuItem id="about" header="_About" />
            </MenuItem>
        </Menu>
    </Window>
)xaml";

constexpr int kZoom = 0, kTheme = 1, kStatus = 2;  // In View
constexpr int kSystem = 0, kLight = 1, kMore = 4;  // In Theme
constexpr Uint64 kLater = ~Uint64{0};              // Past any hover delay

// The bar of kSubmenuMarkup laid out at y = 32 in a 440 px wide window,
// dropdowns inside the window as without popups
struct SubmenuFixture {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(kSubmenuMarkup);
    MenuBar& bar         = *doc.menu;

    SubmenuFixture() {
        velo::LayoutContext ctx;
        ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
        velo::layoutTree(bar, {0, 32, 440, MenuBar::kHeight}, ctx);
    }

    MenuItem* item(const char* id) const { return doc.getById<MenuItem>(id); }
    SDL_Point at(const char* id) const {
        const SDL_Rect& r = item(id)->bounds;
        return {r.x + r.w / 2, r.y + r.h / 2};
    }

    bool send(const SDL_Event& e) { return bar.handleEvent(e); }
    void hover(const char* id) { send(motion(at(id).x, at(id).y)); }
    void press(const char* id) { send(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, at(id).x, at(id).y)); }
    void release(const char* id) { send(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, at(id).x, at(id).y)); }
    void openView() {
        send(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 40));
        send(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, 20, 40));
    }
    void key(SDL_Keycode sym, SDL_Keymod mod = SDL_KMOD_NONE) {
        send(::key(SDL_EVENT_KEY_DOWN, sym, mod));
        send(::key(SDL_EVENT_KEY_UP, sym, mod));
    }
    void altPress(SDL_Keycode sym) {
        send(::key(SDL_EVENT_KEY_DOWN, SDLK_LALT, SDL_KMOD_LALT));
        key(sym, SDL_KMOD_LALT);
        send(::key(SDL_EVENT_KEY_UP, SDLK_LALT));
    }
};

} // namespace

TEST_CASE(menu_submenu_markup_and_measure) {
    SubmenuFixture f;
    CHECK(f.item("theme")->hasSubmenu());
    CHECK(f.item("more")->hasSubmenu());
    CHECK(!f.item("zoom")->hasSubmenu());
    CHECK_EQ(f.item("theme")->items().size(), size_t(5));
    CHECK_EQ(f.item("nord")->parent(), static_cast<velo::Widget*>(f.item("more")));
    // The submenu is as wide as its widest text and shortcut: 32 + 104 + 32 + 48 + 16 + 2
    f.openView();
    f.press("theme");
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK_EQ(f.bar.levelRect(1)->w, 234);
}

TEST_CASE(menu_submenu_opens_beside_its_item_after_the_hover_delay) {
    SubmenuFixture f;
    f.openView();
    CHECK_EQ(f.bar.openLevels(), 1);
    CHECK(f.bar.levelRect(1) == nullptr);
    f.hover("theme");
    CHECK_EQ(f.bar.highlightedItem(), kTheme);
    CHECK_EQ(f.bar.openLevels(), 1); // Not yet
    const Uint64 due = f.bar.nextTick();
    CHECK(due > 0);
    f.hover("theme"); // Moving over the item doesn't restart the delay
    CHECK_EQ(f.bar.nextTick(), due);
    CHECK(!f.bar.tick(due - 1));
    CHECK(f.bar.tick(due));
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK_EQ(f.bar.nextTick(), Uint64{0});
    CHECK_EQ(f.bar.highlightedItem(0), kTheme); // Its item stays highlighted
    CHECK_EQ(f.bar.highlightedItem(1), -1);

    // Beside the dropdown, overlapping its edge by 2 px, the first item level with Theme
    const SDL_Rect& dropdown = *f.bar.levelRect(0);
    const SDL_Rect& submenu  = *f.bar.levelRect(1);
    CHECK_EQ(submenu.x, dropdown.x + dropdown.w - 2);
    CHECK_EQ(f.item("system")->bounds.y, f.item("theme")->bounds.y);

    // Hovering a command of the dropdown starts no delay to open anything
    f.hover("system");
    CHECK_EQ(f.bar.highlightedItem(1), kSystem);
    CHECK_EQ(f.bar.nextTick(), Uint64{0});
}

TEST_CASE(menu_submenu_survives_crossing_other_items_on_the_way) {
    SubmenuFixture f;
    f.openView();
    f.press("theme"); // Opens at once
    CHECK_EQ(f.bar.openLevels(), 2);

    // Crossing Zoom In highlights it, but the submenu waits
    f.hover("zoom");
    CHECK_EQ(f.bar.highlightedItem(0), kZoom);
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK(f.bar.nextTick() > 0);

    // Reaching the submenu in time keeps it, with Theme highlighted again
    f.hover("light");
    CHECK_EQ(f.bar.highlightedItem(0), kTheme);
    CHECK_EQ(f.bar.highlightedItem(1), kLight);
    CHECK_EQ(f.bar.nextTick(), Uint64{0});
    CHECK(!f.bar.tick(kLater));
    CHECK_EQ(f.bar.openLevels(), 2);

    // Staying on another item closes it once the delay is over
    f.hover("status");
    CHECK(f.bar.tick(kLater));
    CHECK_EQ(f.bar.openLevels(), 1);
    CHECK_EQ(f.bar.highlightedItem(), kStatus);

    // Leaving the menus keeps an open submenu
    f.press("theme");
    f.send(motion(430, 290));
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK_EQ(f.bar.highlightedItem(0), kTheme);
    CHECK(!f.bar.tick(kLater));
}

TEST_CASE(menu_submenu_item_with_a_submenu_is_never_chosen) {
    SubmenuFixture f;
    int clicks                  = 0;
    f.item("theme")->onClick    = [&]() { ++clicks; };
    f.openView();
    f.press("theme");
    f.release("theme");
    CHECK(f.bar.isOpen());
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK(!f.bar.runPendingCommands());
    CHECK_EQ(clicks, 0);

    // Clicking a command in the submenu closes everything and runs it
    f.press("dark");
    f.release("dark");
    CHECK(!f.bar.isOpen());
    CHECK_EQ(f.bar.openLevels(), 0);
    CHECK(f.bar.runPendingCommands());
    CHECK(f.item("dark")->isChecked());
    CHECK(!f.item("system")->isChecked());
}

TEST_CASE(menu_submenu_command_of_a_lower_level_is_chosen_while_one_is_open) {
    SubmenuFixture f;
    f.openView();
    f.press("theme");
    f.press("status");
    f.release("status");
    CHECK(!f.bar.isOpen());
    f.bar.runPendingCommands();
    CHECK(!f.item("status")->isChecked());
}

TEST_CASE(menu_submenu_keyboard) {
    SubmenuFixture f;
    f.altPress('v');
    CHECK_EQ(f.bar.highlightedItem(), kZoom);
    f.key(SDLK_DOWN);
    f.key(SDLK_RIGHT); // Opens Theme on its first item
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK_EQ(f.bar.highlightedItem(1), kSystem);
    f.key(SDLK_UP); // Keys act on the submenu, wrapping
    CHECK_EQ(f.bar.highlightedItem(1), kMore);
    CHECK_EQ(f.bar.highlightedItem(0), kTheme);
    f.key(SDLK_RIGHT);
    CHECK_EQ(f.bar.openLevels(), 3);
    CHECK_EQ(f.bar.highlightedItem(2), 0);
    f.key(SDLK_LEFT); // Closes one level, its item still highlighted
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK_EQ(f.bar.highlightedItem(1), kMore);
    f.key(SDLK_ESCAPE);
    CHECK_EQ(f.bar.openLevels(), 1);
    CHECK_EQ(f.bar.highlightedItem(), kTheme);
    f.key(SDLK_RETURN); // Enter opens it too
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK_EQ(f.bar.highlightedItem(1), kSystem);

    // Right on an item without a submenu moves to the next menu, as Left does in the dropdown
    f.key(SDLK_RIGHT);
    CHECK_EQ(f.bar.openIndex(), 1);
    CHECK_EQ(f.bar.openLevels(), 1);
    f.key(SDLK_LEFT);
    CHECK_EQ(f.bar.openIndex(), 0);

    // Esc in the dropdown goes back to the bar
    f.key(SDLK_ESCAPE);
    CHECK(!f.bar.isOpen());
    CHECK(f.bar.capturesInput());
}

TEST_CASE(menu_submenu_access_keys) {
    SubmenuFixture f;
    f.altPress('v');
    f.key('t'); // Opens Theme, as Enter would
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK_EQ(f.bar.highlightedItem(1), kSystem);
    f.key('d');
    CHECK(!f.bar.isOpen());
    CHECK(f.bar.runPendingCommands());
    CHECK(f.item("dark")->isChecked());
}

TEST_CASE(menu_submenu_opens_left_without_room_on_the_right) {
    SubmenuFixture f;
    f.openView();
    f.press("theme");
    f.press("more");
    CHECK_EQ(f.bar.openLevels(), 3);
    const SDL_Rect& theme = *f.bar.levelRect(1);
    const SDL_Rect& more  = *f.bar.levelRect(2);
    CHECK_EQ(more.x, theme.x - more.w + 2); // 440 px leave no room on the right
    CHECK_EQ(f.item("nord")->bounds.y, f.item("more")->bounds.y);

    // Where it overlaps the Theme submenu, the deeper one is on top
    const SDL_Point overlap = {more.x + more.w - 2, f.at("nord").y}; // Its last item column, on Theme's border
    CHECK(velo::contains(theme, overlap.x, overlap.y));
    f.send(motion(overlap.x, overlap.y));
    CHECK_EQ(f.bar.highlightedItem(2), 0);
    f.send(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, overlap.x, overlap.y));
    CHECK(!f.bar.isOpen());
}

TEST_CASE(menu_submenu_of_a_disabled_item) {
    SubmenuFixture f;
    f.item("theme")->setEnabled(false);
    f.openView();
    f.hover("theme");
    CHECK_EQ(f.bar.highlightedItem(), -1);
    CHECK_EQ(f.bar.nextTick(), Uint64{0});
    f.press("theme");
    CHECK_EQ(f.bar.openLevels(), 1);
    f.key(SDLK_DOWN); // Zoom In
    f.key(SDLK_DOWN);
    CHECK_EQ(f.bar.highlightedItem(), kStatus); // Skipped
    f.key('t');
    CHECK_EQ(f.bar.openLevels(), 1);

    // Disabling it while its submenu is open closes the submenu
    f.item("theme")->setEnabled(true);
    f.press("theme");
    f.key(SDLK_DOWN);
    CHECK_EQ(f.bar.openLevels(), 2);
    f.item("theme")->setEnabled(false);
    CHECK(f.bar.closeDisabled());
    CHECK_EQ(f.bar.openLevels(), 1);
    CHECK_EQ(f.bar.highlightedItem(), -1);
    CHECK(f.bar.isOpen());
}

TEST_CASE(menu_submenu_shortcuts) {
    SubmenuFixture f;
    f.key('l', SDL_KMOD_LCTRL);
    CHECK(f.bar.runPendingCommands());
    CHECK(f.item("light")->isChecked());

    f.item("dark")->setChecked(true);
    f.item("theme")->setEnabled(false); // Its items' shortcuts go with it
    CHECK(f.bar.findShortcut(::key(SDL_EVENT_KEY_DOWN, 'l', SDL_KMOD_LCTRL).key) == nullptr);
}

TEST_CASE(menu_submenu_closes_with_the_menu) {
    SubmenuFixture f;
    f.openView();
    f.hover("theme");
    f.bar.close();
    CHECK_EQ(f.bar.openLevels(), 0);
    CHECK_EQ(f.bar.nextTick(), Uint64{0}); // The delay is off too
    f.openView();
    CHECK_EQ(f.bar.openLevels(), 1);
}

TEST_CASE(menu_submenu_in_a_context_menu) {
    velo::ContextMenu menu;
    MenuItem* sort  = menu.addItem(std::make_unique<MenuItem>("_Sort By"));
    MenuItem* name  = sort->addItem(std::make_unique<MenuItem>("_Name"));
    sort->addItem(std::make_unique<MenuItem>("_Date"));
    menu.addItem(std::make_unique<MenuItem>("_Refresh"));
    int names    = 0;
    name->onClick = [&]() { ++names; };

    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    velo::Label target("t");
    CHECK(menu.open(target, {10, 10, 0, 0}, {0, 0, 800, 600}, ctx, true));
    CHECK_EQ(menu.highlightedItem(), 0);

    auto keyDown = [&](SDL_Keycode sym) {
        SDL_KeyboardEvent e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key  = sym;
        e.down = true;
        return menu.handleKey(e);
    };
    keyDown(SDLK_RIGHT);
    CHECK_EQ(menu.openLevels(), 2);
    CHECK(menu.levelRect(1)->x > menu.openRect()->x);
    keyDown(SDLK_ESCAPE); // Closes only the submenu
    CHECK(menu.isOpen());
    CHECK_EQ(menu.openLevels(), 1);
    keyDown(SDLK_RIGHT);
    keyDown(SDLK_RETURN);
    CHECK(!menu.isOpen());
    CHECK(menu.runPendingCommands());
    CHECK_EQ(names, 1);

    // The mouse: a release on the item with the submenu keeps it open
    menu.open(target, {10, 10, 0, 0}, {0, 0, 800, 600}, ctx, false);
    const SDL_Rect& r = sort->bounds;
    SDL_Event up      = mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, r.x + 10, r.y + r.h / 2);
    SDL_Event down    = mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, r.x + 10, r.y + r.h / 2);
    CHECK(menu.handleEvent(down));
    menu.handleEvent(up);
    CHECK(menu.isOpen());
    CHECK_EQ(menu.openLevels(), 2);
    keyDown(SDLK_ESCAPE);
    keyDown(SDLK_ESCAPE);
    CHECK(!menu.isOpen());
}

// --- Changing items: insertItem(), removeItem(), clearItems() ---

TEST_CASE(menu_items_insert_remove_and_clear) {
    MenuItem menu("_File");
    MenuItem* b = menu.addItem(std::make_unique<MenuItem>("_B"));
    MenuItem* a = menu.insertItem(0, std::make_unique<MenuItem>("_A"));
    MenuItem* d = menu.insertItem(99, std::make_unique<MenuItem>("_D")); // Clamped: at the end
    MenuItem* c = menu.insertItem(2, std::make_unique<MenuItem>("_C"));
    CHECK_EQ(menu.items().size(), size_t(4));
    CHECK(menu.items()[0].get() == a && menu.items()[1].get() == b);
    CHECK(menu.items()[2].get() == c && menu.items()[3].get() == d);
    CHECK(c->parent() == &menu);

    CHECK(menu.removeItem(4) == nullptr); // Out of range does nothing
    CHECK_EQ(menu.items().size(), size_t(4));
    std::unique_ptr<MenuItem> removed = menu.removeItem(1);
    CHECK(removed.get() == b);
    CHECK(b->parent() == nullptr);
    CHECK(menu.items()[1].get() == c);

    // It can go into another menu
    MenuItem other("_Edit");
    other.addItem(std::move(removed));
    CHECK(b->parent() == &other);

    CHECK(menu.hasSubmenu());
    menu.clearItems();
    CHECK(menu.items().empty());
    CHECK(!menu.hasSubmenu());
}

TEST_CASE(menu_items_change_while_open_keeps_the_highlight_on_its_item) {
    SubmenuFixture f;
    MenuItem& view = *f.bar.menus()[0];
    f.altPress('v');
    f.key(SDLK_END);
    CHECK_EQ(f.bar.highlightedItem(), kStatus);

    view.insertItem(0, std::make_unique<MenuItem>("_New Window"));
    CHECK(f.bar.isOpen());
    CHECK_EQ(f.bar.highlightedItem(), kStatus + 1);
    view.addItem(std::make_unique<MenuItem>("_Full Screen")); // After it: nothing moves
    CHECK_EQ(f.bar.highlightedItem(), kStatus + 1);
    std::unique_ptr<MenuItem> first = view.removeItem(0);
    CHECK_EQ(f.bar.highlightedItem(), kStatus);

    // Measured again with the next layout, as when it opens
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    const int height = f.bar.levelRect(0)->h;
    velo::layoutTree(f.bar, {0, 32, 440, MenuBar::kHeight}, ctx);
    CHECK_EQ(f.bar.levelRect(0)->h, height + 28); // One item more than it had at first

    // Removing the highlighted item clears the highlight; Down highlights the next
    std::unique_ptr<MenuItem> status = view.removeItem(kStatus);
    CHECK(f.bar.isOpen());
    CHECK_EQ(f.bar.highlightedItem(), -1);
    f.key(SDLK_DOWN);
    CHECK_EQ(f.bar.highlightedItem(), kZoom);
}

TEST_CASE(menu_items_removing_the_item_of_an_open_submenu_closes_it) {
    SubmenuFixture f;
    MenuItem& view = *f.bar.menus()[0];
    f.altPress('v');
    f.key(SDLK_DOWN);
    f.key(SDLK_RIGHT);
    f.key(SDLK_UP);
    f.key(SDLK_RIGHT); // View > Theme > More
    CHECK_EQ(f.bar.openLevels(), 3);

    // Removing an item before Theme's submenu keeps it open, on its item
    std::unique_ptr<MenuItem> zoom = view.removeItem(kZoom);
    CHECK_EQ(f.bar.openLevels(), 3);
    CHECK_EQ(f.bar.highlightedItem(0), kTheme - 1);
    f.key(SDLK_LEFT);
    f.key(SDLK_LEFT);
    CHECK_EQ(f.bar.openLevels(), 1);
    CHECK_EQ(f.bar.highlightedItem(0), kTheme - 1);

    // Removing Theme closes its submenu and the one in it
    f.key(SDLK_RIGHT);
    f.key(SDLK_UP);
    f.key(SDLK_RIGHT);
    CHECK_EQ(f.bar.openLevels(), 3);
    std::unique_ptr<MenuItem> theme = view.removeItem(kTheme - 1);
    CHECK(f.bar.isOpen());
    CHECK_EQ(f.bar.openLevels(), 1);
    CHECK_EQ(f.bar.highlightedItem(0), -1);
    f.key(SDLK_DOWN); // Keys act on the dropdown again
    CHECK_EQ(f.bar.highlightedItem(0), 0);
}

TEST_CASE(menu_items_a_removed_item_s_hover_delay_is_off) {
    SubmenuFixture f;
    MenuItem& view = *f.bar.menus()[0];
    f.openView();
    f.hover("theme");
    CHECK(f.bar.nextTick() > 0);
    view.insertItem(0, std::make_unique<MenuItem>("_New Window")); // The delay follows Theme
    CHECK(f.bar.nextTick() > 0);
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    velo::layoutTree(f.bar, {0, 32, 440, MenuBar::kHeight}, ctx);
    CHECK(f.bar.tick(kLater));
    CHECK_EQ(f.bar.openLevels(), 2);
    CHECK_EQ(f.bar.highlightedItem(0), kTheme + 1);

    f.hover("status"); // Theme's submenu is due to close, Status Bar highlighted
    CHECK(f.bar.nextTick() > 0);
    std::unique_ptr<MenuItem> status = view.removeItem(kStatus + 1);
    CHECK_EQ(f.bar.nextTick(), Uint64{0});
    CHECK_EQ(f.bar.openLevels(), 2);
}

TEST_CASE(menu_items_emptying_an_open_submenu_makes_its_item_a_command) {
    SubmenuFixture f;
    MenuItem& theme = *f.item("theme");
    int clicks      = 0;
    theme.onClick   = [&]() { ++clicks; };
    f.altPress('v');
    f.key('t');
    CHECK_EQ(f.bar.openLevels(), 2);
    theme.clearItems();
    CHECK(!theme.hasSubmenu());
    CHECK_EQ(f.bar.openLevels(), 1);
    CHECK_EQ(f.bar.highlightedItem(), kTheme);
    f.key(SDLK_RETURN);
    CHECK(!f.bar.isOpen());
    CHECK(f.bar.runPendingCommands());
    CHECK_EQ(clicks, 1);

    // Items again make it a submenu again
    theme.addItem(std::make_unique<MenuItem>("_Light"));
    CHECK(theme.hasSubmenu());
}

TEST_CASE(menu_items_emptying_the_open_menu_closes_it) {
    SubmenuFixture f;
    f.openView();
    f.press("theme");
    f.bar.menus()[0]->clearItems();
    CHECK(!f.bar.isOpen());
    CHECK_EQ(f.bar.openLevels(), 0);
    CHECK_EQ(f.bar.nextTick(), Uint64{0});
    f.openView(); // A menu without items doesn't open
    CHECK(!f.bar.isOpen());
}

TEST_CASE(menu_items_removed_items_lose_their_shortcuts_and_queued_commands) {
    SubmenuFixture f;
    MenuItem& theme = *f.item("theme");
    MenuItem& view  = *f.bar.menus()[0];
    SDL_Event ctrlL = key(SDL_EVENT_KEY_DOWN, 'l', SDL_KMOD_LCTRL);
    CHECK(f.bar.findShortcut(ctrlL.key) == f.item("light"));
    std::unique_ptr<MenuItem> light = theme.removeItem(kLight);
    CHECK(f.bar.findShortcut(ctrlL.key) == nullptr);

    // A chosen command removed before it runs doesn't run, nor do commands in a removed submenu
    int zooms = 0, nords = 0;
    f.item("zoom")->onClick = [&]() { ++zooms; };
    f.item("nord")->onClick = [&]() { ++nords; };
    f.openView();
    f.press("zoom");
    f.release("zoom");
    f.item("nord")->setShortcut("Ctrl+N");
    f.send(key(SDL_EVENT_KEY_DOWN, 'n', SDL_KMOD_LCTRL));
    view.removeItem(kZoom).reset();
    std::unique_ptr<MenuItem> removedTheme = view.removeItem(kTheme - 1);
    CHECK(!f.bar.runPendingCommands());
    CHECK_EQ(zooms, 0);
    CHECK_EQ(nords, 0);
}

TEST_CASE(menu_items_a_command_can_remove_itself_and_later_commands) {
    SubmenuFixture f;
    MenuItem& view = *f.bar.menus()[0];
    int statuses = 0, zooms = 0;
    f.item("status")->setShortcut("Ctrl+B");
    f.item("status")->onClick = [&]() { ++statuses; };
    f.item("zoom")->setShortcut("Ctrl+Z");
    // Zoom In replaces every item of the menu, itself and Status Bar included
    f.item("zoom")->onClick = [&]() {
        ++zooms;
        view.clearItems();
        view.addItem(std::make_unique<MenuItem>("_Zoom Out"));
    };
    f.send(key(SDL_EVENT_KEY_DOWN, 'z', SDL_KMOD_LCTRL));
    f.send(key(SDL_EVENT_KEY_DOWN, 'b', SDL_KMOD_LCTRL));
    CHECK(f.bar.runPendingCommands());
    CHECK_EQ(zooms, 1);
    CHECK_EQ(statuses, 0);
    CHECK_EQ(view.items().size(), size_t(1));
}

TEST_CASE(menu_items_removing_a_group_s_checked_item_leaves_none_checked) {
    SubmenuFixture f;
    MenuItem& theme = *f.item("theme");
    std::unique_ptr<MenuItem> system = theme.removeItem(kSystem);
    CHECK(system->isChecked());
    for (const auto& item : theme.items()) CHECK(!item->isChecked());
    theme.items()[0]->activate(); // Light
    CHECK(theme.items()[0]->isChecked());
}
