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
    e.type     = SDL_MOUSEMOTION;
    e.motion.x = x;
    e.motion.y = y;
    return e;
}

SDL_Event mouseButton(Uint32 type, int x, int y) {
    SDL_Event e{};
    e.type          = type;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x      = x;
    e.button.y      = y;
    return e;
}

SDL_Event key(Uint32 type, SDL_Keycode sym, Uint16 mod = KMOD_NONE) {
    SDL_Event e{};
    e.type           = type;
    e.key.keysym.sym = sym;
    e.key.keysym.mod = mod;
    return e;
}

// Menu bar of kMarkup laid out at y = 32 in a 440 px wide window. Headers:
// File 4-56, Edit 56-108, Help 108-160. The File dropdown is at (4, 60);
// its items are centered at y = 79 (Open), 107 (Save), 144 (Word Wrap), 172 (Exit).
struct MenuFixture {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(kMarkup, velo::Theme{});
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
        send(mouseButton(SDL_MOUSEBUTTONDOWN, x, y));
        send(mouseButton(SDL_MOUSEBUTTONUP, x, y));
    }
    void press(SDL_Keycode sym, Uint16 mod = KMOD_NONE) {
        send(key(SDL_KEYDOWN, sym, mod));
        send(key(SDL_KEYUP, sym, mod));
    }
    void altTap() { press(SDLK_LALT, KMOD_LALT); }
    void altPress(SDL_Keycode sym) { // Alt+key, releasing both
        send(key(SDL_KEYDOWN, SDLK_LALT, KMOD_LALT));
        press(sym, KMOD_LALT);
        send(key(SDL_KEYUP, SDLK_LALT));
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
    CHECK(ctrlO.matches(key(SDL_KEYDOWN, 'o', KMOD_LCTRL).key));
    CHECK(ctrlO.matches(key(SDL_KEYDOWN, 'o', KMOD_RCTRL | KMOD_NUM).key)); // Lock keys don't matter
    CHECK(!ctrlO.matches(key(SDL_KEYDOWN, 'o', KMOD_LCTRL | KMOD_LSHIFT).key));
    CHECK(!ctrlO.matches(key(SDL_KEYDOWN, 'o').key));
    CHECK(!ctrlO.matches(key(SDL_KEYDOWN, 'p', KMOD_LCTRL).key));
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
    CHECK(!f.item("mnuSave")->enabled);
    CHECK(f.item("mnuWrap")->checked);
    CHECK(f.item("mnuWrap")->checkable); // checked implies checkable
    CHECK(!f.item("mnuExit")->checkable);
    CHECK(!f.item("mnuEdit")->enabled);

    // The menu doesn't take the content's place
    CHECK(f.doc.getById<velo::StackPanel>("content") == f.doc.root.get());

    velo::Theme theme;
    auto after = velo::UIFactory::loadFromMarkup(R"(<Window><Label id="l" /><Menu><MenuItem header="A" /></Menu></Window>)", theme);
    CHECK(after.menu != nullptr);
    CHECK(after.getById<velo::Label>("l") == after.root.get());

    auto none = velo::UIFactory::loadFromMarkup(R"(<Window><StackPanel /></Window>)", theme);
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
    f.send(mouseButton(SDL_MOUSEBUTTONDOWN, 20, 40));
    f.send(motion(50, 172));
    f.send(mouseButton(SDL_MOUSEBUTTONUP, 50, 172));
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
    CHECK(f.send(mouseButton(SDL_MOUSEBUTTONDOWN, 300, 250)));
    CHECK(!f.bar.isOpen());
    CHECK(!f.bar.capturesInput());
    CHECK(!f.bar.runPendingCommands());
}

TEST_CASE(menu_checkable_item_toggles_before_its_handler) {
    MenuFixture f;
    MenuItem* wrap      = f.item("mnuWrap");
    bool seenInHandler  = true;
    wrap->onClick       = [&]() { seenInHandler = wrap->checked; };
    f.click(20, 40);
    f.click(50, 144);
    f.bar.runPendingCommands();
    CHECK(!wrap->checked);
    CHECK(!seenInHandler);
}

TEST_CASE(menu_shortcuts_activate_enabled_items_while_closed) {
    MenuFixture f;
    f.press('o', KMOD_LCTRL);
    f.press(SDLK_F1);
    f.press('s', KMOD_LCTRL); // Disabled item
    f.press('z', KMOD_LCTRL); // Item in a disabled menu
    f.press('o');             // Missing modifier
    CHECK(!f.bar.isOpen());
    f.bar.runPendingCommands();
    CHECK_EQ(f.opened, 1);
    CHECK_EQ(f.abouts, 1);

    // While a menu is open the keyboard belongs to it
    f.click(20, 40);
    f.press('o', KMOD_LCTRL);
    CHECK(f.bar.isOpen());
    CHECK(!f.bar.runPendingCommands());
}

TEST_CASE(menu_alt_tap_focuses_bar_for_arrow_keys) {
    MenuFixture f;
    f.send(key(SDL_KEYDOWN, SDLK_LALT, KMOD_LALT));
    CHECK(f.bar.accessKeysVisible()); // Underlined while Alt is held
    CHECK(!f.bar.capturesInput());
    f.send(key(SDL_KEYUP, SDLK_LALT));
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

    f.send(key(SDL_KEYDOWN, SDLK_LALT, KMOD_LALT));
    f.send(mouseButton(SDL_MOUSEBUTTONDOWN, 300, 250));
    f.send(key(SDL_KEYUP, SDLK_LALT));
    CHECK(!f.bar.capturesInput());

    f.send(key(SDL_KEYDOWN, SDLK_RALT, KMOD_LCTRL | KMOD_RALT)); // AltGr
    f.send(key(SDL_KEYUP, SDLK_RALT));
    CHECK(!f.bar.capturesInput());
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
    f.send(key(SDL_KEYDOWN, SDLK_LALT, KMOD_LALT));
    f.send(key(SDL_KEYDOWN, 'f', KMOD_LALT));
    CHECK(f.bar.isOpen());
    f.bar.close(); // e.g. the window lost focus
    CHECK(!f.bar.capturesInput());
    CHECK(!f.bar.accessKeysVisible());
    CHECK_EQ(f.bar.hotIndex(), -1);
    f.send(key(SDL_KEYUP, SDLK_LALT)); // Release arrives later: not a tap
    CHECK(!f.bar.capturesInput());
}
