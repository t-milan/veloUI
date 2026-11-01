// Moving tabs between windows (TabControl::insertTab()), Widget::window(),
// placing windows (WindowPlacement) and which window is active. Runs SDL's
// offscreen "dummy" video driver.
#include <velo/Application.h>
#include <velo/ScrollViewer.h>
#include <velo/TabControl.h>
#include <velo/TextBox.h>
#include <velo/TreeView.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <memory>
#include <string>

using velo::TabControl;
using velo::TabItem;
using velo::Window;
using velo::WindowPlacement;
using namespace sdltest;

namespace {

// Two tabs; the first holds a text box, a tree view and a scroll viewer
constexpr const char* kSource = R"(
    <Window title="Source" width="400" height="300">
        <TabControl id="tabs">
            <TabItem id="doc" header="Document" tooltip="The document">
                <StackPanel>
                    <TextBox id="name" text="Hello" />
                    <TreeView id="tree" height="60">
                        <TreeViewItem text="Pages" expanded="true"><TreeViewItem text="One" /></TreeViewItem>
                    </TreeView>
                    <ScrollViewer id="scroll" height="80">
                        <StackPanel padding="0"><Button width="100" height="400" /></StackPanel>
                    </ScrollViewer>
                </StackPanel>
            </TabItem>
            <TabItem header="Other"><Button id="other" text="Other" /></TabItem>
        </TabControl>
    </Window>)";

constexpr const char* kTarget = R"(
    <Window title="Target" width="400" height="300">
        <TabControl id="tabs">
            <TabItem header="First"><Button text="First" /></TabItem>
            <TabItem header="Second"><Button text="Second" /></TabItem>
        </TabControl>
    </Window>)";

TabControl& tabsOf(Window& window) { return *window.getById<TabControl>("tabs"); }

std::string headers(const TabControl& tabs) {
    std::string out;
    for (int i = 0; i < tabs.tabCount(); ++i) out += (i ? "|" : "") + tabs.tab(i)->header();
    return out;
}

} // namespace

TEST_CASE(insert_tab_puts_a_removed_tab_back_at_an_index) {
    AppFixture f;
    Window& window   = f.app.createWindow(kTarget);
    TabControl& tabs = tabsOf(window);
    int changes = 0, moves = 0;
    tabs.onSelectionChanged = [&] { ++changes; };
    tabs.onTabMoved         = [&](int, int) { ++moves; };
    tabs.setSelectedIndex(1);

    std::unique_ptr<TabItem> first = tabs.removeTab(0);
    first->setClosable(false);
    first->setToolTip("Tip");
    TabItem* kept = first.get();
    TabItem& back = tabs.insertTab(std::move(first)); // -1: the last
    CHECK(&back == kept);
    CHECK_EQ(headers(tabs), std::string("Second|First"));
    CHECK_EQ(tabs.selectedIndex(), 0); // Still Second
    CHECK(!back.isClosable());
    CHECK_EQ(back.toolTip(), std::string("Tip"));
    CHECK(back.parent() == &tabs);

    tabs.insertTab(tabs.removeTab(1), 0); // Before the selected tab: the selection follows Second
    CHECK_EQ(headers(tabs), std::string("First|Second"));
    CHECK_EQ(tabs.selectedIndex(), 1);
    tabs.insertTab(tabs.removeTab(0), 99); // Clamped
    CHECK_EQ(headers(tabs), std::string("Second|First"));
    CHECK_EQ(changes, 0);
    CHECK_EQ(moves, 0);

    // Into an empty control, it is the selected tab
    std::unique_ptr<TabItem> a = tabs.removeTab(0);
    std::unique_ptr<TabItem> b = tabs.removeTab(0);
    CHECK_EQ(tabs.selectedIndex(), -1);
    tabs.insertTab(std::move(b));
    CHECK_EQ(tabs.selectedIndex(), 0);
    f.app.processEvents();
    CHECK(tabs.tabRect(0).w > 0); // Laid out again
}

