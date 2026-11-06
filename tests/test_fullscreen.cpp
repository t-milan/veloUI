// Fullscreen windows (Window::setFullscreen()) and a hidden menu bar
// (MenuBar::setVisible(false)), which keeps no row but keeps its shortcuts;
// hidden menus (MenuBar::setMenusVisible(false)), which keep the row for the
// tab strip after them.
// Runs SDL's offscreen "dummy" video driver.
#include <velo/Application.h>
#include <velo/TabControl.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

using velo::MenuBar;
using velo::TitleBar;
using velo::Window;
using velo::WindowPlacement;
using namespace sdltest;

namespace {

// Custom chrome, a menu with a shortcut and a tab strip after it
constexpr const char* kMarkup = R"(
    <Window title="Viewer" width="400" height="300">
        <Menu id="menu">
            <MenuItem header="_File"><MenuItem id="mnuOpen" header="_Open" shortcut="Ctrl+O" /></MenuItem>
            <TabStrip id="strip" for="tabs" />
        </Menu>
        <TabControl id="tabs" compact="true">
            <TabItem header="One"><Button id="button" text="Button" /></TabItem>
            <TabItem header="Two"><Button text="Two" /></TabItem>
        </TabControl>
    </Window>)";

SDL_Rect displayBounds(Window& window) {
    SDL_Rect bounds{};
    SDL_GetDisplayBounds(SDL_GetDisplayForWindow(window.sdlWindow()), &bounds);
    return bounds;
}

SDL_Point sizeOf(Window& window) {
    SDL_Point size{};
    SDL_GetWindowSize(window.sdlWindow(), &size.x, &size.y);
    return size;
}

} // namespace

TEST_CASE(fullscreen_covers_the_display_without_a_title_bar) {
    AppFixture f;
    WindowPlacement place;
    place.position = SDL_Point{100, 60};
    place.size     = SDL_Point{500, 360};
    Window& window = f.app.createWindow(kMarkup, place);
    auto* tabs     = window.getById<velo::TabControl>("tabs");
    CHECK_EQ(tabs->bounds.y, TitleBar::kHeight + MenuBar::kHeight);

    window.setFullscreen(true);
    CHECK(window.isFullscreen());
    CHECK(SDL_GetWindowFlags(window.sdlWindow()) & SDL_WINDOW_FULLSCREEN);
    f.app.processEvents();
    CHECK(window.isFullscreen());
    const SDL_Rect display = displayBounds(window);
    CHECK_EQ(sizeOf(window).x, display.w);
    CHECK_EQ(sizeOf(window).y, display.h);
    CHECK_EQ(window.document().menu->bounds.y, 0); // The menu row moves up to the top
    CHECK_EQ(tabs->bounds.y, MenuBar::kHeight);
    CHECK_EQ(tabs->bounds.h, display.h - MenuBar::kHeight);

    // Meanwhile placement() gives where it goes back to
    const WindowPlacement during = window.placement();
    CHECK_EQ(during.position->x, 100);
    CHECK_EQ(during.position->y, 60);
    CHECK_EQ(during.size->x, 500);
    CHECK_EQ(during.size->y, 360);
    CHECK(!during.maximized);

    window.setFullscreen(false);
    f.app.processEvents();
    CHECK(!window.isFullscreen());
    CHECK(!(SDL_GetWindowFlags(window.sdlWindow()) & SDL_WINDOW_FULLSCREEN));
    CHECK_EQ(sizeOf(window).x, 500);
    CHECK_EQ(sizeOf(window).y, 360);
    CHECK_EQ(tabs->bounds.y, TitleBar::kHeight + MenuBar::kHeight);
    const WindowPlacement after = window.placement();
    CHECK_EQ(after.position->x, 100);
    CHECK_EQ(after.position->y, 60);
}

