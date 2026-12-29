// Tab controls: markup, strip and page layout for every placement, the strip
// scrolling to the selected tab, then in windows (on SDL's offscreen video
// driver) selecting with the mouse and keys, Ctrl+Tab from inside a page, the
// focus leaving hidden pages, dragging tabs to reorder them, renaming them and
// closing them.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/TabControl.h>
#include <velo/TextBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>
#include <vector>

using velo::Button;
using velo::TabControl;
using velo::TabItem;
using velo::TextBox;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

// Fake metrics: 8 px per character, 16 px tall
velo::LayoutContext fakeText() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 16}; };
    return ctx;
}

velo::UIDocument layOut(const std::string& markup, int w = 400, int h = 300) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(markup);
    velo::layoutTree(*doc.root, {0, 0, w, h}, fakeText());
    return doc;
}

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

std::string headers(const TabControl& tabs) {
    std::string out;
    for (int i = 0; i < tabs.tabCount(); ++i) out += (i ? "|" : "") + tabs.tab(i)->header();
    return out;
}

// Three tabs, 80, 48 (the minimum) and 64 px wide with the fake metrics
std::string threeTabs(const char* attributes) {
    return std::string(R"(<Window><TabControl id="tabs" )") + attributes + R"(>
            <TabItem id="t0" header="General"><Button id="b0" text="Zero" /></TabItem>
            <TabItem id="t1" header="A"><Button id="b1" text="One" /></TabItem>
            <TabItem id="t2" header="Colors"><Button id="b2" text="Two" /></TabItem>
        </TabControl></Window>)";
}

// In a window without a title bar: the tab control fills it
std::string windowWith(const char* tabAttributes, int w = 400, int h = 240) {
    return std::string(R"(<Window title="Tabs" chrome="system" width=")") + std::to_string(w) + R"(" height=")" +
           std::to_string(h) + R"(">
            <TabControl id="tabs" )" + tabAttributes + R"(>
                <TabItem header="General">
                    <StackPanel>
                        <TextBox id="name" />
                        <Button id="b0" text="Zero" />
                    </StackPanel>
                </TabItem>
                <TabItem header="Advanced">
                    <StackPanel><Button id="b1" text="One" /></StackPanel>
                </TabItem>
                <TabItem header="About">
                    <StackPanel><Button id="b2" text="Two" /></StackPanel>
                </TabItem>
            </TabControl>
        </Window>)";
}

TabControl& tabsOf(Window& window) { return *window.getById<TabControl>("tabs"); }

SDL_Point centerOf(const SDL_Rect& r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

void mouseAt(Window& window, Uint32 type, int x, int y, Uint8 clicks = 1) {
    SDL_Event e{};
    e.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION) {
        e.motion.windowID = idOf(window);
        e.motion.x        = static_cast<float>(x);
        e.motion.y        = static_cast<float>(y);
    } else {
        e.button.windowID = idOf(window);
        e.button.button   = SDL_BUTTON_LEFT;
        e.button.down     = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks   = clicks;
        e.button.x        = static_cast<float>(x);
        e.button.y        = static_cast<float>(y);
    }
    push(e);
}

void clickTab(AppFixture& f, Window& window, int index, Uint8 clicks = 1) {
    const SDL_Point at = centerOf(tabsOf(window).tabRect(index));
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, clicks);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, clicks);
    f.app.processEvents();
}

void doubleClickTab(AppFixture& f, Window& window, int index) {
    clickTab(f, window, index, 1);
    clickTab(f, window, index, 2);
}

void tapKey(AppFixture& f, Window& window, SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
    tap(window, code, mod);
    f.app.processEvents();
}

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

} // namespace

// --- Markup and layout ---

TEST_CASE(tab_control_is_built_from_markup) {
    auto doc = velo::UIFactory::loadFromMarkup(R"(
        <Window><TabControl id="tabs" placement="Left" allowreorder="true" allowrename="TRUE" selectedindex="1">
            <TabItem id="first" header="First"><Label id="inFirst" text="1" /></TabItem>
            <TabItem header="Second" />
        </TabControl></Window>)");
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK(tabs != nullptr);
    if (!tabs) return;
    CHECK(tabs->placement() == TabControl::Placement::Left);
    CHECK(tabs->allowReorder);
    CHECK(tabs->allowRename);
    CHECK_EQ(tabs->tabCount(), 2);
    CHECK_EQ(headers(*tabs), std::string("First|Second"));
    CHECK_EQ(tabs->selectedIndex(), 1);
    CHECK(doc.getById<TabItem>("first") == tabs->tab(0));
    CHECK(doc.getById<Widget>("inFirst") != nullptr);
    CHECK_EQ(tabs->indexOf(*doc.getById<TabItem>("first")), 0);
    CHECK_EQ(tabs->indexOf(*doc.getById<Widget>("inFirst")), -1);
}

TEST_CASE(tab_control_defaults) {
    auto doc   = velo::UIFactory::loadFromMarkup(threeTabs(""));
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK(tabs->placement() == TabControl::Placement::Top);
    CHECK(!tabs->allowReorder);
    CHECK(!tabs->allowRename);
    CHECK_EQ(tabs->selectedIndex(), 0);

    auto empty = velo::UIFactory::loadFromMarkup(R"(<Window><TabControl id="tabs" /></Window>)");
    CHECK_EQ(empty.getById<TabControl>("tabs")->selectedIndex(), -1);
    CHECK(empty.getById<TabControl>("tabs")->selectedTab() == nullptr);
}

TEST_CASE(horizontal_tabs_on_top_and_the_selected_page_below) {
    auto doc   = layOut(threeTabs(R"(tabstyle="selector")")); // Folder tabs: see folder_tabs_put_the_page_in_a_padded_pane
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 400x36"));
    CHECK_EQ(str(tabs->pageRect()), std::string("0,37 400x263")); // Below the 1 px line
    CHECK_EQ(str(tabs->tabRect(0)), std::string("0,0 80x36"));    // "General": 56 + 2 x 12
    CHECK_EQ(str(tabs->tabRect(1)), std::string("80,0 48x36"));   // The minimum width
    CHECK_EQ(str(tabs->tabRect(2)), std::string("128,0 72x36"));
    CHECK_EQ(str(tabs->tabRect(3)), std::string("0,0 0x0"));

    // Only the selected page has a size: the others take no clicks and are no tab stops
    CHECK_EQ(str(doc.getById<Widget>("t0")->bounds), std::string("0,37 400x263"));
    CHECK_EQ(doc.getById<Widget>("b1")->bounds.w, 0);
    CHECK_EQ(doc.getById<Widget>("b2")->bounds.h, 0);

    CHECK_EQ(tabs->tabAt(100, 10), 1);
    CHECK_EQ(tabs->tabAt(300, 10), -1); // Past the last tab
    CHECK_EQ(tabs->tabAt(100, 50), -1); // On the page
}

TEST_CASE(tabs_at_the_bottom_left_and_right) {
    auto bottom = layOut(threeTabs(R"(tabstyle="selector" placement="bottom")"));
    auto* tabs  = bottom.getById<TabControl>("tabs");
    CHECK_EQ(str(tabs->stripRect()), std::string("0,264 400x36"));
    CHECK_EQ(str(tabs->pageRect()), std::string("0,0 400x263"));
    CHECK_EQ(str(tabs->tabRect(1)), std::string("80,264 48x36"));

    // Vertical strips are as wide as the widest header plus 2 x 16, at least 96
    auto left = layOut(threeTabs(R"(tabstyle="selector" placement="left")"));
    tabs      = left.getById<TabControl>("tabs");
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 96x300"));
    CHECK_EQ(str(tabs->pageRect()), std::string("97,0 303x300"));
    CHECK_EQ(str(tabs->tabRect(0)), std::string("0,0 96x36"));
    CHECK_EQ(str(tabs->tabRect(2)), std::string("0,72 96x36"));
    CHECK_EQ(str(left.getById<Widget>("t0")->bounds), std::string("97,0 303x300"));

    auto right = layOut(R"(<Window><TabControl id="tabs" tabstyle="selector" placement="right">
            <TabItem header="A much longer header" />
            <TabItem header="B" />
        </TabControl></Window>)");
    tabs = right.getById<TabControl>("tabs");
    CHECK_EQ(str(tabs->stripRect()), std::string("208,0 192x300")); // 20 x 8 + 2 x 16
    CHECK_EQ(str(tabs->pageRect()), std::string("0,0 207x300"));
    CHECK_EQ(str(tabs->tabRect(1)), std::string("208,36 192x36"));
}

TEST_CASE(tab_control_wants_its_strip_and_largest_page) {
    auto doc = velo::UIFactory::loadFromMarkup(R"(<Window><StackPanel padding="0">
            <TabControl id="tabs" tabstyle="selector" halign="left">
                <TabItem header="Small"><Button text="S" width="100" height="40" /></TabItem>
                <TabItem header="Large"><Button text="L" width="250" height="90" /></TabItem>
            </TabControl>
            <TabControl id="side" tabstyle="selector" placement="left" halign="left">
                <TabItem header="One" />
                <TabItem header="Two" />
                <TabItem header="Three" />
                <TabItem header="Four" />
            </TabControl>
        </StackPanel></Window>)");
    velo::layoutTree(*doc.root, {0, 0, 800, 600}, fakeText());
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK_EQ(tabs->desiredSize().x, 250);
    CHECK_EQ(tabs->desiredSize().y, 36 + 1 + 90); // The same whichever tab is selected
    auto* side = doc.getById<TabControl>("side");
    CHECK_EQ(side->desiredSize().x, 96 + 1);
    CHECK_EQ(side->desiredSize().y, 4 * 36); // Its tabs, without pages
}

