// Context menus: markup, which menu opens where, mouse and keyboard behavior
// in a window, the text box's standard menu and tab menus. Windows run on
// SDL's offscreen "dummy" video driver.
#include <velo/Application.h>
#include <velo/Menu.h>
#include <velo/TabControl.h>
#include <velo/TextBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <functional>
#include <string>
#include <vector>

using namespace sdltest;
using velo::ContextMenu;
using velo::MenuItem;
using velo::Widget;
using velo::Window;

namespace {

constexpr const char* kMarkup = R"(
    <Window title="Context" width="400" height="320">
        <Menu>
            <MenuItem header="_File">
                <MenuItem id="save" header="_Save" shortcut="Ctrl+S" />
            </MenuItem>
        </Menu>
        <StackPanel id="panel" padding="10" spacing="10">
            <ContextMenu id="panelMenu">
                <MenuItem id="refresh" header="_Refresh" />
            </ContextMenu>
            <Button id="btn" text="Button" halign="left">
                <ContextMenu id="btnMenu">
                    <MenuItem id="copy" header="_Copy" shortcut="Ctrl+C" />
                    <MenuItem id="cut" header="Cu_t" enabled="false" />
                    <Separator />
                    <MenuItem id="paste" header="_Paste" />
                    <MenuItem id="print" header="_Print" />
                </ContextMenu>
            </Button>
            <Label id="lbl" text="Label" />
            <Button id="off" text="Off" enabled="false" halign="left" />
            <TextBox id="box" text="hello world" width="200" halign="left" />
        </StackPanel>
    </Window>)";

struct Fixture {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    int copies = 0, pastes = 0, prints = 0, refreshes = 0, saves = 0, clicks = 0, keys = 0;

    Fixture() {
        item("copy")->onClick    = [this]() { ++copies; };
        item("paste")->onClick   = [this]() { ++pastes; };
        item("print")->onClick   = [this]() { ++prints; };
        item("refresh")->onClick = [this]() { ++refreshes; };
        item("save")->onClick    = [this]() { ++saves; };
        window.getById<velo::Button>("btn")->onClick = [this]() { ++clicks; };
        window.onKeyDown = [this](const SDL_KeyboardEvent&) {
            ++keys;
            return true;
        };
    }

    void run() { f.app.processEvents(); }
    MenuItem* item(const char* id) const { return window.getById<MenuItem>(id); }
    ContextMenu* menu(const char* id) const { return window.getById<ContextMenu>(id); }
    Widget* widget(const char* id) const { return window.getById<Widget>(id); }
    ContextMenu* open() const { return window.openContextMenu(); }

    SDL_Point center(const SDL_Rect& r) const { return {r.x + r.w / 2, r.y + r.h / 2}; }
    SDL_Point center(const char* id) const { return center(widget(id)->bounds); }

    void rightClickOn(SDL_Point at) {
        rightClick(window, at.x, at.y);
        run();
    }
    // Releases the left button over an item of the open menu, as after pressing it
    void clickItem(const char* id) {
        const SDL_Point at = center(item(id)->bounds);
        mouseMove(window, at.x, at.y);
        click(window, at.x, at.y);
        run();
    }
};

} // namespace

TEST_CASE(context_menu_markup_builds_menus_and_registers_ids) {
    Fixture t;
    ContextMenu* menu = t.menu("btnMenu");
    CHECK(menu != nullptr);
    CHECK(t.widget("btn")->contextMenu() == menu);
    CHECK(t.widget("panel")->contextMenu() == t.menu("panelMenu"));
    CHECK(menu->parent() == t.widget("btn"));
    CHECK_EQ(menu->items().size(), size_t{5});
    CHECK(menu->items()[2]->isSeparator());
    CHECK(!t.item("cut")->isEnabled());
    CHECK_EQ(t.item("copy")->getShortcutText(), std::string("Ctrl+C"));
    CHECK(t.widget("lbl")->contextMenu() == nullptr);
    CHECK(t.widget("panel")->getChildren().size() == 4); // The menu isn't a child
    CHECK(!menu->isOpen());
}

TEST_CASE(context_menu_markup_errors) {
    auto error = [](const char* markup) {
        try {
            velo::UIFactory::loadFromMarkup(markup);
        } catch (const velo::MarkupError& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK_EQ(error(R"(<Window><Button><ContextMenu /><ContextMenu /></Button></Window>)"),
             std::string("line 1, column 32: <Button> can have only one <ContextMenu>"));
    CHECK_EQ(error(R"(<Window><ContextMenu /></Window>)"),
             std::string("line 1, column 9: <ContextMenu> must be inside a widget element, such as <Button> or <StackPanel>"));
    CHECK_EQ(error(R"(<Window><Label><ContextMenu><Label /></ContextMenu></Label></Window>)"),
             std::string("line 1, column 29: a <ContextMenu> can contain only <MenuItem>s and <Separator>s, found <Label>"));
    CHECK_EQ(error(R"(<Window><Label><ContextMenu><MenuItem shortcut="F5"><MenuItem /></MenuItem></ContextMenu></Label></Window>)"),
             std::string("line 1, column 29: a <MenuItem> with a submenu can't have 'shortcut': choosing it opens the submenu"));
    CHECK_EQ(error(R"(<Window><Label><ContextMenu title="x" /></Label></Window>)"),
             std::string("line 1, column 16: unknown attribute 'title' on <ContextMenu>"));
    CHECK_EQ(error(R"(<Window><Label><Separator /></Label></Window>)"),
             std::string("line 1, column 16: <Label> can't contain elements other than a <ContextMenu>, found <Separator>"));
    CHECK_EQ(error(R"(<Window><Menu><ContextMenu /></Menu></Window>)"),
             std::string("line 1, column 15: <Menu> can contain only <MenuItem>s and one widget element, found <ContextMenu>"));

    // Allowed in every widget element, also those with items or tabs
    const velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <TabControl id="tabs">
                <ContextMenu id="tabsMenu"><MenuItem header="A" /></ContextMenu>
                <TabItem header="One">
                    <ContextMenu id="oneMenu"><MenuItem header="B" /></ContextMenu>
                    <Label id="page" />
                </TabItem>
            </TabControl>
        </Window>)");
    CHECK(doc.getById<Widget>("tabs")->contextMenu() == doc.getById<ContextMenu>("tabsMenu"));
    CHECK_EQ(doc.getById<velo::TabControl>("tabs")->tabCount(), 1);
    CHECK(doc.getById<velo::TabControl>("tabs")->tab(0)->contextMenu() == doc.getById<ContextMenu>("oneMenu"));
    CHECK(doc.getById<Widget>("page") != nullptr);
}

TEST_CASE(context_menu_opens_on_right_release_at_the_pointer) {
    Fixture t;
    const SDL_Point at = t.center("btn");
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, SDL_BUTTON_RIGHT);
    t.run();
    CHECK(t.open() == nullptr); // Not on the press
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, SDL_BUTTON_RIGHT);
    t.run();
    CHECK(t.open() == t.menu("btnMenu"));
    CHECK(t.menu("btnMenu")->target() == t.widget("btn"));
    const SDL_Rect* rect = t.open()->openRect();
    CHECK(rect != nullptr);
    if (rect) {
        CHECK_EQ(rect->x, at.x);
        CHECK_EQ(rect->y, at.y);
    }
    CHECK_EQ(t.open()->highlightedItem(), -1); // By the mouse: no highlight and no access keys
    CHECK(!t.open()->accessKeysVisible());
    CHECK_EQ(t.clicks, 0);
}

