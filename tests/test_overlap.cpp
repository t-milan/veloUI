// Overlapping widgets, such as a search bar over a document in one grid cell:
// only the widget on top at the pointer takes a click, the wheel, hovering,
// the focus and the tooltip; panels are see-through where they have no
// children; a press holds on to the widget it went to. Windows run on SDL's
// offscreen "dummy" video driver.
#include <velo/Application.h>
#include <velo/Grid.h>
#include <velo/ScrollViewer.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <memory>
#include <string>

using namespace sdltest;
using velo::Button;
using velo::ScrollViewer;
using velo::Widget;
using velo::Window;

namespace {

// In one cell: pages that scroll, a bar of buttons over their top right, and
// a panel stretched over everything with a button in its top left corner
constexpr const char* kMarkup = R"(
    <Window title="Overlap" width="400" height="300">
        <Grid id="cell">
            <ScrollViewer id="sv">
                <StackPanel padding="0" spacing="0">
                    <Button id="page" text="Page" width="360" height="120" tooltip="Page tip" />
                    <Button id="page2" text="Page 2" width="360" height="400" />
                </StackPanel>
            </ScrollViewer>
            <StackPanel id="bar" halign="right" valign="top" orientation="horizontal">
                <Button id="find" text="Find" tooltip="Find tip" />
            </StackPanel>
            <StackPanel id="glass" padding="0">
                <Button id="corner" text="Corner" halign="left" />
            </StackPanel>
        </Grid>
    </Window>)";

struct Fixture {
    AppFixture f;
    Window& window;
    int pageClicks   = 0;
    int findClicks   = 0;
    int cornerClicks = 0;

    Fixture() : window(create(f)) {
        button("page")->onClick   = [this] { ++pageClicks; };
        button("find")->onClick   = [this] { ++findClicks; };
        button("corner")->onClick = [this] { ++cornerClicks; };
    }

    static Window& create(AppFixture& f) {
        f.app.setToolTipTimes({0, 0, 0});
        return f.app.createWindow(kMarkup);
    }

    void run() { f.app.processEvents(); }
    Widget* widget(const char* id) const { return window.getById<Widget>(id); }
    Button* button(const char* id) const { return window.getById<Button>(id); }
    SDL_Point center(const char* id) const {
        const SDL_Rect& r = widget(id)->bounds;
        return {r.x + r.w / 2, r.y + r.h / 2};
    }

    // On the page, under the stretched panel but clear of its button and the bar
    SDL_Point bare() const {
        const SDL_Rect& r = widget("page")->bounds;
        return {r.x + r.w / 2, r.y + r.h - 10};
    }

    void moveTo(SDL_Point at, bool leftHeld = false) {
        SDL_Event e{};
        e.type            = SDL_EVENT_MOUSE_MOTION;
        e.motion.windowID = idOf(window);
        e.motion.state    = leftHeld ? SDL_BUTTON_LMASK : 0;
        e.motion.x        = static_cast<float>(at.x);
        e.motion.y        = static_cast<float>(at.y);
        push(e);
        run();
    }
    void pressAt(SDL_Point at) {
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
        run();
    }
    void releaseAt(SDL_Point at) {
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y);
        run();
    }
    void clickAt(SDL_Point at) {
        click(window, at.x, at.y);
        run();
    }
    void wheelAt(SDL_Point at, float notchesUp) {
        SDL_Event e{};
        e.type            = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.windowID  = idOf(window);
        e.wheel.y         = notchesUp;
        e.wheel.integer_y = static_cast<Sint32>(notchesUp);
        e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
        e.wheel.mouse_x   = static_cast<float>(at.x);
        e.wheel.mouse_y   = static_cast<float>(at.y);
        push(e);
        run();
    }
};

bool inside(const SDL_Rect& r, SDL_Point p) { return velo::contains(r, p.x, p.y); }

} // namespace

TEST_CASE(overlap_fixture_puts_the_buttons_over_the_page) {
    Fixture t;
    const SDL_Rect& page = t.widget("page")->bounds;
    CHECK(inside(page, t.center("find")));
    CHECK(inside(page, t.center("corner")));
    CHECK(inside(page, t.bare()));
    CHECK(!inside(t.widget("bar")->bounds, t.bare()));
    CHECK(!inside(t.widget("corner")->bounds, t.bare()));
    CHECK(inside(t.widget("glass")->bounds, t.bare())); // Stretched over it all
}


TEST_CASE(overlap_top_child_skips_see_through_panels_where_they_are_bare) {
    Fixture t;
    Widget* cell = t.widget("cell");
    SDL_Point at = t.center("find");
    CHECK(cell->topChildAt(at.x, at.y) == t.widget("bar"));
    at = t.center("corner");
    CHECK(cell->topChildAt(at.x, at.y) == t.widget("glass"));
    at = t.bare();
    CHECK(cell->topChildAt(at.x, at.y) == t.widget("sv"));
    CHECK(cell->topChildAt(-5, -5) == nullptr);
    CHECK(t.widget("bar")->seeThrough());
    CHECK(t.widget("cell")->seeThrough());
    CHECK(!t.widget("sv")->seeThrough());
    CHECK(!t.widget("find")->seeThrough());
}