TEST_CASE(folder_tabs_put_the_page_in_a_padded_pane) {
    auto doc   = layOut(threeTabs("")); // The default
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK(tabs->tabStyle() == TabControl::TabStyle::Folder);
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 400x36"));
    CHECK_EQ(str(tabs->tabRect(1)), std::string("80,0 48x36"));
    CHECK_EQ(str(tabs->pageRect()), std::string("9,45 382x246")); // Inside a 1 px border and 8 px padding
    CHECK_EQ(str(doc.getById<Widget>("t0")->bounds), std::string("9,45 382x246"));

    auto right = layOut(threeTabs(R"(placement="right")"));
    tabs       = right.getById<TabControl>("tabs");
    CHECK_EQ(str(tabs->stripRect()), std::string("304,0 96x300"));
    CHECK_EQ(str(tabs->pageRect()), std::string("9,9 286x282"));

    // The Windows 11 look
    tabs->setTabStyle(TabControl::TabStyle::Selector);
    velo::layoutTree(*right.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs->pageRect()), std::string("0,0 303x300"));

    CHECK(velo::UIFactory::loadFromMarkup(threeTabs(R"(tabstyle="selector")"))
              .getById<TabControl>("tabs")
              ->tabStyle() == TabControl::TabStyle::Selector);
    try {
        velo::UIFactory::loadFromMarkup(threeTabs(R"(tabstyle="qt")"));
        CHECK(false);
    } catch (const velo::MarkupError& error) {
        CHECK(error.message().find("'folder', 'selector' or 'joined'") != std::string::npos);
    }
}

TEST_CASE(joined_tabs_run_into_the_page) {
    auto doc   = layOut(threeTabs(R"(tabstyle="joined" closebuttons="true")"));
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK(tabs->tabStyle() == TabControl::TabStyle::Joined);
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 400x36"));
    CHECK_EQ(str(tabs->pageRect()), std::string("0,36 400x264")); // No line or padding between them
    CHECK_EQ(str(doc.getById<Widget>("t0")->bounds), std::string("0,36 400x264"));

    // The tabs are drawn 4 px down in the strip, the selected one level with the
    // others, but take clicks up to its edge
    CHECK_EQ(str(tabs->tabRect(1)), std::string("100,0 52x36"));
    CHECK_EQ(tabs->tabAt(120, 0), 1);
    CHECK_EQ(tabs->closeButtonRect(0).y, 4 + (32 - 20) / 2);
    CHECK_EQ(tabs->closeButtonRect(1).y, tabs->closeButtonRect(0).y);

    for (const auto& [placement, page] : {std::pair{"bottom", "0,0 400x264"}, std::pair{"left", "96,0 304x300"},
                                          std::pair{"right", "0,0 304x300"}}) {
        auto side = layOut(threeTabs((std::string(R"(tabstyle="joined" placement=")") + placement + '"').c_str()));
        CHECK_EQ(str(side.getById<TabControl>("tabs")->pageRect()), std::string(page));
    }

    auto sized = velo::UIFactory::loadFromMarkup(R"(<Window><StackPanel padding="0">
            <TabControl id="tabs" tabstyle="joined" halign="left">
                <TabItem header="Large"><Button text="L" width="250" height="90" /></TabItem>
            </TabControl>
        </StackPanel></Window>)");
    velo::layoutTree(*sized.root, {0, 0, 800, 600}, fakeText());
    CHECK_EQ(sized.getById<TabControl>("tabs")->desiredSize().x, 250);
    CHECK_EQ(sized.getById<TabControl>("tabs")->desiredSize().y, 36 + 90);
}

TEST_CASE(folder_tabs_want_room_for_the_pane) {
    auto doc = velo::UIFactory::loadFromMarkup(R"(<Window><StackPanel padding="0">
            <TabControl id="tabs" halign="left">
                <TabItem header="Large"><Button text="L" width="250" height="90" /></TabItem>
            </TabControl>
            <TabControl id="side" placement="left" halign="left">
                <TabItem header="One"><Button text="S" width="100" height="20" /></TabItem>
                <TabItem header="Two" />
            </TabControl>
        </StackPanel></Window>)");
    velo::layoutTree(*doc.root, {0, 0, 800, 600}, fakeText());
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK_EQ(tabs->desiredSize().x, 250 + 2 * 9);
    CHECK_EQ(tabs->desiredSize().y, 36 + 1 + 90 + 8 + 9);
    auto* side = doc.getById<TabControl>("side");
    CHECK_EQ(side->desiredSize().x, 96 + 1 + 100 + 8 + 9);
    CHECK_EQ(side->desiredSize().y, 2 * 36); // Its tabs are longer than the pane
}

TEST_CASE(a_hidden_strip_gives_the_page_the_whole_control) {
    auto doc   = layOut(threeTabs(R"(strip="never")")); // Folder tabs: no pane either
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK(tabs->stripVisibility() == TabControl::StripVisibility::Never);
    CHECK(!tabs->isStripShown());
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 0x0"));
    CHECK_EQ(str(tabs->pageRect()), std::string("0,0 400x300"));
    CHECK_EQ(str(doc.getById<Widget>("t0")->bounds), std::string("0,0 400x300"));
    CHECK_EQ(doc.getById<Widget>("b1")->bounds.w, 0); // The other pages stay hidden
    CHECK_EQ(str(tabs->tabRect(0)), std::string("0,0 0x0"));
    CHECK_EQ(tabs->tabAt(10, 10), -1);
    tabs->setSelectedIndex(2);
    CHECK_EQ(str(doc.getById<Widget>("t2")->bounds), std::string("0,0 400x300"));

    auto selector = layOut(threeTabs(R"(strip="never" tabstyle="selector" placement="left")")); // No line
    CHECK_EQ(str(selector.getById<TabControl>("tabs")->pageRect()), std::string("0,0 400x300"));

    // Shown again from code
    tabs->setStripVisibility(TabControl::StripVisibility::Always);
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 400x36"));
    CHECK_EQ(str(tabs->pageRect()), std::string("9,45 382x246"));

    // The default, and only valid values
    CHECK(velo::UIFactory::loadFromMarkup(threeTabs("")).getById<TabControl>("tabs")->stripVisibility() ==
          TabControl::StripVisibility::Always);
    try {
        velo::UIFactory::loadFromMarkup(threeTabs(R"(strip="hidden")"));
        CHECK(false);
    } catch (const velo::MarkupError& error) {
        CHECK(error.message().find("'always', 'multiple' or 'never'") != std::string::npos);
    }
}

TEST_CASE(strip_multiple_shows_the_strip_with_two_tabs_or_more) {
    auto doc   = layOut(threeTabs(R"(strip="multiple")"));
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK(tabs->stripVisibility() == TabControl::StripVisibility::Multiple);
    CHECK(tabs->isStripShown());
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 400x36"));

    tabs->removeTab(0);
    tabs->removeTab(0);
    CHECK(!tabs->isStripShown());
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 0x0"));
    CHECK_EQ(str(tabs->pageRect()), std::string("0,0 400x300"));
    CHECK_EQ(str(doc.getById<Widget>("t2")->bounds), std::string("0,0 400x300"));

    tabs->addTab("Second");
    CHECK(tabs->isStripShown());
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 400x36"));
    CHECK_EQ(str(tabs->pageRect()), std::string("9,45 382x246"));
    CHECK_EQ(str(doc.getById<Widget>("t2")->bounds), std::string("9,45 382x246"));

    tabs->removeTab(0);
    tabs->removeTab(0);
    CHECK(!tabs->isStripShown()); // None
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs->pageRect()), std::string("0,0 400x300"));
}

TEST_CASE(a_hidden_strip_takes_no_room) {
    auto doc = velo::UIFactory::loadFromMarkup(R"(<Window><StackPanel padding="0">
            <TabControl id="tabs" strip="never" halign="left">
                <TabItem header="Small"><Button text="S" width="100" height="40" /></TabItem>
                <TabItem header="Large"><Button text="L" width="250" height="90" /></TabItem>
            </TabControl>
            <TabControl id="side" strip="multiple" tabstyle="selector" placement="left" halign="left">
                <TabItem header="A much longer header"><Button text="S" width="100" height="20" /></TabItem>
            </TabControl>
        </StackPanel></Window>)");
    velo::layoutTree(*doc.root, {0, 0, 800, 600}, fakeText());
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK_EQ(tabs->desiredSize().x, 250); // The largest page alone, without the pane
    CHECK_EQ(tabs->desiredSize().y, 90);
    auto* side = doc.getById<TabControl>("side");
    CHECK_EQ(side->desiredSize().x, 100); // Not the long header's strip
    CHECK_EQ(side->desiredSize().y, 20);
}

TEST_CASE(compact_tabs_are_smaller_in_either_style) {
    auto doc   = layOut(threeTabs(R"(compact="true")"));
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK(tabs->isCompact());
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 400x28")); // kCompact.tabHeight
    CHECK_EQ(str(tabs->tabRect(0)), std::string("0,0 72x28"));   // "General": 56 + 2 x 8
    CHECK_EQ(str(tabs->tabRect(1)), std::string("72,0 40x28"));  // The minimum width
    CHECK_EQ(str(tabs->pageRect()), std::string("9,37 382x254")); // Inside a 1 px border and 8 px padding, as when regular
    CHECK_EQ(tabs->desiredSize().y, 28 + 1 + 8 * 2 + 1 + 38);     // The pages' buttons are 38 px tall

    // Vertical strips are as wide as the widest header plus 2 x 10, at least 72
    auto left = layOut(threeTabs(R"(compact="true" tabstyle="selector" placement="left")"));
    tabs      = left.getById<TabControl>("tabs");
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 76x300"));
    CHECK_EQ(str(tabs->tabRect(2)), std::string("0,56 76x28"));
    CHECK_EQ(str(tabs->pageRect()), std::string("77,0 323x300"));

    // Back to the regular sizes
    tabs->setCompact(false);
    velo::layoutTree(*left.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs->stripRect()), std::string("0,0 96x300"));
    CHECK(!velo::UIFactory::loadFromMarkup(threeTabs("")).getById<TabControl>("tabs")->isCompact());
}

