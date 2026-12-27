// Margins and ScrollViewer: margin layout and parsing, viewport and scroll bar
// layout, clamping and bringIntoView, then in windows (on SDL's offscreen
// video driver) the wheel, nested scroll viewers, the scroll bar, scroll keys,
// scrolling the focus into view and clipped mouse input, bar ranges, onScrolled,
// Window::updateLayout() and Ctrl+wheel zooming. Also ClipScope.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ScrollViewer.h>
#include <velo/TextBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <climits>
#include <memory>
#include <string>
#include <vector>

using velo::Button;
using velo::ScrollViewer;
using velo::UIDocument;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

// Fake metrics: 8 px per character, 20 px tall, so labels are 26 px tall
velo::LayoutContext fakeText() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    return ctx;
}

UIDocument load(const char* markup) { return velo::UIFactory::loadFromMarkup(markup); }

void layout(UIDocument& doc, int w, int h) { velo::layoutTree(*doc.root, {0, 0, w, h}, fakeText()); }

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

std::string str(const SDL_Point& p) { return std::to_string(p.x) + "," + std::to_string(p.y); }

std::string rectOf(const UIDocument& doc, const std::string& id) {
    auto* widget = doc.getById<Widget>(id);
    return widget ? str(widget->bounds) : "missing";
}

std::string marginOf(const UIDocument& doc, const std::string& id) {
    const velo::Thickness& m = doc.getById<Widget>(id)->margin();
    return std::to_string(m.left) + "," + std::to_string(m.top) + "," + std::to_string(m.right) + "," +
           std::to_string(m.bottom);
}

// Ten 50 px buttons, 500 px in all
constexpr const char* kList = R"(
    <Window><ScrollViewer id="sv">
        <StackPanel padding="0" spacing="0">
            <Button id="b0" text="0" width="auto" height="50" />
            <Button id="b1" text="1" width="auto" height="50" />
            <Button id="b2" text="2" width="auto" height="50" />
            <Button id="b3" text="3" width="auto" height="50" />
            <Button id="b4" text="4" width="auto" height="50" />
            <Button id="b5" text="5" width="auto" height="50" />
            <Button id="b6" text="6" width="auto" height="50" />
            <Button id="b7" text="7" width="auto" height="50" />
            <Button id="b8" text="8" width="auto" height="50" />
            <Button id="b9" text="9" width="auto" height="50" />
        </StackPanel>
    </ScrollViewer></Window>)";

// The same list below a 40 px header, in a 300x200 window without a title bar:
// the viewport is 0,40 288x160 and the vertical bar 288,40 12x160
constexpr const char* kWindow = R"(
    <Window title="Scroll" width="300" height="200" chrome="system">
        <Grid rows="40,*">
            <Label id="header" text="Header" />
            <ScrollViewer id="sv" row="1">
                <StackPanel id="list" padding="0" spacing="0">
                    <Button id="b0" text="0" width="auto" height="50" />
                    <Button id="b1" text="1" width="auto" height="50" />
                    <Button id="b2" text="2" width="auto" height="50" />
                    <Button id="b3" text="3" width="auto" height="50" />
                    <Button id="b4" text="4" width="auto" height="50" />
                    <Button id="b5" text="5" width="auto" height="50" />
                    <Button id="b6" text="6" width="auto" height="50" />
                    <Button id="b7" text="7" width="auto" height="50" />
                    <Button id="b8" text="8" width="auto" height="50" />
                    <Button id="b9" text="9" width="auto" height="50" />
                </StackPanel>
            </ScrollViewer>
        </Grid>
    </Window>)";

ScrollViewer& viewer(Window& window, const char* id = "sv") { return *window.getById<ScrollViewer>(id); }

void wheel(Window& window, int x, int y, float notchesUp,
           SDL_MouseWheelDirection direction = SDL_MOUSEWHEEL_NORMAL) {
    SDL_Event e{};
    e.type            = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.windowID  = idOf(window);
    e.wheel.y         = notchesUp;
    e.wheel.integer_y = static_cast<Sint32>(notchesUp);
    e.wheel.direction = direction;
    e.wheel.mouse_x   = static_cast<float>(x);
    e.wheel.mouse_y   = static_cast<float>(y);
    push(e);
}

void motion(Window& window, int x, int y) {
    SDL_Event e{};
    e.type            = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = idOf(window);
    e.motion.x        = static_cast<float>(x);
    e.motion.y        = static_cast<float>(y);
    push(e);
}

int countClicks(Window& window, int& counter) {
    for (int i = 0; i < 10; ++i) {
        window.getById<Button>("b" + std::to_string(i))->onClick = [&counter]() { ++counter; };
    }
    return counter;
}

} // namespace

// --- Margins ---

TEST_CASE(margin_values_one_two_or_four) {
    auto doc = load(R"(
        <Window><StackPanel>
            <Label id="all" margin="6" />
            <Label id="pair" margin=" 8 , 4 " />
            <Label id="four" margin="1,2,3,4" />
            <Label id="negative" margin="-4,0" />
            <Label id="none" />
        </StackPanel></Window>)");
    CHECK_EQ(marginOf(doc, "all"), std::string("6,6,6,6"));
    CHECK_EQ(marginOf(doc, "pair"), std::string("8,4,8,4"));
    CHECK_EQ(marginOf(doc, "four"), std::string("1,2,3,4"));
    CHECK_EQ(marginOf(doc, "negative"), std::string("-4,0,-4,0"));
    CHECK_EQ(marginOf(doc, "none"), std::string("0,0,0,0"));
}

TEST_CASE(margin_is_space_around_the_widget_in_its_slot) {
    auto doc = load(R"(
        <Window><StackPanel id="panel" padding="0" spacing="0">
            <Label id="a" text="Hello" margin="10" />
            <Label id="b" text="Hello" margin="8,4" halign="left" />
            <Label id="c" text="Hello" margin="1,2,3,4" halign="right" />
            <Button id="d" text="OK" width="100" height="30" margin="5" />
        </StackPanel></Window>)");
    layout(doc, 400, 300);
    CHECK_EQ(rectOf(doc, "a"), std::string("10,10 380x26")); // Stretched within the margin
    CHECK_EQ(rectOf(doc, "b"), std::string("8,50 40x26"));   // Slot starts at 46
    CHECK_EQ(rectOf(doc, "c"), std::string("357,82 40x26")); // 400 - 3 - 40; slot starts at 80
    CHECK_EQ(rectOf(doc, "d"), std::string("5,117 100x30")); // Explicit size, margin outside it

    // The desired size includes margins: 46 + 34 + 32 + 40 tall, 100 + 10 wide
    CHECK_EQ(str(doc.getById<Widget>("panel")->desiredSize()), std::string("110,152"));
}

