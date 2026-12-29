// A widget after the menus in the menu bar's row (MenuBar::setTrailing(), or a
// widget element in <Menu>), and tab strips placed outside their tab control
// (TabStrip): markup, layout, then in windows (on SDL's offscreen video driver)
// the strip in the menu row selecting, focusing, renaming, closing, dragging,
// tooltips and context menus, and the menu keeping the input while open; the
// menu bar's bottom line, and folder tabs opening onto it; hidden menus giving
// the row to the widget after them.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Menu.h>
#include <velo/TabControl.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <memory>
#include <string>

using velo::Button;
using velo::MenuBar;
using velo::TabControl;
using velo::TabStrip;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

// Fake metrics: 8 px per character, 16 px tall
velo::LayoutContext fakeText(float scale = 1.0f) {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 16}; };
    ctx.scale       = scale;
    return ctx;
}

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

SDL_Point centerOf(const SDL_Rect& r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

std::string loadError(const std::string& markup) {
    try {
        velo::UIFactory::loadFromMarkup(markup);
    } catch (const velo::MarkupError& e) {
        return e.what();
    }
    return "no error";
}

// Three tabs, 80, 48 (the minimum) and 72 px wide with the fake metrics
constexpr const char* kTabs = R"(
    <TabItem id="t0" header="General"><Button id="b0" text="Zero" /></TabItem>
    <TabItem id="t1" header="A"><Button id="b1" text="One" /></TabItem>
    <TabItem id="t2" header="Colors"><Button id="b2" text="Two" /></TabItem>)";

// A strip above its tab control, which fills the rest of a grid
std::string stripAbove(const char* tabAttributes) {
    return std::string(R"(<Window><Grid rows="auto,*">
            <TabStrip id="strip" for="tabs" halign="left" />
            <TabControl id="tabs" row="1" )") + tabAttributes + ">" + kTabs + "</TabControl></Grid></Window>";
}

// The strip in the menu row of a window without a title bar: the row is y 0-28
constexpr const char* kWindow = R"(
    <Window title="Strip" chrome="system" width="520" height="300">
        <Menu>
            <MenuItem header="_File"><MenuItem id="mnuExit" header="E_xit" /></MenuItem>
            <TabStrip id="strip" for="tabs" />
        </Menu>
        <TabControl id="tabs" compact="true" tabstyle="selector" allowreorder="true" allowrename="true"
                    closebuttons="true">
            <ContextMenu id="tabMenu"><MenuItem header="Close" /></ContextMenu>
            <TabItem header="One" tooltip="First tab"><StackPanel><Button id="b0" text="Zero" /></StackPanel></TabItem>
            <TabItem header="Two"><StackPanel><Button id="b1" text="One" /></StackPanel></TabItem>
            <TabItem header="Three"><StackPanel><Button id="b2" text="Two" /></StackPanel></TabItem>
        </TabControl>
    </Window>)";

struct StripWindow {
    AppFixture f;
    Window& window;
    TabControl& tabs;
    TabStrip& strip;

    StripWindow()
        : window(f.app.createWindow(kWindow)), tabs(*window.getById<TabControl>("tabs")),
          strip(*window.getById<TabStrip>("strip")) {}

    void run() { f.app.processEvents(); }

    void mouse(Uint32 type, SDL_Point at, Uint8 clicks = 1, Uint8 button = SDL_BUTTON_LEFT) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) {
            e.motion.windowID = idOf(window);
            e.motion.x        = static_cast<float>(at.x);
            e.motion.y        = static_cast<float>(at.y);
        } else {
            e.button.windowID = idOf(window);
            e.button.button   = button;
            e.button.down     = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.clicks   = clicks;
            e.button.x        = static_cast<float>(at.x);
            e.button.y        = static_cast<float>(at.y);
        }
        push(e);
    }
    void clickAt(SDL_Point at, Uint8 clicks = 1) {
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, at, clicks);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, at, clicks);
        run();
    }
    void clickTab(int index, Uint8 clicks = 1) { clickAt(centerOf(tabs.tabRect(index)), clicks); }
    void tapKey(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        tap(window, code, mod);
        run();
    }
    std::string headers() const {
        std::string out;
        for (int i = 0; i < tabs.tabCount(); ++i) out += (i ? "|" : "") + tabs.tab(i)->header();
        return out;
    }
};

} // namespace

// --- The menu row's trailing widget ---

