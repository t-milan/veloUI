// Widgets in the title bar (Window::setTitleBarWidget() and
// setTitleBarEndWidget(), or a <TitleBar> element): markup, layout and the
// hit test, then in windows (on SDL's offscreen video driver) a tab strip in
// the title's place and an icon button before the caption buttons: input,
// focus, tooltips, context menus, drops, open menus and dialogs, fullscreen,
// the scale, the window's least width and the colors.
#include <velo/Application.h>
#include <velo/DragDrop.h>
#include <velo/IconButton.h>
#include <velo/Menu.h>
#include <velo/TabControl.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>

using velo::Button;
using velo::IconButton;
using velo::TabControl;
using velo::TabStrip;
using velo::TitleBar;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

constexpr int kIconEnd = 12 + 16 + 10; // Where the title, or the widget in its place, starts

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

template <typename F>
bool throwsLogicError(F f) {
    try {
        f();
    } catch (const std::logic_error&) {
        return true;
    }
    return false;
}

velo::LayoutContext fakeText() { // 8 px per character, 16 px tall
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 16}; };
    return ctx;
}

// Three tabs in the title bar, a pin button before the caption buttons, and a menu
constexpr const char* kWindow = R"(
    <Window title="Folders" width="700" height="300">
        <TitleBar>
            <TabStrip id="strip" for="tabs" />
            <TitleBarEnd><IconButton id="pin" checkable="true" width="28" height="24" tooltip="Pin" /></TitleBarEnd>
        </TitleBar>
        <Menu><MenuItem header="_File"><MenuItem header="E_xit" /></MenuItem></Menu>
        <TabControl id="tabs" compact="true" tabstyle="selector" strip="multiple" closebuttons="true" allowreorder="true">
            <ContextMenu id="tabMenu"><MenuItem header="Close" /></ContextMenu>
            <TabItem header="One" tooltip="First tab"><Button id="b0" text="Zero" /></TabItem>
            <TabItem header="Two"><Button id="b1" text="One" /></TabItem>
            <TabItem header="Three"><Button id="b2" text="Two" /></TabItem>
        </TabControl>
    </Window>)";

struct TitleWindow {
    AppFixture f;
    Window& window;
    TabControl& tabs;
    TabStrip& strip;
    IconButton& pin;

    explicit TitleWindow(float scale = 1.0f)
        : window(create(f.app, scale)), tabs(*window.getById<TabControl>("tabs")),
          strip(*window.getById<TabStrip>("strip")), pin(*window.getById<IconButton>("pin")) {}

    static Window& create(velo::Application& app, float scale) {
        app.setScaleFactor(scale);
        return app.createWindow(kWindow);
    }

    void run() { f.app.processEvents(); }
    void clickAt(SDL_Point at, Uint8 button = SDL_BUTTON_LEFT) {
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, button);
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, button);
        run();
    }
    SDL_HitTestResult hit(int x, int y) const { return window.hitTestAt({x, y}); }
    SDL_HitTestResult hit(SDL_Point at) const { return window.hitTestAt(at); }
    int width() const {
        int w = 0, h = 0;
        SDL_GetWindowSize(window.sdlWindow(), &w, &h);
        return w;
    }
    int captionLeft() const { return width() - 3 * 46; }
    std::string headers() const {
        std::string out;
        for (int i = 0; i < tabs.tabCount(); ++i) out += (i ? "|" : "") + tabs.tab(i)->header();
        return out;
    }
};

// How far the pixels in area are from the window's background: the largest
// difference of a color channel; 0 where nothing is drawn
int ink(Window& window, const SDL_Rect& area) {
    SDL_Surface* frame = SDL_RenderReadPixels(SDL_GetRenderer(window.sdlWindow()), nullptr);
    if (!frame) return -1;
    const SDL_Color bg = window.theme().windowBg;
    int most           = 0;
    for (int y = area.y; y < area.y + area.h; ++y) {
        for (int x = area.x; x < area.x + area.w; ++x) {
            Uint8 r = 0, g = 0, b = 0, a = 0;
            SDL_ReadSurfacePixel(frame, x, y, &r, &g, &b, &a);
            most = std::max({most, std::abs(r - bg.r), std::abs(g - bg.g), std::abs(b - bg.b)});
        }
    }
    SDL_DestroySurface(frame);
    return most;
}

// Takes files, and notes what reached it
class DropStrip : public TabStrip {
public:
    using TabStrip::TabStrip;
    int overs = 0, drops = 0, leaves = 0, tab = -1;