TEST_CASE(margin_in_grid_cells_and_horizontal_stacks) {
    auto doc = load(R"(
        <Window><StackPanel padding="0" spacing="0">
            <Grid columns="auto,*">
                <Label id="name" text="Name" margin="0,0,12,0" />
                <Label id="value" text="Ada" column="1" />
            </Grid>
            <StackPanel orientation="horizontal" padding="0" spacing="0">
                <Button id="x" text="X" width="50" height="30" margin="0,0,10,0" />
                <Button id="y" text="Y" width="50" height="30" margin="4" />
            </StackPanel>
        </StackPanel></Window>)");
    layout(doc, 400, 300);
    CHECK_EQ(rectOf(doc, "name"), std::string("0,0 32x26"));   // The auto column is 32 + 12 wide
    CHECK_EQ(rectOf(doc, "value"), std::string("44,0 356x26"));
    CHECK_EQ(rectOf(doc, "x"), std::string("0,26 50x30"));
    CHECK_EQ(rectOf(doc, "y"), std::string("64,30 50x30"));    // After 50 + 10, then its own 4
}

// --- ScrollViewer layout ---

TEST_CASE(scroll_viewer_markup) {
    auto doc = load(R"(
        <Window><StackPanel>
            <ScrollViewer id="plain" />
            <ScrollViewer id="set" vscroll="Disabled" hscroll="VISIBLE" />
            <ScrollViewer id="hidden" vscroll="hidden" hscroll="auto" />
        </StackPanel></Window>)");
    using Bar  = ScrollViewer::ScrollBar;
    auto* plain = doc.getById<ScrollViewer>("plain");
    CHECK(plain->verticalScrollBar() == Bar::Auto && plain->horizontalScrollBar() == Bar::Disabled);
    auto* set = doc.getById<ScrollViewer>("set");
    CHECK(set->verticalScrollBar() == Bar::Disabled && set->horizontalScrollBar() == Bar::Visible);
    auto* hidden = doc.getById<ScrollViewer>("hidden");
    CHECK(hidden->verticalScrollBar() == Bar::Hidden && hidden->horizontalScrollBar() == Bar::Auto);
}

TEST_CASE(scroll_viewer_shows_a_bar_and_scrolls_the_content) {
    auto doc = load(kList);
    layout(doc, 300, 200);
    auto* sv = doc.getById<ScrollViewer>("sv");
    CHECK_EQ(str(sv->viewport()), std::string("0,0 288x200")); // Less the 12 px bar
    CHECK_EQ(str(sv->extent()), std::string("288,500"));
    CHECK_EQ(str(sv->maxOffset()), std::string("0,300"));
    CHECK_EQ(rectOf(doc, "b0"), std::string("0,0 288x50"));

    CHECK(sv->scrollTo(0, 120));
    CHECK_EQ(rectOf(doc, "b0"), std::string("0,-120 288x50"));
    CHECK_EQ(rectOf(doc, "b3"), std::string("0,30 288x50"));
    CHECK(!sv->scrollTo(0, 120)); // Unchanged

    CHECK(sv->scrollTo(50, 1000)); // Clamped; the horizontal axis doesn't scroll
    CHECK_EQ(str(sv->offset()), std::string("0,300"));
    CHECK(sv->scrollBy(0, -400));
    CHECK_EQ(str(sv->offset()), std::string("0,0"));
}

TEST_CASE(scroll_viewer_keeps_its_offset_within_a_new_size) {
    auto doc = load(kList);
    auto* sv = doc.getById<ScrollViewer>("sv");
    sv->scrollTo(0, INT_MAX); // Before the first layout: clamped by it
    layout(doc, 300, 200);
    CHECK_EQ(str(sv->offset()), std::string("0,300"));

    layout(doc, 300, 400); // Taller: less to scroll
    CHECK_EQ(str(sv->offset()), std::string("0,100"));
    CHECK_EQ(rectOf(doc, "b0"), std::string("0,-100 288x50"));

    layout(doc, 300, 600); // Everything fits: no bar, back at the top
    CHECK_EQ(str(sv->offset()), std::string("0,0"));
    CHECK_EQ(str(sv->viewport()), std::string("0,0 300x600"));
    CHECK_EQ(str(sv->extent()), std::string("300,600"));
}

TEST_CASE(scroll_viewer_horizontal_bar_can_make_a_vertical_one_necessary) {
    auto doc = load(R"(
        <Window><ScrollViewer id="sv" hscroll="auto">
            <Button id="wide" text="W" width="500" height="190" />
        </ScrollViewer></Window>)");
    layout(doc, 300, 200);
    auto* sv = doc.getById<ScrollViewer>("sv");
    // 190 fits in 200, but not in the 188 left by the horizontal bar
    CHECK_EQ(str(sv->viewport()), std::string("0,0 288x188"));
    CHECK_EQ(str(sv->extent()), std::string("500,190"));
    CHECK_EQ(str(sv->maxOffset()), std::string("212,2"));
    sv->scrollTo(100, 0);
    CHECK_EQ(rectOf(doc, "wide"), std::string("-100,0 500x190"));
}

TEST_CASE(scroll_viewer_hidden_disabled_and_visible_bars) {
    auto doc = load(R"(
        <Window><StackPanel orientation="horizontal" padding="0" spacing="0">
            <ScrollViewer id="hidden" vscroll="hidden" width="100" height="100">
                <Button id="h" text="H" width="auto" height="300" />
            </ScrollViewer>
            <ScrollViewer id="disabled" vscroll="disabled" width="100" height="100">
                <Button id="d" text="D" width="auto" height="300" valign="top" />
            </ScrollViewer>
            <ScrollViewer id="visible" vscroll="visible" valign="top">
                <Button id="v" text="V" width="50" height="40" />
            </ScrollViewer>
        </StackPanel></Window>)");
    layout(doc, 400, 300);

    auto* hidden = doc.getById<ScrollViewer>("hidden"); // Scrolls, without a bar
    CHECK_EQ(str(hidden->viewport()), std::string("0,0 100x100"));
    CHECK(hidden->scrollTo(0, 50));
    CHECK_EQ(rectOf(doc, "h"), std::string("0,-50 100x300"));

    auto* disabled = doc.getById<ScrollViewer>("disabled"); // The content gets the viewport's size
    CHECK(!disabled->scrollTo(0, 50));
    CHECK_EQ(rectOf(doc, "d"), std::string("100,0 100x100"));

    auto* visible = doc.getById<ScrollViewer>("visible"); // Wants room for its bar
    CHECK_EQ(str(visible->desiredSize()), std::string("62,40"));
    CHECK_EQ(str(visible->viewport()), std::string("200,0 50x40"));
    CHECK_EQ(str(visible->maxOffset()), std::string("0,0"));
}