TEST_CASE(menu_trailing_widget_fills_the_rest_of_the_row) {
    auto doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <Menu>
                <MenuItem header="_File" />
                <Label id="after" text="Status" />
                <MenuItem header="_Help" />
            </Menu>
            <StackPanel />
        </Window>)");
    MenuBar& bar = *doc.menu;
    CHECK(bar.trailing() == doc.getById<Widget>("after"));
    CHECK_EQ(bar.menus().size(), size_t{2}); // After the menus wherever it is in the markup
    velo::layoutTree(bar, {0, 32, 440, MenuBar::kHeight}, fakeText());
    CHECK_EQ(str(bar.menus()[1]->bounds), std::string("56,32 52x28"));
    CHECK_EQ(str(bar.trailingSlot()), std::string("108,32 332x28"));
    CHECK_EQ(str(bar.trailing()->bounds), std::string("108,32 332x28")); // Stretched

    // The bar wants room for it too
    CHECK_EQ(bar.measure(fakeText()).x, 108 + 6 * 8);

    // Replaced from code: the old one is handed back
    std::unique_ptr<Widget> old = bar.setTrailing(std::make_unique<Button>("Go", 60, 24));
    CHECK(old.get() != nullptr && old->id == "after");
    CHECK(old && old->parent() == nullptr);
    velo::layoutTree(bar, {0, 32, 440, MenuBar::kHeight}, fakeText());
    CHECK_EQ(str(bar.trailing()->bounds), std::string("108,32 60x24")); // Its own size, at the start
    CHECK(bar.setTrailing(nullptr) != nullptr);
    CHECK(bar.trailing() == nullptr);
}

TEST_CASE(menu_with_widget_elements_markup_errors) {
    CHECK_EQ(loadError("<Window><Menu><Label /><Button /></Menu></Window>"),
             std::string("line 1, column 24: a <Menu> can have only one element other than <MenuItem>s"));
    CHECK_EQ(loadError("<Window><Menu><Separator /></Menu></Window>"),
             std::string("line 1, column 15: <Menu> can contain only <MenuItem>s and one widget element, found <Separator>"));
    CHECK_EQ(loadError("<Window><Menu><TabItem /></Menu></Window>"),
             std::string("line 1, column 15: <TabItem> must be inside a <TabControl>"));
}

TEST_CASE(menu_trailing_widget_gets_input_while_no_menu_has_it) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Row" chrome="system" width="400" height="200">
            <Menu>
                <MenuItem header="_File"><MenuItem header="E_xit" /></MenuItem>
                <Button id="go" text="Go" width="60" height="24" halign="right" tooltip="Go now" />
            </Menu>
            <StackPanel><Button id="other" text="Other" /></StackPanel>
        </Window>)");
    auto* go = window.getById<Button>("go");
    auto* menu = window.document().menu.get();
    int clicks = 0;
    go->onClick = [&] { ++clicks; };
    CHECK_EQ(go->bounds.x + go->bounds.w, 400); // halign right in the rest of the row
    CHECK(go->bounds.y >= 0 && go->bounds.y + go->bounds.h <= MenuBar::kHeight);

    clickCenter(window, "go");
    f.app.processEvents();
    CHECK_EQ(clicks, 1);
    CHECK(window.focusedWidget() == go);

    // Its tab stop comes before the content's
    window.setFocus(nullptr);
    CHECK(window.moveFocus());
    CHECK(window.focusedWidget() == go);
    CHECK(window.moveFocus());
    CHECK(window.focusedWidget() == window.getById<Button>("other"));

    // While a menu is open, a click on it only closes the menu
    const SDL_Rect& file = menu->menus()[0]->bounds;
    click(window, file.x + 5, file.y + 5);
    f.app.processEvents();
    CHECK(menu->isOpen());
    clickCenter(window, "go");
    f.app.processEvents();
    CHECK(!menu->isOpen());
    CHECK_EQ(clicks, 1);

    // Tooltips show over it
    f.app.setToolTipTimes({0, 0, 0});
    mouseMove(window, go->bounds.x + 5, go->bounds.y + 5);
    f.app.processEvents();
    CHECK(window.toolTipWidget() == go);

    // Disabling the bar disables it
    menu->setEnabled(false);
    CHECK(!go->isEnabled());
    clickCenter(window, "go");
    f.app.processEvents();
    CHECK_EQ(clicks, 1);
}

// --- Tab strips ---