    bool acceptsDrops() const override { return true; }
    velo::DropFeedback dragOver(const velo::DragOver& drag) override {
        ++overs;
        tab = tabControl()->tabAt(drag.at.x, drag.at.y);
        velo::DropFeedback feedback;
        feedback.effect = velo::DropEffect::Copy;
        return feedback;
    }
    void dragLeave() override { ++leaves; }
    velo::DropResult drop(const velo::DragOver&, velo::DropEffect effect) override {
        ++drops;
        return {effect, false};
    }
};

// A bar of 600 px without an icon: the widget from x 12, the caption buttons from x 462
struct Bar {
    TitleBar bar{"Title"};
    void layout(int width = 600) { velo::layoutTree(bar, {0, 0, width, TitleBar::kHeight}, fakeText()); }
};

} // namespace

// --- Markup and the document ---

TEST_CASE(title_bar_markup_places_its_widgets) {
    auto doc = velo::UIFactory::loadFromMarkup(kWindow);
    CHECK(doc.titleBarWidget && doc.titleBarWidget.get() == doc.getById<Widget>("strip"));
    CHECK(doc.titleBarEndWidget && doc.titleBarEndWidget.get() == doc.getById<Widget>("pin"));
    CHECK(doc.getById<TabStrip>("strip")->tabControl() == doc.getById<TabControl>("tabs"));

    // Either alone, or neither, in any order with the content
    auto end = velo::UIFactory::loadFromMarkup(
        R"(<Window><StackPanel /><TitleBar><TitleBarEnd><Button id="b" /></TitleBarEnd></TitleBar></Window>)");
    CHECK(!end.titleBarWidget && end.titleBarEndWidget.get() == end.getById<Widget>("b"));
    auto none = velo::UIFactory::loadFromMarkup("<Window><TitleBar /><StackPanel /></Window>");
    CHECK(!none.titleBarWidget && !none.titleBarEndWidget);
}

TEST_CASE(title_bar_markup_errors) {
    CHECK_EQ(loadError("<Window><TitleBar /><TitleBar /></Window>"),
             std::string("line 1, column 21: a <Window> can have only one <TitleBar>"));
    CHECK_EQ(loadError("<Window><TitleBar><Label /><Label /></TitleBar></Window>"),
             std::string("line 1, column 28: a <TitleBar> can have only one element other than <TitleBarAfter> and <TitleBarEnd>"));
    CHECK_EQ(loadError("<Window><TitleBar><TitleBarEnd /></TitleBar></Window>"),
             std::string("line 1, column 19: <TitleBarEnd> must contain one element"));
    CHECK_EQ(loadError("<Window><TitleBar><TitleBarEnd><Label /></TitleBarEnd><TitleBarEnd><Label /></TitleBarEnd></TitleBar></Window>"),
             std::string("line 1, column 55: a <TitleBar> can have only one <TitleBarEnd>"));
    CHECK_EQ(loadError("<Window><StackPanel><TitleBar /></StackPanel></Window>"),
             std::string("line 1, column 21: <TitleBar> must be a child of <Window>"));
    CHECK_EQ(loadError("<Window><TitleBarEnd /></Window>"),
             std::string("line 1, column 9: <TitleBarEnd> must be inside a <TitleBar>"));
    CHECK_EQ(loadError(R"(<Window chrome="system"><TitleBar /></Window>)"),
             std::string("line 1, column 25: a <Window> with chrome=\"system\" can't have a <TitleBar>"));
    CHECK(loadError(R"(<Window><TitleBar id="t" /></Window>)") != "no error");
    CHECK(loadError("<Window><TitleBar><ContextMenu /></TitleBar></Window>") != "no error");
}

TEST_CASE(system_chrome_has_no_title_bar_widgets) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(<Window chrome="system"><StackPanel /></Window>)");
    CHECK(throwsLogicError([&] { window.setTitleBarWidget(std::make_unique<Button>("B", 60, 24)); }));
    CHECK(throwsLogicError([&] { window.setTitleBarEndWidget(nullptr); }));
    CHECK(window.titleBarWidget() == nullptr);
    CHECK(window.titleBarEndWidget() == nullptr);
    CHECK_EQ(window.hitTestAt({100, 10}), SDL_HITTEST_NORMAL);

    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(<Window chrome="system"><StackPanel /></Window>)");
    doc.titleBarWidget   = std::make_unique<Button>("B", 60, 24);
    CHECK(throwsLogicError([&] { f.app.createWindow(std::move(doc)); }));
}

