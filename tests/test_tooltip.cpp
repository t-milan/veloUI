// Tooltips: markup, which tooltip shows, timing, and what puts them away.
// Windows run on SDL's offscreen "dummy" video driver.
#include <velo/Application.h>
#include <velo/Menu.h>
#include <velo/TabControl.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>

using namespace sdltest;
using velo::Widget;
using velo::Window;

namespace {

constexpr const char* kMarkup = R"(
    <Window title="Tips" width="400" height="300">
        <Menu>
            <MenuItem header="_File">
                <MenuItem header="_Save" />
            </MenuItem>
        </Menu>
        <StackPanel id="panel" padding="10" spacing="10" tooltip="Panel tip">
            <Button id="btn" text="Button" halign="left" tooltip="Button tip" />
            <Button id="other" text="Other" halign="left" tooltip="Other tip" />
            <Label id="lbl" text="Label">
                <ContextMenu><MenuItem header="_Hello" /></ContextMenu>
            </Label>
            <Button id="off" text="Off" enabled="false" halign="left" tooltip="Off tip" />
        </StackPanel>
    </Window>)";

struct Fixture {
    AppFixture f;
    Window& window;

    // Tooltips show at once unless a test asks for delays
    explicit Fixture(velo::Application::ToolTipTimes times = {0, 0, 0}) : window(create(f, times)) {}

    static Window& create(AppFixture& f, const velo::Application::ToolTipTimes& times) {
        f.app.setToolTipTimes(times);
        return f.app.createWindow(kMarkup);
    }

    void run() { f.app.processEvents(); }
    Widget* widget(const char* id) const { return window.getById<Widget>(id); }
    SDL_Point center(const char* id) const {
        const SDL_Rect& r = widget(id)->bounds;
        return {r.x + r.w / 2, r.y + r.h / 2};
    }
    void moveTo(SDL_Point at) {
        mouseMove(window, at.x, at.y);
        run();
    }
    void moveTo(const char* id) { moveTo(center(id)); }
    Widget* shown() const { return window.toolTipWidget(); }
};

} // namespace

TEST_CASE(tooltip_markup_sets_the_text) {
    Fixture t;
    CHECK_EQ(t.widget("btn")->toolTip(), std::string("Button tip"));
    CHECK_EQ(t.widget("lbl")->toolTip(), std::string());
    CHECK(t.shown() == nullptr);
    CHECK(t.window.toolTipRect() == nullptr);
}

TEST_CASE(tooltip_of_the_innermost_widget_with_one_shows_below_the_pointer) {
    Fixture t;
    const SDL_Point at = t.center("btn");
    t.moveTo(at);
    CHECK(t.shown() == t.widget("btn"));
    if (const SDL_Rect* rect = t.window.toolTipRect()) {
        CHECK_EQ(rect->x, at.x);
        CHECK_EQ(rect->y, at.y + 20);
        CHECK(rect->w > 0 && rect->h > 0);
    }

    t.moveTo({at.x + 3, at.y + 2}); // Moving within the widget keeps it in place
    CHECK(t.shown() == t.widget("btn"));
    if (const SDL_Rect* rect = t.window.toolTipRect()) CHECK_EQ(rect->x, at.x);

    t.moveTo("lbl"); // No tooltip of its own: the panel's
    CHECK(t.shown() == t.widget("panel"));
    t.moveTo("off"); // Disabled: none, not even the panel's
    CHECK(t.shown() == nullptr);
    t.moveTo("other");
    CHECK(t.shown() == t.widget("other"));
    t.moveTo({200, 40}); // The menu bar
    CHECK(t.shown() == nullptr);
    t.moveTo("btn");
    windowEvent(t.window, SDL_EVENT_WINDOW_MOUSE_LEAVE);
    t.run();
    CHECK(t.shown() == nullptr);
}

TEST_CASE(tooltip_goes_on_a_press_and_waits_for_another_widget) {
    Fixture t;
    t.moveTo("btn");
    CHECK(t.shown() != nullptr);
    clickCenter(t.window, "btn");
    t.run();
    CHECK(t.shown() == nullptr);
    t.moveTo({t.center("btn").x + 5, t.center("btn").y});
    CHECK(t.shown() == nullptr); // Not again over the same widget
    t.moveTo("other");
    CHECK(t.shown() == t.widget("other"));
    t.moveTo("btn");
    CHECK(t.shown() == t.widget("btn"));

    tap(t.window, SDLK_A); // A key press
    t.run();
    CHECK(t.shown() == nullptr);
    t.moveTo("other");
    CHECK(t.shown() == t.widget("other"));
    wheel(t.window, 1); // The wheel
    t.run();
    CHECK(t.shown() == nullptr);

    // Not while a button is held, e.g. dragging over another widget
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, t.center("other").x, t.center("other").y);
    t.moveTo("btn");
    CHECK(t.shown() == nullptr);
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, t.center("btn").x, t.center("btn").y);
    t.moveTo({t.center("btn").x + 1, t.center("btn").y});
    CHECK(t.shown() == t.widget("btn"));
}