TEST_CASE(overlap_click_goes_to_the_widget_on_top_only) {
    Fixture t;
    t.clickAt(t.center("find"));
    CHECK_EQ(t.findClicks, 1);
    CHECK_EQ(t.pageClicks, 0);
    CHECK(t.window.focusedWidget() == t.widget("find"));

    t.clickAt(t.center("corner"));
    CHECK_EQ(t.cornerClicks, 1);
    CHECK_EQ(t.pageClicks, 0);
    CHECK(t.window.focusedWidget() == t.widget("corner"));
}

TEST_CASE(overlap_click_goes_through_a_bare_part_of_a_panel) {
    Fixture t;
    t.clickAt(t.bare());
    CHECK_EQ(t.pageClicks, 1);
    CHECK_EQ(t.findClicks + t.cornerClicks, 0);
    CHECK(t.window.focusedWidget() == t.widget("page"));
}

TEST_CASE(overlap_only_the_widget_on_top_is_hovered) {
    Fixture t;
    t.moveTo(t.center("find"));
    CHECK(t.button("find")->isHovered());
    CHECK(!t.button("page")->isHovered());

    t.moveTo(t.bare());
    CHECK(!t.button("find")->isHovered());
    CHECK(t.button("page")->isHovered());

    t.moveTo(t.center("corner"));
    CHECK(t.button("corner")->isHovered());
    CHECK(!t.button("page")->isHovered());
}

TEST_CASE(overlap_tooltip_of_the_widget_on_top) {
    Fixture t;
    t.moveTo(t.center("find"));
    CHECK(t.window.toolTipWidget() == t.widget("find"));
    t.moveTo(t.bare()); // The stretched panel doesn't hide the page's tooltip
    CHECK(t.window.toolTipWidget() == t.widget("page"));
}

TEST_CASE(overlap_a_drag_from_below_carries_on_under_the_widget_on_top) {
    Fixture t;
    t.pressAt(t.bare());
    CHECK(t.button("page")->isPressed());

    t.moveTo(t.center("find"), true); // The page still has the pointer
    CHECK(t.button("page")->isPressed());
    CHECK(t.button("page")->isHovered());
    CHECK(!t.button("find")->isHovered());

    t.releaseAt(t.center("find"));
    CHECK(!t.button("page")->isPressed());
    CHECK_EQ(t.findClicks, 0);

    t.moveTo(t.center("find")); // Free again
    CHECK(t.button("find")->isHovered());
    CHECK(!t.button("page")->isHovered());
}

TEST_CASE(overlap_a_drag_from_the_top_widget_leaves_the_one_below_alone) {
    Fixture t;
    t.pressAt(t.center("find"));
    CHECK(t.button("find")->isPressed());
    CHECK(!t.button("page")->isPressed());

    t.moveTo(t.bare(), true);
    CHECK(!t.button("page")->isHovered());
    t.moveTo(t.center("corner"), true); // Over another one on top
    CHECK(!t.button("corner")->isHovered());

    t.releaseAt(t.center("corner"));
    CHECK_EQ(t.findClicks + t.cornerClicks + t.pageClicks, 0);
    CHECK(!t.button("find")->isPressed());
}

TEST_CASE(overlap_a_lost_release_ends_the_hold_on_the_next_move) {
    Fixture t;
    t.pressAt(t.bare());
    t.moveTo(t.center("find")); // No button held: the release went elsewhere
    CHECK(t.button("find")->isHovered());
}

TEST_CASE(overlap_wheel_over_the_widget_on_top_does_not_scroll_below) {
    Fixture t;
    auto* sv = t.window.getById<ScrollViewer>("sv");
    t.wheelAt(t.center("find"), -1);
    CHECK_EQ(sv->offset().y, 0);
    t.wheelAt(t.bare(), -1);
    CHECK(sv->offset().y > 0);
}

TEST_CASE(overlap_a_disabled_widget_on_top_still_covers) {
    Fixture t;
    t.widget("find")->setEnabled(false);
    t.clickAt(t.center("find"));
    CHECK_EQ(t.pageClicks + t.findClicks, 0);
    CHECK(t.window.focusedWidget() == nullptr);
    t.moveTo(t.center("find"));
    CHECK(!t.button("page")->isHovered());
}

TEST_CASE(overlap_hidden_widget_on_top_lets_the_pointer_through) {
    Fixture t;
    const SDL_Point at = t.center("find");
    t.widget("bar")->setVisible(false);
    t.run();
    t.clickAt(at);
    CHECK_EQ(t.pageClicks, 1);
    CHECK_EQ(t.findClicks, 0);
}

TEST_CASE(overlap_removing_the_pressed_widget_mid_press) {
    Fixture t;
    const SDL_Point at = t.center("find");
    t.pressAt(at);
    std::unique_ptr<Widget> bar = t.widget("cell")->removeChild(*t.widget("bar"));
    CHECK(bar != nullptr);
    t.run();
    t.moveTo(t.bare(), true);
    CHECK(!t.button("page")->isHovered()); // The rest of the press goes nowhere
    t.releaseAt(t.bare());
    CHECK_EQ(t.pageClicks + t.findClicks, 0);
    t.clickAt(t.bare());
    CHECK_EQ(t.pageClicks, 1);
}