// --- Layout and the hit test ---

TEST_CASE(title_bar_widgets_leave_room_to_drag) {
    Bar b;
    b.bar.setWidget(std::make_unique<Button>("Main", 100, 24));
    b.layout();
    CHECK_EQ(str(b.bar.widget()->bounds), std::string("12,0 100x24")); // At its own height

    b.bar.setEndWidget(std::make_unique<Button>("End", 40, 32));
    b.layout();
    CHECK_EQ(str(b.bar.endWidget()->bounds), std::string("422,0 40x32")); // Touches the minimize button

    // Too wide: cut short 48 px before the end widget, or the caption buttons without one
    b.bar.widget()->setWidth(2000);
    b.layout();
    CHECK_EQ(str(b.bar.widget()->bounds), std::string("12,0 362x24"));
    CHECK(!b.bar.isDragArea(373, 16));
    for (int x = 374; x < 422; ++x) CHECK(b.bar.isDragArea(x, 16));
    CHECK(!b.bar.isDragArea(422, 16));
    b.bar.endWidget()->setVisible(false); // Takes no room
    b.layout();
    CHECK_EQ(str(b.bar.widget()->bounds), std::string("12,0 402x24"));

    // Too narrow for anything: nothing has a negative size or overlaps the buttons
    b.bar.endWidget()->setVisible(true);
    b.layout(150);
    CHECK_EQ(b.bar.widget()->bounds.w, 0);
    CHECK_EQ(b.bar.endWidget()->bounds.w, 0);

    // Setting one hands back the old one
    auto old = b.bar.setEndWidget(nullptr);
    CHECK(old && old->parent() == nullptr);
    CHECK(b.bar.endWidget() == nullptr);
    b.layout();
    CHECK_EQ(b.bar.widget()->bounds.w, 402);
}

TEST_CASE(title_bar_minimum_width_counts_the_widgets) {
    TitleBar bar("Dialog");
    CHECK_EQ(bar.minimumWidth(fakeText()), 12 + 48 + 8 + 3 * 46);
    bar.setEndWidget(std::make_unique<Button>("End", 40, 24));
    CHECK_EQ(bar.minimumWidth(fakeText()), 12 + 48 + 8 + 40 + 3 * 46);
    bar.setWidget(std::make_unique<Button>("Main", 100, 24));
    CHECK_EQ(bar.minimumWidth(fakeText()), 12 + 100 + TitleBar::kDragRoom + 40 + 3 * 46);
}

TEST_CASE(after_widget_follows_the_title_or_the_main_widget) {
    Bar b; // "Title" is 40 px wide
    b.bar.setAfterWidget(std::make_unique<Button>("+", 28, 24));
    b.layout();
    CHECK_EQ(str(b.bar.afterWidget()->bounds), std::string("60,0 28x24"));
    CHECK(!b.bar.isDragArea(70, 10) && b.bar.isDragArea(59, 10) && b.bar.isDragArea(88, 10));
    CHECK_EQ(str(b.bar.headArea()), std::string("0,0 88x32"));
    CHECK_EQ(b.bar.minimumWidth(fakeText()), 12 + 40 + 8 + 28 + 48 + 3 * 46);
    b.bar.setTitle("A longer title");
    b.layout();
    CHECK_EQ(b.bar.afterWidget()->bounds.x, 12 + 14 * 8 + 8);
    b.bar.setTitle(std::string(100, 'x')); // Too long: 48 px stay empty
    b.layout();
    CHECK_EQ(b.bar.afterWidget()->bounds.x, 462 - 48 - 28);

    // After the main widget, which is cut short for it; and the end widget
    b.bar.setWidget(std::make_unique<Button>("Main", 100, 24));
    b.bar.setEndWidget(std::make_unique<Button>("End", 40, 24));
    b.layout();
    CHECK_EQ(b.bar.afterWidget()->bounds.x, 112);
    CHECK_EQ(str(b.bar.headArea()), std::string("0,0 140x32"));
    b.bar.widget()->setWidth(2000);
    b.layout();
    CHECK_EQ(b.bar.afterWidget()->bounds.x, 422 - 48 - 28);
    CHECK_EQ(b.bar.leastWidth(), 12 + 28 + 48 + 40 + 3 * 46);

    // In a window, from markup
    AppFixture f;
    Window& window = f.app.createWindow(R"(<Window title="W" width="600" height="200">
        <TitleBar><TitleBarAfter><Button id="new" width="28" height="24" /></TitleBarAfter></TitleBar></Window>)");
    auto* button = window.getById<Button>("new");
    int clicks   = 0;
    button->onClick = [&] { ++clicks; };
    f.app.processEvents();
    const SDL_Rect before = button->bounds;
    CHECK(window.titleBarAfterWidget() == button);
    CHECK_EQ(window.hitTestAt(centerOf(before)), SDL_HITTEST_NORMAL);
    window.setTitle("A much longer title"); // It moves along
    f.app.processEvents();
    CHECK(button->bounds.x > before.x + 40);
    click(window, centerOf(button->bounds).x, centerOf(button->bounds).y);
    f.app.processEvents();
    CHECK_EQ(clicks, 1);
    CHECK_EQ(loadError("<Window><TitleBarAfter /></Window>"),
             std::string("line 1, column 9: <TitleBarAfter> must be inside a <TitleBar>"));
}