TEST_CASE(compact_tabs_use_the_caption_font) {
    const char* path = "C:/Windows/Fonts/segoeui.ttf";
    if (!SDL_GetPathInfo(path, nullptr)) return;
    AppFixture f; // Initializes SDL_ttf
    velo::LayoutContext ctx;
    ctx.font        = TTF_OpenFont(path, 16);
    ctx.captionFont = TTF_OpenFont(path, 13);
    CHECK(ctx.font && ctx.captionFont);
    if (!ctx.font || !ctx.captionFont) return;

    TabControl tabs;
    tabs.addTab("A rather long header");
    velo::layoutTree(tabs, {0, 0, 400, 300}, ctx);
    CHECK_EQ(tabs.tabRect(0).w, ctx.textSize("A rather long header").x + 2 * 12);
    CHECK(!tabs.renameBox().usesCaptionFont());
    tabs.setCompact(true);
    velo::layoutTree(tabs, {0, 0, 400, 300}, ctx);
    CHECK_EQ(tabs.tabRect(0).w, ctx.textSize("A rather long header", ctx.captionFont).x + 2 * 8);
    CHECK(tabs.renameBox().usesCaptionFont()); // The rename box too, so the header keeps its size
    CHECK_EQ(tabs.pageRect().y, 28 + 1 + 8); // The same padding as regular tabs

    TTF_CloseFont(ctx.font);
    TTF_CloseFont(ctx.captionFont);
}

TEST_CASE(set_selected_index_and_move_tab_from_code) {
    auto doc   = layOut(threeTabs(""));
    auto* tabs = doc.getById<TabControl>("tabs");
    int changes = 0, moves = 0;
    tabs->onSelectionChanged = [&] { ++changes; };
    tabs->onTabMoved         = [&](int, int) { ++moves; };

    tabs->setSelectedIndex(2);
    CHECK_EQ(tabs->selectedIndex(), 2);
    CHECK_EQ(str(doc.getById<Widget>("t2")->bounds), std::string("9,45 382x246")); // Laid out at once
    CHECK_EQ(doc.getById<Widget>("t0")->bounds.w, 0);

    tabs->moveTab(2, 0); // The selection stays on the moved tab
    CHECK_EQ(headers(*tabs), std::string("Colors|General|A"));
    CHECK_EQ(tabs->selectedIndex(), 0);
    CHECK_EQ(str(tabs->tabRect(0)), std::string("0,0 72x36"));
    tabs->moveTab(1, 2); // Another tab moves past the selected one, which stays put
    CHECK_EQ(headers(*tabs), std::string("Colors|A|General"));
    CHECK_EQ(tabs->selectedIndex(), 0);
    tabs->moveTab(0, 99);
    CHECK_EQ(headers(*tabs), std::string("A|General|Colors"));
    CHECK_EQ(tabs->selectedIndex(), 2);
    CHECK_EQ(changes, 0); // Callbacks are for the user's changes only
    CHECK_EQ(moves, 0);
}

TEST_CASE(add_tab_from_code) {
    TabControl tabs;
    CHECK_EQ(tabs.selectedIndex(), -1);
    TabItem& first = tabs.addTab("First", std::make_unique<Button>("Hi", 80, 30));
    tabs.addTab("Second");
    CHECK_EQ(tabs.tabCount(), 2);
    CHECK_EQ(tabs.selectedIndex(), 0);
    CHECK(tabs.selectedTab() == &first);
    CHECK_EQ(first.getChildren().size(), size_t{1});
    CHECK(first.parent() == &tabs);
    first.setHeader("Renamed");
    CHECK_EQ(tabs.tab(0)->header(), std::string("Renamed"));
}

TEST_CASE(strip_scrolls_to_keep_the_selected_tab_in_view) {
    // Three tabs, 80 + 48 + 72 = 200 px, in a 120 px wide control
    auto doc   = layOut(threeTabs(""), 120, 200);
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK_EQ(tabs->stripOffset(), 0);
    tabs->setSelectedIndex(2);
    CHECK_EQ(tabs->stripOffset(), 80); // Its end at the strip's end
    CHECK_EQ(str(tabs->tabRect(2)), std::string("48,0 72x36"));
    tabs->setSelectedIndex(0);
    CHECK_EQ(tabs->stripOffset(), 0);

    // Wider again: no scrolling needed
    tabs->setSelectedIndex(2);
    velo::layoutTree(*doc.root, {0, 0, 400, 200}, fakeText());
    CHECK_EQ(tabs->stripOffset(), 0);
}

// --- In a window ---

TEST_CASE(clicking_a_tab_selects_it_and_focuses_the_tab_control) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(""));
    TabControl& tabs = tabsOf(window);
    int changes = 0;
    tabs.onSelectionChanged = [&] { ++changes; };
    int ones = 0;
    window.getById<Button>("b1")->onClick = [&] { ++ones; };

    // The hidden page's button is laid out with no size: nothing can click it
    CHECK_EQ(window.getById<Button>("b1")->bounds.w, 0);

    clickTab(f, window, 1);
    CHECK_EQ(tabs.selectedIndex(), 1);
    CHECK_EQ(changes, 1);
    CHECK(window.focusedWidget() == &tabs);
    CHECK(window.getById<Button>("b1")->bounds.w > 0);
    CHECK_EQ(window.getById<Button>("b0")->bounds.w, 0);
    clickTab(f, window, 1); // Already selected
    CHECK_EQ(changes, 1);

    clickCenter(window, "b1");
    f.app.processEvents();
    CHECK_EQ(ones, 1);
    CHECK(window.focusedWidget() == window.getById<Button>("b1"));

    // A click on the page where nothing takes focus doesn't focus the tab control
    window.setFocus(nullptr);
    const SDL_Rect page = tabs.pageRect();
    click(window, page.x + page.w - 5, page.y + page.h - 5);
    f.app.processEvents();
    CHECK(window.focusedWidget() == nullptr);
}

TEST_CASE(arrow_keys_home_and_end_select_tabs) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(""));
    TabControl& tabs = tabsOf(window);
    int changes = 0;
    tabs.onSelectionChanged = [&] { ++changes; };
    window.setFocus(&tabs);

    tapKey(f, window, SDLK_RIGHT);
    CHECK_EQ(tabs.selectedIndex(), 1);
    tapKey(f, window, SDLK_RIGHT);
    tapKey(f, window, SDLK_RIGHT); // No wrapping
    CHECK_EQ(tabs.selectedIndex(), 2);
    tapKey(f, window, SDLK_HOME);
    CHECK_EQ(tabs.selectedIndex(), 0);
    tapKey(f, window, SDLK_END);
    CHECK_EQ(tabs.selectedIndex(), 2);
    tapKey(f, window, SDLK_LEFT);
    CHECK_EQ(tabs.selectedIndex(), 1);
    CHECK_EQ(changes, 5);
    tapKey(f, window, SDLK_DOWN); // Across horizontal tabs: not for the tab control
    CHECK_EQ(tabs.selectedIndex(), 1);
    CHECK(window.focusedWidget() == &tabs);
}

TEST_CASE(up_and_down_select_vertical_tabs) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(placement="left")"));
    TabControl& tabs = tabsOf(window);
    window.setFocus(&tabs);
    tapKey(f, window, SDLK_DOWN);
    CHECK_EQ(tabs.selectedIndex(), 1);
    tapKey(f, window, SDLK_RIGHT);
    CHECK_EQ(tabs.selectedIndex(), 1);
    tapKey(f, window, SDLK_UP);
    CHECK_EQ(tabs.selectedIndex(), 0);
}

TEST_CASE(ctrl_tab_switches_tabs_from_inside_a_page) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(""));
    TabControl& tabs = tabsOf(window);
    auto* name = window.getById<TextBox>("name");
    window.setFocus(name);

    tapKey(f, window, SDLK_TAB, SDL_KMOD_LCTRL);
    CHECK_EQ(tabs.selectedIndex(), 1);
    // The text box is hidden now: the focus goes to the tab control
    CHECK(window.focusedWidget() == &tabs);

    tapKey(f, window, SDLK_TAB, SDL_KMOD_LCTRL);
    tapKey(f, window, SDLK_TAB, SDL_KMOD_LCTRL); // Wraps around
    CHECK_EQ(tabs.selectedIndex(), 0);
    tapKey(f, window, SDLK_TAB, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT);
    CHECK_EQ(tabs.selectedIndex(), 2);
    tapKey(f, window, SDLK_PAGEUP, SDL_KMOD_LCTRL);
    CHECK_EQ(tabs.selectedIndex(), 1);
    tapKey(f, window, SDLK_PAGEDOWN, SDL_KMOD_RCTRL);
    CHECK_EQ(tabs.selectedIndex(), 2);

    // From a button on the shown page, which keeps the focus
    window.setFocus(window.getById<Button>("b2"));
    tapKey(f, window, SDLK_PAGEDOWN, SDL_KMOD_LCTRL);
    CHECK_EQ(tabs.selectedIndex(), 0);
    CHECK(window.focusedWidget() == &tabs);

    // Without reordering, Ctrl+Shift+PgDn does nothing
    tapKey(f, window, SDLK_PAGEDOWN, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT);
    CHECK_EQ(headers(tabs), std::string("General|Advanced|About"));
}