TEST_CASE(tab_strip_binds_to_its_tab_control_in_markup) {
    auto doc    = velo::UIFactory::loadFromMarkup(kWindow);
    auto* strip = doc.getById<TabStrip>("strip");
    auto* tabs  = doc.getById<TabControl>("tabs");
    CHECK(strip && tabs);
    if (!strip || !tabs) return;
    CHECK(strip->tabControl() == tabs); // The tab control comes later in the markup
    CHECK(tabs->tabStrip() == strip);
    CHECK(doc.menu->trailing() == strip);

    CHECK_EQ(loadError(R"(<Window><TabStrip /></Window>)"),
             std::string("line 1, column 9: <TabStrip> needs for=\"...\", the id of its <TabControl>"));
    CHECK_EQ(loadError(R"(<Window><TabStrip for="nope" /></Window>)"),
             std::string("line 1, column 9: invalid for=\"nope\" on <TabStrip>: no element has that id"));
    CHECK_EQ(loadError(R"(<Window><StackPanel id="p"><TabStrip for="p" /></StackPanel></Window>)"),
             std::string("line 1, column 28: invalid for=\"p\" on <TabStrip>: 'p' isn't a <TabControl>"));
    CHECK_EQ(loadError(R"(<Window><StackPanel><TabStrip for="t" /><TabStrip for="t" /><TabControl id="t" /></StackPanel></Window>)"),
             std::string("line 1, column 41: <TabControl> 't' already has a <TabStrip>"));
    CHECK_EQ(loadError(R"(<Window><TabStrip for="t"><Label /></TabStrip></Window>)"),
             std::string("line 1, column 27: <TabStrip> can't contain elements other than a <ContextMenu>, found <Label>"));
}

TEST_CASE(tab_strip_holds_the_tabs_and_the_control_only_its_pages) {
    for (const char* style : {R"(tabstyle="selector")", R"(tabstyle="folder")", R"(tabstyle="joined")"}) {
        velo::UIDocument doc = velo::UIFactory::loadFromMarkup(stripAbove(style));
        velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
        auto& strip = *doc.getById<TabStrip>("strip");
        auto& tabs  = *doc.getById<TabControl>("tabs");
        CHECK_EQ(str(strip.bounds), std::string("0,0 200x36")); // As long as its tabs
        CHECK_EQ(str(tabs.stripRect()), std::string("0,0 200x36"));
        CHECK_EQ(str(tabs.tabRect(0)), std::string("0,0 80x36"));
        CHECK_EQ(str(tabs.tabRect(2)), std::string("128,0 72x36"));
        CHECK_EQ(tabs.tabAt(130, 10), 2);
        CHECK_EQ(str(tabs.bounds), std::string("0,36 400x264"));
        CHECK_EQ(str(tabs.pageRect()), std::string("0,36 400x264")); // No strip, line or pane
        CHECK_EQ(str(doc.getById<Widget>("t0")->bounds), std::string("0,36 400x264"));
        CHECK(!tabs.inTabOrder()); // The strip is the tab stop
        CHECK(strip.inTabOrder());
        CHECK(strip.contextTargetAt(130, 10) == tabs.tab(2));
        CHECK(strip.contextTargetAt(250, 10) == &strip);

        // Unbound, the tabs go back into the control
        strip.setTabControl(nullptr);
        CHECK(tabs.tabStrip() == nullptr);
        velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
        CHECK_EQ(strip.bounds.h, 0);
        CHECK_EQ(str(tabs.stripRect()), std::string("0,0 400x36"));
        CHECK(!strip.acceptsFocus());
    }
}

TEST_CASE(tab_strip_measured_before_its_control_uses_the_scale) {
    // The strip comes first: its tabs are measured before the control's measure pass
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(stripAbove(R"(tabstyle="selector" closebuttons="true")"));
    velo::layoutTree(*doc.root, {0, 0, 800, 600}, fakeText(2.0f));
    auto& tabs = *doc.getById<TabControl>("tabs");
    CHECK_EQ(doc.getById<TabStrip>("strip")->bounds.h, 72);
    CHECK_EQ(tabs.tabRect(0).w, 56 + 12 * 2 * 2 + 20 * 2); // Header, padding and close button at 200%
}

TEST_CASE(tab_strip_follows_the_strip_visibility) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(stripAbove(R"(strip="multiple")"));
    auto& strip = *doc.getById<TabStrip>("strip");
    auto& tabs  = *doc.getById<TabControl>("tabs");
    tabs.removeTab(2);
    tabs.removeTab(1);
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(strip.bounds.h, 0); // Takes no room
    CHECK_EQ(str(tabs.tabRect(0)), std::string("0,0 0x0"));
    CHECK(!strip.inTabOrder());
    tabs.addTab("Second");
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(strip.bounds.h, 36);

    // Nor while the tab control is hidden
    tabs.setVisible(false);
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs.tabRect(0)), std::string("0,0 0x0"));
}

