// Dragging tabs between windows: tearing a tab off into a window made for it,
// dropping it onto another window's strip, cancelling with Esc, and the only
// tab of a window moving its whole window. Runs SDL's offscreen "dummy" video
// driver, where the drag takes the pointer to be at the event's coordinates
// plus its window's position (see docs/testing.md).
#include <velo/Application.h>
#include <velo/TabControl.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>
#include <vector>

using velo::Button;
using velo::TabControl;
using velo::Window;
using velo::WindowPlacement;
using namespace sdltest;

namespace {

std::string tabWindow(const char* title, const std::vector<const char*>& tabs, const char* attributes = "") {
    std::string markup = std::string(R"(<Window title=")") + title + R"(" width="500" height="300">
        <TabControl id="tabs" allowreorder="true" allowtearoff="true" draggroup="docs" )" + attributes + ">";
    for (const char* header : tabs) markup += std::string(R"(<TabItem header=")") + header + R"("><Button text="x" /></TabItem>)";
    return markup + "</TabControl></Window>";
}

WindowPlacement at(int x, int y) {
    WindowPlacement place;
    place.position = SDL_Point{x, y};
    return place;
}

TabControl& tabsOf(Window& window) { return *window.getById<TabControl>("tabs"); }

std::string headers(const TabControl& tabs) {
    std::string out;
    for (int i = 0; i < tabs.tabCount(); ++i) out += (i ? "|" : "") + tabs.tab(i)->header();
    return out;
}

SDL_Point positionOf(Window& window) {
    SDL_Point p;
    SDL_GetWindowPosition(window.sdlWindow(), &p.x, &p.y);
    return p;
}

// The center of a tab, on the screen
SDL_Point tabOnScreen(Window& window, int index) {
    const SDL_Rect r = tabsOf(window).tabRect(index);
    const SDL_Point p = positionOf(window);
    return {p.x + r.x + r.w / 2, p.y + r.y + r.h / 2};
}

SDL_Point offset(SDL_Point p, int dx, int dy) { return {p.x + dx, p.y + dy}; }

bool hidden(Window& window) { return (SDL_GetWindowFlags(window.sdlWindow()) & SDL_WINDOW_HIDDEN) != 0; }

// Input to the window the drag began in, which keeps the mouse
struct Pointer {
    AppFixture& f;
    Window& input;

    SDL_Point local(SDL_Point screen) const {
        const SDL_Point p = positionOf(input);
        return {screen.x - p.x, screen.y - p.y};
    }
    void press(SDL_Point screen) {
        const SDL_Point l = local(screen);
        mouseButton(input, SDL_EVENT_MOUSE_BUTTON_DOWN, l.x, l.y);
        f.app.processEvents();
    }
    void moveTo(SDL_Point screen) {
        const SDL_Point l = local(screen);
        SDL_Event e{};
        e.type            = SDL_EVENT_MOUSE_MOTION;
        e.motion.windowID = idOf(input);
        e.motion.state    = SDL_BUTTON_LMASK;
        e.motion.x        = static_cast<float>(l.x);
        e.motion.y        = static_cast<float>(l.y);
        push(e);
        f.app.processEvents();
    }
    void release(SDL_Point screen) {
        const SDL_Point l = local(screen);
        mouseButton(input, SDL_EVENT_MOUSE_BUTTON_UP, l.x, l.y);
        f.app.processEvents();
    }
};

// Records the callbacks of a tab control
struct Calls {
    std::vector<std::string> log;
    void watch(TabControl& tabs, const std::string& name) {
        tabs.onTabMovedOut = [this, name](int i) { log.push_back(name + " out " + std::to_string(i)); };
        tabs.onTabMovedIn  = [this, name](int i) { log.push_back(name + " in " + std::to_string(i)); };
        tabs.onTabMoved    = [this, name](int a, int b) {
            log.push_back(name + " moved " + std::to_string(a) + ">" + std::to_string(b));
        };
    }
    std::string str() const {
        std::string out;
        for (const auto& entry : log) out += (out.empty() ? "" : ", ") + entry;
        return out;
    }
};

// onTabTearOff making a window with an empty tab control of the group
struct Maker {
    AppFixture& f;
    Window* made    = nullptr;
    int asked       = 0;
    int index       = -1;
    bool closed     = false;
    bool refuse     = false;
    void serve(TabControl& tabs) {
        tabs.onTabTearOff = [this](int i, SDL_Point screen) -> Window* {
            ++asked;
            index = i;
            if (refuse) return nullptr;
            WindowPlacement place = at(screen.x, screen.y);
            place.size            = SDL_Point{400, 250};
            made                  = &f.app.createWindow(tabWindow("Made", {}), place);
            made->onClosed        = [this] { closed = true; };
            return made;
        };
    }
};

} // namespace

TEST_CASE(tearing_a_tab_off_moves_it_into_a_window_that_follows_the_pointer) {
    AppFixture f;
    Window& source = f.app.createWindow(tabWindow("Source", {"One", "Two", "Three"}), at(100, 100));
    Maker maker{f};
    maker.serve(tabsOf(source));
    Calls calls;
    calls.watch(tabsOf(source), "source");
    Pointer pointer{f, source};

    const SDL_Point two = tabOnScreen(source, 1);
    pointer.press(two);
    pointer.moveTo(offset(two, 6, 0));  // A reorder drag
    pointer.moveTo(offset(two, 6, 20)); // Not far enough across the strip yet
    CHECK_EQ(maker.asked, 0);
    pointer.moveTo(offset(two, 6, 100));
    CHECK_EQ(maker.asked, 1);
    CHECK_EQ(maker.index, 1);
    CHECK(maker.made != nullptr);
    if (!maker.made) return;
    Window& made = *maker.made;
    CHECK_EQ(headers(tabsOf(source)), std::string("One|Three"));
    CHECK_EQ(headers(tabsOf(made)), std::string("Two"));
    CHECK(calls.log.empty()); // Not until the drag ends

    // The pointer is over the tab in the window made for it, which follows
    const SDL_Point pointerAt = offset(two, 6, 100);
    const SDL_Point tab       = tabOnScreen(made, 0);
    CHECK(SDL_abs(tab.y - pointerAt.y) <= 1);
    const SDL_Point before = positionOf(made);
    pointer.moveTo(offset(two, 56, 150));
    const SDL_Point after = positionOf(made);
    CHECK_EQ(after.x - before.x, 50);
    CHECK_EQ(after.y - before.y, 50);
    CHECK(SDL_GetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN) != nullptr); // Windows show without the focus