TEST_CASE(bare_parts_of_a_title_bar_widget_drag_the_window) {
    // A panel holding a button and a label
    auto doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <TitleBar>
                <StackPanel id="panel" orientation="horizontal" padding="0" spacing="10">
                    <Button id="b" width="50" height="32" /><Label id="l" text="Text" height="32" />
                </StackPanel>
            </TitleBar>
        </Window>)");
    auto* panel = doc.getById<Widget>("panel");
    auto* label = doc.getById<Widget>("l");
    Bar b;
    b.bar.setWidget(std::move(doc.titleBarWidget));
    b.layout();
    CHECK(!b.bar.isDragArea(20, 16));                                       // The button
    CHECK(b.bar.isDragArea(12 + 55, 16));                                   // Between the two
    CHECK(b.bar.isDragArea(label->bounds.x + 5, 16));                       // The label
    label->setToolTip("Tip");                                               // Shows only where the window has the pointer
    CHECK(!b.bar.isDragArea(label->bounds.x + 5, 16));
    CHECK(b.bar.isDragArea(12 + 55, 16));
    panel->setContextMenu(std::make_unique<velo::ContextMenu>());
    CHECK(!b.bar.isDragArea(12 + 55, 16));

    // A strip wider than its tabs: beside them
    TabControl tabs;
    tabs.addTab("One");
    tabs.addTab("Two");
    auto strip = std::make_unique<TabStrip>(&tabs);
    strip->setWidth(300);
    b.bar.setWidget(std::move(strip));
    tabs.measure(fakeText());
    tabs.layout({0, 32, 600, 200});
    b.layout();
    const SDL_Rect last = tabs.tabRect(1);
    CHECK(last.w > 0 && last.x + last.w < 312);
    CHECK(!b.bar.isDragArea(last.x + last.w - 1, 16));
    CHECK(b.bar.isDragArea(last.x + last.w, 16));
    b.bar.setWidget(nullptr);
}

TEST_CASE(hit_test_over_title_bar_widgets) {
    TitleWindow t;
    for (int i = 0; i < 3; ++i) CHECK_EQ(t.hit(centerOf(t.tabs.tabRect(i))), SDL_HITTEST_NORMAL);
    CHECK_EQ(t.hit(centerOf(t.pin.bounds)), SDL_HITTEST_NORMAL);
    CHECK_EQ(t.hit(20, 16), SDL_HITTEST_DRAGGABLE); // The icon
    const int tabsEnd = t.strip.bounds.x + t.strip.bounds.w;
    CHECK_EQ(t.hit(tabsEnd, 16), SDL_HITTEST_DRAGGABLE);
    CHECK_EQ(t.hit(t.pin.bounds.x - 1, 16), SDL_HITTEST_DRAGGABLE);
    CHECK_EQ(t.hit(t.captionLeft() + 5, 16), SDL_HITTEST_NORMAL);

    // The top edge and corners still resize
    CHECK_EQ(t.hit(centerOf(t.tabs.tabRect(1)).x, 0), SDL_HITTEST_RESIZE_TOP);
    CHECK_EQ(t.hit(centerOf(t.pin.bounds).x, 2), SDL_HITTEST_RESIZE_TOP);
    CHECK_EQ(t.hit(0, 2), SDL_HITTEST_RESIZE_TOPLEFT);
}