TEST_CASE(context_menu_of_the_innermost_widget_with_one_opens) {
    Fixture t;
    t.rightClickOn(t.center("lbl")); // The label has none: the panel's
    CHECK(t.open() == t.menu("panelMenu"));
    CHECK(t.menu("panelMenu")->target() == t.widget("lbl"));
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK(t.open() == nullptr);

    const SDL_Rect& panel = t.widget("panel")->bounds;
    t.rightClickOn({panel.x + panel.w - 5, panel.y + 5}); // The panel itself
    CHECK(t.open() == t.menu("panelMenu"));
    CHECK(t.menu("panelMenu")->target() == t.widget("panel"));
    tap(t.window, SDLK_ESCAPE);
    t.run();

    t.rightClickOn(t.center("off")); // Disabled: no menu, not even the panel's
    CHECK(t.open() == nullptr);

    t.rightClickOn({200, 40}); // The menu bar
    CHECK(t.open() == nullptr);
}

TEST_CASE(context_menu_item_click_runs_after_closing) {
    Fixture t;
    t.rightClickOn(t.center("btn"));
    t.clickItem("paste");
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.pastes, 1);
    CHECK_EQ(t.clicks, 0);

    // The right button picks too, and disabled items and separators keep the menu open
    t.rightClickOn(t.center("btn"));
    const SDL_Point cut = t.center(t.item("cut")->bounds);
    mouseMove(t.window, cut.x, cut.y);
    rightClick(t.window, cut.x, cut.y);
    t.run();
    CHECK(t.open() != nullptr);
    CHECK_EQ(t.open()->highlightedItem(), -1); // Disabled items don't highlight
    const SDL_Point copy = t.center(t.item("copy")->bounds);
    mouseMove(t.window, copy.x, copy.y);
    t.run();
    CHECK_EQ(t.open()->highlightedItem(), 0);
    rightClick(t.window, copy.x, copy.y);
    t.run();
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.copies, 1);
}

TEST_CASE(context_menu_left_press_outside_only_closes) {
    Fixture t;
    t.rightClickOn(t.center("lbl"));
    CHECK(t.open() != nullptr);
    clickCenter(t.window, "btn"); // Closes the menu; the button doesn't see the press
    t.run();
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.clicks, 0);
}

TEST_CASE(context_menu_right_click_elsewhere_opens_the_menu_there) {
    Fixture t;
    t.rightClickOn(t.center("lbl"));
    CHECK(t.open() == t.menu("panelMenu"));
    const SDL_Point at = t.center("btn");
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, SDL_BUTTON_RIGHT);
    t.run();
    CHECK(t.open() == nullptr); // The press closes it
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, SDL_BUTTON_RIGHT);
    t.run();
    CHECK(t.open() == t.menu("btnMenu")); // The release opens the one there
    CHECK(t.menu("btnMenu")->target() == t.widget("btn"));
    if (const SDL_Rect* rect = t.open() ? t.open()->openRect() : nullptr) {
        CHECK_EQ(rect->x, at.x);
        CHECK_EQ(rect->y, at.y);
    }
    CHECK_EQ(t.refreshes, 0);
    CHECK_EQ(t.clicks, 0);

    // The same menu opens again at the new spot
    const SDL_Rect& panel = t.widget("panel")->bounds;
    t.rightClickOn({panel.x + panel.w - 5, panel.y + 5});
    t.rightClickOn(t.center("lbl"));
    CHECK(t.open() == t.menu("panelMenu"));
    CHECK(t.menu("panelMenu")->target() == t.widget("lbl"));

    // A right-click focuses as usual
    auto* box = t.window.getById<velo::TextBox>("box");
    t.rightClickOn(t.center("box"));
    CHECK(t.window.focusedWidget() == box);
    CHECK(t.open() != nullptr && t.open()->parent() == box);

    // Where there is none, it only closes
    t.rightClickOn(t.center("off"));
    CHECK(t.open() == nullptr);
    t.rightClickOn(t.center("lbl"));
    t.rightClickOn({200, 40}); // The menu bar
    CHECK(t.open() == nullptr);
    CHECK(!t.window.document().menu->capturesInput());
}

