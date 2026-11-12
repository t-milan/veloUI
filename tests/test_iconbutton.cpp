// Icon buttons: markup (icon files, errors), size and alignment, clicks and
// keys, checkable buttons and exclusive groups, then in windows (on SDL's
// offscreen video driver) a group's single tab stop, the arrow keys, drawing
// in every theme, and dropdown menus.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/IconButton.h>

#include <check.h>
#include <sdl_events.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <utility>

using velo::IconButton;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

velo::LayoutContext fakeMetrics() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * 8, 16}; };
    return ctx;
}

// An SVG icon in the temp directory for the markup to load, removed afterwards
struct IconFile {
    std::string path = (std::filesystem::temp_directory_path() / "velo_test_icon.svg").generic_string();

    IconFile() {
        std::ofstream(path) << R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">)"
                               R"(<path d="M2 2h12v12H2z" fill="currentColor" /></svg>)";
    }
    ~IconFile() { std::remove(path.c_str()); }
};

std::string toolbar(const IconFile& icon) {
    return R"(<Window title="Toolbar">
        <StackPanel orientation="horizontal" padding="0" spacing="0" height="40">
            <IconButton id="bold" icon=")" + icon.path + R"(" checkable="true" monochrome="true" />
            <IconButton id="single" icon=")" + icon.path + R"(" group="view" />
            <IconButton id="double" icon=")" + icon.path + R"(" group="view" checked="true" />
            <IconButton id="wide" icon=")" + icon.path + R"(" group="view" iconsize="24" />
            <IconButton id="plain" />
        </StackPanel>
    </Window>)";
}

velo::UIDocument layOut(const std::string& markup) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(markup);
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeMetrics());
    return doc;
}

void clickOn(Widget& widget) {
    SDL_Event e{};
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x      = static_cast<float>(widget.bounds.x + widget.bounds.w / 2);
    e.button.y      = static_cast<float>(widget.bounds.y + widget.bounds.h / 2);
    e.type          = SDL_EVENT_MOUSE_BUTTON_DOWN;
    widget.handleEvent(e);
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    widget.handleEvent(e);
}

bool keyTo(Widget& widget, SDL_Keycode code, bool down = true) {
    SDL_KeyboardEvent e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key  = code;
    e.down = down;
    return widget.handleKey(e);
}

std::string dropdownToolbar(const IconFile& icon) {
    return R"(<Window title="Dropdown" width="400" height="300">
        <StackPanel id="panel" orientation="horizontal" padding="10" spacing="4">
            <ContextMenu id="panelMenu">
                <MenuItem header="_Customize..." />
            </ContextMenu>
            <IconButton id="more" icon=")" + icon.path + R"(">
                <DropdownMenu id="moreMenu">
                    <MenuItem id="export" header="_Export" shortcut="Ctrl+E" />
                    <Separator />
                    <MenuItem id="print" header="_Print" />
                </DropdownMenu>
            </IconButton>
            <IconButton id="own" icon=")" + icon.path + R"(">
                <ContextMenu id="ownMenu"><MenuItem header="_Remove" /></ContextMenu>
                <DropdownMenu id="ownDropdown"><MenuItem header="_Open" /></DropdownMenu>
            </IconButton>
            <IconButton id="plain" icon=")" + icon.path + R"(" />
        </StackPanel>
    </Window>)";
}

// A window with dropdownToolbar(), counting clicks and commands
struct DropdownFixture {
    IconFile icon;
    AppFixture f;
    Window& window = f.app.createWindow(dropdownToolbar(icon));
    IconButton* more = window.getById<IconButton>("more");
    int clicks = 0, exports = 0, prints = 0;

    DropdownFixture() {
        more->onClick = [this]() { ++clicks; };
        window.getById<velo::MenuItem>("export")->onClick = [this]() { ++exports; };
        window.getById<velo::MenuItem>("print")->onClick  = [this]() { ++prints; };
    }

    void run() { f.app.processEvents(); }
    velo::ContextMenu* open() const { return window.openContextMenu(); }
    velo::ContextMenu* menu(const char* id) const { return window.getById<velo::ContextMenu>(id); }
    SDL_Point center(const SDL_Rect& r) const { return {r.x + r.w / 2, r.y + r.h / 2}; }
    SDL_Point itemCenter(const char* id) const { return center(window.getById<velo::MenuItem>(id)->bounds); }
    void button(Uint32 type, SDL_Point at, Uint8 which = SDL_BUTTON_LEFT) {
        mouseButton(window, type, at.x, at.y, which);
        run();
    }
    void keys(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        tap(window, code, mod);
        run();
    }
};