TEST_CASE(end_widget_touches_the_caption_buttons) {
    TitleWindow t;
    CHECK_EQ(t.pin.bounds.x + t.pin.bounds.w, t.captionLeft());
    CHECK_EQ(t.strip.bounds.x, kIconEnd);
    CHECK_EQ(t.tabs.tabRect(0).x, kIconEnd);
    std::unique_ptr<Widget> strip = t.window.setTitleBarWidget(nullptr); // Alone
    CHECK(strip.get() == &t.strip);
    t.run();
    CHECK_EQ(t.pin.bounds.x + t.pin.bounds.w, t.captionLeft());

    // Without a maximize button, and in a dialog, with just a close button
    constexpr const char* kFixed = R"(
        <Window title="F" width="400" height="100" resizable="false">
            <TitleBar><TitleBarEnd><Button id="end" width="30" height="24" /></TitleBarEnd></TitleBar><StackPanel />
        </Window>)";
    Window& fixed  = t.f.app.createWindow(kFixed);
    const auto end = [](Window& window) {
        const SDL_Rect& r = window.getById<Button>("end")->bounds;
        return r.x + r.w;
    };
    CHECK_EQ(end(fixed), 400 - 2 * 46);
    CHECK_EQ(end(fixed.openDialog(kFixed)), 400 - 46);
}

// --- The title ---

TEST_CASE(title_shows_while_the_widget_takes_no_room) {
    TitleWindow t;
    TabControl& tabs         = t.tabs;
    const SDL_Rect titleArea = {kIconEnd, 6, 40, 20};
    const SDL_Rect content   = tabs.bounds;
    tabs.removeTab(2);
    tabs.removeTab(1);
    t.run();
    CHECK_EQ(t.strip.bounds.w, 0);
    CHECK(ink(t.window, titleArea) > 100); // "Folders"
    CHECK_EQ(t.hit(kIconEnd + 10, 16), SDL_HITTEST_DRAGGABLE);
    CHECK_EQ(str(tabs.bounds), str(content));

    // A second tab: the tabs, without the title. Blank headers leave the bar's middle empty.
    tabs.addTab("Two");
    t.run();
    CHECK(t.strip.bounds.w > 0);
    CHECK_EQ(str(tabs.bounds), str(content)); // Where it was
    t.window.setTitle("A title much longer than the two tabs are, up to the end widget");
    t.run();
    const int tabsEnd = t.strip.bounds.x + t.strip.bounds.w;
    CHECK_EQ(ink(t.window, {tabsEnd, 6, t.pin.bounds.x - tabsEnd, 20}), 0);
    CHECK_EQ(t.window.title().substr(0, 7), std::string("A title"));

    t.strip.setVisible(false); // Hidden: the title again
    t.run();
    CHECK(ink(t.window, {tabsEnd, 6, 40, 20}) > 100);
}

TEST_CASE(a_long_title_is_clipped_before_the_end_widget) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="A title that is much too long for the window it is in, whichever way one looks at it" width="400" height="100">
            <TitleBar><TitleBarEnd><Button id="end" width="30" height="24" /></TitleBarEnd></TitleBar><StackPanel />
        </Window>)");
    const int end = window.getById<Button>("end")->bounds.x;
    CHECK(ink(window, {end - 60, 6, 50, 20}) > 100);
    CHECK_EQ(ink(window, {end - 8, 0, 8, 32}), 0);
}

TEST_CASE(many_tabs_scroll_and_leave_the_empty_stretch) {
    TitleWindow t;
    for (int i = 0; i < 30; ++i) t.tabs.addTab("Folder " + std::to_string(i));
    t.run();
    CHECK_EQ(t.strip.bounds.x + t.strip.bounds.w, t.pin.bounds.x - TitleBar::kDragRoom);
    CHECK_EQ(t.hit(t.pin.bounds.x - 24, 16), SDL_HITTEST_DRAGGABLE);

    const int first = t.tabs.tabRect(0).x;
    wheelAt(t.window, -3, t.strip.bounds.x + 50, 16);
    t.run();
    CHECK(t.tabs.tabRect(0).x < first);
    t.tabs.setSelectedIndex(32);
    t.run();
    const SDL_Rect last = t.tabs.tabRect(32);
    CHECK(last.x + last.w <= t.strip.bounds.x + t.strip.bounds.w);

    t.pin.setVisible(false); // Without an end widget: before the caption buttons
    t.run();
    CHECK_EQ(t.strip.bounds.x + t.strip.bounds.w, t.captionLeft() - TitleBar::kDragRoom);
}

// --- Input ---