    pointer.release(offset(two, 56, 150));
    CHECK_EQ(calls.str(), std::string("source out 1"));
    CHECK(made.isOpen());
    CHECK(!maker.closed);
    CHECK(!hidden(made));
    CHECK(SDL_GetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN) == nullptr); // Given back
    CHECK(!tabsOf(source).isDragging());
}

TEST_CASE(a_torn_off_tab_reports_moving_in_on_release) {
    AppFixture f;
    Window& source = f.app.createWindow(tabWindow("Source", {"One", "Two"}), at(100, 100));
    Maker maker{f};
    maker.serve(tabsOf(source));
    Calls calls;
    calls.watch(tabsOf(source), "source");
    Pointer pointer{f, source};
    const SDL_Point one = tabOnScreen(source, 0);
    pointer.press(one);
    pointer.moveTo(offset(one, 6, 0));
    pointer.moveTo(offset(one, 6, 100));
    CHECK(maker.made != nullptr);
    if (!maker.made) return;
    calls.watch(tabsOf(*maker.made), "made");
    pointer.release(offset(one, 6, 100));
    CHECK_EQ(calls.str(), std::string("source out 0, made in 0"));
}

TEST_CASE(dropping_a_tab_onto_another_windows_strip_moves_it_there) {
    AppFixture f;
    Window& source = f.app.createWindow(tabWindow("Source", {"One", "Two", "Three"}), at(100, 100));
    Window& target = f.app.createWindow(tabWindow("Target", {"X", "Y"}), at(700, 100));
    Maker maker{f};
    maker.serve(tabsOf(source));
    Calls calls;
    calls.watch(tabsOf(source), "source");
    calls.watch(tabsOf(target), "target");
    Pointer pointer{f, source};

    const SDL_Point two = tabOnScreen(source, 1);
    pointer.press(two);
    pointer.moveTo(offset(two, 6, 0));
    pointer.moveTo(offset(two, 6, 100));
    CHECK(maker.made != nullptr);
    if (!maker.made) return;
    Window& made = *maker.made;

    // Over the target's strip, past its last tab: the tab joins it at the end
    const SDL_Point y = tabOnScreen(target, 1);
    pointer.moveTo(offset(y, 200, 0));
    CHECK_EQ(headers(tabsOf(target)), std::string("X|Y|Two"));
    CHECK(tabsOf(target).isDragging());
    CHECK(hidden(made));
    CHECK_EQ(tabsOf(made).tabCount(), 0);

    // Along the strip, it moves past the middle of its neighbours
    pointer.moveTo(offset(tabOnScreen(target, 0), -30, 0));
    CHECK_EQ(headers(tabsOf(target)), std::string("Two|X|Y"));

    // Off the strip again: back in the made window, which shows
    pointer.moveTo(offset(tabOnScreen(target, 0), 0, 120));
    CHECK_EQ(headers(tabsOf(target)), std::string("X|Y"));
    CHECK_EQ(headers(tabsOf(made)), std::string("Two"));
    CHECK(!hidden(made));

    // Dropped between X and Y
    const SDL_Point x = tabOnScreen(target, 0);
    pointer.moveTo(offset(x, 0, 0));
    pointer.moveTo(offset(tabOnScreen(target, 1), -10, 0));
    pointer.release(offset(tabOnScreen(target, 1), -10, 0));
    const std::string order = headers(tabsOf(target));
    CHECK(order == "X|Two|Y" || order == "Two|X|Y" || order == "X|Y|Two");
    const int index = tabsOf(target).selectedIndex();
    CHECK_EQ(tabsOf(target).selectedTab()->header(), std::string("Two"));
    CHECK(!tabsOf(target).isDragging());
    CHECK(maker.closed); // The made window it left
    CHECK(!made.isOpen());
    CHECK_EQ(calls.str(), "source out 1, target in " + std::to_string(index));
    CHECK_EQ(headers(tabsOf(source)), std::string("One|Three"));
}