TEST_CASE(context_menu_shortcuts_work_for_the_focus) {
    Fixture t;
    t.item("refresh")->setShortcut("F5");
    tap(t.window, SDLK_C, SDL_KMOD_LCTRL); // Nothing focused: only the content's menu counts
    tap(t.window, SDLK_F5);
    t.run();
    CHECK_EQ(t.copies, 0);
    CHECK_EQ(t.refreshes, 1);
    CHECK(t.menu("panelMenu")->target() == t.widget("panel"));
    CHECK(t.open() == nullptr); // Without opening it
    CHECK_EQ(t.keys, 1); // Ctrl+C went on to onKeyDown

    t.window.setFocus(t.widget("btn"));
    tap(t.window, SDLK_C, SDL_KMOD_LCTRL); // The button's own menu
    tap(t.window, SDLK_F5);                 // The panel's, around it
    tap(t.window, SDLK_S, SDL_KMOD_LCTRL); // Menu bar shortcuts still work
    t.run();
    CHECK_EQ(t.copies, 1);
    CHECK_EQ(t.refreshes, 2);
    CHECK(t.menu("btnMenu")->target() == t.widget("btn"));
    CHECK(t.menu("panelMenu")->target() == t.widget("btn"));
    CHECK_EQ(t.saves, 1);
    CHECK_EQ(t.keys, 1);

    // Ahead of the menu bar, after the focused widget
    t.item("paste")->setShortcut("Ctrl+S");
    t.item("print")->setShortcut("Enter");
    tap(t.window, SDLK_S, SDL_KMOD_LCTRL);
    tap(t.window, SDLK_RETURN); // The button's
    t.run();
    CHECK_EQ(t.pastes, 1);
    CHECK_EQ(t.saves, 1);
    CHECK_EQ(t.prints, 0);
    CHECK_EQ(t.clicks, 1);

    // onOpening runs first: an item it enables works, one it disables doesn't
    t.item("cut")->setShortcut("Ctrl+X");
    int cuts = 0, openings = 0;
    t.item("cut")->onClick = [&]() { ++cuts; };
    t.menu("btnMenu")->onOpening = [&](Widget&) {
        ++openings;
        t.item("cut")->setEnabled(true);
        t.item("paste")->setEnabled(false);
    };
    tap(t.window, SDLK_X, SDL_KMOD_LCTRL);
    tap(t.window, SDLK_S, SDL_KMOD_LCTRL); // Paste is disabled now: the menu bar's
    tap(t.window, SDLK_Q, SDL_KMOD_LCTRL); // No item has it: onOpening doesn't run
    t.run();
    CHECK_EQ(cuts, 1);
    CHECK_EQ(t.pastes, 1);
    CHECK_EQ(t.saves, 2);
    CHECK_EQ(openings, 2);
    CHECK_EQ(t.keys, 2);

    // Not while a menu is open
    tap(t.window, SDLK_APPLICATION);
    tap(t.window, SDLK_C, SDL_KMOD_LCTRL);
    t.run();
    CHECK(t.open() != nullptr);
    CHECK_EQ(t.copies, 1);
    tap(t.window, SDLK_ESCAPE);
    t.run();

    // A disabled panel takes its menus and those inside it out
    t.widget("panel")->setEnabled(false);
    t.run();
    tap(t.window, SDLK_C, SDL_KMOD_LCTRL);
    tap(t.window, SDLK_F5);
    t.run();
    CHECK_EQ(t.copies, 1);
    CHECK_EQ(t.refreshes, 2);
}

TEST_CASE(context_menu_invocation_tells_pointer_keyboard_and_shortcut) {
    using velo::MenuInvocation;
    Fixture t;
    ContextMenu* menu = t.menu("btnMenu");
    Widget* btn       = t.widget("btn");
    CHECK(menu->invocation() == MenuInvocation::Pointer); // Until first invoked
    CHECK(menu->target() == nullptr);

    // What onOpening and the item's onClick saw, in turn
    std::vector<MenuInvocation> openings, commands;
    menu->onOpening          = [&](Widget&) { openings.push_back(menu->invocation()); };
    t.item("copy")->onClick  = [&]() { commands.push_back(menu->invocation()); };
    auto sawBoth = [&](size_t count, MenuInvocation how) {
        return openings.size() == count && commands.size() == count && openings.back() == how &&
               commands.back() == how && menu->invocation() == how;
    };

    // A shortcut first, so that the pointer's isn't just the initial value
    CHECK(t.window.setFocus(btn));
    tap(t.window, SDLK_C, SDL_KMOD_LCTRL);
    t.run();
    CHECK(t.open() == nullptr);
    CHECK(sawBoth(1, MenuInvocation::Shortcut));

    t.rightClickOn(t.center("btn"));
    CHECK(t.open() == menu);
    CHECK(menu->invocation() == MenuInvocation::Pointer);
    t.clickItem("copy");
    CHECK(sawBoth(2, MenuInvocation::Pointer)); // Kept once the menu has closed

    tap(t.window, SDLK_F10, SDL_KMOD_LSHIFT);
    tap(t.window, SDLK_RETURN); // Copy, the first item
    t.run();
    CHECK(sawBoth(3, MenuInvocation::Keyboard));

    tap(t.window, SDLK_C, SDL_KMOD_LCTRL);
    t.run();
    CHECK(sawBoth(4, MenuInvocation::Shortcut));

    tap(t.window, SDLK_APPLICATION);
    tap(t.window, SDLK_C); // Access key
    t.run();
    CHECK(sawBoth(5, MenuInvocation::Keyboard));

    // From code: after a mouse press as by the pointer, after a key as by the keyboard
    clickCenter(t.window, "lbl");
    t.run();
    CHECK(t.window.showContextMenu(*btn));
    CHECK(menu->invocation() == MenuInvocation::Pointer);
    t.clickItem("copy");
    CHECK(sawBoth(6, MenuInvocation::Pointer));

    tap(t.window, SDLK_Q, SDL_KMOD_LCTRL); // No item has it: not an invocation
    t.run();
    CHECK(sawBoth(6, MenuInvocation::Pointer));
    CHECK(t.window.showContextMenu(*btn));
    CHECK(menu->invocation() == MenuInvocation::Keyboard);
    tap(t.window, SDLK_RETURN);
    t.run();
    CHECK(sawBoth(7, MenuInvocation::Keyboard));

    // A shortcut that matches only disabled items: onOpening sees it as a
    // shortcut, for the new target, and then both are as they were
    t.item("cut")->setShortcut("Ctrl+X");
    Widget* lbl = t.widget("lbl");
    Widget* seenTarget = nullptr;
    menu->onOpening = [&](Widget& target) {
        openings.push_back(menu->invocation());
        seenTarget = menu->target();
        CHECK(&target == lbl);
    };
    SDL_KeyboardEvent ctrlX{};
    ctrlX.type = SDL_EVENT_KEY_DOWN;
    ctrlX.key  = 'x';
    ctrlX.mod  = SDL_KMOD_LCTRL;
    ctrlX.down = true;
    CHECK(!menu->activateShortcut(*lbl, ctrlX));
    CHECK_EQ(openings.size(), size_t{8});
    CHECK(openings.back() == MenuInvocation::Shortcut);
    CHECK(seenTarget == lbl);
    CHECK(menu->invocation() == MenuInvocation::Keyboard);
    CHECK(menu->target() == btn);
    CHECK_EQ(commands.size(), size_t{7});

    // Each menu has its own: the panel's hasn't been invoked
    CHECK(t.menu("panelMenu")->invocation() == MenuInvocation::Pointer);
}