TEST_CASE(tab_strip_binding_works_both_ways) {
    TabControl tabs;
    tabs.addTab("One");
    {
        auto first = std::make_unique<TabStrip>(&tabs);
        CHECK(tabs.tabStrip() == first.get());
        TabStrip second;
        second.setTabControl(&tabs); // Takes over
        CHECK(tabs.tabStrip() == &second);
        CHECK(first->tabControl() == nullptr);
    } // The strip goes: the control lets go of it
    CHECK(tabs.tabStrip() == nullptr);

    TabStrip strip;
    {
        TabControl other;
        strip.setTabControl(&other);
    }
    CHECK(strip.tabControl() == nullptr);
}

TEST_CASE(tab_strip_in_the_menu_row_selects_and_takes_the_focus) {
    StripWindow s;
    int changes = 0;
    s.tabs.onSelectionChanged = [&] { ++changes; };
    const SDL_Rect strip = s.strip.bounds;
    const SDL_Rect file  = s.window.document().menu->menus()[0]->bounds;
    CHECK_EQ(strip.x, file.x + file.w);
    CHECK_EQ(strip.y, 0);
    CHECK_EQ(strip.h, MenuBar::kHeight); // Compact tabs fit the row
    CHECK_EQ(s.tabs.tabRect(0).x, strip.x);
    CHECK_EQ(s.tabs.bounds.y, MenuBar::kHeight);
    CHECK_EQ(s.tabs.pageRect().y, MenuBar::kHeight); // The page right below the row

    s.clickTab(1);
    CHECK_EQ(s.tabs.selectedIndex(), 1);
    CHECK_EQ(changes, 1);
    CHECK(s.window.focusedWidget() == &s.strip);
    CHECK(s.window.getById<Button>("b1")->bounds.w > 0);

    // Keys for the strip while it is focused
    s.tapKey(SDLK_RIGHT);
    CHECK_EQ(s.tabs.selectedIndex(), 2);
    s.tapKey(SDLK_HOME);
    CHECK_EQ(s.tabs.selectedIndex(), 0);
    s.tapKey(SDLK_TAB, SDL_KMOD_CTRL);
    CHECK_EQ(s.tabs.selectedIndex(), 1);

    // Ctrl+Tab from a widget on a page, through the tab control
    s.window.setFocus(s.window.getById<Button>("b1"));
    s.tapKey(SDLK_TAB, SDL_KMOD_CTRL);
    CHECK_EQ(s.tabs.selectedIndex(), 2);
    CHECK(s.window.focusedWidget() == &s.tabs); // b1's page went: the control has the focus
    s.tapKey(SDLK_RIGHT);                       // The control has no strip keys now
    CHECK_EQ(s.tabs.selectedIndex(), 2);
    s.tapKey(SDLK_PAGEUP, SDL_KMOD_CTRL); // But Ctrl+PgUp works
    CHECK_EQ(s.tabs.selectedIndex(), 1);

    // The strip is the first tab stop
    s.window.setFocus(nullptr);
    CHECK(s.window.moveFocus());
    CHECK(s.window.focusedWidget() == &s.strip);
}

TEST_CASE(tab_strip_in_the_menu_row_waits_while_a_menu_is_open) {
    StripWindow s;
    MenuBar& menu       = *s.window.document().menu;
    const SDL_Rect file = menu.menus()[0]->bounds;
    s.clickAt({file.x + 5, file.y + 5});
    CHECK(menu.isOpen());
    s.clickTab(2); // Only closes the menu
    CHECK(!menu.isOpen());
    CHECK_EQ(s.tabs.selectedIndex(), 0);
    s.clickTab(2);
    CHECK_EQ(s.tabs.selectedIndex(), 2);
}