TEST_CASE(tabs_work_in_the_title_bar) {
    TitleWindow t;
    t.clickAt(centerOf(t.tabs.tabRect(1)));
    CHECK_EQ(t.tabs.selectedIndex(), 1);
    CHECK(t.window.focusedWidget() == &t.strip);

    // Reordering: the first tab past the second
    const SDL_Point from = centerOf(t.tabs.tabRect(0));
    const SDL_Rect two   = t.tabs.tabRect(1);
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, from.x, from.y);
    mouseMove(t.window, from.x + 10, from.y);
    mouseMove(t.window, two.x + two.w, from.y);
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, two.x + two.w, from.y);
    t.run();
    CHECK_EQ(t.headers(), std::string("Two|One|Three"));

    // The tooltip and the context menu of a tab
    t.f.app.setToolTipTimes({0, 0, 0});
    const SDL_Point one = centerOf(t.tabs.tabRect(1));
    mouseMove(t.window, one.x, one.y);
    t.run();
    CHECK(t.window.toolTipWidget() == t.tabs.tab(1));
    t.clickAt(one, SDL_BUTTON_RIGHT);
    velo::ContextMenu* menu = t.window.openContextMenu();
    CHECK(menu && menu == t.tabs.contextMenu());
    CHECK(menu && menu->target() == t.tabs.tab(1));
    CHECK_EQ(t.hit(200, 16), SDL_HITTEST_NORMAL); // A press anywhere closes the menu
    tap(t.window, SDLK_ESCAPE);
    t.run();

    // Closing, by the button and with the middle button
    t.clickAt(centerOf(t.tabs.closeButtonRect(1)));
    CHECK_EQ(t.headers(), std::string("Two|Three"));
    t.clickAt(centerOf(t.tabs.tabRect(1)), SDL_BUTTON_MIDDLE);
    CHECK_EQ(t.headers(), std::string("Two"));
}

TEST_CASE(a_checkable_button_before_the_caption_buttons_toggles) {
    TitleWindow t;
    int x = 0, y = 0, atX = 0, atY = 0;
    SDL_GetWindowPosition(t.window.sdlWindow(), &x, &y);
    t.clickAt(centerOf(t.pin.bounds));
    CHECK(t.pin.isChecked());
    t.clickAt(centerOf(t.pin.bounds));
    CHECK(!t.pin.isChecked());
    SDL_GetWindowPosition(t.window.sdlWindow(), &atX, &atY);
    CHECK(x == atX && y == atY);
    CHECK(t.window.isOpen());

    t.f.app.setToolTipTimes({0, 0, 0});
    mouseMove(t.window, 300, 200);
    mouseMove(t.window, centerOf(t.pin.bounds).x, centerOf(t.pin.bounds).y);
    t.run();
    CHECK(t.window.toolTipWidget() == &t.pin);
}

TEST_CASE(title_bar_widgets_are_the_first_tab_stops) {
    TitleWindow t;
    t.window.setFocus(nullptr);
    CHECK(t.window.moveFocus());
    CHECK(t.window.focusedWidget() == &t.strip);
    CHECK(t.window.moveFocus());
    CHECK(t.window.focusedWidget() == &t.pin);
    CHECK(t.window.moveFocus()); // The caption buttons are no tab stops
    CHECK(t.window.focusedWidget() == t.window.getById<Button>("b0"));
    CHECK(t.window.moveFocus());
    CHECK(t.window.focusedWidget() == &t.strip);

    // Removing the focused one clears the focus, and its id goes
    t.window.setFocus(&t.pin);
    std::unique_ptr<Widget> pin = t.window.setTitleBarEndWidget(nullptr);
    CHECK(pin.get() == &t.pin);
    CHECK(t.window.focusedWidget() == nullptr);
    CHECK(t.window.getById<Widget>("pin") == nullptr);
    t.run();
}

TEST_CASE(menus_and_dialogs_keep_input_from_title_bar_widgets) {
    TitleWindow t;
    const SDL_Point pin = centerOf(t.pin.bounds), two = centerOf(t.tabs.tabRect(1));
    auto& menu          = *t.window.document().menu;
    for (const SDL_Point at : {pin, two}) {
        tap(t.window, SDLK_F, SDL_KMOD_LALT);
        t.run();
        CHECK(menu.isOpen());
        t.clickAt(at); // Only closes the menu
        CHECK(!menu.isOpen());
    }
    CHECK(!t.pin.isChecked());
    CHECK_EQ(t.tabs.selectedIndex(), 0);

    Window& dialog = t.window.openDialog(R"(<Window title="D" width="200" height="100"><StackPanel /></Window>)");
    t.run();
    t.clickAt(pin);
    t.clickAt(two);
    CHECK(!t.pin.isChecked());
    CHECK_EQ(t.tabs.selectedIndex(), 0);
    CHECK_EQ(t.hit(200, 16), SDL_HITTEST_NORMAL); // Nor does it move
    dialog.close();
    t.run();
    t.clickAt(pin);
    CHECK(t.pin.isChecked());
}