TEST_CASE(tooltip_waits_for_the_delay_then_follows_sooner) {
    Fixture t({100, 0, 0});
    t.moveTo("btn");
    CHECK(t.shown() == nullptr);
    t.moveTo({t.center("btn").x + 4, t.center("btn").y}); // Moving within doesn't restart the delay
    SDL_Delay(120);
    t.run();
    CHECK(t.shown() == t.widget("btn"));
    t.moveTo("other"); // Moving on from a tooltip that is up: after reshowDelay
    CHECK(t.shown() == t.widget("other"));
}

TEST_CASE(tooltip_goes_after_the_duration) {
    Fixture t({0, 0, 40});
    t.moveTo("btn");
    CHECK(t.shown() == t.widget("btn"));
    SDL_Delay(60);
    t.run();
    CHECK(t.shown() == nullptr);
    t.moveTo({t.center("btn").x + 4, t.center("btn").y});
    CHECK(t.shown() == nullptr);
    t.moveTo("other");
    CHECK(t.shown() == t.widget("other"));
}

TEST_CASE(tooltip_follows_changes_to_its_text) {
    Fixture t;
    t.moveTo("btn");
    const SDL_Rect before = *t.window.toolTipRect();
    t.widget("btn")->setToolTip("A much longer tip than before");
    t.run();
    CHECK(t.shown() == t.widget("btn"));
    CHECK_EQ(t.window.toolTipRect()->x, before.x);
    CHECK(t.window.toolTipRect()->w > before.w);
    t.widget("btn")->setToolTip("");
    t.run();
    CHECK(t.shown() == nullptr);

    // Long text wraps at the maximum width
    t.widget("other")->setToolTip(std::string(200, 'x') + " " + std::string(10, 'y'));
    t.moveTo("other");
    CHECK(t.window.toolTipRect() != nullptr);
    if (const SDL_Rect* rect = t.window.toolTipRect()) CHECK(rect->w <= 320);
}

TEST_CASE(tooltip_not_while_menus_are_open_or_the_window_is_inactive) {
    Fixture t;
    rightClick(t.window, t.center("lbl").x, t.center("lbl").y);
    t.run();
    CHECK(t.window.openContextMenu() != nullptr);
    t.moveTo("btn");
    CHECK(t.shown() == nullptr);
    tap(t.window, SDLK_ESCAPE);
    t.run();
    t.moveTo({t.center("btn").x + 1, t.center("btn").y});
    CHECK(t.shown() == t.widget("btn"));

    // Opening the menu bar puts it away
    press(t.window, SDLK_LALT, SDL_KMOD_LALT);
    tap(t.window, SDLK_F, SDL_KMOD_LALT);
    key(t.window, SDLK_LALT, false);
    t.run();
    CHECK(t.window.document().menu->isOpen());
    t.moveTo("other");
    CHECK(t.shown() == nullptr);
    tap(t.window, SDLK_ESCAPE);
    tap(t.window, SDLK_ESCAPE);
    t.run();

    t.moveTo("btn");
    CHECK(t.shown() == t.widget("btn"));
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK(t.shown() == nullptr);
    t.moveTo("other");
    CHECK(t.shown() == nullptr);
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.moveTo("btn");
    CHECK(t.shown() == t.widget("btn"));
}

TEST_CASE(tooltip_of_a_tab_shows_over_its_tab_only) {
    AppFixture f;
    f.app.setToolTipTimes({0, 0, 0});
    Window& window = f.app.createWindow(R"(
        <Window title="Tabs" width="400" height="300">
            <TabControl id="tabs" tooltip="Tabs tip">
                <TabItem header="One" tooltip="First tab">
                    <Label id="page" text="Page" />
                </TabItem>
                <TabItem header="Two" />
            </TabControl>
        </Window>)");
    auto* tabs = window.getById<velo::TabControl>("tabs");
    auto at    = [&](SDL_Point p) {
        mouseMove(window, p.x, p.y);
        f.app.processEvents();
        return window.toolTipWidget();
    };
    const SDL_Rect one = tabs->tabRect(0), two = tabs->tabRect(1);
    CHECK(at({one.x + one.w / 2, one.y + one.h / 2}) == tabs->tab(0));
    CHECK(at({two.x + two.w / 2, two.y + two.h / 2}) == tabs);
    const SDL_Rect& page = window.getById<Widget>("page")->bounds;
    CHECK(at({page.x + 2, page.y + 2}) == tabs);
}

TEST_CASE(tooltip_renders_in_every_theme) {
    Fixture t;
    t.moveTo("btn");
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        t.f.app.setTheme(theme);
        t.run(); // Draws the tooltip without crashing
    }
    CHECK(t.shown() == t.widget("btn"));
}