TEST_CASE(escape_puts_a_torn_off_tab_back) {
    AppFixture f;
    Window& source = f.app.createWindow(tabWindow("Source", {"One", "Two", "Three"}), at(100, 100));
    Window& target = f.app.createWindow(tabWindow("Target", {"X", "Y"}), at(700, 100));
    Maker maker{f};
    maker.serve(tabsOf(source));
    Calls calls;
    calls.watch(tabsOf(source), "source");
    calls.watch(tabsOf(target), "target");
    Pointer pointer{f, source};

    const SDL_Point two = tabOnScreen(source, 1);
    pointer.press(two);
    pointer.moveTo(offset(two, -40, 0)); // Reordered first: Two|One|Three
    CHECK_EQ(headers(tabsOf(source)), std::string("Two|One|Three"));
    pointer.moveTo(offset(two, -40, 100));
    CHECK_EQ(headers(tabsOf(source)), std::string("One|Three")); // Left from its place
    pointer.moveTo(offset(tabOnScreen(target, 1), 100, 0));
    CHECK_EQ(headers(tabsOf(target)), std::string("X|Y|Two"));

    tap(source, SDLK_ESCAPE);
    f.app.processEvents();
    CHECK_EQ(headers(tabsOf(source)), std::string("One|Two|Three"));
    CHECK_EQ(tabsOf(source).selectedIndex(), 1);
    CHECK_EQ(headers(tabsOf(target)), std::string("X|Y"));
    CHECK(!tabsOf(target).isDragging());
    CHECK(maker.closed);
    CHECK(calls.log.empty());

    // The release afterwards does nothing more
    pointer.release(two);
    CHECK(calls.log.empty());
    CHECK_EQ(headers(tabsOf(source)), std::string("One|Two|Three"));
}