TEST_CASE(fullscreen_closes_an_open_menu) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    tap(window, SDLK_F, SDL_KMOD_LALT);
    f.app.processEvents();
    CHECK(window.document().menu->isOpen());
    window.setFullscreen(true);
    CHECK(!window.document().menu->isOpen());
}

TEST_CASE(dialogs_dont_go_fullscreen) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    Window& dialog = window.openDialog(R"(<Window title="Dialog" width="200" height="100"><Button /></Window>)");
    dialog.setFullscreen(true);
    CHECK(!dialog.isFullscreen());
    CHECK(!(SDL_GetWindowFlags(dialog.sdlWindow()) & SDL_WINDOW_FULLSCREEN));
}

TEST_CASE(on_fullscreen_changed_follows_the_system_only) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    int changes    = 0;
    window.onFullscreenChanged = [&] { ++changes; };

    window.setFullscreen(true); // Not for its own change
    f.app.processEvents();
    window.setFullscreen(false);
    f.app.processEvents();
    CHECK_EQ(changes, 0);

    // The system takes it into fullscreen and out again
    SDL_SetWindowFullscreen(window.sdlWindow(), true);
    f.app.processEvents();
    CHECK_EQ(changes, 1);
    CHECK(window.isFullscreen());
    CHECK_EQ(window.getById<velo::TabControl>("tabs")->bounds.y, MenuBar::kHeight); // Laid out without a title bar

    SDL_SetWindowFullscreen(window.sdlWindow(), false);
    f.app.processEvents();
    CHECK_EQ(changes, 2);
    CHECK(!window.isFullscreen());
    CHECK_EQ(window.getById<velo::TabControl>("tabs")->bounds.y, TitleBar::kHeight + MenuBar::kHeight);
}

TEST_CASE(a_hidden_menu_bar_keeps_no_row) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    MenuBar& menu  = *window.document().menu;
    auto* tabs     = window.getById<velo::TabControl>("tabs");
    auto* strip    = window.getById<velo::TabStrip>("strip");
    const int height = sizeOf(window).y;
    CHECK(strip->bounds.w > 0);

    menu.setVisible(false);
    f.app.processEvents();
    CHECK_EQ(tabs->bounds.y, TitleBar::kHeight);
    CHECK_EQ(tabs->bounds.h, height - TitleBar::kHeight);
    CHECK(!strip->isVisible()); // Its trailing widget goes with it
    CHECK_EQ(strip->bounds.w, 0);
    CHECK_EQ(menu.bounds.h, 0);

    // Fullscreen too: the content fills the screen
    window.setFullscreen(true);
    f.app.processEvents();
    CHECK_EQ(tabs->bounds.y, 0);
    CHECK_EQ(tabs->bounds.h, displayBounds(window).h);
    window.setFullscreen(false);

    menu.setVisible(true);
    f.app.processEvents();
    CHECK_EQ(tabs->bounds.y, TitleBar::kHeight + MenuBar::kHeight);
    CHECK(strip->bounds.w > 0);
}

TEST_CASE(a_hidden_menu_bar_keeps_its_shortcuts_only) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    MenuBar& menu  = *window.document().menu;
    int opened     = 0;
    window.getById<velo::MenuItem>("mnuOpen")->onClick = [&] { ++opened; };
    menu.setVisible(false);
    f.app.processEvents();

    tap(window, SDLK_O, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(opened, 1);

    // Alt, F10 and access keys don't bring it back
    tap(window, SDLK_LALT);
    f.app.processEvents();
    CHECK(!menu.capturesInput());
    tap(window, SDLK_F10);
    f.app.processEvents();
    CHECK(!menu.capturesInput());
    tap(window, SDLK_F, SDL_KMOD_LALT);
    f.app.processEvents();
    CHECK(!menu.isOpen());

    // Nor does a click where its headers were: that goes to the content
    click(window, 20, TitleBar::kHeight + 10);
    f.app.processEvents();
    CHECK(!menu.isOpen());
    CHECK_EQ(opened, 1);
}