TEST_CASE(tab_strip_renames_closes_and_drags_tabs) {
    StripWindow s;
    int renamed = -1, moved = 0;
    s.tabs.onTabRenamed = [&](int index) { renamed = index; };
    s.tabs.onTabMoved   = [&](int, int) { ++moved; };

    // Renaming: double-click the selected tab
    s.clickTab(0, 1);
    s.clickTab(0, 2);
    CHECK(s.tabs.isRenaming());
    CHECK(s.strip.wantsTextInput());
    CHECK(s.window.focusedWidget() == &s.strip);
    typeText(s.window, "Home");
    s.run();
    s.tapKey(SDLK_RETURN);
    CHECK(!s.tabs.isRenaming());
    CHECK_EQ(s.headers(), std::string("Home|Two|Three"));
    CHECK_EQ(renamed, 0);

    // F2 renames too; moving the focus away keeps the new name
    s.tapKey(SDLK_F2);
    CHECK(s.tabs.isRenaming());
    typeText(s.window, "Start");
    s.run();
    s.window.setFocus(s.window.getById<Button>("b0"));
    s.run();
    CHECK(!s.tabs.isRenaming());
    CHECK_EQ(s.headers(), std::string("Start|Two|Three"));

    // Dragging the first tab past the second
    const SDL_Point from = centerOf(s.tabs.tabRect(0));
    const SDL_Rect two   = s.tabs.tabRect(1);
    s.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, from);
    s.mouse(SDL_EVENT_MOUSE_MOTION, {from.x + 10, from.y});
    s.mouse(SDL_EVENT_MOUSE_MOTION, {two.x + two.w, from.y});
    s.mouse(SDL_EVENT_MOUSE_BUTTON_UP, {two.x + two.w, from.y});
    s.run();
    CHECK_EQ(s.headers(), std::string("Two|Start|Three"));
    CHECK_EQ(moved, 1);
    CHECK_EQ(s.tabs.selectedIndex(), 1);

    // Closing with a close button
    s.clickAt(centerOf(s.tabs.closeButtonRect(2)));
    CHECK_EQ(s.headers(), std::string("Two|Start"));
}

TEST_CASE(tab_strip_tooltips_and_context_menus_are_the_tabs) {
    StripWindow s;
    s.f.app.setToolTipTimes({0, 0, 0});
    const SDL_Point one = centerOf(s.tabs.tabRect(0));
    mouseMove(s.window, one.x, one.y);
    s.run();
    CHECK(s.window.toolTipWidget() == s.tabs.tab(0));

    // A right-click opens the tab control's menu for the tab, without selecting it
    const SDL_Point three = centerOf(s.tabs.tabRect(2));
    rightClick(s.window, three.x, three.y);
    s.run();
    velo::ContextMenu* menu = s.window.openContextMenu();
    CHECK(menu == s.window.getById<velo::ContextMenu>("tabMenu"));
    CHECK(menu && menu->target() == s.tabs.tab(2));
    CHECK_EQ(s.tabs.selectedIndex(), 0);
    s.tapKey(SDLK_ESCAPE);
    CHECK(s.window.openContextMenu() == nullptr);

    // Shift+F10 from the focused strip opens it for the selected tab
    s.clickTab(1);
    s.tapKey(SDLK_F10, SDL_KMOD_SHIFT);
    menu = s.window.openContextMenu();
    CHECK(menu && menu->target() == s.tabs.tab(1));
}

TEST_CASE(tab_strip_removed_from_the_menu_row_gives_the_tabs_back) {
    StripWindow s;
    s.clickTab(1);
    CHECK(s.window.focusedWidget() == &s.strip);
    std::unique_ptr<Widget> strip = s.window.document().menu->setTrailing(nullptr);
    CHECK(s.window.focusedWidget() == nullptr); // The window let go of it
    strip.reset();
    CHECK(s.tabs.tabStrip() == nullptr);
    s.window.updateLayout();
    CHECK_EQ(s.tabs.stripRect().y, s.tabs.bounds.y); // Back at the top of the control
    CHECK(s.tabs.pageRect().y > s.tabs.bounds.y);
    CHECK_EQ(s.tabs.selectedIndex(), 1);
}

// --- The menu bar's bottom line ---

namespace {

SDL_Color pixelColor(SDL_Surface* surface, int x, int y) {
    Uint32 pixel = reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + y * surface->pitch)[x];
    SDL_Color c;
    SDL_GetRGBA(pixel, SDL_GetPixelFormatDetails(surface->format), nullptr, &c.r, &c.g, &c.b, &c.a);
    return c;
}

bool sameColor(SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

} // namespace