TEST_CASE(scroll_viewer_brings_rects_into_view) {
    auto doc = load(kList);
    layout(doc, 300, 200);
    auto* sv = doc.getById<ScrollViewer>("sv");
    auto* b5 = doc.getById<Widget>("b5");
    CHECK(sv->bringIntoView(b5->bounds)); // 250..300: its bottom at the viewport's
    CHECK_EQ(str(sv->offset()), std::string("0,100"));
    CHECK(!sv->bringIntoView(b5->bounds)); // Already in view

    CHECK(sv->bringIntoView(doc.getById<Widget>("b1")->bounds)); // Above: its top at the viewport's
    CHECK_EQ(str(sv->offset()), std::string("0,50"));

    CHECK(sv->bringIntoView({0, 100, 288, 400})); // Taller than the viewport: its top
    CHECK_EQ(str(sv->offset()), std::string("0,150"));
}

// --- In a window ---

TEST_CASE(scroll_wheel_scrolls_the_viewer_under_the_pointer) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    CHECK_EQ(str(sv.viewport()), std::string("0,40 288x160"));

    wheel(window, 150, 100, -1.0f); // One notch down
    f.app.processEvents();
    CHECK_EQ(str(sv.offset()), std::string("0,48"));
    // The content moved under the pointer: what is now there is hovered
    // (100 - 40 + 48 = 108, in b2)
    CHECK(window.getById<Button>("b2")->isHovered());

    wheel(window, 150, 20, -1.0f); // Over the header: nothing
    f.app.processEvents();
    CHECK_EQ(str(sv.offset()), std::string("0,48"));

    wheel(window, 150, 100, 3.0f); // Up, past the top
    f.app.processEvents();
    CHECK_EQ(str(sv.offset()), std::string("0,0"));

    wheel(window, 150, 100, -0.25f); // A touchpad's fraction of a notch
    wheel(window, 150, 100, -0.25f);
    f.app.processEvents();
    CHECK_EQ(str(sv.offset()), std::string("0,24"));
}

// The system has turned the amounts around already: "flipped" only says so
TEST_CASE(scroll_wheel_follows_the_systems_natural_scrolling) {
    AppFixture f;
    Window& window   = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    wheel(window, 150, 100, -1.0f, SDL_MOUSEWHEEL_FLIPPED);
    f.app.processEvents();
    CHECK_EQ(str(sv.offset()), std::string("0,48"));
    wheel(window, 150, 100, 0.5f, SDL_MOUSEWHEEL_FLIPPED); // A touchpad's
    f.app.processEvents();
    CHECK_EQ(str(sv.offset()), std::string("0,24"));

    float zoomed = 0;
    sv.onZoom    = [&](float notches, SDL_Point) { zoomed += notches; };
    SDL_SetModState(SDL_KMOD_LCTRL);
    wheel(window, 150, 100, 1.0f, SDL_MOUSEWHEEL_FLIPPED);
    f.app.processEvents();
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK_EQ(zoomed, 1.0f);
}

TEST_CASE(scroll_shift_wheel_scrolls_sideways) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Wide" width="300" height="200" chrome="system">
            <ScrollViewer id="sv" hscroll="auto">
                <Button text="Wide" width="600" height="100" valign="top" />
            </ScrollViewer>
        </Window>)");
    SDL_SetModState(SDL_KMOD_LSHIFT);
    wheel(window, 100, 50, -1.0f);
    f.app.processEvents();
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK_EQ(str(viewer(window).offset()), std::string("48,0"));
}

TEST_CASE(scroll_wheel_goes_to_the_inner_viewer_until_it_reaches_its_end) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Nested" width="300" height="200" chrome="system">
            <ScrollViewer id="outer">
                <StackPanel padding="0" spacing="0">
                    <ScrollViewer id="inner" height="100">
                        <Button text="Inner" width="auto" height="150" />
                    </ScrollViewer>
                    <Button text="Outer" width="auto" height="400" />
                </StackPanel>
            </ScrollViewer>
        </Window>)");
    ScrollViewer& outer = viewer(window, "outer");
    ScrollViewer& inner = viewer(window, "inner");

    wheel(window, 100, 50, -1.0f);
    f.app.processEvents();
    CHECK_EQ(inner.offset().y, 48);
    CHECK_EQ(outer.offset().y, 0);

    wheel(window, 100, 50, -1.0f); // The inner one reaches its end
    f.app.processEvents();
    CHECK_EQ(inner.offset().y, 50);
    CHECK_EQ(outer.offset().y, 0);

    wheel(window, 100, 50, -1.0f); // Then the outer one scrolls
    f.app.processEvents();
    CHECK_EQ(inner.offset().y, 50);
    CHECK_EQ(outer.offset().y, 48);

    wheel(window, 100, 150, 1.0f); // Below the inner one: only the outer
    f.app.processEvents();
    CHECK_EQ(outer.offset().y, 0);
    CHECK_EQ(inner.offset().y, 50);
}

TEST_CASE(scroll_content_out_of_view_takes_no_clicks) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    int clicks = 0;
    countClicks(window, clicks);
    viewer(window).scrollTo(0, 30); // b0 is at 10..60, its top 30 px hidden above the viewport
    f.app.processEvents();

    click(window, 150, 20); // Over the header, where b0's hidden part is
    f.app.processEvents();
    CHECK_EQ(clicks, 0);
    CHECK(window.focusedWidget() == nullptr);

    click(window, 150, 50); // Its visible part
    f.app.processEvents();
    CHECK_EQ(clicks, 1);
    CHECK(window.focusedWidget() == window.getById<Widget>("b0"));
    CHECK_EQ(viewer(window).offset().y, 30); // A click doesn't scroll the focus into view

    motion(window, 294, 100); // Over the bar: nothing in the content is hovered
    f.app.processEvents();
    for (int i = 0; i < 10; ++i) CHECK(!window.getById<Button>("b" + std::to_string(i))->isHovered());
}