TEST_CASE(hiding_the_menu_bar_closes_its_menu_and_moves_the_focus_off_its_row) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    MenuBar& menu  = *window.document().menu;
    tap(window, SDLK_F, SDL_KMOD_LALT);
    f.app.processEvents();
    CHECK(menu.isOpen());
    menu.setVisible(false);
    f.app.processEvents();
    CHECK(!menu.isOpen());
    CHECK(!menu.capturesInput());

    menu.setVisible(true);
    f.app.processEvents();
    auto* strip = window.getById<velo::TabStrip>("strip");
    CHECK(window.setFocus(strip));
    menu.setVisible(false);
    f.app.processEvents();
    CHECK(window.focusedWidget() != strip);
}

TEST_CASE(hidden_menus_keep_the_row_for_the_widget_after_them) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    MenuBar& menu  = *window.document().menu;
    auto* tabs     = window.getById<velo::TabControl>("tabs");
    auto* strip    = window.getById<velo::TabStrip>("strip");
    int opened     = 0;
    window.getById<velo::MenuItem>("mnuOpen")->onClick = [&] { ++opened; };
    const int stripX = strip->bounds.x;
    const int row    = TitleBar::kHeight;

    // An open menu closes; the row and the strip stay, the strip where the headers were
    tap(window, SDLK_F, SDL_KMOD_LALT);
    f.app.processEvents();
    CHECK(menu.isOpen());
    menu.setMenusVisible(false);
    f.app.processEvents();
    CHECK(!menu.isOpen());
    CHECK(!menu.capturesInput());
    CHECK_EQ(tabs->bounds.y, row + MenuBar::kHeight);
    CHECK(strip->isVisible());
    CHECK_EQ(strip->bounds.x, menu.bounds.x + 4); // After the padding before the first header
    CHECK(strip->bounds.x < stripX);

    // Item shortcuts work; Alt, F10 and access keys don't bring the menus back
    tap(window, SDLK_O, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(opened, 1);
    tap(window, SDLK_LALT);
    f.app.processEvents();
    CHECK(!menu.capturesInput());
    tap(window, SDLK_F10);
    f.app.processEvents();
    CHECK(!menu.capturesInput());
    tap(window, SDLK_F, SDL_KMOD_LALT);
    f.app.processEvents();
    CHECK(!menu.isOpen());

    // The strip takes clicks, also where the headers were, and the first tab stop
    const SDL_Rect second = tabs->tabRect(1);
    click(window, second.x + second.w / 2, second.y + second.h / 2);
    f.app.processEvents();
    CHECK_EQ(tabs->selectedIndex(), 1);
    CHECK(window.focusedWidget() == strip);
    click(window, 20, row + 10);
    f.app.processEvents();
    CHECK(!menu.isOpen());
    CHECK_EQ(tabs->selectedIndex(), 0);
    window.setFocus(nullptr);
    CHECK(window.moveFocus());
    CHECK(window.focusedWidget() == strip);

    // Keyboard mode on the bar ends too
    menu.setMenusVisible(true);
    f.app.processEvents();
    tap(window, SDLK_F10);
    f.app.processEvents();
    CHECK(menu.capturesInput());
    menu.setMenusVisible(false);
    CHECK(!menu.capturesInput());

    // Shown again, the row is as it was
    menu.setMenusVisible(true);
    f.app.processEvents();
    CHECK_EQ(strip->bounds.x, stripX);
    tap(window, SDLK_F, SDL_KMOD_LALT);
    f.app.processEvents();
    CHECK(menu.isOpen());
}

TEST_CASE(markup_can_hide_the_menu_bar) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Hidden" width="300" height="200">
            <Menu visible="false"><MenuItem header="_File"><MenuItem header="E_xit" /></MenuItem></Menu>
            <Button id="button" text="Button" />
        </Window>)");
    CHECK(!window.document().menu->isVisible());
    CHECK_EQ(sizeOf(window).y, 200 + TitleBar::kHeight); // No row for it
}