TEST_CASE(tab_order_skips_hidden_pages_and_set_focus_shows_the_page) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(""));
    TabControl& tabs = tabsOf(window);
    auto* name = window.getById<TextBox>("name");
    auto* b0   = window.getById<Button>("b0");

    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == &tabs); // Before its pages
    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == name);
    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == b0);
    tapKey(f, window, SDLK_TAB); // b1 and b2 are on hidden pages
    CHECK(window.focusedWidget() == &tabs);

    // Focusing a widget on a hidden page from code shows its page
    CHECK(window.setFocus(window.getById<Button>("b2")));
    CHECK_EQ(tabs.selectedIndex(), 2);
    CHECK(window.getById<Button>("b2")->bounds.w > 0);
    f.app.processEvents();
    CHECK(window.focusedWidget() == window.getById<Button>("b2"));

    // Switching from code hides the focused widget: the focus moves to the tabs
    tabs.setSelectedIndex(0);
    f.app.processEvents();
    CHECK(window.focusedWidget() == &tabs);
}

TEST_CASE(tab_order_skips_widgets_with_a_size_of_their_own_on_hidden_pages) {
    AppFixture f;
    velo::Window& window = f.app.createWindow(R"(
        <Window title="Pages" width="400" height="300">
            <TabControl id="tabs" placement="left">
                <TabItem header="One"><StackPanel><Button id="one" text="One" width="80" height="32" /></StackPanel></TabItem>
                <TabItem header="Two"><StackPanel><Button id="two" text="Two" width="80" height="32" /></StackPanel></TabItem>
            </TabControl>
        </Window>)");
    auto* tabs = window.getById<velo::TabControl>("tabs");
    window.setFocus(tabs);
    tabs->setSelectedIndex(1);
    f.app.processEvents();
    tap(window, SDLK_TAB);
    f.app.processEvents();
    CHECK(window.focusedWidget() == window.getById<velo::Widget>("two"));
    CHECK_EQ(tabs->selectedIndex(), 1);
    tap(window, SDLK_TAB); // Around, past the hidden page's
    f.app.processEvents();
    CHECK(window.focusedWidget() == tabs);
    CHECK_EQ(tabs->selectedIndex(), 1);
}

TEST_CASE(tab_keys_switch_pages_behind_a_hidden_strip) {
    AppFixture f;
    Window& window   = f.app.createWindow(windowWith(R"(strip="never" allowrename="true" allowreorder="true")"));
    TabControl& tabs = tabsOf(window);
    auto* name = window.getById<TextBox>("name");

    // No tab stop: Tab goes straight to the page
    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == name);

    tapKey(f, window, SDLK_TAB, SDL_KMOD_LCTRL);
    CHECK_EQ(tabs.selectedIndex(), 1);
    CHECK(window.focusedWidget() == &tabs); // The text box is hidden: Ctrl+Tab goes on working from here
    tapKey(f, window, SDLK_PAGEDOWN, SDL_KMOD_LCTRL);
    CHECK_EQ(tabs.selectedIndex(), 2);
    tapKey(f, window, SDLK_PAGEUP, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT); // Moves the tab, from code's point of view
    CHECK_EQ(headers(tabs), std::string("General|About|Advanced"));

    // The keys for the strip do nothing, nor does renaming
    tapKey(f, window, SDLK_RIGHT);
    tapKey(f, window, SDLK_HOME);
    CHECK_EQ(tabs.selectedIndex(), 1);
    tapKey(f, window, SDLK_F2);
    CHECK(!tabs.isRenaming());
    CHECK(!tabs.startRename(1));

    // Tab from the tab control moves on into the page
    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == window.getById<Button>("b2"));
}

TEST_CASE(hiding_the_strip_ends_a_rename) {
    AppFixture f;
    Window& window   = f.app.createWindow(windowWith(R"(strip="multiple" allowrename="true")"));
    TabControl& tabs = tabsOf(window);
    f.app.processEvents();
    window.setFocus(&tabs);
    CHECK(tabs.startRename(0));
    tabs.renameBox().setText("Renamed");
    tabs.setStripVisibility(TabControl::StripVisibility::Never);
    CHECK(!tabs.isRenaming());
    CHECK_EQ(tabs.tab(0)->header(), std::string("Renamed"));
    f.app.processEvents(); // Lays out and draws without the strip
    CHECK_EQ(str(tabs.pageRect()), str(tabs.bounds));

    // Closing down to one tab hides a strip shown only for several
    tabs.setStripVisibility(TabControl::StripVisibility::Multiple);
    f.app.processEvents();
    CHECK(tabs.stripRect().h > 0);
    CHECK(tabs.closeTab(2));
    CHECK(tabs.closeTab(1));
    f.app.processEvents();
    CHECK_EQ(str(tabs.stripRect()), std::string("0,0 0x0"));
    CHECK_EQ(str(tabs.pageRect()), str(tabs.bounds));
}

TEST_CASE(nested_tab_controls_take_ctrl_tab_innermost_first) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Nested" chrome="system" width="400" height="300">
            <TabControl id="outer">
                <TabItem header="Outer 1">
                    <TabControl id="inner" placement="left">
                        <TabItem header="Inner 1"><Button id="deep" text="Deep" /></TabItem>
                        <TabItem header="Inner 2" />
                    </TabControl>
                </TabItem>
                <TabItem header="Outer 2"><Button id="other" text="Other" /></TabItem>
            </TabControl>
        </Window>)");
    auto* outer = window.getById<TabControl>("outer");
    auto* inner = window.getById<TabControl>("inner");
    window.setFocus(window.getById<Button>("deep"));
    tapKey(f, window, SDLK_TAB, SDL_KMOD_LCTRL);
    CHECK_EQ(inner->selectedIndex(), 1);
    CHECK_EQ(outer->selectedIndex(), 0);
    CHECK(window.focusedWidget() == inner);

    // Showing a widget inside a hidden inner page selects both tabs
    window.setFocus(window.getById<Button>("other"));
    CHECK_EQ(outer->selectedIndex(), 1);
    CHECK(window.setFocus(window.getById<Button>("deep")));
    CHECK_EQ(outer->selectedIndex(), 0);
    CHECK_EQ(inner->selectedIndex(), 0);
    CHECK(window.getById<Button>("deep")->bounds.w > 0);
    f.app.processEvents();
    CHECK(window.focusedWidget() == window.getById<Button>("deep"));

    // A focused widget two hidden levels deep goes to the outer tab control
    outer->setSelectedIndex(1);
    f.app.processEvents();
    CHECK(window.focusedWidget() == outer);
}

// --- Dragging ---

TEST_CASE(dragging_a_tab_needs_allow_reorder) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(""));
    TabControl& tabs = tabsOf(window);
    const SDL_Point from = centerOf(tabs.tabRect(0));
    const SDL_Rect last  = tabs.tabRect(2);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, from.x, from.y);
    mouseAt(window, SDL_EVENT_MOUSE_MOTION, last.x + last.w - 2, from.y);
    f.app.processEvents();
    CHECK(!tabs.isDragging());
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, last.x + last.w - 2, from.y);
    f.app.processEvents();
    CHECK_EQ(headers(tabs), std::string("General|Advanced|About"));
    CHECK_EQ(tabs.selectedIndex(), 0);
}

TEST_CASE(dragging_a_tab_moves_it_past_the_middle_of_its_neighbours) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowreorder="true")"));
    TabControl& tabs = tabsOf(window);
    std::vector<std::pair<int, int>> moves;
    tabs.onTabMoved = [&](int from, int to) { moves.push_back({from, to}); };

    const SDL_Rect first  = tabs.tabRect(0);
    const SDL_Rect second = tabs.tabRect(1);
    const int y           = first.y + first.h / 2;
    const int grabX       = first.x + 10;
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, grabX, y);
    mouseAt(window, SDL_EVENT_MOUSE_MOTION, grabX + 2, y); // Under the threshold
    f.app.processEvents();
    CHECK(!tabs.isDragging());

    // Its right edge just short of the middle of the next tab: stays
    const int toMiddle = second.x + second.w / 2 - (first.x + first.w);
    mouseAt(window, SDL_EVENT_MOUSE_MOTION, grabX + toMiddle, y);
    f.app.processEvents();
    CHECK(tabs.isDragging());
    CHECK_EQ(headers(tabs), std::string("General|Advanced|About"));
    CHECK_EQ(tabs.tabRect(0).x, first.x + toMiddle); // Drawn under the pointer

    mouseAt(window, SDL_EVENT_MOUSE_MOTION, grabX + toMiddle + 1, y);
    f.app.processEvents();
    CHECK_EQ(headers(tabs), std::string("Advanced|General|About"));
    CHECK_EQ(tabs.selectedIndex(), 1); // Still the dragged tab
    CHECK_EQ(tabs.tabRect(0).x, first.x); // The neighbour took its place
    CHECK(moves.empty());                 // Reported on release

    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, grabX + toMiddle + 1, y);
    f.app.processEvents();
    CHECK(!tabs.isDragging());
    CHECK_EQ(moves.size(), size_t{1});
    if (!moves.empty()) {
        CHECK_EQ(moves[0].first, 0);
        CHECK_EQ(moves[0].second, 1);
    }
    CHECK_EQ(tabs.tabRect(1).x, first.x + second.w); // Settled in its slot

    // Dragged far left: clamped to the start of the strip, and first again
    const SDL_Point at = centerOf(tabs.tabRect(1));
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
    mouseAt(window, SDL_EVENT_MOUSE_MOTION, -500, at.y);
    f.app.processEvents();
    CHECK_EQ(tabs.tabRect(0).x, tabs.stripRect().x);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, -500, at.y);
    f.app.processEvents();
    CHECK_EQ(headers(tabs), std::string("General|Advanced|About"));
    CHECK_EQ(moves.size(), size_t{2});
    if (moves.size() == 2) {
        CHECK_EQ(moves[1].first, 1);
        CHECK_EQ(moves[1].second, 0);
    }
}