TEST_CASE(scroll_bar_track_pages_and_thumb_drags) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    int clicks = 0;
    countClicks(window, clicks);
    // Track 42..198 (156 px), thumb 156 * 160 / 500 = 49 px at the top: 42..91

    click(window, 294, 150); // The track below the thumb: a page down
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 112); // 160 less a 48 px step

    click(window, 294, 45); // Above the thumb: a page up
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 0);

    // The thumb travels 107 px for the 340 px of offset
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, 294, 60);
    motion(window, 294, 60 + 107);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 340);
    motion(window, 150, 60 + 53); // Away from the bar, the drag goes on
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 168);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, 150, 60 + 53);
    motion(window, 150, 60);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 168);
    CHECK_EQ(clicks, 0);
}

TEST_CASE(scroll_bar_range_decides_whether_the_bar_shows) {
    auto doc = load(R"(
        <Window><StackPanel orientation="horizontal" padding="0" spacing="0">
            <ScrollViewer id="auto" width="100" height="100">
                <Button id="a" text="A" width="auto" height="40" />
            </ScrollViewer>
            <ScrollViewer id="tall" width="100" height="100">
                <Button id="t" text="T" width="auto" height="300" />
            </ScrollViewer>
            <ScrollViewer id="visible" vscroll="visible" width="100" height="100">
                <Button id="v" text="V" width="auto" height="40" />
            </ScrollViewer>
            <ScrollViewer id="hidden" vscroll="hidden" width="100" height="100">
                <Button id="h" text="H" width="auto" height="40" />
            </ScrollViewer>
        </StackPanel></Window>)");
    layout(doc, 400, 100);
    auto* fits = doc.getById<ScrollViewer>("auto");
    CHECK_EQ(str(fits->viewport()), std::string("0,0 100x100"));

    // Under Auto, a bar while the page is less than the range, though the content fits
    fits->setVerticalBarRange(ScrollViewer::BarRange{0, 10, 5});
    layout(doc, 400, 100);
    CHECK_EQ(str(fits->viewport()), std::string("0,0 88x100"));
    CHECK_EQ(rectOf(doc, "a"), std::string("0,0 88x40")); // Beside the bar
    CHECK_EQ(str(fits->maxOffset()), std::string("0,0"));
    fits->setVerticalBarRange(ScrollViewer::BarRange{0, 10, 10});
    layout(doc, 400, 100);
    CHECK_EQ(str(fits->viewport()), std::string("0,0 100x100"));
    fits->setVerticalBarRange(ScrollViewer::BarRange{0, 10, 5});
    fits->setVerticalBarRange(std::nullopt); // The content's offset again
    layout(doc, 400, 100);
    CHECK_EQ(str(fits->viewport()), std::string("0,0 100x100"));
    CHECK(!fits->verticalBarRange());

    // Taller content with a range that fits: no bar, but the content still scrolls
    auto* tall = doc.getById<ScrollViewer>("tall");
    tall->setVerticalBarRange(ScrollViewer::BarRange{0, 3, 5});
    layout(doc, 400, 100);
    CHECK_EQ(str(tall->viewport()), std::string("100,0 100x100"));
    CHECK(tall->scrollTo(0, 50));
    CHECK_EQ(rectOf(doc, "t"), std::string("100,-50 100x300"));

    // Visible always has a bar; Hidden never does
    auto* visible = doc.getById<ScrollViewer>("visible");
    auto* hidden  = doc.getById<ScrollViewer>("hidden");
    visible->setVerticalBarRange(ScrollViewer::BarRange{0, 3, 5});
    hidden->setVerticalBarRange(ScrollViewer::BarRange{0, 10, 5});
    layout(doc, 400, 100);
    CHECK_EQ(str(visible->viewport()), std::string("200,0 88x100"));
    CHECK_EQ(str(hidden->viewport()), std::string("300,0 100x100"));
}

TEST_CASE(scroll_bar_range_reports_where_the_bar_moves) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    int clicks = 0;
    countClicks(window, clicks);
    std::vector<double> moves;
    bool follow = true; // The app sets each position it is told
    sv.onVerticalBarMoved = [&](double position) {
        moves.push_back(position);
        if (follow) sv.setVerticalBarRange(ScrollViewer::BarRange{position, 1000, 100});
    };
    sv.setVerticalBarRange(ScrollViewer::BarRange{0, 1000, 100});
    window.updateLayout();
    CHECK_EQ(str(sv.viewport()), std::string("0,40 288x160"));
    // Track 42..198 (156 px); the thumb is 156 * 100 / 1000 = 15, at least 24
    // px, so it travels 132 px: at the top, 42..66

    click(window, 294, 150); // The track below the thumb: a page down
    f.app.processEvents();
    CHECK_EQ(moves.size(), size_t(1));
    CHECK_EQ(moves.back(), 100.0);
    CHECK_EQ(sv.offset().y, 0); // The content didn't move

    // The thumb is now at 42 + 132 * 100 / 900 = 56: above it pages up
    click(window, 294, 50);
    f.app.processEvents();
    CHECK_EQ(moves.size(), size_t(2));
    CHECK_EQ(moves.back(), 0.0);
    click(window, 294, 41); // Above the thumb at the top: nothing to report
    f.app.processEvents();
    CHECK_EQ(moves.size(), size_t(2));

    // Dragging: 66 px is half the travel
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, 294, 50);
    motion(window, 294, 50 + 66);
    f.app.processEvents();
    CHECK_EQ(moves.size(), size_t(3));
    CHECK_EQ(moves.back(), 450.0);
    motion(window, 150, 50 + 500); // Past the end, away from the bar: clamped
    motion(window, 150, 50 + 600); // No further: not reported again
    f.app.processEvents();
    CHECK_EQ(moves.size(), size_t(4));
    CHECK_EQ(moves.back(), 900.0);

    // An app that keeps its own position: each new place is still reported once
    follow = false;
    motion(window, 150, 50 + 33);
    motion(window, 150, 50 + 33);
    f.app.processEvents();
    CHECK_EQ(moves.size(), size_t(5));
    CHECK_EQ(moves.back(), 225.0);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, 150, 50 + 33);
    f.app.processEvents();
    CHECK_EQ(sv.verticalBarRange()->position, 900.0);
    CHECK_EQ(sv.offset().y, 0);

    // The wheel still scrolls the content
    wheel(window, 150, 100, -1.0f);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 48);
    CHECK_EQ(moves.size(), size_t(5));
    CHECK_EQ(clicks, 0);
}