std::string markupError(const std::string& markup) {
    try {
        velo::UIFactory::loadFromMarkup(markup);
    } catch (const velo::MarkupError& e) {
        return e.what();
    }
    return "none";
}

} // namespace

TEST_CASE(icon_buttons_are_built_from_markup_and_share_their_icon) {
    IconFile icon;
    velo::UIDocument doc = layOut(toolbar(icon));
    auto* bold   = doc.getById<IconButton>("bold");
    auto* single = doc.getById<IconButton>("single");
    auto* wide   = doc.getById<IconButton>("wide");
    auto* plain  = doc.getById<IconButton>("plain");
    CHECK(bold && single && wide && plain);
    if (!bold || !single || !wide || !plain) return;
    CHECK(bold->icon() != nullptr);
    CHECK(bold->icon() == single->icon()); // Loaded once
    CHECK(bold->isMonochrome());
    CHECK(!single->isMonochrome());
    CHECK(bold->isCheckable());
    CHECK(!bold->isChecked());
    CHECK(single->isCheckable()); // Implied by the group
    CHECK_EQ(single->group, std::string("view"));
    CHECK(doc.getById<IconButton>("double")->isChecked());
    CHECK(plain->icon() == nullptr);
    CHECK(!plain->isCheckable());
    CHECK(bold->acceptsFocus());
}

TEST_CASE(icon_button_markup_reports_icons_that_dont_load) {
    const std::string error = markupError(R"(<Window><IconButton icon="no/such/icon.svg" /></Window>)");
    CHECK(error.find("invalid icon=\"no/such/icon.svg\" on <IconButton>") != std::string::npos);
    CHECK(error.find("line 1") != std::string::npos);
    CHECK(markupError(R"(<Window><IconButton iconsize="0" /></Window>)").find("iconsize") != std::string::npos);
    CHECK(markupError(R"(<Window><IconButton text="Bold" /></Window>)").find("unknown attribute 'text'") !=
          std::string::npos);
}

TEST_CASE(icon_button_is_its_icon_plus_padding_and_centered_vertically) {
    IconFile icon;
    velo::UIDocument doc = layOut(toolbar(icon));
    auto* bold = doc.getById<IconButton>("bold");
    auto* wide = doc.getById<IconButton>("wide");
    const int side = IconButton::kIconSize + IconButton::kPadding * 2;
    CHECK_EQ(bold->bounds.w, side);
    CHECK_EQ(bold->bounds.h, side);
    CHECK_EQ(bold->bounds.y, (40 - side) / 2); // Not stretched to the panel's height
    CHECK_EQ(wide->bounds.w, 24 + IconButton::kPadding * 2);

    // Scaled with the window
    IconButton scaled;
    velo::LayoutContext ctx = fakeMetrics();
    ctx.scale               = 1.5f;
    CHECK_EQ(scaled.measure(ctx).x, 36);
}

TEST_CASE(icon_button_click_space_and_enter_call_on_click) {
    IconButton button;
    int clicks     = 0;
    button.onClick = [&]() { ++clicks; };
    velo::layoutTree(button, {0, 0, 100, 100}, fakeMetrics());
    clickOn(button);
    CHECK_EQ(clicks, 1);
    CHECK(keyTo(button, SDLK_SPACE));
    CHECK_EQ(clicks, 1); // On release
    CHECK(keyTo(button, SDLK_SPACE, false));
    CHECK_EQ(clicks, 2);
    CHECK(keyTo(button, SDLK_RETURN));
    CHECK_EQ(clicks, 3);
    CHECK(!keyTo(button, SDLK_RIGHT)); // No group: the arrows go on
    CHECK(!button.isChecked());        // Not checkable
}

TEST_CASE(checkable_icon_button_toggles_before_on_click) {
    IconFile icon;
    velo::UIDocument doc = layOut(toolbar(icon));
    auto* bold    = doc.getById<IconButton>("bold");
    bool seen     = false;
    bold->onClick = [&]() { seen = bold->isChecked(); };
    clickOn(*bold);
    CHECK(bold->isChecked());
    CHECK(seen);
    clickOn(*bold);
    CHECK(!bold->isChecked());
    CHECK(!seen);
}