TEST_CASE(menu_bottom_line_ends_the_trailing_slot_above_it) {
    auto doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <Menu bottomline="true">
                <MenuItem header="_File" />
                <Label id="after" text="Status" />
            </Menu>
            <StackPanel />
        </Window>)");
    MenuBar& bar = *doc.menu;
    CHECK(bar.hasBottomLine());
    CHECK_EQ(bar.measure(fakeText()).y, MenuBar::kHeight); // The line is part of the row
    velo::layoutTree(bar, {0, 32, 440, MenuBar::kHeight}, fakeText());
    CHECK_EQ(str(bar.bottomLineRect()), std::string("0,59 440x1"));
    CHECK_EQ(str(bar.trailingSlot()), std::string("56,32 384x27"));
    CHECK_EQ(str(bar.trailing()->bounds), std::string("56,32 384x27"));
    CHECK_EQ(str(bar.menus()[0]->bounds), std::string("4,32 52x28")); // The headers keep the whole row

    // At 150%, the line is as thick as other lines
    velo::layoutTree(bar, {0, 0, 660, 42}, fakeText(1.5f));
    CHECK_EQ(str(bar.bottomLineRect()), std::string("0,40 660x2"));
    CHECK_EQ(bar.trailingSlot().h, 40);

    bar.setBottomLine(false);
    velo::layoutTree(bar, {0, 32, 440, MenuBar::kHeight}, fakeText());
    CHECK_EQ(str(bar.bottomLineRect()), std::string("0,0 0x0"));
    CHECK_EQ(bar.trailingSlot().h, MenuBar::kHeight);

    CHECK(!velo::UIFactory::loadFromMarkup("<Window><Menu /><StackPanel /></Window>").menu->hasBottomLine());
    CHECK(loadError(R"(<Window><Menu bottomline="yes" /><StackPanel /></Window>)").find("'true' or 'false'") !=
          std::string::npos);
}