TEST_CASE(drags_reach_a_title_bar_widget) {
    TitleWindow t;
    auto owned = std::make_unique<DropStrip>(&t.tabs); // Takes the tabs from the first strip
    DropStrip& strip = *owned;
    t.window.setTitleBarWidget(std::move(owned));
    t.run();
    CHECK(t.window.titleBarWidget() == &strip);
    velo::DragData files;
    files.files = {"C:/files/a.txt"};
    CHECK(t.f.app.simulateDragEnter(t.window, files, centerOf(t.tabs.tabRect(1))) == velo::DropEffect::Copy);
    CHECK_EQ(strip.tab, 1);
    CHECK(t.f.app.simulateDrop().effect == velo::DropEffect::Copy);
    CHECK_EQ(strip.drops, 1);
    t.f.app.simulateDragEnter(t.window, files, centerOf(t.tabs.tabRect(2)));
    CHECK_EQ(strip.tab, 2);
    t.f.app.simulateDragLeave();
    CHECK_EQ(strip.drops, 1);
    CHECK_EQ(strip.leaves, 1);
}

// --- The window's states ---

TEST_CASE(fullscreen_takes_the_title_bar_widgets_away) {
    TitleWindow t;
    const std::string strip = str(t.strip.bounds), pin = str(t.pin.bounds);
    const SDL_Point at      = centerOf(t.pin.bounds);
    t.window.setFocus(&t.pin);
    t.window.setFullscreen(true);
    t.run();
    CHECK_EQ(t.strip.bounds.w, 0);
    CHECK_EQ(t.pin.bounds.w, 0);
    CHECK_EQ(t.tabs.tabRect(0).w, 0);
    CHECK(t.window.focusedWidget() == t.window.getById<Button>("b0")); // On to one that shows
    t.clickAt(at);
    CHECK(!t.pin.isChecked());
    t.window.setFocus(nullptr);
    CHECK(t.window.moveFocus());
    CHECK(t.window.focusedWidget() == t.window.getById<Button>("b0"));

    t.window.setFullscreen(false);
    t.run();
    CHECK_EQ(str(t.strip.bounds), strip);
    CHECK_EQ(str(t.pin.bounds), pin);
    t.clickAt(at);
    CHECK(t.pin.isChecked());
}

TEST_CASE(title_bar_widgets_follow_the_scale) {
    TitleWindow t(1.5f);
    CHECK_EQ(t.width(), 1050);
    CHECK_EQ(t.strip.bounds.x, 18 + 24 + 15);
    CHECK_EQ(str(t.pin.bounds), std::to_string(1050 - 3 * 69 - 42) + ",6 42x36");
    for (int i = 0; i < 30; ++i) t.tabs.addTab("Folder");
    t.run();
    CHECK_EQ(t.strip.bounds.x + t.strip.bounds.w, t.pin.bounds.x - 72);

    // And when it changes
    t.f.app.setScaleFactor(1.0f);
    t.run();
    CHECK_EQ(t.width(), 700);
    CHECK_EQ(t.strip.bounds.x, kIconEnd);
    CHECK_EQ(t.pin.bounds.x + t.pin.bounds.w, t.captionLeft());
    CHECK_EQ(t.strip.bounds.x + t.strip.bounds.w, t.pin.bounds.x - 48);
}

TEST_CASE(least_width_leaves_room_for_the_end_widget) {
    TitleWindow t;
    const auto leastWidth = [&] {
        int w = 0, h = 0;
        SDL_GetWindowMinimumSize(t.window.sdlWindow(), &w, &h);
        return w;
    };
    CHECK_EQ(leastWidth(), 3 * 46 + 120); // Room enough for a small one
    t.pin.setWidth(200);
    t.run();
    CHECK_EQ(leastWidth(), kIconEnd + 48 + 200 + 3 * 46);
    t.window.setTitleBarEndWidget(nullptr);
    t.run();
    CHECK_EQ(leastWidth(), 3 * 46 + 120);
}