TEST_CASE(escape_cancels_a_drag) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowreorder="true" placement="left")"));
    TabControl& tabs = tabsOf(window);
    int moves = 0;
    tabs.onTabMoved = [&](int, int) { ++moves; };

    const SDL_Point from = centerOf(tabs.tabRect(0));
    const SDL_Rect last  = tabs.tabRect(2);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, from.x, from.y);
    mouseAt(window, SDL_EVENT_MOUSE_MOTION, from.x, last.y + last.h - 1); // Down, along the vertical strip
    f.app.processEvents();
    CHECK_EQ(headers(tabs), std::string("Advanced|About|General"));
    tapKey(f, window, SDLK_ESCAPE);
    CHECK(!tabs.isDragging());
    CHECK_EQ(headers(tabs), std::string("General|Advanced|About"));
    CHECK_EQ(tabs.selectedIndex(), 0);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, from.x, last.y + last.h - 1);
    f.app.processEvents();
    CHECK_EQ(headers(tabs), std::string("General|Advanced|About"));
    CHECK_EQ(moves, 0);
}

TEST_CASE(tabs_slide_aside_while_one_is_dragged) {
    AppFixture f;
    f.app.setAnimations(true);
    for (const char* attributes : {R"(allowreorder="true")", R"(allowreorder="true" tabstyle="selector")"}) {
        Window& window   = f.app.createWindow(windowWith(attributes));
        TabControl& tabs = tabsOf(window);
        f.app.processEvents();
        const SDL_Rect first = tabs.tabRect(0), second = tabs.tabRect(1);
        const int y = first.y + first.h / 2, grabX = first.x + 10;
        const auto settle = [&] {
            for (int i = 0; i < 200 && tabs.nextTick(); ++i) tabs.tick(tabs.nextTick());
            CHECK_EQ(tabs.nextTick(), Uint64(0)); // Still once there
        };

        mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, grabX, y);
        mouseAt(window, SDL_EVENT_MOUSE_MOTION, grabX + second.w, y);
        f.app.processEvents();
        CHECK_EQ(headers(tabs), std::string("Advanced|General|About")); // At once
        CHECK(tabs.nextTick() != 0);
        tabs.tick(tabs.nextTick());
        CHECK(tabs.tabRect(0).x > first.x); // On its way
        CHECK(tabs.tabRect(0).x < second.x);
        settle();
        CHECK_EQ(tabs.tabRect(0).x, first.x);
        CHECK_EQ(tabs.tabRect(1).x, first.x + second.w); // The dragged one, under the pointer

        // Let go of a little further, it slides into its place
        mouseAt(window, SDL_EVENT_MOUSE_MOTION, grabX + second.w + 12, y);
        f.app.processEvents();
        CHECK_EQ(tabs.tabRect(1).x, first.x + second.w + 12);
        mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, grabX + second.w + 12, y);
        f.app.processEvents();
        CHECK(!tabs.isDragging());
        CHECK(tabs.nextTick() != 0);
        settle();
        CHECK_EQ(tabs.tabRect(1).x, first.x + second.w);

        // Esc: all slide back
        const SDL_Point at = centerOf(tabs.tabRect(1));
        mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
        mouseAt(window, SDL_EVENT_MOUSE_MOTION, -500, at.y);
        f.app.processEvents();
        settle();
        CHECK_EQ(headers(tabs), std::string("General|Advanced|About"));
        tapKey(f, window, SDLK_ESCAPE);
        CHECK_EQ(headers(tabs), std::string("Advanced|General|About"));
        CHECK(tabs.tabRect(1).x < first.x + second.w);
        settle();
        CHECK_EQ(tabs.tabRect(0).x, first.x);
        CHECK_EQ(tabs.tabRect(1).x, first.x + second.w);
        mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y);
        f.app.processEvents();

        // By the keys too; from code they jump
        tapKey(f, window, SDLK_PAGEUP, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT);
        CHECK_EQ(headers(tabs), std::string("General|Advanced|About"));
        CHECK(tabs.nextTick() != 0);
        settle();
        CHECK_EQ(tabs.tabRect(0).x, first.x);
        tabs.moveTab(0, 2);
        CHECK_EQ(tabs.nextTick(), Uint64(0));
        CHECK_EQ(tabs.tabRect(0).x, first.x);

        // Removed while they slide
        tabs.moveTab(2, 0);
        tapKey(f, window, SDLK_PAGEDOWN, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT);
        tabs.removeTab(1);
        settle();
        CHECK_EQ(tabs.tabRect(0).x, first.x);
        CHECK_EQ(tabs.tabRect(1).x, first.x + tabs.tabRect(0).w);
    }
}

TEST_CASE(ctrl_shift_page_keys_move_the_selected_tab) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowreorder="true")"));
    TabControl& tabs = tabsOf(window);
    std::vector<std::pair<int, int>> moves;
    tabs.onTabMoved = [&](int from, int to) { moves.push_back({from, to}); };
    window.setFocus(window.getById<TextBox>("name")); // Also from inside a page

    tapKey(f, window, SDLK_PAGEDOWN, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT);
    CHECK_EQ(headers(tabs), std::string("Advanced|General|About"));
    CHECK_EQ(tabs.selectedIndex(), 1);
    CHECK(window.focusedWidget() == window.getById<TextBox>("name")); // Its page is still shown
    tapKey(f, window, SDLK_PAGEDOWN, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT);
    tapKey(f, window, SDLK_PAGEDOWN, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT); // Already last
    CHECK_EQ(headers(tabs), std::string("Advanced|About|General"));
    tapKey(f, window, SDLK_PAGEUP, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT);
    CHECK_EQ(headers(tabs), std::string("Advanced|General|About"));
    CHECK_EQ(moves.size(), size_t{3});
    if (moves.size() == 3) {
        CHECK_EQ(moves[2].first, 2);
        CHECK_EQ(moves[2].second, 1);
    }
}

// --- Renaming ---

TEST_CASE(double_click_renames_only_with_allow_rename) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(""));
    TabControl& tabs = tabsOf(window);
    doubleClickTab(f, window, 1);
    CHECK_EQ(tabs.selectedIndex(), 1);
    CHECK(!tabs.isRenaming());
    tapKey(f, window, SDLK_F2);
    CHECK(!tabs.isRenaming());
    CHECK(!SDL_TextInputActive(window.sdlWindow()));
}

TEST_CASE(double_click_edits_the_header_and_enter_keeps_it) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowrename="true")"));
    TabControl& tabs = tabsOf(window);
    std::vector<int> renamed;
    tabs.onTabRenamed = [&](int index) { renamed.push_back(index); };

    clickTab(f, window, 1);
    CHECK(!tabs.isRenaming()); // A single click only selects
    doubleClickTab(f, window, 1);
    CHECK(tabs.isRenaming());
    CHECK_EQ(tabs.renamingIndex(), 1);
    CHECK_EQ(tabs.renameBox().getText(), std::string("Advanced"));
    CHECK(tabs.renameBox().hasSelection()); // Typing replaces the old name
    CHECK(tabs.renameBox().isFocused());
    CHECK(SDL_TextInputActive(window.sdlWindow()));
    CHECK(tabs.nextTick() != 0); // Its caret blinks

    typeText(window, "Expert");
    f.app.processEvents();
    CHECK_EQ(tabs.renameBox().getText(), std::string("Expert"));
    CHECK_EQ(tabs.tab(1)->header(), std::string("Advanced")); // Not yet

    tapKey(f, window, SDLK_RETURN);
    CHECK(!tabs.isRenaming());
    CHECK_EQ(tabs.tab(1)->header(), std::string("Expert"));
    CHECK_EQ(renamed.size(), size_t{1});
    CHECK(!SDL_TextInputActive(window.sdlWindow()));
    CHECK(window.focusedWidget() == &tabs);
}

TEST_CASE(escape_and_an_empty_name_keep_the_old_header) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowrename="true")"));
    TabControl& tabs = tabsOf(window);
    int renamed = 0;
    tabs.onTabRenamed = [&](int) { ++renamed; };

    doubleClickTab(f, window, 0);
    typeText(window, "Basics");
    f.app.processEvents();
    tapKey(f, window, SDLK_ESCAPE); // Doesn't reach anything else
    CHECK(!tabs.isRenaming());
    CHECK_EQ(tabs.tab(0)->header(), std::string("General"));

    window.setFocus(&tabs);
    tapKey(f, window, SDLK_F2);
    CHECK(tabs.isRenaming());
    tapKey(f, window, SDLK_DELETE);
    CHECK_EQ(tabs.renameBox().getText(), std::string(""));
    tapKey(f, window, SDLK_RETURN);
    CHECK_EQ(tabs.tab(0)->header(), std::string("General"));
    CHECK_EQ(renamed, 0);
}

TEST_CASE(clicking_elsewhere_or_tab_keeps_the_new_name) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowrename="true")"));
    TabControl& tabs = tabsOf(window);

    // A click on another tab keeps the name and selects that tab
    doubleClickTab(f, window, 0);
    typeText(window, "Basics");
    f.app.processEvents();
    clickTab(f, window, 2);
    CHECK(!tabs.isRenaming());
    CHECK_EQ(tabs.tab(0)->header(), std::string("Basics"));
    CHECK_EQ(tabs.selectedIndex(), 2);

    // Tab keeps it and moves the focus on
    doubleClickTab(f, window, 2);
    typeText(window, "Credits");
    f.app.processEvents();
    tapKey(f, window, SDLK_TAB);
    CHECK(!tabs.isRenaming());
    CHECK_EQ(tabs.tab(2)->header(), std::string("Credits"));
    CHECK(window.focusedWidget() == window.getById<Button>("b2"));

    // Focusing a page's widget with a click keeps it too
    window.setFocus(&tabs);
    tapKey(f, window, SDLK_F2);
    typeText(window, "Thanks");
    f.app.processEvents();
    clickCenter(window, "b2");
    f.app.processEvents();
    CHECK(!tabs.isRenaming());
    CHECK_EQ(tabs.tab(2)->header(), std::string("Thanks"));
}