TEST_CASE(tabs_slide_as_one_leaves_and_joins_a_strip) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& source = f.app.createWindow(tabWindow("Source", {"One", "Two", "Three"}), at(100, 100));
    Window& target = f.app.createWindow(tabWindow("Target", {"X", "Y"}), at(700, 100));
    f.app.processEvents();
    Maker maker{f};
    maker.serve(tabsOf(source));
    Pointer pointer{f, source};
    const auto settle = [](TabControl& tabs) {
        for (int i = 0; i < 200 && tabs.nextTick(); ++i) tabs.tick(tabs.nextTick());
        CHECK_EQ(tabs.nextTick(), Uint64(0));
    };
    const int start = tabsOf(source).tabRect(0).x;

    // Out of its strip: the others close up
    const SDL_Point one = tabOnScreen(source, 0);
    pointer.press(one);
    pointer.moveTo(offset(one, 6, 0));
    pointer.moveTo(offset(one, 6, 100));
    CHECK_EQ(headers(tabsOf(source)), std::string("Two|Three"));
    CHECK(tabsOf(source).tabRect(0).x > start);
    settle(tabsOf(source));
    CHECK_EQ(tabsOf(source).tabRect(0).x, start);

    // Into another: they make room
    pointer.moveTo(offset(tabOnScreen(target, 0), -10, 0));
    CHECK_EQ(headers(tabsOf(target)), std::string("One|X|Y"));
    CHECK(tabsOf(target).nextTick() != 0);
    settle(tabsOf(target));
    CHECK_EQ(tabsOf(target).tabRect(1).x, start + tabsOf(target).tabRect(0).w);

    // Esc: out again, and back in its place
    tap(source, SDLK_ESCAPE);
    f.app.processEvents();
    settle(tabsOf(source));
    settle(tabsOf(target));
    CHECK_EQ(headers(tabsOf(source)), std::string("One|Two|Three"));
    CHECK_EQ(tabsOf(source).tabRect(0).x, start);
    CHECK_EQ(tabsOf(source).tabRect(1).x, start + tabsOf(source).tabRect(0).w);
    CHECK_EQ(tabsOf(target).tabRect(0).x, start);
    pointer.release(one);
}

TEST_CASE(dropping_a_torn_off_tab_back_on_its_strip_is_a_reorder) {
    AppFixture f;
    Window& source = f.app.createWindow(tabWindow("Source", {"One", "Two", "Three"}), at(100, 100));
    Maker maker{f};
    maker.serve(tabsOf(source));
    Calls calls;
    calls.watch(tabsOf(source), "source");
    Pointer pointer{f, source};

    const SDL_Point one = tabOnScreen(source, 0);
    const SDL_Point end = offset(tabOnScreen(source, 2), 200, 0); // Past the last tab
    pointer.press(one);
    pointer.moveTo(offset(one, 6, 0));
    pointer.moveTo(offset(one, 6, 100));
    CHECK(maker.made != nullptr);
    pointer.moveTo(end);
    CHECK_EQ(headers(tabsOf(source)), std::string("Two|Three|One"));
    pointer.release(end);
    CHECK_EQ(calls.str(), std::string("source moved 0>2"));
    CHECK(maker.closed);
    CHECK_EQ(tabsOf(source).selectedIndex(), 2);
}