TEST_CASE(context_menu_keyboard_opens_below_the_focus) {
    Fixture t;
    tap(t.window, SDLK_F10, SDL_KMOD_LSHIFT); // Nothing focused: the content's menu
    t.run();
    CHECK(t.open() == t.menu("panelMenu"));
    CHECK(t.menu("panelMenu")->target() == t.widget("panel"));
    tap(t.window, SDLK_ESCAPE);
    t.run();

    Widget* btn = t.widget("btn");
    CHECK(t.window.setFocus(btn));
    tap(t.window, SDLK_APPLICATION);
    t.run();
    CHECK(t.open() == t.menu("btnMenu"));
    if (const SDL_Rect* rect = t.open() ? t.open()->openRect() : nullptr) {
        CHECK_EQ(rect->x, btn->bounds.x);
        CHECK_EQ(rect->y, btn->bounds.y + btn->bounds.h);
    }
    CHECK_EQ(t.open()->highlightedItem(), 0); // First item, with access keys shown
    CHECK(t.open()->accessKeysVisible());

    tap(t.window, SDLK_DOWN); // Skips the disabled item and the separator
    t.run();
    CHECK_EQ(t.open()->highlightedItem(), 3);
    tap(t.window, SDLK_END);
    t.run();
    CHECK_EQ(t.open()->highlightedItem(), 4);
    tap(t.window, SDLK_RETURN);
    t.run();
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.prints, 1);
    CHECK_EQ(t.clicks, 0); // Enter went to the menu, not the focused button

    tap(t.window, SDLK_F10, SDL_KMOD_LSHIFT);
    tap(t.window, SDLK_C); // Access key
    t.run();
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.copies, 1);
}

TEST_CASE(context_menu_opens_from_code_below_an_anchor) {
    Fixture t;
    auto* btn      = t.window.getById<velo::Button>("btn");
    Widget* target = nullptr;
    t.menu("btnMenu")->onOpening = [&](Widget& w) { target = &w; };
    btn->onClick = [&]() {
        ++t.clicks;
        CHECK(t.window.showContextMenu(*btn, btn->bounds));
    };
    clickCenter(t.window, "btn");
    t.run();
    CHECK_EQ(t.clicks, 1);
    CHECK(t.open() == t.menu("btnMenu"));
    CHECK(target == btn);
    if (const SDL_Rect* rect = t.open() ? t.open()->openRect() : nullptr) {
        CHECK_EQ(rect->x, btn->bounds.x);
        CHECK_EQ(rect->y, btn->bounds.y + btn->bounds.h);
    }
    CHECK_EQ(t.open()->highlightedItem(), -1); // Opened by the mouse
    CHECK(!t.open()->accessKeysVisible());
    CHECK(!btn->isPressed());
    CHECK(!btn->isHovered());

    // A second click on the button only closes the menu
    clickCenter(t.window, "btn");
    t.run();
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.clicks, 1);

    clickCenter(t.window, "btn");
    t.run();
    CHECK(t.open() != nullptr);
    t.clickItem("paste");
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.pastes, 1);
    CHECK_EQ(t.clicks, 2);
}