TEST_CASE(rename_box_keeps_its_keys_and_clicks) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowrename="true" allowreorder="true")"));
    TabControl& tabs = tabsOf(window);
    doubleClickTab(f, window, 1);
    CHECK(tabs.isRenaming());

    // Arrows edit, they don't switch tabs; Up/Down do nothing
    tapKey(f, window, SDLK_HOME);
    tapKey(f, window, SDLK_RIGHT);
    CHECK_EQ(tabs.renameBox().caret(), size_t{1});
    tapKey(f, window, SDLK_DOWN);
    CHECK(tabs.isRenaming());
    CHECK_EQ(tabs.selectedIndex(), 1);

    // Modifiers pressed on their own, on the way to a capital or a shortcut, don't end it
    tapKey(f, window, SDLK_LSHIFT, SDL_KMOD_LSHIFT);
    tapKey(f, window, SDLK_RSHIFT, SDL_KMOD_RSHIFT);
    tapKey(f, window, SDLK_LCTRL, SDL_KMOD_LCTRL);
    tapKey(f, window, SDLK_CAPSLOCK);
    CHECK(tabs.isRenaming());

    // A press in the box places the caret rather than ending the edit or dragging
    const SDL_Rect box = tabs.renameBox().bounds;
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, box.x + box.w - 3, box.y + box.h / 2);
    mouseAt(window, SDL_EVENT_MOUSE_MOTION, box.x + box.w + 40, box.y + box.h / 2);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, box.x + box.w + 40, box.y + box.h / 2);
    f.app.processEvents();
    CHECK(tabs.isRenaming());
    CHECK(!tabs.isDragging());
    CHECK_EQ(tabs.renameBox().caret(), tabs.renameBox().getText().size());

    // Ctrl+Tab ends the edit and switches
    typeText(window, "!");
    f.app.processEvents();
    tapKey(f, window, SDLK_TAB, SDL_KMOD_LCTRL);
    CHECK(!tabs.isRenaming());
    CHECK_EQ(tabs.tab(1)->header(), std::string("Advanced!"));
    CHECK_EQ(tabs.selectedIndex(), 2);
}

TEST_CASE(rename_box_counts_clicks_afresh) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowrename="true" compact="true")"));
    TabControl& tabs = tabsOf(window);
    TextBox& box     = tabs.renameBox();
    doubleClickTab(f, window, 1);
    CHECK(tabs.isRenaming());
    CHECK(box.hasSelection());

    // SDL counts a quick click after the double-click as the third: in the box it is the first
    const SDL_Point at = {box.bounds.x + TextBox::kPaddingX + 2, box.bounds.y + box.bounds.h / 2};
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, 3);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, 3);
    f.app.processEvents();
    CHECK(!box.hasSelection());
    CHECK_EQ(box.caret(), size_t{0});

    // The next one is its double-click, selecting the word
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, 4);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, 4);
    f.app.processEvents();
    CHECK(box.hasSelection());

    // A new run of clicks counts as it comes
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, 1);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, 1);
    f.app.processEvents();
    CHECK(!box.hasSelection());
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, 2);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, 2);
    f.app.processEvents();
    CHECK(box.hasSelection());
    CHECK(tabs.isRenaming());
}

TEST_CASE(renaming_a_tab_resizes_it) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowrename="true")"));
    TabControl& tabs = tabsOf(window);
    const int before = tabs.tabRect(0).w;
    const int nextX  = tabs.tabRect(1).x;
    doubleClickTab(f, window, 0);
    typeText(window, "A much longer header");
    f.app.processEvents();
    tapKey(f, window, SDLK_RETURN);
    CHECK(tabs.tabRect(0).w > before);
    CHECK_EQ(tabs.tabRect(1).x, tabs.tabRect(0).x + tabs.tabRect(0).w);
    CHECK(tabs.tabRect(1).x > nextX);
}

TEST_CASE(rename_needs_focus_and_ends_when_the_window_is_deactivated) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith(R"(allowrename="true")"));
    TabControl& tabs = tabsOf(window);
    CHECK(!tabs.startRename(0)); // Not focused
    window.setFocus(&tabs);
    CHECK(tabs.startRename(2));
    CHECK_EQ(tabs.selectedIndex(), 2); // Renaming shows the tab
    typeText(window, "Later");
    f.app.processEvents();
    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_LOST);
    f.app.processEvents();
    CHECK(!tabs.isRenaming());
    CHECK_EQ(tabs.tab(2)->header(), std::string("Later"));
    CHECK(!tabs.startRename(5));
}

// --- Scrolling the strip and drawing ---

TEST_CASE(wheel_scrolls_an_overflowing_strip) {
    AppFixture f;
    Window& window = f.app.createWindow(windowWith("", 140, 200));
    TabControl& tabs = tabsOf(window);
    const SDL_Rect strip = tabs.stripRect();
    CHECK_EQ(tabs.stripOffset(), 0);
    wheel(window, strip.x + 20, strip.y + 10, -1.0f); // Down: towards the last tab
    f.app.processEvents();
    CHECK(tabs.stripOffset() > 0);
    const int most = tabs.stripOffset();
    wheel(window, strip.x + 20, strip.y + 10, -5.0f);
    f.app.processEvents();
    CHECK(tabs.stripOffset() >= most);
    CHECK_EQ(tabs.tabRect(2).x + tabs.tabRect(2).w, strip.x + strip.w); // The last tab's end at the strip's end
    wheel(window, strip.x + 20, strip.y + 100, 5.0f); // Over the page: not for the strip
    f.app.processEvents();
    CHECK(tabs.stripOffset() > 0);
    wheel(window, strip.x + 20, strip.y + 10, 10.0f);
    f.app.processEvents();
    CHECK_EQ(tabs.stripOffset(), 0);

    // Natural scrolling: the system has turned the amount around already
    wheel(window, strip.x + 20, strip.y + 10, -1.0f, SDL_MOUSEWHEEL_FLIPPED);
    f.app.processEvents();
    CHECK(tabs.stripOffset() > 0);
    wheel(window, strip.x + 20, strip.y + 10, 10.0f, SDL_MOUSEWHEEL_FLIPPED);
    f.app.processEvents();
    CHECK_EQ(tabs.stripOffset(), 0);

    // Keys bring the selected tab into view
    window.setFocus(&tabs);
    tapKey(f, window, SDLK_END);
    CHECK(tabs.stripOffset() > 0);
}

TEST_CASE(tab_controls_render_in_every_theme_and_state) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Tabs" chrome="system" width="500" height="560">
            <Grid columns="*,*" rows="*,*,*,*">
                <TabControl id="top" tabstyle="selector" allowrename="true" allowreorder="true">
                    <TabItem header="One"><Label text="1" /></TabItem>
                    <TabItem header="Two" />
                </TabControl>
                <TabControl id="bottom" tabstyle="selector" placement="bottom" closebuttons="true" column="1">
                    <TabItem header="One" /><TabItem header="Two" />
                </TabControl>
                <TabControl id="left" tabstyle="selector" placement="left" closebuttons="true" row="1">
                    <TabItem header="One" /><TabItem header="Two" />
                </TabControl>
                <TabControl id="right" tabstyle="selector" placement="right" row="1" column="1">
                    <TabItem header="One" /><TabItem header="Two" />
                </TabControl>
                <TabControl id="folder" allowrename="true" allowreorder="true" row="2">
                    <TabItem header="One"><Label text="1" /></TabItem>
                    <TabItem header="Two" enabled="false" />
                </TabControl>
                <TabControl id="folderLeft" placement="left" compact="true" closebuttons="true" row="2" column="1">
                    <TabItem header="One" /><TabItem header="Two" />
                </TabControl>
                <TabControl id="joined" tabstyle="joined" allowrename="true" allowreorder="true" row="3">
                    <TabItem header="One"><Label text="1" /></TabItem>
                    <TabItem header="Two" />
                    <TabItem header="Three" enabled="false" />
                </TabControl>
                <TabControl id="joinedLeft" tabstyle="joined" placement="left" compact="true" closebuttons="true" row="3" column="1">
                    <TabItem header="One" /><TabItem header="Two" /><TabItem header="Three" />
                </TabControl>
            </Grid>
        </Window>)");
    for (TabControl* top : {window.getById<TabControl>("top"), window.getById<TabControl>("folder"),
                            window.getById<TabControl>("joined")}) {
        for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                         velo::Theme::nord()}) {
            f.app.setTheme(theme);
            window.moveFocus(); // Focus rings
            f.app.processEvents();

            // Mid-drag and mid-rename draw too
            const SDL_Point at = centerOf(top->tabRect(0));
            mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
            mouseAt(window, SDL_EVENT_MOUSE_MOTION, at.x + 30, at.y);
            f.app.processEvents();
            CHECK(top->isDragging());
            tapKey(f, window, SDLK_ESCAPE);
            mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x + 30, at.y);
            f.app.processEvents();
            CHECK(top->startRename(0));
            f.app.processEvents();
            top->endRename(false);
            f.app.processEvents();
        }
    }

    // A hovered and a pressed close button
    auto* left         = window.getById<TabControl>("left");
    const SDL_Point at = centerOf(left->closeButtonRect(1));
    mouseAt(window, SDL_EVENT_MOUSE_MOTION, at.x, at.y);
    f.app.processEvents();
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
    f.app.processEvents();
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x + 200, at.y);
    f.app.processEvents();
    CHECK_EQ(left->tabCount(), 2);
}

// --- Closing tabs ---