TEST_CASE(scroll_keys_go_to_the_viewers_around_the_focus) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    int keys = 0;
    window.onKeyDown = [&keys](const SDL_KeyboardEvent&) {
        ++keys;
        return true;
    };

    // Nothing focused: the first scroll viewer
    tap(window, SDLK_PAGEDOWN);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 112);
    tap(window, SDLK_END);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 340);
    tap(window, SDLK_DOWN); // At the end: the key goes on to onKeyDown
    f.app.processEvents();
    CHECK_EQ(keys, 1);
    tap(window, SDLK_HOME);
    tap(window, SDLK_DOWN);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 48);
    tap(window, SDLK_UP, SDL_KMOD_LALT); // Alt+arrows are left alone
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 48);
    CHECK_EQ(keys, 2);

    // A focused button doesn't use the arrows
    window.setFocus(window.getById<Widget>("b2")); // In view: doesn't scroll
    CHECK_EQ(sv.offset().y, 48);
    tap(window, SDLK_DOWN);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 96);
    CHECK_EQ(keys, 2); // Used by the scroll viewer, not passed on
}

TEST_CASE(scroll_keys_the_focused_widget_uses_dont_scroll) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Box" width="300" height="200" chrome="system">
            <ScrollViewer id="sv">
                <StackPanel padding="0" spacing="0">
                    <TextBox id="txt" text="Hello" />
                    <Button text="Tall" width="auto" height="400" />
                </StackPanel>
            </ScrollViewer>
        </Window>)");
    window.setFocus(window.getById<Widget>("txt"));
    tap(window, SDLK_END); // Moves the caret
    f.app.processEvents();
    CHECK_EQ(viewer(window).offset().y, 0);
    tap(window, SDLK_PAGEDOWN); // Not used by text boxes
    f.app.processEvents();
    CHECK_EQ(viewer(window).offset().y, 152); // The 200 px viewport less a 48 px step
}

TEST_CASE(scroll_keys_go_to_an_overridden_scroll_by_key_even_when_focused) {
    // A focusable page view that turns Home into a page down and leaves End alone
    class PageView : public ScrollViewer {
    public:
        bool acceptsFocus() const override { return true; }
        bool scrollByKey(const SDL_KeyboardEvent& key) override {
            if (key.key == SDLK_HOME) return key.down && scrollBy(0, 100);
            if (key.key == SDLK_END) return false;
            return ScrollViewer::scrollByKey(key);
        }
    };
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Pages" width="300" height="200" chrome="system"><Grid id="root" /></Window>)");
    auto view   = std::make_unique<PageView>();
    PageView* v = view.get();
    v->addChild(std::make_unique<Button>("Tall", 100, 1000));
    window.getById<Widget>("root")->addChild(std::move(view));
    window.updateLayout();
    int keys = 0;
    window.onKeyDown = [&keys](const SDL_KeyboardEvent&) {
        ++keys;
        return true;
    };

    window.setFocus(v);
    tap(window, SDLK_DOWN);
    f.app.processEvents();
    CHECK_EQ(v->offset().y, 48);
    tap(window, SDLK_HOME);
    f.app.processEvents();
    CHECK_EQ(v->offset().y, 148);
    tap(window, SDLK_END); // Passed on
    f.app.processEvents();
    CHECK_EQ(v->offset().y, 148);
    CHECK_EQ(keys, 1);
}

TEST_CASE(scroll_tab_brings_the_focus_into_view) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    for (int i = 0; i < 5; ++i) tap(window, SDLK_TAB);
    f.app.processEvents();
    Widget* b4 = window.getById<Widget>("b4");
    CHECK(window.focusedWidget() == b4);
    // b4 is at 240..290 in the window; shown with 4 px of room below it
    CHECK_EQ(sv.offset().y, 94);
    CHECK_EQ(b4->bounds.y + b4->bounds.h, 196);

    for (int i = 0; i < 4; ++i) tap(window, SDLK_TAB, SDL_KMOD_LSHIFT);
    f.app.processEvents();
    CHECK(window.focusedWidget() == window.getById<Widget>("b0"));
    CHECK_EQ(sv.offset().y, 0);

    window.setFocus(window.getById<Widget>("b9")); // From code too
    CHECK_EQ(sv.offset().y, 340);
}

TEST_CASE(scroll_nested_viewers_both_bring_the_focus_into_view) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Nested" width="300" height="200" chrome="system">
            <ScrollViewer id="outer">
                <StackPanel padding="0" spacing="0">
                    <Button text="Top" width="auto" height="300" />
                    <ScrollViewer id="inner" height="100">
                        <StackPanel padding="0" spacing="0">
                            <Button text="Spacer" width="auto" height="200" tabstop="false" />
                            <Button id="deep" text="Deep" width="auto" height="40" />
                        </StackPanel>
                    </ScrollViewer>
                </StackPanel>
            </ScrollViewer>
        </Window>)");
    Widget* deep = window.getById<Widget>("deep");
    window.setFocus(deep);
    const SDL_Rect& inner = viewer(window, "inner").viewport();
    CHECK(deep->bounds.y >= inner.y && deep->bounds.y + deep->bounds.h <= inner.y + inner.h);
    CHECK(inner.y >= 0 && inner.y + inner.h <= 200);
    CHECK_EQ(viewer(window, "inner").offset().y, 140); // Its end: 240 - 100
    CHECK_EQ(viewer(window, "outer").offset().y, 200); // Its end: the inner viewer's bottom, 300 + 100, at 200
}

TEST_CASE(scroll_focus_leaves_a_widget_that_fills_the_view) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Pages" width="300" height="200" chrome="system">
            <ScrollViewer id="sv">
                <StackPanel padding="0" spacing="0">
                    <Button id="top" text="Top" width="auto" height="100" />
                    <Button id="pages" text="Pages" width="auto" height="1000" />
                </StackPanel>
            </ScrollViewer>
        </Window>)");
    window.updateLayout();
    ScrollViewer& sv = viewer(window);
    Widget* pages    = window.getById<Widget>("pages");

    sv.scrollTo(0, 500); // In the middle of the pages
    CHECK(window.setFocus(pages));
    CHECK_EQ(sv.offset().y, 500);

    // Not filling the view: its top, with the room for the focus ring
    window.setFocus(window.getById<Widget>("top"));
    CHECK_EQ(sv.offset().y, 0);
    sv.scrollTo(0, 50); // Part of Top still in view
    window.setFocus(pages);
    CHECK_EQ(sv.offset().y, 96);
}