TEST_CASE(icon_button_group_is_exclusive) {
    IconFile icon;
    velo::UIDocument doc = layOut(toolbar(icon));
    auto* single = doc.getById<IconButton>("single");
    auto* dbl    = doc.getById<IconButton>("double");
    auto* wide   = doc.getById<IconButton>("wide");
    auto* bold   = doc.getById<IconButton>("bold");
    int clicks   = 0;
    for (IconButton* b : {single, dbl, wide}) b->onClick = [&]() { ++clicks; };
    CHECK_EQ(single->groupMembers().size(), size_t(3));
    CHECK_EQ(bold->groupMembers().size(), size_t(1));

    clickOn(*single);
    CHECK(single->isChecked());
    CHECK(!dbl->isChecked());
    CHECK_EQ(clicks, 1);
    clickOn(*single); // Already checked: nothing happens
    CHECK(single->isChecked());
    CHECK_EQ(clicks, 1);

    wide->setChecked(true); // From code too, without onClick
    CHECK(!single->isChecked());
    CHECK_EQ(clicks, 1);
    bold->setChecked(true); // Not in the group
    CHECK(wide->isChecked());
}

TEST_CASE(icon_button_group_is_one_tab_stop_with_arrow_keys) {
    IconFile icon;
    AppFixture f;
    Window& window = f.app.createWindow(toolbar(icon));
    auto* bold   = window.getById<IconButton>("bold");
    auto* single = window.getById<IconButton>("single");
    auto* dbl    = window.getById<IconButton>("double");
    auto* wide   = window.getById<IconButton>("wide");
    auto* plain  = window.getById<IconButton>("plain");
    CHECK(!single->inTabOrder());
    CHECK(dbl->inTabOrder());
    CHECK(!wide->inTabOrder());

    // Tab: bold, the group's checked button, plain
    for (IconButton* expected : {bold, dbl, plain}) {
        tap(window, SDLK_TAB);
        f.app.processEvents();
        CHECK(window.focusedWidget() == expected);
    }

    window.setFocus(dbl);
    tap(window, SDLK_RIGHT);
    f.app.processEvents();
    CHECK(window.focusedWidget() == wide);
    CHECK(wide->isChecked());
    CHECK(!dbl->isChecked());
    tap(window, SDLK_RIGHT); // Wraps around
    f.app.processEvents();
    CHECK(window.focusedWidget() == single);
    CHECK(single->isChecked());

    // A disabled button is skipped
    dbl->setEnabled(false);
    tap(window, SDLK_RIGHT);
    f.app.processEvents();
    CHECK(window.focusedWidget() == wide);
}

TEST_CASE(icon_buttons_render_in_every_theme) {
    IconFile icon;
    AppFixture f;
    Window& window = f.app.createWindow(toolbar(icon));
    window.getById<IconButton>("bold")->setChecked(true);
    window.getById<IconButton>("single")->setEnabled(false);
    tap(window, SDLK_TAB); // Focus ring
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        f.app.setTheme(theme);
        f.app.processEvents(); // Draws without crashing
    }
    CHECK(window.isOpen());
}

TEST_CASE(icon_button_dropdown_menu_markup) {
    IconFile icon;
    velo::UIDocument doc = layOut(dropdownToolbar(icon));
    auto* more  = doc.getById<IconButton>("more");
    auto* own   = doc.getById<IconButton>("own");
    auto* plain = doc.getById<IconButton>("plain");
    velo::ContextMenu* menu = doc.getById<velo::ContextMenu>("moreMenu");
    CHECK(menu != nullptr);
    CHECK(more->dropdownMenu() == menu);
    CHECK(menu->parent() == more);
    CHECK(more->contextMenu() == nullptr); // Not its context menu
    CHECK_EQ(menu->items().size(), size_t{3});
    CHECK(own->contextMenu() == doc.getById<velo::ContextMenu>("ownMenu"));
    CHECK(own->dropdownMenu() == doc.getById<velo::ContextMenu>("ownDropdown"));
    CHECK(plain->dropdownMenu() == nullptr);
    CHECK(more->getChildren().empty());

    // The chevron widens it
    CHECK_EQ(more->bounds.w, plain->bounds.w + IconButton::kChevronGap + IconButton::kChevronSize);
    CHECK_EQ(more->bounds.h, plain->bounds.h);

    const auto has = [](const std::string& error, const char* text) { return error.find(text) != std::string::npos; };
    CHECK(has(markupError(R"(<Window><IconButton><DropdownMenu /><DropdownMenu /></IconButton></Window>)"),
              "<IconButton> can have only one <DropdownMenu>"));
    CHECK(has(markupError(R"(<Window><IconButton><Label /></IconButton></Window>)"),
              "<IconButton> can contain only a <ContextMenu> and a <DropdownMenu>, found <Label>"));
    CHECK(has(markupError(R"(<Window><Button><DropdownMenu /></Button></Window>)"),
              "<DropdownMenu> must be inside an <IconButton>"));
    CHECK(has(markupError(R"(<Window><StackPanel><DropdownMenu /></StackPanel></Window>)"),
              "<DropdownMenu> must be inside an <IconButton>"));
    CHECK(has(markupError(R"(<Window><IconButton><DropdownMenu><Label /></DropdownMenu></IconButton></Window>)"),
              "a <DropdownMenu> can contain only <MenuItem>s and <Separator>s, found <Label>"));
}