namespace {

std::string closableTabs(const char* attributes) {
    return std::string(R"(<Window title="Tabs" chrome="system" width="500" height="240">
            <TabControl id="tabs" closebuttons="true" )") + attributes + R"(>
                <TabItem id="t0" header="General">
                    <StackPanel><TextBox id="name" /><Button id="b0" text="Zero" /></StackPanel>
                </TabItem>
                <TabItem id="t1" header="Home" closable="false">
                    <StackPanel><Button id="b1" text="One" /></StackPanel>
                </TabItem>
                <TabItem id="t2" header="About">
                    <StackPanel><Button id="b2" text="Two" /></StackPanel>
                </TabItem>
            </TabControl>
        </Window>)";
}

void clickAt(AppFixture& f, Window& window, SDL_Point at, Uint8 button = SDL_BUTTON_LEFT) {
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, button);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, button);
    f.app.processEvents();
}

} // namespace

TEST_CASE(close_buttons_from_markup_widen_closable_tabs) {
    velo::UIDocument plain  = layOut(threeTabs(""));
    velo::UIDocument closer = layOut(threeTabs(R"(closebuttons="true")"));
    auto& without = *plain.getById<TabControl>("tabs");
    auto& with    = *closer.getById<TabControl>("tabs");
    CHECK(!without.hasCloseButtons());
    CHECK(with.hasCloseButtons());
    CHECK(with.tab(0)->isClosable());
    CHECK_EQ(str(without.closeButtonRect(0)), std::string("0,0 0x0"));

    // "General": 56 px of text, 12 px either side, then the 20 px button,
    // ending 6 px from the tab's end; the folder style's other tabs sit 3 px lower
    CHECK_EQ(with.tabRect(0).w, without.tabRect(0).w + 20);
    CHECK_EQ(str(with.tabRect(0)), std::string("0,0 100x36"));
    CHECK_EQ(str(with.closeButtonRect(0)), std::string("74,8 20x20"));
    CHECK_EQ(with.closeButtonRect(1).y, 8 + 1); // Centered on the lower face: 33 px from 3 down
    CHECK_EQ(with.closeButtonAt(80, 15), 0);
    CHECK_EQ(with.closeButtonAt(60, 15), -1);

    velo::UIDocument mixed = layOut(R"(<Window><TabControl id="tabs" closebuttons="true">
            <TabItem header="General" closable="false" /><TabItem header="Other" />
        </TabControl></Window>)");
    auto& tabs = *mixed.getById<TabControl>("tabs");
    CHECK(!tabs.tab(0)->isClosable());
    CHECK_EQ(tabs.tabRect(0).w, 80);
    CHECK_EQ(str(tabs.closeButtonRect(0)), std::string("0,0 0x0"));
    CHECK(tabs.closeButtonRect(1).w > 0);

    // Vertical tabs: the strip widens for the button, at the tab's end
    velo::UIDocument side = layOut(R"(<Window><TabControl id="tabs" placement="left" closebuttons="true">
            <TabItem header="General" /><TabItem header="A" />
        </TabControl></Window>)");
    auto& vertical = *side.getById<TabControl>("tabs");
    CHECK_EQ(vertical.stripRect().w, 56 + 32 + 20);
    const SDL_Rect button = vertical.closeButtonRect(0);
    CHECK_EQ(button.x + button.w, vertical.stripRect().w - 8);
}

TEST_CASE(clicking_a_close_button_closes_the_tab_without_selecting_it) {
    AppFixture f;
    Window& window   = f.app.createWindow(closableTabs(""));
    TabControl& tabs = tabsOf(window);
    int changes = 0;
    tabs.onSelectionChanged = [&] { ++changes; };
    auto* name = window.getById<TextBox>("name");
    window.setFocus(name);

    // Another tab: the selection and the focus stay
    clickAt(f, window, centerOf(tabs.closeButtonRect(2)));
    CHECK_EQ(headers(tabs), std::string("General|Home"));
    CHECK_EQ(tabs.selectedIndex(), 0);
    CHECK(window.focusedWidget() == name);
    CHECK_EQ(changes, 0);
    CHECK(window.getById<Button>("b2") == nullptr); // Its ids are gone
    CHECK(window.getById<TabItem>("t2") == nullptr);

    // The selected tab, with the focus on its page: the next tab is selected
    // and the focus goes to the tab control
    clickAt(f, window, centerOf(tabs.closeButtonRect(0)));
    CHECK_EQ(headers(tabs), std::string("Home"));
    CHECK_EQ(tabs.selectedIndex(), 0);
    CHECK(window.focusedWidget() == &tabs);
    CHECK_EQ(changes, 1);
    CHECK(window.getById<TextBox>("name") == nullptr);
    CHECK(window.getById<Button>("b1")->bounds.w > 0); // Its page is shown

    // Home isn't closable
    CHECK_EQ(str(tabs.closeButtonRect(0)), std::string("0,0 0x0"));
    clickAt(f, window, centerOf(tabs.tabRect(0)), SDL_BUTTON_MIDDLE);
    CHECK_EQ(tabs.tabCount(), 1);
}

TEST_CASE(a_close_button_acts_on_release_over_it) {
    AppFixture f;
    Window& window   = f.app.createWindow(closableTabs(""));
    TabControl& tabs = tabsOf(window);
    const SDL_Point at = centerOf(tabs.closeButtonRect(2));
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x - 40, at.y); // Moved off it
    f.app.processEvents();
    CHECK_EQ(tabs.tabCount(), 3);
    CHECK_EQ(tabs.selectedIndex(), 0);
    CHECK(window.focusedWidget() == nullptr); // Nor did the press focus the tab control

    // A middle-click anywhere on a closable tab closes it
    clickAt(f, window, centerOf(tabs.tabRect(2)), SDL_BUTTON_MIDDLE);
    CHECK_EQ(headers(tabs), std::string("General|Home"));

    // A disabled tab's button does nothing
    tabs.tab(0)->setEnabled(false);
    f.app.processEvents();
    const SDL_Point button = centerOf(tabs.closeButtonRect(0));
    CHECK_EQ(tabs.closeButtonAt(button.x, button.y), -1);
    clickAt(f, window, button);
    clickAt(f, window, centerOf(tabs.tabRect(0)), SDL_BUTTON_MIDDLE);
    CHECK_EQ(tabs.tabCount(), 2);
}

TEST_CASE(on_tab_close_requested_can_keep_the_tab) {
    AppFixture f;
    Window& window   = f.app.createWindow(closableTabs(""));
    TabControl& tabs = tabsOf(window);
    std::vector<int> asked;
    tabs.onTabCloseRequested = [&](int index) {
        asked.push_back(index);
        return false; // Unsaved changes
    };
    clickAt(f, window, centerOf(tabs.closeButtonRect(2)));
    clickAt(f, window, centerOf(tabs.tabRect(0)), SDL_BUTTON_MIDDLE);
    CHECK_EQ(tabs.tabCount(), 3);
    CHECK(asked == (std::vector<int>{2, 0}));

    // A handler that removes the tab itself: nothing else is removed
    std::unique_ptr<TabItem> kept;
    tabs.onTabCloseRequested = [&](int index) {
        kept = tabs.removeTab(index);
        return true;
    };
    CHECK(tabs.closeTab(2));
    CHECK_EQ(headers(tabs), std::string("General|Home"));
    CHECK(kept && kept->header() == "About" && kept->parent() == nullptr);

    // closeTab() works without a close button, e.g. for a Close Tab menu item
    tabs.onTabCloseRequested = nullptr;
    CHECK(tabs.closeTab(1));
    CHECK_EQ(headers(tabs), std::string("General"));
    CHECK(!tabs.closeTab(5));
}

TEST_CASE(remove_tab_selects_a_neighbour_and_runs_no_callbacks) {
    AppFixture f;
    Window& window   = f.app.createWindow(windowWith(R"(allowrename="true")"));
    TabControl& tabs = tabsOf(window);
    int changes = 0;
    tabs.onSelectionChanged = [&] { ++changes; };
    tabs.setSelectedIndex(2);
    std::unique_ptr<TabItem> last = tabs.removeTab(2); // The last, selected: the one before
    CHECK(last != nullptr);
    CHECK_EQ(tabs.selectedIndex(), 1);
    tabs.setSelectedIndex(0);
    tabs.removeTab(1); // After the selection: it stays
    CHECK_EQ(tabs.selectedIndex(), 0);
    CHECK_EQ(headers(tabs), std::string("General"));
    CHECK(tabs.removeTab(3) == nullptr);
    CHECK_EQ(changes, 0);

    // A tab being renamed: its edit goes with it
    tabs.addTab("Second");
    tabs.addTab("Third");
    f.app.processEvents();
    window.setFocus(&tabs);
    tabs.setSelectedIndex(1);
    CHECK(tabs.startRename(1));
    tabs.removeTab(1);
    CHECK(!tabs.isRenaming());
    CHECK_EQ(headers(tabs), std::string("General|Third"));
    CHECK_EQ(tabs.selectedIndex(), 1);
    f.app.processEvents();
    CHECK(tabs.tabRect(1).x == tabs.tabRect(0).x + tabs.tabRect(0).w); // Placed again

    tabs.removeTab(0);
    tabs.removeTab(0);
    CHECK_EQ(tabs.selectedIndex(), -1);
    f.app.processEvents(); // Lays out and draws with no tabs
    CHECK(window.focusedWidget() == &tabs);
}

// --- A max tab width ---