TEST_CASE(dragging_a_windows_only_tab_moves_the_window_and_can_merge_it) {
    AppFixture f;
    Window& single = f.app.createWindow(tabWindow("Single", {"Solo"}), at(100, 100));
    Window& target = f.app.createWindow(tabWindow("Target", {"X", "Y"}), at(700, 100));
    Maker maker{f};
    maker.serve(tabsOf(single));
    Calls calls;
    calls.watch(tabsOf(single), "single");
    calls.watch(tabsOf(target), "target");
    tabsOf(single).onTabMovedOut = [&](int i) {
        calls.log.push_back("single out " + std::to_string(i));
        if (tabsOf(single).tabCount() == 0) single.close(); // The application closes an emptied window
    };
    Pointer pointer{f, single};

    const SDL_Point solo = tabOnScreen(single, 0);
    pointer.press(solo);
    pointer.moveTo(offset(solo, 6, 0));
    pointer.moveTo(offset(solo, 6, 100));
    CHECK_EQ(maker.asked, 0); // Nothing to tear off from
    SDL_Point p = positionOf(single);
    CHECK_EQ(p.x, 106);
    CHECK_EQ(p.y, 200);
    pointer.moveTo(offset(solo, 26, 130));
    p = positionOf(single);
    CHECK_EQ(p.x, 126);
    CHECK_EQ(p.y, 230);

    // Over the target's strip: the tab joins it, and the window goes see-through
    pointer.moveTo(offset(tabOnScreen(target, 1), 200, 0));
    CHECK_EQ(headers(tabsOf(target)), std::string("X|Y|Solo"));
    CHECK_EQ(tabsOf(single).tabCount(), 0);
    pointer.release(offset(tabOnScreen(target, 1), 200, 0));
    CHECK_EQ(calls.str(), std::string("single out 0, target in 2"));
    CHECK(!single.isOpen());
}

TEST_CASE(escape_puts_a_window_that_followed_the_pointer_back) {
    AppFixture f;
    Window& single = f.app.createWindow(tabWindow("Single", {"Solo"}), at(100, 100));
    Window& target = f.app.createWindow(tabWindow("Target", {"X"}), at(700, 100));
    Calls calls;
    calls.watch(tabsOf(single), "single");
    calls.watch(tabsOf(target), "target");
    Pointer pointer{f, single};
    const SDL_Point solo = tabOnScreen(single, 0);
    pointer.press(solo);
    pointer.moveTo(offset(solo, 6, 0));
    pointer.moveTo(offset(solo, 6, 100));
    pointer.moveTo(offset(tabOnScreen(target, 0), 150, 0));
    CHECK_EQ(headers(tabsOf(target)), std::string("X|Solo"));
    tap(single, SDLK_ESCAPE);
    f.app.processEvents();
    CHECK_EQ(headers(tabsOf(single)), std::string("Solo"));
    CHECK_EQ(headers(tabsOf(target)), std::string("X"));
    const SDL_Point p = positionOf(single);
    CHECK_EQ(p.x, 100);
    CHECK_EQ(p.y, 100);
    CHECK(calls.log.empty());

    // Released anywhere else, the window stays where it went, and nothing is reported
    pointer.press(solo);
    pointer.moveTo(offset(solo, 6, 0));
    pointer.moveTo(offset(solo, 6, 100));
    pointer.release(offset(solo, 6, 100));
    const SDL_Point moved = positionOf(single);
    CHECK_EQ(moved.y, 200);
    CHECK(calls.log.empty());
}