TEST_CASE(title_bar_widgets_dim_with_the_window) {
    TitleWindow t;
    t.run();
    const SDL_Rect header = t.tabs.tabRect(0); // The selected tab's header, without its accent bar
    const SDL_Rect text   = {header.x + 8, 8, header.w / 2, 14};
    const int active      = ink(t.window, text);
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    const int inactive = ink(t.window, text);
    CHECK(inactive > 0);
    CHECK(inactive < active - 40);
    CHECK_EQ(ink(t.window, {kIconEnd + t.strip.bounds.w + 5, 31, 20, 1}), 0); // No line under the strip

    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.run();
    CHECK_EQ(ink(t.window, text), active);
}

TEST_CASE(joined_tabs_darken_the_title_bar) {
    TitleWindow t;
    const auto at = [&t](int x, int y) {
        t.run();
        SDL_Color c        = {0, 0, 0, 0};
        SDL_Surface* frame = SDL_RenderReadPixels(SDL_GetRenderer(t.window.sdlWindow()), nullptr);
        if (frame) SDL_ReadSurfacePixel(frame, x, y, &c.r, &c.g, &c.b, &c.a);
        SDL_DestroySurface(frame);
        return c;
    };
    const auto is = [](SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; };
    const int bare = t.captionLeft() - 60; // Beside the tabs
    CHECK(is(at(bare, 16), t.window.theme().windowBg)); // Not with the other styles

    t.tabs.setTabStyle(TabControl::TabStyle::Joined);
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        t.f.app.setTheme(theme);
        CHECK(is(at(bare, 16), theme.tabStripBg));
        CHECK(is(at(2, 16), theme.tabStripBg)); // Before the icon
        const SDL_Rect selected = t.tabs.tabRect(0);
        CHECK(is(at(selected.x + 12, 31), theme.windowBg)); // Down to the bar's last row
        CHECK(is(at(selected.x + 12, 2), theme.tabStripBg));
    }

    // In a panel too
    const velo::Theme light = velo::Theme::light();
    t.f.app.setTheme(light);
    auto panel = std::make_unique<velo::StackPanel>();
    panel->addChild(t.window.setTitleBarWidget(nullptr));
    CHECK(is(at(bare, 16), light.windowBg)); // Without the strip there
    t.window.setTitleBarWidget(std::move(panel));
    CHECK(is(at(bare, 16), light.tabStripBg));

    // A theme's own title bar color goes first, and the strip leaves it be
    velo::Theme own = light;
    own.titleBarBg  = {200, 220, 240, 255};
    t.f.app.setTheme(own);
    CHECK(is(at(bare, 16), own.titleBarBg));
    CHECK(is(at(t.tabs.tabRect(0).x + 12, 2), own.titleBarBg));
    t.f.app.setTheme(light);

    // With one tab, whose strip="multiple" hides it, the bar is as without tabs
    t.tabs.removeTab(2);
    t.tabs.removeTab(1);
    CHECK(!t.strip.showsJoinedTabs());
    CHECK(is(at(bare, 16), light.windowBg));
}

TEST_CASE(title_bar_tabs_share_the_room_with_a_min_width) {
    TitleWindow t;
    t.tabs.setMinTabWidth(120);
    t.run();
    const int count = t.tabs.tabCount();
    CHECK_EQ(t.strip.bounds.w, count * 120);
    for (int i = 0; i < count; ++i) CHECK_EQ(t.tabs.tabRect(i).w, 120);

    // More than fit at that width fill the bar up to the stretch it keeps
    // empty, the same width give or take a pixel
    while (t.tabs.tabCount() < 6) t.tabs.addTab("X");
    t.run();
    const int end = t.pin.bounds.x - TitleBar::kDragRoom;
    CHECK_EQ(t.strip.bounds.x + t.strip.bounds.w, end);
    const SDL_Rect last = t.tabs.tabRect(5);
    CHECK_EQ(last.x + last.w, end);
    CHECK(last.w < 120 && std::abs(last.w - t.tabs.tabRect(4).w) <= 1);
    while (t.tabs.tabCount() > count) t.tabs.removeTab(count);
    t.run();
    CHECK_EQ(t.strip.bounds.w, count * 120);
}

TEST_CASE(least_width_shrinks_with_the_scale) {
    TitleWindow t(2.0f);
    t.pin.setWidth(300); // Decides the least width
    t.run();
    SDL_SetWindowSize(t.window.sdlWindow(), 1, 400);
    t.run();
    const int least = kIconEnd + 48 + 300 + 3 * 46;
    CHECK_EQ(t.width(), 2 * least);
    t.f.app.setScaleFactor(1.0f);
    t.run();
    CHECK_EQ(t.width(), least);
}