TEST_CASE(context_menu_from_code_after_a_key_opens_as_from_the_keyboard) {
    Fixture t;
    auto* btn    = t.window.getById<velo::Button>("btn");
    btn->onClick = [&]() { t.window.showContextMenu(*btn, btn->bounds); };
    CHECK(t.window.setFocus(btn));
    press(t.window, SDLK_RETURN);
    t.run();
    CHECK(t.open() == t.menu("btnMenu"));
    CHECK_EQ(t.open()->highlightedItem(), 0);
    CHECK(t.open()->accessKeysVisible());

    // Enter held down doesn't choose the highlighted item
    SDL_Event repeat{};
    repeat.type         = SDL_EVENT_KEY_DOWN;
    repeat.key.windowID = SDL_GetWindowID(t.window.sdlWindow());
    repeat.key.key      = SDLK_RETURN;
    repeat.key.down     = true;
    repeat.key.repeat   = true;
    SDL_PushEvent(&repeat);
    key(t.window, SDLK_RETURN, false);
    t.run();
    CHECK(t.open() != nullptr);
    CHECK_EQ(t.copies, 0);
    tap(t.window, SDLK_RETURN);
    t.run();
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.copies, 1);

    // Space opens it on release
    press(t.window, SDLK_SPACE);
    t.run();
    CHECK(t.open() == nullptr);
    key(t.window, SDLK_SPACE, false);
    t.run();
    CHECK(t.open() == t.menu("btnMenu"));
    CHECK_EQ(t.open()->highlightedItem(), 0);
    tap(t.window, SDLK_ESCAPE);
    t.run();

    // After a mouse press, as by the mouse; without an anchor, below the widget
    clickCenter(t.window, "lbl");
    t.run();
    CHECK(t.window.showContextMenu(*btn));
    CHECK(t.open() == t.menu("btnMenu"));
    CHECK_EQ(t.open()->highlightedItem(), -1);
    if (const SDL_Rect* rect = t.open() ? t.open()->openRect() : nullptr) {
        CHECK_EQ(rect->x, btn->bounds.x);
        CHECK_EQ(rect->y, btn->bounds.y + btn->bounds.h);
    }
}

TEST_CASE(context_menu_from_code_closes_other_menus_or_opens_nothing) {
    Fixture t;
    Widget* lbl = t.widget("lbl");
    CHECK(t.window.showContextMenu(*lbl)); // The menu around it, for it
    CHECK(t.open() == t.menu("panelMenu"));
    CHECK(t.menu("panelMenu")->target() == lbl);

    // The open one closes first
    CHECK(t.window.showContextMenu(*t.widget("btn"), {5, 6, 0, 0}));
    CHECK(t.open() == t.menu("btnMenu"));
    CHECK(!t.menu("panelMenu")->isOpen());
    if (const SDL_Rect* rect = t.open() ? t.open()->openRect() : nullptr) {
        CHECK_EQ(rect->x, 5);
        CHECK_EQ(rect->y, 6);
    }
    tap(t.window, SDLK_ESCAPE);
    t.run();

    // So does the menu bar
    tap(t.window, SDLK_F10);
    t.run();
    CHECK(t.window.document().menu->capturesInput());
    CHECK(t.window.showContextMenu(*lbl));
    CHECK(!t.window.document().menu->capturesInput());
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK(t.open() == nullptr);

    // Nothing opens for a disabled, hidden or loose widget...
    CHECK(!t.window.showContextMenu(*t.widget("off")));
    lbl->setVisible(false);
    CHECK(!t.window.showContextMenu(*lbl));
    lbl->setVisible(true);
    velo::Label loose("Loose");
    loose.setContextMenu(std::make_unique<ContextMenu>());
    loose.contextMenu()->addItem(std::make_unique<MenuItem>("_Item"));
    CHECK(!t.window.showContextMenu(loose));

    // ...nor in an inactive window, or one with a dialog open
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK(!t.window.showContextMenu(*lbl));
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.run();
    CHECK(t.window.showContextMenu(*lbl));
    tap(t.window, SDLK_ESCAPE);
    t.run();
    t.window.openDialog(R"(<Window title="Dialog" width="100" height="60"><StackPanel /></Window>)");
    t.run();
    CHECK(!t.window.showContextMenu(*lbl));
    CHECK(t.open() == nullptr);
}

TEST_CASE(context_menu_takes_all_keys_while_open) {
    Fixture t;
    t.window.setFocus(t.widget("box"));
    t.rightClickOn(t.center("lbl"));
    CHECK(t.open() != nullptr);
    tap(t.window, SDLK_S, SDL_KMOD_LCTRL); // No menu shortcuts
    tap(t.window, SDLK_X);                 // No access key: swallowed, and its text isn't typed
    typeText(t.window, "x");
    tap(t.window, SDLK_TAB);
    t.run();
    CHECK(t.open() != nullptr);
    CHECK_EQ(t.saves, 0);
    CHECK_EQ(t.keys, 0);
    CHECK(t.window.focusedWidget() == t.widget("box"));
    CHECK_EQ(t.window.getById<velo::TextBox>("box")->getText(), std::string("hello world"));

    press(t.window, SDLK_LALT, SDL_KMOD_LALT); // Alt closes it, without focusing the menu bar
    key(t.window, SDLK_LALT, false);
    t.run();
    CHECK(t.open() == nullptr);
    CHECK(!t.window.document().menu->capturesInput());
}

TEST_CASE(context_menu_on_opening_prepares_items_for_the_target) {
    Fixture t;
    Widget* target = nullptr;
    ContextMenu* menu = t.menu("panelMenu");
    menu->onOpening = [&](Widget& w) {
        target = &w;
        t.item("refresh")->setEnabled(&w != t.widget("lbl"));
    };
    t.rightClickOn(t.center("lbl"));
    CHECK(target == t.widget("lbl"));
    CHECK(!t.item("refresh")->isEnabled());
    tap(t.window, SDLK_R);
    tap(t.window, SDLK_RETURN);
    t.run();
    CHECK_EQ(t.refreshes, 0);
    tap(t.window, SDLK_ESCAPE);
    t.run();

    // A menu that is still empty after onOpening doesn't open
    auto empty    = std::make_unique<ContextMenu>();
    bool asked    = false;
    empty->onOpening = [&](Widget&) { asked = true; };
    t.widget("lbl")->setContextMenu(std::move(empty));
    t.rightClickOn(t.center("lbl"));
    CHECK(asked);
    CHECK(t.open() == nullptr);

    // Items added there count
    t.widget("lbl")->contextMenu()->onOpening = [&](Widget&) {
        ContextMenu* own = t.widget("lbl")->contextMenu();
        if (own->items().empty()) own->addItem(std::make_unique<MenuItem>("_Hello"));
    };
    t.rightClickOn(t.center("lbl"));
    CHECK(t.open() == t.widget("lbl")->contextMenu());
}