TEST_CASE(tear_off_needs_a_group_and_can_be_refused) {
    AppFixture f;
    Window& source = f.app.createWindow(tabWindow("Source", {"One", "Two"}), at(100, 100));
    Maker maker{f};
    maker.serve(tabsOf(source));
    maker.refuse = true;
    Pointer pointer{f, source};
    const SDL_Point one = tabOnScreen(source, 0);
    pointer.press(one);
    pointer.moveTo(offset(one, 6, 0));
    pointer.moveTo(offset(one, 6, 100));
    pointer.moveTo(offset(one, 6, 120));
    CHECK_EQ(maker.asked, 1); // Once per press
    CHECK(tabsOf(source).isDragging()); // Still a reorder
    pointer.release(offset(one, 6, 120));
    CHECK_EQ(headers(tabsOf(source)), std::string("One|Two"));

    // Without a drag group, no tear-off is asked for
    maker.refuse          = false;
    tabsOf(source).dragGroup.clear();
    pointer.press(one);
    pointer.moveTo(offset(one, 6, 0));
    pointer.moveTo(offset(one, 6, 100));
    pointer.release(offset(one, 6, 100));
    CHECK_EQ(maker.asked, 1);
    CHECK(maker.made == nullptr);
}

TEST_CASE(other_groups_and_hidden_strips_take_no_tabs) {
    AppFixture f;
    Window& source = f.app.createWindow(tabWindow("Source", {"One", "Two"}), at(100, 100));
    Window& other  = f.app.createWindow(tabWindow("Other", {"X", "Y"}), at(700, 100));
    Window& hiddenStrip = f.app.createWindow(tabWindow("Hidden", {"Z"}, R"(strip="multiple")"), at(100, 600));
    tabsOf(other).dragGroup = "pictures";
    Maker maker{f};
    maker.serve(tabsOf(source));
    Pointer pointer{f, source};
    const SDL_Point one = tabOnScreen(source, 0);
    pointer.press(one);
    pointer.moveTo(offset(one, 6, 0));
    pointer.moveTo(offset(one, 6, 100));
    pointer.moveTo(offset(tabOnScreen(other, 0), 0, 0));
    CHECK_EQ(headers(tabsOf(other)), std::string("X|Y"));
    const SDL_Point hiddenAt = positionOf(hiddenStrip);
    pointer.moveTo({hiddenAt.x + 40, hiddenAt.y + 50}); // Where its strip would be
    CHECK_EQ(headers(tabsOf(hiddenStrip)), std::string("Z"));
    pointer.release({hiddenAt.x + 40, hiddenAt.y + 50});
    CHECK(maker.made && maker.made->isOpen());
}

TEST_CASE(a_title_bar_strip_takes_tabs_close_to_its_own) {
    AppFixture f;
    const auto window = [&](const char* tabs, int x) -> Window& {
        return f.app.createWindow(std::string(R"(<Window title="W" width="600" height="300">
            <TitleBar><TabStrip for="tabs" /><TitleBarEnd><Button id="end" width="30" height="24" /></TitleBarEnd></TitleBar>
            <TabControl id="tabs" compact="true" allowreorder="true" allowtearoff="true" draggroup="docs">)") +
            tabs + "</TabControl></Window>", at(x, 100));
    };
    Window& source = window(R"(<TabItem header="One" /><TabItem header="Two" />)", 100);
    Window& target = window(R"(<TabItem header="Other" />)", 900);
    Maker maker{f};
    maker.serve(tabsOf(source));
    Pointer pointer{f, source};
    const SDL_Point from = tabOnScreen(source, 0);
    pointer.press(from);
    pointer.moveTo(offset(from, 10, 0));
    pointer.moveTo(offset(from, 10, 80));
    CHECK_EQ(maker.asked, 1);

    // Not in the empty room well past the target's only tab, but just beside it
    const SDL_Rect strip = tabsOf(target).stripRect();
    const int end        = target.getById<Button>("end")->bounds.x;
    pointer.moveTo(offset(positionOf(target), end - 10, 16));
    CHECK_EQ(headers(tabsOf(target)), std::string("Other"));
    pointer.moveTo(offset(positionOf(target), strip.x + strip.w + 30, 16));
    CHECK_EQ(headers(tabsOf(target)), std::string("Other"));
    const SDL_Point room = offset(positionOf(target), strip.x + strip.w + 20, 16);
    pointer.moveTo(room);
    CHECK_EQ(headers(tabsOf(target)), std::string("Other|One"));
    pointer.moveTo(offset(room, 0, 60)); // Out again
    CHECK_EQ(headers(tabsOf(target)), std::string("Other"));
    pointer.moveTo(offset(positionOf(target), end + 10, 16)); // Not over the end widget
    CHECK_EQ(headers(tabsOf(target)), std::string("Other"));
    pointer.moveTo(room);
    pointer.release(room);
    CHECK_EQ(headers(tabsOf(target)), std::string("Other|One"));
    CHECK_EQ(headers(tabsOf(source)), std::string("Two"));
}