TEST_CASE(icon_button_dropdown_menu_opens_on_press_below_the_button) {
    DropdownFixture t;
    velo::Widget* target = nullptr;
    t.menu("moreMenu")->onOpening = [&](velo::Widget& w) { target = &w; };
    const SDL_Point at = t.center(t.more->bounds);
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, at);
    CHECK(t.open() == t.menu("moreMenu"));
    CHECK(t.more->isDropdownOpen());
    CHECK(target == t.more);
    if (const SDL_Rect* rect = t.open() ? t.open()->openRect() : nullptr) {
        CHECK_EQ(rect->x, t.more->bounds.x);
        CHECK_EQ(rect->y, t.more->bounds.y + t.more->bounds.h);
    }
    CHECK_EQ(t.open()->highlightedItem(), -1);
    CHECK(t.menu("moreMenu")->invocation() == velo::MenuInvocation::Pointer);
    t.button(SDL_EVENT_MOUSE_BUTTON_UP, at); // Released over the button: stays open
    CHECK(t.open() == t.menu("moreMenu"));

    // Pressing it again only closes the menu
    click(t.window, at.x, at.y);
    t.run();
    CHECK(t.open() == nullptr);
    CHECK(!t.more->isDropdownOpen());
    CHECK_EQ(t.clicks, 0); // No onClick

    // Press, drag to an item and release picks it
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, at);
    mouseMove(t.window, t.itemCenter("print").x, t.itemCenter("print").y);
    t.button(SDL_EVENT_MOUSE_BUTTON_UP, t.itemCenter("print"));
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.prints, 1);
    CHECK_EQ(t.clicks, 0);
}

TEST_CASE(icon_button_dropdown_menu_is_not_its_context_menu) {
    DropdownFixture t;
    // A right-click shows the menu around it, for it
    rightClick(t.window, t.center(t.more->bounds).x, t.center(t.more->bounds).y);
    t.run();
    CHECK(t.open() == t.menu("panelMenu"));
    CHECK(t.menu("panelMenu")->target() == t.more);
    t.keys(SDLK_ESCAPE);

    // Or the button's own context menu
    auto* own = t.window.getById<IconButton>("own");
    rightClick(t.window, t.center(own->bounds).x, t.center(own->bounds).y);
    t.run();
    CHECK(t.open() == t.menu("ownMenu"));
    t.keys(SDLK_ESCAPE);

    // Shift+F10 too, and its items' shortcuts do nothing
    CHECK(t.window.setFocus(t.more));
    t.keys(SDLK_F10, SDL_KMOD_LSHIFT);
    CHECK(t.open() == t.menu("panelMenu"));
    t.keys(SDLK_ESCAPE);
    t.keys(SDLK_E, SDL_KMOD_LCTRL);
    CHECK_EQ(t.exports, 0);

    // A right press closes the open dropdown menu and opens the context menu
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, t.center(t.more->bounds));
    t.button(SDL_EVENT_MOUSE_BUTTON_UP, t.center(t.more->bounds));
    CHECK(t.open() == t.menu("moreMenu"));
    rightClick(t.window, t.center(own->bounds).x, t.center(own->bounds).y);
    t.run();
    CHECK(t.open() == t.menu("ownMenu"));
    CHECK(!t.more->isDropdownOpen());
}