TEST_CASE(a_moved_tab_starts_over_in_another_window_at_another_scale) {
    AppFixture f;
    Window& source   = f.app.createWindow(kSource);
    auto* box        = source.getById<velo::TextBox>("name");
    auto* tree       = source.getById<velo::TreeView>("tree");
    auto* scroll     = source.getById<velo::ScrollViewer>("scroll");
    TabItem* doc     = source.getById<TabItem>("doc");
    CHECK(box->window() == &source);
    CHECK(doc->window() == &source);
    CHECK(source.setFocus(box));
    scroll->scrollTo(0, 50);
    f.app.processEvents();
    const SDL_Rect boxAtOne = box->bounds;

    std::unique_ptr<TabItem> moved = tabsOf(source).removeTab(0);
    CHECK(source.focusedWidget() == &tabsOf(source)); // Off the page that left
    CHECK(!box->isFocused());
    CHECK(box->window() == nullptr);
    CHECK(source.getById<velo::TextBox>("name") == nullptr);

    f.app.setScaleFactor(2.0f);
    Window& target = f.app.createWindow(kTarget);
    CHECK_EQ(target.scale(), 2.0f);
    TabControl& tabs = tabsOf(target);
    tabs.insertTab(std::move(moved), 1);
    CHECK(box->window() == &target);
    CHECK(target.getById<velo::TextBox>("name") == nullptr); // Neither window finds its ids
    CHECK_EQ(headers(tabs), std::string("First|Document|Second"));
    CHECK_EQ(tabs.selectedIndex(), 0);

    // Shown there: laid out at the new scale, and it takes input
    tabs.setSelectedIndex(1);
    f.app.processEvents();
    CHECK_EQ(box->scale(), 2.0f);
    CHECK(box->bounds.h >= boxAtOne.h * 2 - 2); // The font at twice the size, give or take its rounding
    CHECK_EQ(scroll->offset().y, 100); // The same part of the way
    CHECK(target.setFocus(box));
    tap(target, SDLK_END);
    typeText(target, "!");
    f.app.processEvents();
    CHECK_EQ(box->getText(), std::string("Hello!"));

    // Its old window goes; the tab's texts are drawn with the new renderer
    source.close();
    f.app.processEvents();
    tabs.setSelectedIndex(0);
    f.app.processEvents();
    tabs.setSelectedIndex(1);
    target.markDirty();
    CHECK(f.app.processEvents());
}

TEST_CASE(a_tab_hidden_while_its_old_window_goes_draws_in_the_new_one) {
    AppFixture f;
    Window& source = f.app.createWindow(kSource);
    Window& target = f.app.createWindow(kTarget);
    f.app.processEvents(); // Both drew their tabs' headers
    tabsOf(target).insertTab(tabsOf(source).removeTab(0)); // Not selected: not drawn yet
    source.close();
    f.app.processEvents(); // Destroys the source and its renderer
    SDL_ClearError();
    for (int i = 0; i < 3; ++i) { // Header, then page drawn with textures of the new renderer
        tabsOf(target).setSelectedIndex(2 - i);
        f.app.processEvents();
    }
    tabsOf(target).removeTab(2); // Destroys texts made for either renderer
    CHECK_EQ(tabsOf(target).tabCount(), 2);
    // Textures of the old renderer were neither drawn nor destroyed: SDL
    // reports those as invalid (or, at a reused address, takes another's)
    CHECK(std::string(SDL_GetError()).find("invalid") == std::string::npos);
}

TEST_CASE(removing_a_widget_lets_go_of_its_press) {
    AppFixture f;
    Window& window = f.app.createWindow(kTarget);
    auto& tabs     = tabsOf(window);
    auto* button   = dynamic_cast<velo::Button*>(tabs.tab(0)->getChildren()[0].get());
    int clicks     = 0;
    button->onClick = [&] { ++clicks; };
    f.app.processEvents();
    const SDL_Rect b = button->bounds;
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, b.x + 4, b.y + 4);
    f.app.processEvents();
    std::unique_ptr<TabItem> item = tabs.removeTab(0);
    tabs.insertTab(std::move(item), 0);
    tabs.setSelectedIndex(0);
    f.app.processEvents();
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, b.x + 4, b.y + 4);
    f.app.processEvents();
    CHECK_EQ(clicks, 0); // The press ended when it left
}