TEST_CASE(the_only_tab_in_a_title_bar_moves_its_window_at_once) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(<Window title="W" width="600" height="300">
            <TitleBar><TabStrip for="tabs" /></TitleBar>
            <TabControl id="tabs" allowreorder="true" allowtearoff="true" draggroup="docs" mintabwidth="180">
                <TabItem header="One" />
            </TabControl></Window>)", at(100, 100));
    Pointer pointer{f, window};
    const SDL_Point tab = offset(tabOnScreen(window, 0), 20, 7); // Not its middle

    // Along the bar, with the pointer staying where it is on the tab
    pointer.press(tab);
    pointer.moveTo(offset(tab, 3, 0)); // Not far enough for a drag
    CHECK_EQ(positionOf(window).x, 100);
    pointer.moveTo(offset(tab, 30, 0));
    CHECK_EQ(positionOf(window).x, 130);
    CHECK_EQ(positionOf(window).y, 100);
    pointer.moveTo(offset(tab, 50, 40));
    CHECK_EQ(positionOf(window).x, 150);
    CHECK_EQ(positionOf(window).y, 140);
    pointer.release(offset(tab, 50, 40));
    CHECK(!tabsOf(window).isDragging());

    // Straight down too
    const SDL_Point again = tabOnScreen(window, 0);
    pointer.press(again);
    pointer.moveTo(offset(again, 0, 10));
    CHECK_EQ(positionOf(window).x, 150);
    CHECK_EQ(positionOf(window).y, 150);
    pointer.release(offset(again, 0, 10));

    // One of two moves along the strip, and the window stays
    tabsOf(window).addTab("Two");
    f.app.processEvents();
    const SDL_Point first = tabOnScreen(window, 0);
    pointer.press(first);
    pointer.moveTo(offset(first, 120, 0));
    CHECK_EQ(positionOf(window).x, 150);
    CHECK_EQ(headers(tabsOf(window)), std::string("Two|One"));
    pointer.release(offset(first, 120, 0));
}