TEST_CASE(tab_strip_openontoline_attribute) {
    auto doc = velo::UIFactory::loadFromMarkup(std::string(R"(
        <Window>
            <Menu bottomline="true">
                <TabStrip id="strip" for="tabs" openontoline="false" />
            </Menu>
            <TabControl id="tabs">)") + kTabs + "</TabControl></Window>");
    CHECK(!doc.getById<velo::TabStrip>("strip")->opensOntoLine());
    CHECK(velo::TabStrip().opensOntoLine()); // On by default
    CHECK(loadError(std::string(R"(<Window><Menu><TabStrip for="tabs" openontoline="no" /></Menu>
            <TabControl id="tabs">)") + kTabs + "</TabControl></Window>")
              .find("'true' or 'false'") != std::string::npos);
}

TEST_CASE(menu_bottom_line_has_a_gap_under_the_selected_folder_tab) {
    auto doc = velo::UIFactory::loadFromMarkup(std::string(R"(
        <Window>
            <Menu bottomline="true">
                <MenuItem header="_File" />
                <TabStrip id="strip" for="tabs" />
            </Menu>
            <TabControl id="tabs" compact="true">)") + kTabs + "</TabControl></Window>");
    MenuBar& bar = *doc.menu;
    auto& tabs   = *doc.getById<TabControl>("tabs");
    tabs.setSelectedIndex(1);

    SDL_Surface* surface   = SDL_CreateSurface(440, 40, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    CHECK(renderer != nullptr);
    if (!renderer) return;
    velo::RenderContext ctx;
    ctx.renderer = renderer;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    const velo::Theme& theme = ctx.theme;

    auto draw = [&] {
        velo::layoutTree(bar, {0, 0, 440, MenuBar::kHeight}, fakeText());
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
        bar.render(ctx);
        SDL_FlushRenderer(renderer);
    };
    draw();
    // Compact tabs, 72, 40 and 64 px wide, from x 56; the line is row 27
    const SDL_Rect selected = tabs.tabRect(1);
    CHECK_EQ(str(selected), std::string("128,0 40x27"));
    const int line = 27, middle = selected.x + selected.w / 2;
    CHECK(sameColor(pixelColor(surface, 20, line), theme.menuBarLine));  // Under the menus
    CHECK(sameColor(pixelColor(surface, 92, line), theme.menuBarLine));  // Under another tab, which sits on it
    CHECK(!sameColor(pixelColor(surface, 92, line - 1), theme.menuBarLine));
    CHECK(sameColor(pixelColor(surface, middle, line), theme.inputBg));  // The selected tab covers it
    CHECK(sameColor(pixelColor(surface, middle, line - 1), theme.inputBg));
    CHECK(sameColor(pixelColor(surface, selected.x, line), theme.dialogBorder)); // Its sides reach the line
    CHECK(sameColor(pixelColor(surface, 300, line), theme.menuBarLine)); // After the tabs
    CHECK(pixelColor(surface, middle, line + 1).a == 0);                // Not past the line

    // The selector style and tabs at the bottom leave the line whole
    tabs.setTabStyle(TabControl::TabStyle::Selector);
    draw();
    CHECK(sameColor(pixelColor(surface, middle, line), theme.menuBarLine));
    tabs.setTabStyle(TabControl::TabStyle::Folder);
    tabs.setPlacement(TabControl::Placement::Bottom);
    draw();
    CHECK(sameColor(pixelColor(surface, middle, line), theme.menuBarLine));

    // Opted out, the selected tab sits on the line like the others, still in its own color
    tabs.setPlacement(TabControl::Placement::Top);
    auto& strip = *doc.getById<velo::TabStrip>("strip");
    CHECK(strip.opensOntoLine());
    strip.setOpenOntoLine(false);
    draw();
    CHECK_EQ(str(tabs.tabRect(1)), std::string("128,0 40x27"));
    CHECK(sameColor(pixelColor(surface, middle, line), theme.menuBarLine));
    CHECK(sameColor(pixelColor(surface, selected.x, line), theme.menuBarLine));
    CHECK(sameColor(pixelColor(surface, middle, line - 1), theme.inputBg));
    CHECK(!sameColor(pixelColor(surface, 92, line - 1), theme.inputBg)); // The others aren't
    strip.setOpenOntoLine(true);
    draw();
    CHECK(sameColor(pixelColor(surface, middle, line), theme.inputBg));

    // Without the line, the folder tabs fill the row as before
    tabs.setPlacement(TabControl::Placement::Top);
    bar.setBottomLine(false);
    draw();
    CHECK_EQ(tabs.tabRect(1).h, MenuBar::kHeight);
    CHECK(sameColor(pixelColor(surface, middle, line), theme.inputBg));
    CHECK(sameColor(pixelColor(surface, 20, line), SDL_Color{0, 0, 0, 0}));

    // With the menus hidden, the tabs move into their room and still open onto the line
    bar.setBottomLine(true);
    bar.setMenusVisible(false);
    draw();
    const SDL_Rect moved = tabs.tabRect(1);
    CHECK_EQ(str(moved), std::string("76,0 40x27"));
    CHECK(sameColor(pixelColor(surface, moved.x + moved.w / 2, line), theme.inputBg));
    CHECK(sameColor(pixelColor(surface, 2, line), theme.menuBarLine));  // Before the tabs
    CHECK(sameColor(pixelColor(surface, 40, line), theme.menuBarLine)); // Under another tab

    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
}

TEST_CASE(joined_tabs_have_the_window_color_on_a_darker_strip) {
    auto doc = velo::UIFactory::loadFromMarkup(std::string(R"(
        <Window>
            <Menu bottomline="true"><MenuItem header="_File" /><TabStrip id="strip" for="tabs" /></Menu>
            <TabControl id="tabs" tabstyle="joined">)") + kTabs + "</TabControl></Window>");
    MenuBar& bar = *doc.menu;
    auto& strip  = *doc.getById<TabStrip>("strip");
    auto& tabs   = *doc.getById<TabControl>("tabs");
    tabs.setCompact(true);
    tabs.setSelectedIndex(1);

    SDL_Surface* surface   = SDL_CreateSurface(440, 200, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    CHECK(renderer != nullptr);
    if (!renderer) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    velo::RenderContext ctx;
    ctx.renderer = renderer;
    const auto draw = [&](Widget& widget, const SDL_Rect& rect) {
        velo::layoutTree(widget, rect, fakeText());
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
        widget.render(ctx);
        SDL_FlushRenderer(renderer);
    };
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        ctx.theme = theme;
        CHECK(!sameColor(theme.tabStripBg, theme.windowBg));

        // In a menu row: only the strip is darker, and the selected tab covers the line
        draw(bar, {0, 0, 440, MenuBar::kHeight});
        const SDL_Rect selected = tabs.tabRect(1), other = tabs.tabRect(0);
        const int line = 27, middle = selected.x + selected.w / 2;
        CHECK_EQ(str(selected), std::string("128,0 40x27"));
        CHECK(sameColor(pixelColor(surface, middle, 2), theme.tabStripBg)); // Above the tab
        CHECK(sameColor(pixelColor(surface, middle, 6), theme.windowBg));
        CHECK(sameColor(pixelColor(surface, middle, line - 1), theme.windowBg));
        CHECK(sameColor(pixelColor(surface, middle, line), theme.windowBg));
        CHECK(sameColor(pixelColor(surface, other.x + 4, 6), theme.tabStripBg)); // Nothing behind the others
        CHECK(sameColor(pixelColor(surface, other.x + 4, line), theme.menuBarLine));
        CHECK(pixelColor(surface, 20, 2).a == 0); // The menus' part is the menu bar's
        strip.setOpenOntoLine(false);
        draw(bar, {0, 0, 440, MenuBar::kHeight});
        CHECK(sameColor(pixelColor(surface, middle, line), theme.menuBarLine));
        strip.setOpenOntoLine(true);

        // In the control: the strip is dark to its end, right down to the page
        strip.setTabControl(nullptr);
        draw(tabs, {0, 0, 440, 200});
        const SDL_Rect inside = tabs.tabRect(1);
        const int bottom      = tabs.stripRect().h - 1;
        CHECK(sameColor(pixelColor(surface, inside.x + inside.w / 2, bottom), theme.windowBg));
        CHECK(sameColor(pixelColor(surface, 430, bottom), theme.tabStripBg));
        CHECK(pixelColor(surface, 430, bottom + 1).a == 0); // No line
        // A line after the last tab, but none beside the selected one
        const SDL_Rect last = tabs.tabRect(2), first = tabs.tabRect(0);
        CHECK(!sameColor(pixelColor(surface, last.x + last.w - 1, 14), theme.tabStripBg));
        CHECK(sameColor(pixelColor(surface, first.x + first.w - 1, 14), theme.tabStripBg));
        strip.setTabControl(&tabs);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
}

TEST_CASE(menu_hidden_menus_give_the_row_to_the_trailing_widget) {
    auto doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <Menu bottomline="true" menusvisible="false">
                <MenuItem header="_File" />
                <Label id="after" text="Status" />
            </Menu>
            <StackPanel />
        </Window>)");
    MenuBar& bar = *doc.menu;
    CHECK(!bar.menusVisible());
    CHECK_EQ(bar.measure(fakeText()).x, 4 + 6 * 8); // The padding and the widget
    velo::layoutTree(bar, {0, 32, 440, MenuBar::kHeight}, fakeText());
    CHECK_EQ(str(bar.trailingSlot()), std::string("4,32 436x27")); // Where it starts without menus
    CHECK_EQ(str(bar.trailing()->bounds), std::string("4,32 436x27"));
    CHECK_EQ(bar.menus()[0]->bounds.w, 0);
    CHECK_EQ(str(bar.bottomLineRect()), std::string("0,59 440x1")); // The line stays

    // Shown again, the row is as it was
    bar.setMenusVisible(true);
    velo::layoutTree(bar, {0, 32, 440, MenuBar::kHeight}, fakeText());
    CHECK_EQ(str(bar.menus()[0]->bounds), std::string("4,32 52x28"));
    CHECK_EQ(str(bar.trailingSlot()), std::string("56,32 384x27"));
    CHECK_EQ(bar.measure(fakeText()).x, 56 + 6 * 8);

    CHECK(MenuBar().menusVisible()); // Shown by default
    CHECK(loadError(R"(<Window><Menu menusvisible="no" /><StackPanel /></Window>)").find("'true' or 'false'") !=
          std::string::npos);
}

TEST_CASE(tab_strip_keeps_its_tab_controls_max_tab_width) {
    // 80, 48 and 72 px without it: the first and last are cut to 60 px
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(stripAbove(R"(tabstyle="selector" maxtabwidth="60")"));
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    auto& tabs = *doc.getById<TabControl>("tabs");
    CHECK_EQ(str(doc.getById<TabStrip>("strip")->bounds), std::string("0,0 168x36"));
    CHECK_EQ(str(tabs.tabRect(0)), std::string("0,0 60x36"));
    CHECK_EQ(str(tabs.tabRect(2)), std::string("108,0 60x36"));

    // Drawn in the menu row, the header is cut short
    AppFixture f;
    Window& window   = f.app.createWindow(kWindow);
    TabControl& menu = *window.getById<TabControl>("tabs");
    menu.setMaxTabWidth(100);
    menu.tab(0)->setHeader("A really rather long document name.txt");
    f.app.processEvents();
    CHECK_EQ(menu.tabRect(0).w, 100);
    const std::string shown = menu.tab(0)->shownHeader();
    CHECK(shown.size() < menu.tab(0)->header().size());
    CHECK_EQ(shown.substr(shown.size() - 3), std::string("\xE2\x80\xA6"));
}