// --- ClipScope ---

// --- Scroll notifications, layout on demand and zooming ---

TEST_CASE(scroll_viewer_reports_every_offset_change) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    std::vector<std::string> seen;
    sv.onScrolled = [&] { seen.push_back(str(sv.offset())); };

    wheel(window, 150, 100, -1.0f);
    f.app.processEvents();
    tap(window, SDLK_DOWN); // Nothing focused: the window's first scroll viewer
    f.app.processEvents();
    click(window, 294, 190); // The track below the thumb: a page down
    f.app.processEvents();
    CHECK_EQ(seen.size(), size_t{3});
    if (seen.size() == 3) {
        CHECK_EQ(seen[0], std::string("0,48"));
        CHECK_EQ(seen[1], std::string("0,96"));
        CHECK_EQ(seen[2], std::string("0,208"));
    }

    // From code, at once; nothing when the offset stays
    seen.clear();
    CHECK(sv.scrollTo(0, 10));
    CHECK_EQ(seen.size(), size_t{1});
    CHECK(!sv.scrollTo(0, 10));
    CHECK(sv.bringIntoView(window.getById<Button>("b9")->bounds));
    CHECK_EQ(seen.size(), size_t{2});
    CHECK_EQ(seen.back(), std::string("0,340"));
    CHECK(!sv.scrollTo(0, INT_MAX)); // Already at the bottom
    CHECK_EQ(seen.size(), size_t{2});
}

TEST_CASE(scroll_viewer_reports_a_layout_clamping_its_offset_once_laid_out) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    auto* header     = window.getById<velo::Label>("header");
    sv.scrollTo(0, INT_MAX);

    // The callback sees the new layout and may change widgets, which are laid
    // out again before the window repaints
    int calls = 0;
    SDL_Point most = {0, 0};
    sv.onScrolled = [&] {
        ++calls;
        most = sv.maxOffset();
        header->setText("Scrolled to " + std::to_string(sv.offset().y) + " of a longer header");
    };
    const int before = header->desiredSize().x;
    window.getById<Button>("b9")->setHeight(10); // 40 px less content: at most 300
    f.app.processEvents();
    CHECK_EQ(calls, 1);
    CHECK_EQ(str(sv.offset()), std::string("0,300"));
    CHECK_EQ(str(most), std::string("0,300"));
    CHECK(header->desiredSize().x > before);
    CHECK_EQ(header->getText(), std::string("Scrolled to 300 of a longer header"));

    // One that removes a widget and lays out again: the window lays out for
    // its changes and raises the next clamp
    int later = 0;
    bool removed = false;
    sv.onScrolled = [&] {
        ++later;
        auto* list = window.getById<velo::StackPanel>("list");
        if (!removed) {
            removed = true;
            list->removeChild(*window.getById<Button>("b9")); // 10 px
            window.updateLayout();
        }
    };
    window.getById<Button>("b8")->setHeight(10); // At most 260, then 250
    f.app.processEvents();
    CHECK_EQ(later, 2);
    CHECK_EQ(sv.offset().y, 250);
    CHECK(window.getById<Button>("b9") == nullptr);
}

TEST_CASE(update_layout_lets_scroll_to_pass_the_old_maximum) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    sv.scrollTo(0, 500);
    CHECK_EQ(sv.offset().y, 340); // The extent from the last layout

    // Zooming in: the content grows to 700 px, which the viewer doesn't know yet
    window.getById<Button>("b0")->setHeight(250);
    sv.scrollTo(0, 500);
    CHECK_EQ(sv.offset().y, 340);
    window.updateLayout();
    CHECK_EQ(sv.extent().y, 700);
    CHECK_EQ(window.getById<Button>("b1")->bounds.y, 40 + 250 - 340); // Fresh bounds
    CHECK(sv.scrollTo(0, 500));
    CHECK_EQ(sv.offset().y, 500);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 500);

    window.updateLayout(); // Nothing pending: nothing happens
    CHECK_EQ(sv.offset().y, 500);
}

TEST_CASE(ctrl_wheel_zooms_instead_of_scrolling) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    float zoomed   = 0;
    SDL_Point at   = {0, 0};
    sv.onZoom = [&](float notches, SDL_Point where) {
        zoomed += notches;
        at = where;
    };
    SDL_SetModState(SDL_KMOD_LCTRL);
    wheel(window, 150, 100, 1.0f); // Away from you: zoom in
    wheel(window, 150, 100, -0.5f);
    wheel(window, 150, 20, 1.0f); // Over the header: nothing
    f.app.processEvents();
    CHECK_EQ(zoomed, 0.5f);
    CHECK_EQ(str(at), std::string("150,100"));
    CHECK_EQ(sv.offset().y, 0);

    sv.onZoom = nullptr; // Without it, Ctrl+wheel scrolls
    wheel(window, 150, 100, -1.0f);
    f.app.processEvents();
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK_EQ(sv.offset().y, 48);
}

TEST_CASE(ctrl_wheel_goes_to_the_innermost_viewer_that_zooms) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Nested" width="300" height="200" chrome="system">
            <ScrollViewer id="outer">
                <StackPanel padding="0" spacing="0">
                    <ScrollViewer id="inner" height="100">
                        <Button text="Inner" width="auto" height="150" />
                    </ScrollViewer>
                    <Button text="Outer" width="auto" height="400" />
                </StackPanel>
            </ScrollViewer>
        </Window>)");
    ScrollViewer& outer = viewer(window, "outer");
    ScrollViewer& inner = viewer(window, "inner");
    int outerZooms = 0, innerZooms = 0;
    outer.onZoom = [&](float, SDL_Point) { ++outerZooms; };

    SDL_SetModState(SDL_KMOD_LCTRL);
    wheel(window, 100, 50, -1.0f); // Over the inner one, which doesn't zoom: the outer one does
    f.app.processEvents();
    CHECK_EQ(outerZooms, 1);
    CHECK_EQ(inner.offset().y, 0);

    inner.onZoom = [&](float, SDL_Point) { ++innerZooms; };
    wheel(window, 100, 50, -1.0f);
    wheel(window, 100, 150, -1.0f); // Below it
    f.app.processEvents();
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK_EQ(innerZooms, 1);
    CHECK_EQ(outerZooms, 2);
    CHECK_EQ(outer.offset().y, 0);
}