TEST_CASE(context_menu_closes_with_its_widget_and_the_window) {
    Fixture t;
    t.rightClickOn(t.center("btn"));
    CHECK(t.open() != nullptr);
    t.widget("btn")->setEnabled(false);
    t.run();
    CHECK(t.open() == nullptr);
    t.widget("btn")->setEnabled(true);

    // Disabling the highlighted item only clears the highlight
    t.window.setFocus(t.widget("btn"));
    tap(t.window, SDLK_APPLICATION);
    t.run();
    CHECK_EQ(t.open()->highlightedItem(), 0);
    t.item("copy")->setEnabled(false);
    t.run();
    CHECK(t.open() != nullptr);
    CHECK_EQ(t.open()->highlightedItem(), -1);
    tap(t.window, SDLK_ESCAPE);
    t.run();

    t.rightClickOn(t.center("lbl"));
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK(t.open() == nullptr);
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);

    t.rightClickOn(t.center("lbl"));
    CHECK(t.open() != nullptr);
    t.window.openDialog(R"(<Window title="Dialog" width="100" height="60"><StackPanel /></Window>)");
    t.run();
    CHECK(t.open() == nullptr);
}

TEST_CASE(context_menu_commands_disabled_before_they_run_dont_run) {
    Fixture t;
    t.rightClickOn(t.center("btn"));
    tap(t.window, SDLK_RETURN); // Copy, queued
    t.item("copy")->setEnabled(false);
    t.run();
    CHECK_EQ(t.copies, 0);
}

TEST_CASE(context_menu_renders_open_in_every_theme) {
    Fixture t;
    t.rightClickOn(t.center("btn"));
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        t.f.app.setTheme(theme);
        t.run(); // Draws the menu without crashing
    }
    CHECK(t.open() != nullptr);
}

TEST_CASE(context_menu_placement_flips_at_the_area_edges) {
    ContextMenu menu;
    menu.addItem(std::make_unique<MenuItem>("One"));
    menu.addItem(std::make_unique<MenuItem>("Two"));
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    Widget target;
    const SDL_Rect area = {0, 0, 400, 300};

    // 160 x 66: two 28 px items, 4 px padding above and below, a 1 px border
    CHECK(menu.open(target, {10, 20, 0, 0}, area, ctx, false));
    CHECK_EQ(menu.openRect()->w, 160);
    CHECK_EQ(menu.openRect()->h, 66);
    CHECK_EQ(menu.openRect()->x, 10);
    CHECK_EQ(menu.openRect()->y, 20);
    CHECK_EQ(menu.items()[1]->bounds.y, 20 + 1 + 4 + 28);

    menu.open(target, {390, 290, 0, 0}, area, ctx, false); // Left of and above the pointer
    CHECK_EQ(menu.openRect()->x, 390 - 160);
    CHECK_EQ(menu.openRect()->y, 290 - 66);

    menu.open(target, {300, 250, 80, 30}, area, ctx, true); // A widget: ends at its right edge, above it
    CHECK_EQ(menu.openRect()->x, 380 - 160);
    CHECK_EQ(menu.openRect()->y, 250 - 66);

    menu.open(target, {100, 10, 0, 0}, {0, 0, 400, 50}, ctx, false); // Fits neither way: as low as it fits
    CHECK_EQ(menu.openRect()->y, 0);

    target.setEnabled(false); // Its owner's state doesn't matter, the menu's own does
    CHECK(menu.open(target, {10, 20, 0, 0}, area, ctx, false));
    menu.setEnabled(false);
    CHECK(!menu.open(target, {10, 20, 0, 0}, area, ctx, false));
    CHECK(!menu.isOpen());
}

TEST_CASE(context_menu_text_box_standard_menu) {
    Fixture t;
    auto* box = t.window.getById<velo::TextBox>("box");
    int changes = 0;
    box->onTextChanged = [&]() { ++changes; };
    CHECK(box->contextMenu() == nullptr); // Its standard menu isn't one set on it

    // A right-click focuses the box and places the caret, outside the selection
    const SDL_Point at = {box->bounds.x + 4, box->bounds.y + box->bounds.h / 2};
    t.rightClickOn(at);
    CHECK(t.window.focusedWidget() == box);
    CHECK_EQ(box->caret(), size_t{0});
    ContextMenu* menu = t.open();
    CHECK(menu != nullptr);
    if (!menu) return;
    CHECK(menu->parent() == box);
    CHECK_EQ(menu->items().size(), size_t{8});
    auto enabled = [&](size_t i) { return menu->items()[i]->isEnabled(); };
    CHECK(!enabled(0)); // Undo: nothing to undo
    CHECK(!enabled(2)); // Cut, Copy and Delete need a selection
    CHECK(!enabled(3));
    CHECK(!enabled(5));
    CHECK(enabled(7)); // Select All
    tap(t.window, SDLK_A); // Select All by its access key
    t.run();
    CHECK(t.open() == nullptr);
    CHECK_EQ(box->selectedText(), std::string("hello world"));

    // Inside the selection, a right-click keeps it
    t.rightClickOn(at);
    CHECK_EQ(box->selectedText(), std::string("hello world"));
    CHECK(enabled(2));
    CHECK(!enabled(7)); // Everything is selected already
    tap(t.window, SDLK_T); // Cut
    t.run();
    CHECK_EQ(box->getText(), std::string());
    CHECK_EQ(changes, 1);

    t.rightClickOn(at);
    CHECK(enabled(0)); // Undo
    CHECK(enabled(4) == SDL_HasClipboardText());
    tap(t.window, SDLK_U);
    t.run();
    CHECK_EQ(box->getText(), std::string("hello world"));
    CHECK_EQ(changes, 2);

    // An empty menu turns the standard one off
    box->setContextMenu(std::make_unique<ContextMenu>());
    t.rightClickOn(at);
    CHECK(t.open() == nullptr);
}