TEST_CASE(widget_window_is_null_outside_a_window) {
    AppFixture f;
    velo::Widget loose;
    CHECK(loose.window() == nullptr);
    Window& window = f.app.createWindow(kTarget);
    CHECK(tabsOf(window).window() == &window);
}

TEST_CASE(create_window_takes_a_placement) {
    AppFixture f;
    WindowPlacement place;
    place.position = SDL_Point{120, 80};
    place.size     = SDL_Point{500, 350};
    Window& window = f.app.createWindow(kTarget, place);
    int x, y, w, h;
    SDL_GetWindowPosition(window.sdlWindow(), &x, &y);
    SDL_GetWindowSize(window.sdlWindow(), &w, &h);
    CHECK_EQ(x, 120);
    CHECK_EQ(y, 80);
    CHECK_EQ(w, 500); // The whole window, title bar included
    CHECK_EQ(h, 350);

    WindowPlacement now = window.placement();
    CHECK(now.position && now.size);
    CHECK_EQ(now.position->x, 120);
    CHECK_EQ(now.position->y, 80);
    CHECK_EQ(now.size->x, 500);
    CHECK_EQ(now.size->y, 350);
    CHECK(!now.maximized);

    // The next one beside it, the same size
    now.position->x += 32;
    now.position->y += 32;
    Window& next = f.app.createWindow(kTarget, now);
    WindowPlacement placed = next.placement();
    CHECK_EQ(placed.position->x, 152);
    CHECK_EQ(placed.position->y, 112);
    CHECK_EQ(placed.size->x, 500);
    CHECK_EQ(placed.size->y, 350);

    next.setPosition({300, 200});
    const WindowPlacement moved = next.placement();
    CHECK_EQ(moved.position->x, 300);
    CHECK_EQ(moved.position->y, 200);
    f.app.processEvents();
    const WindowPlacement later = next.placement();
    CHECK_EQ(later.position->x, 300);

    // Without a size: the document's, plus the chrome
    WindowPlacement only;
    only.position  = SDL_Point{10, 10};
    Window& sized  = f.app.createWindow(kTarget, only);
    SDL_GetWindowSize(sized.sdlWindow(), &w, &h);
    CHECK_EQ(w, 400);
    CHECK_EQ(h, 300 + velo::TitleBar::kHeight);
}

TEST_CASE(placement_sizes_are_logical_pixels) {
    AppFixture f;
    f.app.setScaleFactor(1.5f);
    WindowPlacement place;
    place.size     = SDL_Point{400, 300};
    Window& window = f.app.createWindow(kTarget, place);
    int w, h;
    SDL_GetWindowSize(window.sdlWindow(), &w, &h);
    CHECK_EQ(w, 600);
    CHECK_EQ(h, 450);
    const WindowPlacement now = window.placement();
    CHECK_EQ(now.size->x, 400);
    CHECK_EQ(now.size->y, 300);
}

TEST_CASE(is_active_and_on_activated_follow_the_focus) {
    AppFixture f;
    Window& window = f.app.createWindow(kTarget);
    int activated  = 0;
    window.onActivated = [&] { ++activated; };
    f.app.processEvents();
    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_LOST);
    f.app.processEvents();
    CHECK(!window.isActive());
    CHECK_EQ(activated, 0);
    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_GAINED); // Already active: once
    f.app.processEvents();
    CHECK(window.isActive());
    CHECK_EQ(activated, 1);
    Window& other = f.app.createWindow(kTarget);
    CHECK(other.isActive());
    other.close();
    CHECK(!other.isActive());
}