TEST_CASE(a_window_moved_by_its_title_bar_goes_into_another_as_a_tab) {
    AppFixture f;
    const auto window = [&](const char* title, const char* tabs, int x) -> Window& {
        return f.app.createWindow(std::string(R"(<Window title=")") + title + R"(" width="600" height="300">
            <TitleBar><TabStrip for="tabs" /></TitleBar>
            <TabControl id="tabs" strip="multiple" compact="true" allowreorder="true" allowtearoff="true" draggroup="docs">)" +
            tabs + "</TabControl></Window>", at(x, 100));
    };
    Window& moved  = window("Moved", R"(<TabItem header="One" />)", 100);
    Window& target = window("Target of the drag", R"(<TabItem header="Other" />)", 900);
    Calls calls;
    calls.watch(tabsOf(moved), "moved");
    calls.watch(tabsOf(target), "target");
    f.app.processEvents();
    const SDL_Point bar = offset(positionOf(target), 165, 16), away = offset(bar, 0, 150);
    const auto opacity  = [&] { return SDL_GetWindowOpacity(moved.sdlWindow()); };

    // Elsewhere, it is a window on the move
    f.app.simulateWindowMove(moved, away);
    CHECK_EQ(tabsOf(moved).tabCount(), 1);
    f.app.simulateWindowMoveEnd(moved, away);

    // Nor in the empty end of a title bar
    f.app.simulateWindowMove(moved, offset(positionOf(target), 400, 16));
    CHECK_EQ(tabsOf(moved).tabCount(), 1);
    CHECK_EQ(opacity(), 1.0f);

    // Over the title of a window with a lone tab, it is a tab beside that
    f.app.simulateWindowMove(moved, bar);
    CHECK_EQ(headers(tabsOf(target)), std::string("Other|One"));
    CHECK(tabsOf(target).isStripShown());
    CHECK_EQ(tabsOf(target).selectedIndex(), 1);
    CHECK_EQ(tabsOf(moved).tabCount(), 0);
    f.app.simulateWindowMove(moved, away); // And out again
    CHECK_EQ(headers(tabsOf(target)), std::string("Other"));
    CHECK_EQ(headers(tabsOf(moved)), std::string("One"));
    CHECK(!tabsOf(target).isStripShown());
    CHECK_EQ(opacity(), 1.0f);

    // Esc, while it is in there
    const SDL_Point place = positionOf(moved);
    f.app.simulateWindowMove(moved, bar);
    f.app.simulateWindowMoveEnd(moved, bar, true);
    f.app.processEvents();
    CHECK_EQ(headers(tabsOf(target)), std::string("Other"));
    CHECK_EQ(headers(tabsOf(moved)), std::string("One"));
    CHECK(positionOf(moved).x == place.x && positionOf(moved).y == place.y); // The system's to put back
    CHECK_EQ(opacity(), 1.0f);
    CHECK_EQ(calls.str(), std::string(""));

    // Let go of there: told from the event loop, as the window may be closed
    f.app.simulateWindowMove(moved, bar);
    f.app.simulateWindowMoveEnd(moved, bar);
    CHECK_EQ(calls.str(), std::string(""));
    f.app.processEvents();
    CHECK_EQ(calls.str(), std::string("moved out 0, target in 1"));
    CHECK_EQ(headers(tabsOf(target)), std::string("Other|One"));

    // With more than one tab, a window only moves
    Window& third = window("Third", R"(<TabItem header="Third" />)", 100);
    const SDL_Point thirdBar = offset(positionOf(third), 165, 16);
    f.app.simulateWindowMove(target, thirdBar);
    f.app.simulateWindowMoveEnd(target, thirdBar);
    CHECK_EQ(tabsOf(target).tabCount(), 2);
    CHECK_EQ(headers(tabsOf(third)), std::string("Third"));

    // Its target closed on the way, nothing is left half done
    f.app.simulateWindowMove(third, offset(positionOf(target), tabsOf(target).stripRect().x + tabsOf(target).stripRect().w + 10, 16));
    CHECK_EQ(headers(tabsOf(target)), std::string("Other|One|Third"));
    target.close();
    f.app.simulateWindowMove(third, away);
    f.app.simulateWindowMoveEnd(third, away);
    f.app.processEvents();
    CHECK_EQ(SDL_GetWindowOpacity(third.sdlWindow()), 1.0f);

    // A title longer than the tabs that replace it: the tab stays where it came in
    Window& wide = window("A title that is quite a bit longer than two short tabs are", R"(<TabItem header="W" />)", 900);
    f.app.processEvents();
    Window& last        = window("Last", R"(<TabItem header="L" />)", 100);
    const SDL_Point end = offset(positionOf(wide), 300, 16);
    for (int i = 0; i < 4; ++i) {
        f.app.simulateWindowMove(last, offset(end, i % 2, 0));
        CHECK_EQ(tabsOf(wide).tabCount(), 2);
    }
    f.app.simulateWindowMoveEnd(last, end, true);
}