TEST_CASE(context_menu_opens_on_a_tab_that_is_not_selected) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Tabs" width="400" height="300">
            <TabControl id="tabs">
                <TabItem header="One">
                    <Label id="page" text="Page"><ContextMenu id="pageMenu"><MenuItem header="_Page" /></ContextMenu></Label>
                </TabItem>
                <TabItem header="Two">
                    <ContextMenu id="twoMenu"><MenuItem id="rename" header="_Rename" /></ContextMenu>
                </TabItem>
            </TabControl>
        </Window>)");
    auto* tabs    = window.getById<velo::TabControl>("tabs");
    auto* twoMenu = window.getById<ContextMenu>("twoMenu");
    int renames   = 0;
    window.getById<MenuItem>("rename")->onClick = [&]() { ++renames; };
    auto openAt = [&](const SDL_Rect& r) {
        rightClick(window, r.x + r.w / 2, r.y + r.h / 2);
        f.app.processEvents();
        return window.openContextMenu();
    };

    // The menu is the tab's, which shows although its page doesn't
    CHECK(openAt(tabs->tabRect(1)) == twoMenu);
    CHECK(twoMenu->target() == tabs->tab(1));
    CHECK_EQ(tabs->selectedIndex(), 0);
    tap(window, SDLK_R); // It stays open for input, and runs its commands
    f.app.processEvents();
    CHECK_EQ(renames, 1);
    CHECK(!window.openContextMenu());

    // Hiding the tab itself closes it
    CHECK(openAt(tabs->tabRect(1)) == twoMenu);
    tabs->tab(1)->setVisible(false);
    f.app.processEvents();
    CHECK(!window.openContextMenu());
    tabs->tab(1)->setVisible(true);
    f.app.processEvents();

    // And a menu on a page still closes when the page is switched away from
    CHECK(openAt(window.getById<Widget>("page")->bounds) == window.getById<ContextMenu>("pageMenu"));
    tabs->setSelectedIndex(1);
    f.app.processEvents();
    CHECK(!window.openContextMenu());
}

TEST_CASE(context_menu_tabs_have_their_own_menus) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Tabs" width="400" height="300">
            <TabControl id="tabs">
                <ContextMenu id="tabsMenu"><MenuItem header="_Close" /></ContextMenu>
                <TabItem id="one" header="One">
                    <ContextMenu id="oneMenu"><MenuItem header="_Rename" /></ContextMenu>
                    <StackPanel>
                        <Label id="page" text="Page" />
                        <Label id="own" text="Own menu">
                            <ContextMenu id="ownMenu"><MenuItem header="_Own" /></ContextMenu>
                        </Label>
                        <Button id="pageBtn" text="Go" halign="left" />
                    </StackPanel>
                </TabItem>
                <TabItem id="two" header="Two" />
            </TabControl>
        </Window>)");
    auto* tabs = window.getById<velo::TabControl>("tabs");
    auto open  = [&](SDL_Point at) {
        rightClick(window, at.x, at.y);
        f.app.processEvents();
        return window.openContextMenu();
    };
    auto escape = [&]() {
        tap(window, SDLK_ESCAPE);
        f.app.processEvents();
    };
    auto middle = [](const SDL_Rect& r) { return SDL_Point{r.x + r.w / 2, r.y + r.h / 2}; };

    CHECK(open(middle(tabs->tabRect(0))) == window.getById<ContextMenu>("oneMenu"));
    escape();
    CHECK(open(middle(tabs->tabRect(1))) == window.getById<ContextMenu>("tabsMenu")); // Its tab has none
    CHECK(window.getById<ContextMenu>("tabsMenu")->target() == tabs->tab(1));
    CHECK_EQ(tabs->selectedIndex(), 0); // A right-click doesn't select the tab
    escape();
    CHECK(open(middle(window.getById<Widget>("page")->bounds)) == window.getById<ContextMenu>("tabsMenu"));
    escape();
    const SDL_Rect& page = tabs->pageRect();
    CHECK(open({page.x + page.w - 5, page.y + page.h - 5}) == window.getById<ContextMenu>("tabsMenu"));
    escape();

    // From the keyboard, the selected tab's, below it
    window.setFocus(tabs);
    tap(window, SDLK_F10, SDL_KMOD_LSHIFT);
    f.app.processEvents();
    CHECK(window.openContextMenu() == window.getById<ContextMenu>("oneMenu"));
    if (window.openContextMenu()) CHECK_EQ(window.openContextMenu()->openRect()->y, tabs->tabRect(0).y + tabs->tabRect(0).h);
    escape();

    // So do the shortcuts: the selected tab's own, or the tab control's
    int renames = 0, closes = 0;
    MenuItem* rename = window.getById<ContextMenu>("oneMenu")->items()[0].get();
    MenuItem* close  = window.getById<ContextMenu>("tabsMenu")->items()[0].get();
    rename->setShortcut("Ctrl+R");
    close->setShortcut("Ctrl+W");
    rename->onClick = [&]() { ++renames; };
    close->onClick  = [&]() { ++closes; };
    tap(window, SDLK_R, SDL_KMOD_LCTRL);
    tap(window, SDLK_W, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(renames, 1);
    CHECK_EQ(closes, 1);
    CHECK(window.getById<ContextMenu>("oneMenu")->target() == tabs->tab(0));
    tabs->setSelectedIndex(1);
    tap(window, SDLK_R, SDL_KMOD_LCTRL); // Tab Two has none
    tap(window, SDLK_W, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(renames, 1);
    CHECK_EQ(closes, 2);
    CHECK(window.getById<ContextMenu>("tabsMenu")->target() == tabs->tab(1));
    tabs->setSelectedIndex(0);
    f.app.processEvents();

    // A tab's menu doesn't cover its page, the tab control's does
    CHECK(window.setFocus(window.getById<Widget>("pageBtn")));
    tap(window, SDLK_R, SDL_KMOD_LCTRL);
    tap(window, SDLK_W, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(renames, 1);
    CHECK_EQ(closes, 3);

    // A menu of a widget on a page closes when its page is hidden
    CHECK(open(middle(window.getById<Widget>("own")->bounds)) == window.getById<ContextMenu>("ownMenu"));
    tabs->setSelectedIndex(1);
    f.app.processEvents();
    CHECK(window.openContextMenu() == nullptr);
}

TEST_CASE(submenus_in_a_window) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Submenus" width="400" height="320">
            <Menu id="bar">
                <MenuItem id="view" header="_View">
                    <MenuItem id="theme" header="_Theme">
                        <MenuItem id="light" header="_Light" />
                        <MenuItem id="dark" header="_Dark" />
                    </MenuItem>
                </MenuItem>
            </Menu>
            <StackPanel id="panel" />
        </Window>)");
    auto* bar   = window.getById<velo::MenuBar>("bar");
    int darks   = 0;
    window.getById<MenuItem>("dark")->onClick = [&]() { ++darks; };

    // Keys reach the submenu through the window
    press(window, SDLK_LALT, SDL_KMOD_LALT);
    tap(window, 'v', SDL_KMOD_LALT);
    key(window, SDLK_LALT, false);
    tap(window, SDLK_RIGHT);
    f.app.processEvents();
    CHECK_EQ(bar->openLevels(), 2);
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic()}) {
        f.app.setTheme(theme);
        f.app.processEvents(); // Draws both levels without crashing
    }
    tap(window, SDLK_DOWN);
    tap(window, SDLK_RETURN);
    f.app.processEvents();
    CHECK(!bar->isOpen());
    CHECK_EQ(darks, 1);

    // The window runs the hover delay: the submenu opens without further input
    clickCenter(window, "panel"); // Somewhere else first
    clickCenter(window, "view");
    f.app.processEvents();
    CHECK(bar->isOpen());
    const SDL_Rect& item = window.getById<MenuItem>("theme")->bounds;
    mouseMove(window, item.x + 10, item.y + item.h / 2);
    f.app.processEvents();
    CHECK_EQ(bar->openLevels(), 1);
    const Uint64 start = SDL_GetTicks();
    while (bar->openLevels() < 2 && SDL_GetTicks() - start < 2000) {
        SDL_Delay(10);
        f.app.processEvents();
    }
    CHECK_EQ(bar->openLevels(), 2);
    CHECK(SDL_GetTicks() - start >= velo::MenuLevels::kHoverDelay - 20);
}