TEST_CASE(icon_button_dropdown_menu_opens_from_the_keyboard) {
    DropdownFixture t;
    CHECK(t.window.setFocus(t.more));
    const std::pair<SDL_Keycode, SDL_Keymod> openers[] = {
        {SDLK_RETURN, SDL_KMOD_NONE}, {SDLK_SPACE, SDL_KMOD_NONE}, {SDLK_F4, SDL_KMOD_NONE}, {SDLK_DOWN, SDL_KMOD_LALT}};
    for (const auto& [code, mod] : openers) {
        t.keys(code, mod);
        CHECK(t.open() == t.menu("moreMenu"));
        if (!t.open()) continue;
        CHECK_EQ(t.open()->highlightedItem(), 0);
        CHECK(t.open()->accessKeysVisible());
        CHECK(t.open()->invocation() == velo::MenuInvocation::Keyboard);
        t.keys(SDLK_ESCAPE);
        CHECK(t.open() == nullptr);
    }
    CHECK_EQ(t.clicks, 0);
    CHECK(t.menu("moreMenu")->invocation() == velo::MenuInvocation::Keyboard); // Kept once closed

    t.keys(SDLK_F4);
    t.keys(SDLK_DOWN); // Over the separator
    t.keys(SDLK_RETURN);
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.prints, 1);
    CHECK(t.window.focusedWidget() == t.more);

    t.keys(SDLK_DOWN); // Without Alt, nothing: the button isn't in a group
    CHECK(t.open() == nullptr);
}

TEST_CASE(icon_button_dropdown_menu_closes_goes_and_comes) {
    DropdownFixture t;
    const SDL_Point at = t.center(t.more->bounds);
    const int width    = t.more->bounds.w;
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, at);
    CHECK(t.open() != nullptr);
    t.more->setEnabled(false);
    t.run();
    CHECK(t.open() == nullptr);
    t.button(SDL_EVENT_MOUSE_BUTTON_UP, at);
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, at); // Disabled: nothing opens
    t.button(SDL_EVENT_MOUSE_BUTTON_UP, at);
    CHECK(t.open() == nullptr);
    t.more->setEnabled(true);

    // Replacing the open menu closes it
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, at);
    t.button(SDL_EVENT_MOUSE_BUTTON_UP, at);
    CHECK(t.open() != nullptr);
    auto other = std::make_unique<velo::ContextMenu>();
    velo::MenuItem* hello = other->addItem(std::make_unique<velo::MenuItem>("_Hello"));
    int hellos = 0;
    hello->onClick = [&]() { ++hellos; };
    t.more->setDropdownMenu(std::move(other));
    t.run();
    CHECK(t.open() == nullptr);
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, at);
    CHECK(t.open() == t.more->dropdownMenu());
    t.button(SDL_EVENT_MOUSE_BUTTON_UP, at);
    click(t.window, t.center(hello->bounds).x, t.center(hello->bounds).y);
    t.run();
    CHECK_EQ(hellos, 1);

    // Without one, a plain button again
    t.more->setDropdownMenu(nullptr);
    t.run();
    CHECK_EQ(t.more->bounds.w, width - IconButton::kChevronGap - IconButton::kChevronSize);
    click(t.window, t.more->bounds.x + 2, at.y);
    t.run();
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.clicks, 1);

    // A command may remove the button whose menu it is in
    auto bar = std::make_unique<velo::ContextMenu>();
    std::unique_ptr<velo::Widget> removed;
    velo::MenuItem* remove = bar->addItem(std::make_unique<velo::MenuItem>("_Remove"));
    remove->onClick = [&]() { removed = t.window.getById<velo::Widget>("panel")->removeChild(*t.more); };
    t.more->setDropdownMenu(std::move(bar));
    t.run();
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, t.center(t.more->bounds));
    t.button(SDL_EVENT_MOUSE_BUTTON_UP, t.center(remove->bounds));
    CHECK(removed.get() == t.more);
    CHECK(t.open() == nullptr);
    CHECK(t.window.getById<IconButton>("more") == nullptr);
}

TEST_CASE(icon_button_dropdown_renders_in_every_theme) {
    DropdownFixture t;
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, t.center(t.more->bounds)); // Open: drawn pressed
    t.window.getById<IconButton>("own")->setEnabled(false);
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        t.f.app.setTheme(theme);
        t.run();
    }
    CHECK(t.more->isDropdownOpen());
}