TEST_CASE(max_tab_width_from_markup_limits_long_tabs) {
    velo::UIDocument plain = layOut(threeTabs(""));
    CHECK_EQ(plain.getById<TabControl>("tabs")->maxTabWidth(), 0); // No limit by default

    // 80, 48 and 64 px wide without it: the first and last are cut to 60 px
    velo::UIDocument doc = layOut(threeTabs(R"(maxtabwidth="60")"));
    auto& tabs = *doc.getById<TabControl>("tabs");
    CHECK_EQ(tabs.maxTabWidth(), 60);
    CHECK_EQ(str(tabs.tabRect(0)), std::string("0,0 60x36"));
    CHECK_EQ(str(tabs.tabRect(1)), std::string("60,0 48x36"));
    CHECK_EQ(str(tabs.tabRect(2)), std::string("108,0 60x36"));
    CHECK_EQ(headers(tabs), std::string("General|A|Colors")); // Kept whole

    // The close button stays inside the limit
    velo::UIDocument closer = layOut(threeTabs(R"(maxtabwidth="60" closebuttons="true")"));
    auto& closing = *closer.getById<TabControl>("tabs");
    CHECK_EQ(closing.tabRect(0).w, 60);
    const SDL_Rect button = closing.closeButtonRect(0);
    CHECK_EQ(button.x + button.w, 60 - 6);

    // Never below the minimum tab width
    velo::UIDocument narrow = layOut(threeTabs(R"(maxtabwidth="30")"));
    CHECK_EQ(narrow.getById<TabControl>("tabs")->tabRect(0).w, 48);

    // Vertical tabs: the strip's width, at least the minimum strip width
    const std::string side = R"(<Window><TabControl id="tabs" placement="left" maxtabwidth="%">
            <TabItem header="A rather long header" /><TabItem header="A" />
        </TabControl></Window>)";
    auto withLimit = [&](const char* limit) {
        std::string markup = side;
        markup.replace(markup.find('%'), 1, limit);
        return markup;
    };
    velo::UIDocument wide = layOut(withLimit("0"));
    CHECK_EQ(wide.getById<TabControl>("tabs")->stripRect().w, 160 + 32);
    velo::UIDocument limited = layOut(withLimit("120"));
    CHECK_EQ(limited.getById<TabControl>("tabs")->stripRect().w, 120);
    velo::UIDocument tiny = layOut(withLimit("50"));
    CHECK_EQ(tiny.getById<TabControl>("tabs")->stripRect().w, 96);

    bool failed = false;
    try {
        velo::UIFactory::loadFromMarkup(R"(<Window><TabControl maxtabwidth="-5" /></Window>)");
    } catch (const velo::MarkupError&) {
        failed = true;
    }
    CHECK(failed); // Not negative
}

TEST_CASE(min_tab_width_goes_down_as_the_strip_fills_up) {
    CHECK_EQ(layOut(threeTabs("")).getById<TabControl>("tabs")->minTabWidth(), 0); // Only the sizes' own by default

    // 80, 48 and 72 px wide without it, in a strip of 400
    velo::UIDocument doc = layOut(threeTabs(R"(mintabwidth="120")"));
    auto& tabs           = *doc.getById<TabControl>("tabs");
    CHECK_EQ(tabs.minTabWidth(), 120);
    const auto widths = [&](int strip) {
        velo::layoutTree(*doc.root, {0, 0, strip, 300}, fakeText());
        std::string out;
        for (int i = 0; i < tabs.tabCount(); ++i) out += (i ? " " : "") + std::to_string(tabs.tabRect(i).w);
        return out;
    };
    CHECK_EQ(widths(400), std::string("120 120 120"));
    CHECK_EQ(widths(360), std::string("120 120 120"));
    CHECK_EQ(widths(359), std::string("120 120 119")); // To the strip's end, whatever is left over
    CHECK_EQ(widths(300), std::string("100 100 100"));
    CHECK_EQ(widths(230), std::string("80 75 75")); // Those that need more keep it
    CHECK_EQ(widths(210), std::string("80 58 72"));
    CHECK_EQ(widths(200), std::string("80 48 72")); // Only what they need: then it scrolls
    CHECK_EQ(widths(150), std::string("80 48 72"));
    CHECK_EQ(widths(400), std::string("120 120 120")); // And back
    CHECK_EQ(tabs.tabRect(2).x, 240);

    // A tab that goes gives its room to the others; a longer header takes some
    widths(300);
    tabs.removeTab(1);
    CHECK_EQ(widths(300), std::string("120 120"));
    tabs.tab(0)->setHeader("A header of 160 px..");
    CHECK_EQ(widths(400), std::string("184 120"));
    CHECK_EQ(widths(290), std::string("184 106"));

    // Not past the max tab width, nor under the sizes' own minimum
    tabs.setMaxTabWidth(100);
    CHECK_EQ(widths(400), std::string("100 100"));
    tabs.setMaxTabWidth(0);
    tabs.setMinTabWidth(20);
    tabs.tab(0)->setHeader("A");
    CHECK_EQ(widths(400), std::string("48 72"));

    // Vertical tabs: the strip's width
    velo::UIDocument side = layOut(threeTabs(R"(placement="left" mintabwidth="150")"));
    CHECK_EQ(side.getById<TabControl>("tabs")->stripRect().w, 150);
    CHECK_EQ(side.getById<TabControl>("tabs")->tabRect(1).h, 36);
}

TEST_CASE(max_tab_width_cuts_the_drawn_header_with_an_ellipsis) {
    const std::string kEllipsis = "\xE2\x80\xA6";
    const std::string full      = "A really rather long document name.txt";
    auto endsCut = [&](const std::string& shown) {
        return shown.size() > kEllipsis.size() && shown.size() < full.size() &&
               shown.compare(shown.size() - kEllipsis.size(), kEllipsis.size(), kEllipsis) == 0 &&
               full.compare(0, shown.size() - kEllipsis.size(), shown, 0, shown.size() - kEllipsis.size()) == 0;
    };
    AppFixture f;
    Window& window   = f.app.createWindow(windowWith(R"(maxtabwidth="140" closebuttons="true" allowrename="true")", 600));
    TabControl& tabs = tabsOf(window);
    tabs.tab(0)->setHeader(full);
    f.app.processEvents();
    CHECK_EQ(tabs.tabRect(0).w, 140);
    CHECK_EQ(tabs.tab(0)->header(), full);
    CHECK(endsCut(tabs.tab(0)->shownHeader()));
    CHECK_EQ(tabs.tab(1)->shownHeader(), std::string("Advanced")); // Fits

    // Renaming edits the whole header; a long new name is cut too
    window.setFocus(&tabs);
    CHECK(tabs.startRename(0));
    CHECK_EQ(tabs.renameBox().getText(), full);
    tabs.endRename(false);
    CHECK(tabs.startRename(1));
    tabs.renameBox().setText(full);
    tabs.endRename(true);
    f.app.processEvents();
    CHECK_EQ(tabs.tab(1)->header(), full);
    CHECK(endsCut(tabs.tab(1)->shownHeader()));

    // A shorter header, or no limit, shows whole again
    tabs.tab(1)->setHeader("Short");
    f.app.processEvents();
    CHECK_EQ(tabs.tab(1)->shownHeader(), std::string("Short"));
    tabs.setMaxTabWidth(0);
    f.app.processEvents();
    CHECK_EQ(tabs.tab(0)->shownHeader(), full);
    CHECK(tabs.tabRect(0).w > 140);
}

TEST_CASE(a_tab_with_an_icon_has_room_for_it) {
    const auto icon = velo::Image::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><rect width="16" height="16"/></svg>)");
    auto doc   = layOut(threeTabs(R"(tabstyle="selector")"));
    auto* tabs = doc.getById<TabControl>("tabs");
    CHECK(!tabs->tab(0)->icon() && tabs->tab(0)->iconSize() == velo::TabItem::kIconSize);
    tabs->tab(0)->setIcon(icon);
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs->tabRect(0)), std::string("0,0 104x36")); // 80 + 16 + 8
    tabs->tab(0)->setHeader("");
    tabs->tab(0)->setIconSize(32);
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs->tabRect(0)), std::string("0,0 56x36")); // 32 + 2 x 12, without the gap

    // Vertical: the strip is as wide as the widest, its icon included
    auto left = layOut(threeTabs(R"(tabstyle="selector" placement="left")"));
    tabs      = left.getById<TabControl>("tabs");
    tabs->tab(0)->setIcon(icon);
    velo::layoutTree(*left.root, {0, 0, 400, 300}, fakeText());
    CHECK_EQ(str(tabs->tabRect(0)), std::string("0,0 112x36")); // 56 + 24 + 2 x 16
}

TEST_CASE(a_monochrome_tab_icon_takes_the_headers_color) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Icons" width="400" height="300">
            <TabControl id="tabs" placement="left" tabstyle="selector">
                <TabItem header="One" monochrome="true" /><TabItem header="Two" monochrome="true" />
            </TabControl>
        </Window>)");
    auto* tabs = window.getById<TabControl>("tabs");
    for (int i = 0; i < 2; ++i) {
        CHECK(tabs->tab(i)->isMonochromeIcon());
        tabs->tab(i)->setIcon(velo::Image::fromSvg(
            R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><rect width="16" height="16"/></svg>)"));
    }
    f.app.processEvents();
    SDL_Surface* frame = SDL_RenderReadPixels(SDL_GetRenderer(window.sdlWindow()), nullptr);
    CHECK(frame != nullptr);
    if (!frame) return;
    const SDL_Color colors[] = {f.app.theme().textPrimary, f.app.theme().textSecondary};
    for (int i = 0; i < 2; ++i) {
        const SDL_Rect tab = tabs->tabRect(i);
        SDL_Color c{};
        SDL_ReadSurfacePixel(frame, tab.x + TabControl::kRegular.verticalInset + 8, tab.y + tab.h / 2, &c.r, &c.g, &c.b, &c.a);
        CHECK(c.r == colors[i].r && c.g == colors[i].g && c.b == colors[i].b);
    }
    SDL_DestroySurface(frame);
}