// --- Smooth scrolling ---

namespace {

// Runs the glide's frames one after another, as fast as they come due;
// returns how many it took (at most 100)
int settle(ScrollViewer& sv) {
    int frames = 0;
    for (; sv.nextTick() && frames < 100; ++frames) sv.tick(sv.nextTick());
    return frames;
}

// Runs the event loop in real time until the glide ends, or a second passes:
// the window must tick the scroll viewer itself
void runUntilStill(velo::Application& app, const ScrollViewer& sv) {
    const Uint64 until = SDL_GetTicks() + 1000;
    do {
        SDL_Delay(2);
        app.processEvents();
    } while (sv.nextTick() && SDL_GetTicks() < until);
}

} // namespace

TEST_CASE(scroll_wheel_notches_glide_and_add_up) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    CHECK(!sv.smoothScrolling()); // Off unless asked for: the wheel jumps
    wheel(window, 150, 100, -1.0f);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 48);
    sv.scrollTo(0, 0);
    sv.setSmoothScrolling(true);

    wheel(window, 150, 100, -1.0f);
    f.app.processEvents();
    CHECK_EQ(sv.targetOffset().y, 48);
    CHECK(sv.offset().y > 0); // The first frame shows at once
    CHECK(sv.offset().y < 48);
    CHECK(sv.nextTick() != 0);

    wheel(window, 150, 100, -1.0f); // A notch on the way goes on from where it is going
    f.app.processEvents();
    CHECK_EQ(sv.targetOffset().y, 96);
    const int frames = settle(sv);
    CHECK(frames <= 12); // ~120 ms at 60 Hz
    CHECK_EQ(sv.offset().y, 96);
    CHECK_EQ(sv.nextTick(), Uint64{0});

    wheel(window, 150, 100, 1.0f);
    f.app.processEvents();
    runUntilStill(f.app, sv);
    CHECK_EQ(sv.offset().y, 48);
    CHECK_EQ(sv.nextTick(), Uint64{0});
}

TEST_CASE(scroll_smooth_scroll_time_sets_how_long_a_glide_takes) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    sv.setSmoothScrolling(true);
    auto framesFor = [&](int ms) {
        sv.scrollTo(0, 0);
        sv.setSmoothScrollTime(ms);
        wheel(window, 150, 100, -1.0f);
        f.app.processEvents(); // The first frame
        const int frames = 1 + settle(sv);
        CHECK_EQ(sv.offset().y, 48);
        return frames;
    };
    // At 60 Hz, 16 ms a frame
    const int snappy = framesFor(50), normal = framesFor(120), soft = framesFor(400);
    CHECK(snappy <= 4);
    CHECK(normal >= 6 && normal <= 9);
    CHECK(soft >= 22 && soft <= 27);
}

TEST_CASE(scroll_step_sets_how_far_notches_and_keys_go) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    CHECK_EQ(sv.scrollStep(), ScrollViewer::kDefaultStep);
    sv.setScrollStep(20);

    wheel(window, 150, 100, -1.0f);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 20);
    tap(window, SDLK_DOWN);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 40);
    wheel(window, 150, 100, -0.25f); // A touchpad's fraction of a notch speeds up with it
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 45);
    tap(window, SDLK_PAGEDOWN); // A page less a step
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 185);

    sv.setScrollStep(120); // A page less a step, but at least half a page
    tap(window, SDLK_PAGEUP);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 105);

    auto doc = load(R"(<Window><ScrollViewer id="sv" scrollstep="120" /></Window>)");
    ScrollViewer* fromMarkup = doc.getById<ScrollViewer>("sv");
    CHECK_EQ(fromMarkup->scrollStep(), 120);
    bool rejected = false; // Out of range in markup is an error; from code it is clamped
    try {
        load(R"(<Window><ScrollViewer scrollstep="0" /></Window>)");
    } catch (const velo::MarkupError&) {
        rejected = true;
    }
    CHECK(rejected);
    fromMarkup->setScrollStep(0);
    CHECK_EQ(fromMarkup->scrollStep(), ScrollViewer::kMinStep);
    fromMarkup->setScrollStep(5000);
    CHECK_EQ(fromMarkup->scrollStep(), ScrollViewer::kMaxStep);
}

TEST_CASE(scroll_glide_reports_each_frame) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    sv.setSmoothScrolling(true);
    std::vector<int> seen;
    sv.onScrolled = [&] { seen.push_back(sv.offset().y); };

    wheel(window, 150, 100, -1.0f);
    f.app.processEvents();
    settle(sv);
    CHECK(seen.size() > 2);
    CHECK(std::is_sorted(seen.begin(), seen.end()));
    if (!seen.empty()) CHECK_EQ(seen.back(), 48);
}

TEST_CASE(scroll_keys_track_and_focus_glide) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    sv.setSmoothScrolling(true);

    tap(window, SDLK_PAGEDOWN); // Nothing focused: the first scroll viewer
    f.app.processEvents();
    CHECK_EQ(sv.targetOffset().y, 112);
    CHECK(sv.offset().y < 112);
    tap(window, SDLK_END); // From where it is going
    f.app.processEvents();
    CHECK_EQ(sv.targetOffset().y, 340);
    settle(sv);
    CHECK_EQ(sv.offset().y, 340);

    tap(window, SDLK_HOME);
    f.app.processEvents();
    settle(sv);
    CHECK_EQ(sv.offset().y, 0);

    click(window, 294, 190); // The track below the thumb: a page down
    f.app.processEvents();
    CHECK_EQ(sv.targetOffset().y, 112);
    settle(sv);
    CHECK_EQ(sv.offset().y, 112);
    sv.scrollTo(0, 0);

    for (int i = 0; i < 5; ++i) tap(window, SDLK_TAB);
    f.app.processEvents();
    Widget* b4 = window.getById<Widget>("b4");
    CHECK(window.focusedWidget() == b4);
    CHECK_EQ(sv.targetOffset().y, 94); // As without gliding
    settle(sv);
    CHECK_EQ(b4->bounds.y + b4->bounds.h, 196);
}