// --- Changing items: insertItem(), removeItem(), clearItems() ---

TEST_CASE(context_menu_items_change_while_open) {
    Fixture t;
    ContextMenu* menu = t.menu("btnMenu");
    t.rightClickOn(t.center("btn"));
    CHECK(t.open() == menu);
    const SDL_Point paste = t.center(t.item("paste")->bounds);
    mouseMove(t.window, paste.x, paste.y);
    t.run();
    CHECK_EQ(menu->highlightedItem(), 3);

    // The highlight follows its item, and the window measures the menu again
    const int height = menu->openRect()->h;
    menu->insertItem(0, std::make_unique<MenuItem>("_Undo"));
    CHECK_EQ(menu->highlightedItem(), 4);
    t.run();
    CHECK(t.open() == menu);
    CHECK_EQ(menu->openRect()->h, height + 28);

    // Removing the highlighted item clears the highlight; the window lets go of it
    std::unique_ptr<MenuItem> removed = menu->removeItem(4);
    CHECK(removed->getText() == "Paste");
    CHECK(removed->parent() == nullptr);
    CHECK_EQ(menu->highlightedItem(), -1);
    CHECK(t.item("paste") == nullptr);
    t.run();
    CHECK_EQ(menu->openRect()->h, height);

    // A menu left without items closes
    menu->clearItems();
    CHECK(!menu->isOpen());
    t.run();
    CHECK(t.open() == nullptr);
    CHECK(t.item("copy") == nullptr);
    CHECK(menu->removeItem(0) == nullptr);
    t.rightClickOn(t.center("btn")); // A menu without items doesn't open
    CHECK(t.open() == nullptr);
}

TEST_CASE(context_menu_items_a_command_can_rebuild_its_menu) {
    Fixture t;
    ContextMenu* menu = t.menu("btnMenu");
    int rebuilt       = 0;
    std::function<void()> rebuild;
    rebuild = [&]() {
        ++rebuilt;
        menu->clearItems(); // The item whose command is running, too
        MenuItem* again = menu->addItem(std::make_unique<MenuItem>("_Again"));
        again->setShortcut("Ctrl+G");
        again->onClick = [&]() { rebuild(); };
    };
    t.item("print")->onClick = [&]() { rebuild(); };
    t.rightClickOn(t.center("btn"));
    t.clickItem("print");
    CHECK_EQ(rebuilt, 1);
    CHECK_EQ(menu->items().size(), size_t(1));

    // The removed items' shortcuts are gone, the new item's works
    SDL_KeyboardEvent ctrlC{};
    ctrlC.type = SDL_EVENT_KEY_DOWN;
    ctrlC.key  = 'c';
    ctrlC.mod  = SDL_KMOD_LCTRL;
    ctrlC.down = true;
    CHECK(!menu->activateShortcut(*t.widget("btn"), ctrlC));
    SDL_KeyboardEvent ctrlG = ctrlC;
    ctrlG.key               = 'g';
    CHECK(menu->activateShortcut(*t.widget("btn"), ctrlG));
    CHECK(menu->runPendingCommands());
    CHECK_EQ(rebuilt, 2);
    CHECK_EQ(t.copies, 0);
}