TEST_CASE(scroll_glide_stops_for_a_jump) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    sv.setSmoothScrolling(true);

    tap(window, SDLK_END);
    f.app.processEvents();
    CHECK(sv.nextTick() != 0);
    CHECK(sv.scrollTo(0, 10));
    CHECK_EQ(sv.offset().y, 10);
    CHECK_EQ(sv.targetOffset().y, 10);
    CHECK_EQ(sv.nextTick(), Uint64{0});

    // Smooth from code glides; scrollBy from where it is going
    CHECK(sv.scrollTo(0, 100, ScrollViewer::Scroll::Smooth));
    CHECK(sv.scrollBy(0, 50, ScrollViewer::Scroll::Smooth));
    CHECK_EQ(sv.targetOffset().y, 150);
    CHECK(!sv.scrollBy(0, 0, ScrollViewer::Scroll::Smooth));

    // Turning smooth scrolling off jumps to where it was going
    sv.setSmoothScrolling(false);
    CHECK_EQ(sv.offset().y, 150);
    CHECK_EQ(sv.nextTick(), Uint64{0});
}

TEST_CASE(scroll_touchpads_and_smooth_scrolling_off_jump) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer& sv = viewer(window);
    sv.setSmoothScrolling(true);

    wheel(window, 150, 100, -0.25f); // A touchpad's fractions of a notch
    wheel(window, 150, 100, -0.25f);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 24);
    CHECK_EQ(sv.nextTick(), Uint64{0});

    sv.setSmoothScrolling(false);
    wheel(window, 150, 100, -1.0f);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 72);
    CHECK_EQ(sv.nextTick(), Uint64{0});

    auto doc = load(R"(
        <Window><StackPanel>
            <ScrollViewer id="plain" />
            <ScrollViewer id="smooth" smoothscroll="true" smoothscrolltime="250" />
        </StackPanel></Window>)");
    ScrollViewer* plain = doc.getById<ScrollViewer>("plain");
    CHECK(!plain->smoothScrolling()); // Off unless asked for
    CHECK_EQ(plain->smoothScrollTime(), ScrollViewer::kDefaultSmoothScrollTime);
    CHECK(doc.getById<ScrollViewer>("smooth")->smoothScrolling());
    CHECK_EQ(doc.getById<ScrollViewer>("smooth")->smoothScrollTime(), 250);
    bool rejected = false; // Out of range in markup is an error; from code it is clamped
    try {
        load(R"(<Window><ScrollViewer smoothscrolltime="5" /></Window>)");
    } catch (const velo::MarkupError&) {
        rejected = true;
    }
    CHECK(rejected);
    plain->setSmoothScrollTime(5);
    CHECK_EQ(plain->smoothScrollTime(), ScrollViewer::kMinSmoothScrollTime);
    plain->setSmoothScrollTime(5000);
    CHECK_EQ(plain->smoothScrollTime(), ScrollViewer::kMaxSmoothScrollTime);
    f.app.setAnimations(false); // Overrides the system's setting
    CHECK(!f.app.animations());
    f.app.setAnimations(true);
    CHECK(f.app.animations());
}

TEST_CASE(scroll_glide_hands_the_wheel_on_from_where_it_is_going) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& window = f.app.createWindow(R"(
        <Window title="Nested" width="300" height="200" chrome="system">
            <ScrollViewer id="outer">
                <StackPanel padding="0" spacing="0">
                    <ScrollViewer id="inner" height="100">
                        <Button text="Inner" width="auto" height="150" />
                    </ScrollViewer>
                    <Button text="Outer" width="auto" height="400" />
                </StackPanel>
            </ScrollViewer>
        </Window>)");
    ScrollViewer& outer = viewer(window, "outer");
    ScrollViewer& inner = viewer(window, "inner");
    outer.setSmoothScrolling(true);
    inner.setSmoothScrolling(true);

    wheel(window, 100, 50, -1.0f);
    wheel(window, 100, 50, -1.0f); // Up to the inner one's end
    f.app.processEvents();
    CHECK_EQ(inner.targetOffset().y, 50);
    CHECK(inner.offset().y < 50); // Still on its way, but going no further
    wheel(window, 100, 50, -1.0f);
    f.app.processEvents();
    CHECK_EQ(inner.targetOffset().y, 50);
    CHECK_EQ(outer.targetOffset().y, 48);
}

TEST_CASE(scroll_glide_survives_leaving_the_tree) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& window = f.app.createWindow(kWindow);
    ScrollViewer* sv = &viewer(window);
    sv->setSmoothScrolling(true);
    Widget* grid     = sv->parent();

    // Out of the tree mid-glide, and back: it goes on
    tap(window, SDLK_END);
    f.app.processEvents();
    std::unique_ptr<Widget> removed = grid->removeChild(*sv);
    f.app.processEvents();
    grid->addChild(std::move(removed));
    f.app.processEvents();
    runUntilStill(f.app, *sv);
    CHECK_EQ(sv->offset().y, 340);
    CHECK_EQ(sv->nextTick(), Uint64{0});

    // onScrolled removes it mid-glide: the window lets go of it
    tap(window, SDLK_HOME);
    sv->onScrolled = [&] {
        if (!removed) removed = grid->removeChild(*sv);
    };
    f.app.processEvents();
    CHECK(removed != nullptr);
    f.app.processEvents();
    removed.reset(); // Destroyed while it was gliding
    f.app.processEvents();

    // Destroyed with its window mid-glide
    Window& other = f.app.createWindow(kWindow);
    viewer(other).setSmoothScrolling(true);
    tap(other, SDLK_END);
    f.app.processEvents();
    CHECK(viewer(other).nextTick() != 0);
    other.close();
    f.app.processEvents();
}

TEST_CASE(clip_scopes_nest_and_restore) {
    SDL_Surface* surface   = SDL_CreateSurface(100, 100, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(surface);
    CHECK(renderer != nullptr);
    if (!renderer) return;
    SDL_Rect clip;
    {
        velo::ClipScope outer(renderer, {10, 10, 50, 50});
        {
            velo::ClipScope inner(renderer, {40, 40, 50, 50});
            SDL_GetRenderClipRect(renderer, &clip);
            CHECK_EQ(str(clip), std::string("40,40 20x20"));
            CHECK(!inner.empty());
            velo::ClipScope apart(renderer, {80, 80, 10, 10}); // Outside the clip
            CHECK(apart.empty());
        }
        SDL_GetRenderClipRect(renderer, &clip);
        CHECK_EQ(str(clip), std::string("10,10 50x50"));
    }
    CHECK(!SDL_RenderClipEnabled(renderer));
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
}
