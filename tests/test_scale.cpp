// High DPI: logical sizes scaled to window pixels, in layout, widget parts,
// the title bar's hit testing and real windows (Application::setScaleFactor()
// stands in for a scaled display: the dummy video driver's scale is 1).
// Layout tests measure text with a fake font (8 px per character, 20 px
// tall), as a font sized for the scale would.
#include <velo/Application.h>
#include <velo/ComboBox.h>
#include <velo/Document.h>
#include <velo/Image.h>
#include <velo/ListView.h>
#include <velo/Grid.h>
#include <velo/ScrollViewer.h>
#include <velo/TabControl.h>
#include <velo/TextBox.h>
#include <velo/TitleBar.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <cstdlib>
#include <string>
#include <memory>
#include <string_view>
#include <vector>

using velo::Window;
using namespace sdltest;

namespace {

velo::LayoutContext fakeText(float scale) {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    ctx.scale       = scale;
    return ctx;
}

velo::UIDocument load(const char* markup) { return velo::UIFactory::loadFromMarkup(markup); }

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

std::string rectOf(const velo::UIDocument& doc, const std::string& id) {
    auto* widget = doc.getById<velo::Widget>(id);
    return widget ? str(widget->bounds) : "missing";
}

std::string windowSize(Window& window) {
    int w, h;
    SDL_GetWindowSize(window.sdlWindow(), &w, &h);
    return std::to_string(w) + "x" + std::to_string(h);
}

// A 100x40 button below the 32 px title bar, in a 300x200 content area
constexpr const char* kMarkup = R"(
    <Window title="Main" width="300" height="200">
        <StackPanel padding="0" spacing="0">
            <Button id="btn" text="Go" width="100" height="40" />
            <Button id="auto" text="A caption to measure" width="auto" height="auto" halign="left" />
        </StackPanel>
    </Window>)";

} // namespace

TEST_CASE(scaled_rounds_to_whole_pixels) {
    CHECK_EQ(velo::scaled(10, 1.0f), 10);
    CHECK_EQ(velo::scaled(10, 1.5f), 15);
    CHECK_EQ(velo::scaled(10, 1.25f), 13); // 12.5 rounds up
    CHECK_EQ(velo::scaled(1, 1.25f), 1);
    CHECK_EQ(velo::scaled(1, 1.5f), 2);
    CHECK_EQ(velo::scaled(1, 0.3f), 1); // A line never disappears
    CHECK_EQ(velo::scaled(0, 2.0f), 0);
    CHECK_EQ(velo::scaled(-4, 1.5f), -6);
}

TEST_CASE(layout_scales_logical_sizes) {
    auto doc = load(R"(
        <Window><StackPanel padding="10" spacing="4">
            <Button id="btn" text="OK" width="100" height="40" margin="2" />
            <Label id="lbl" text="Hello" />
        </StackPanel></Window>)");
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText(1.5f));
    CHECK_EQ(doc.root->scale(), 1.5f);
    CHECK_EQ(rectOf(doc, "btn"), std::string("18,18 150x60")); // Padding 15, margin 3
    CHECK_EQ(rectOf(doc, "lbl"), std::string("15,87 370x39")); // Spacing 6; Label::kMinHeight 26 * 1.5
}

TEST_CASE(grid_scales_pixel_tracks_padding_and_spacing) {
    auto doc = load(R"(
        <Window><Grid id="grid" columns="50,*" rows="auto" padding="8" spacing="10">
            <Label id="a" text="A" />
            <Label id="b" text="B" column="1" />
        </Grid></Window>)");
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText(2.0f));
    CHECK_EQ(rectOf(doc, "a"), std::string("16,16 100x52"));
    CHECK_EQ(rectOf(doc, "b"), std::string("136,16 248x52")); // 16 + 100 + 20
}

TEST_CASE(widget_parts_scale) {
    // Scroll bars take their scaled thickness
    auto doc = load(R"(
        <Window><ScrollViewer id="sv" vscroll="visible"><StackPanel padding="0" /></ScrollViewer></Window>)");
    velo::layoutTree(*doc.root, {0, 0, 300, 200}, fakeText(2.0f));
    CHECK_EQ(doc.getById<velo::ScrollViewer>("sv")->viewport().w, 300 - 2 * velo::ScrollViewer::kBarSize);

    // Text boxes and combo boxes are at least their scaled minimum height
    velo::TextBox box;
    CHECK_EQ(box.measure(fakeText(1.5f)).y, 48);
    CHECK_EQ(box.measure(fakeText(1.5f)).x, 240); // kDefaultWidth 160

    velo::ComboBox combo;
    combo.addItem("One");
    combo.addItem("Two");
    velo::layoutTree(combo, {0, 0, 200, 48}, fakeText(1.5f));
    combo.open();
    CHECK_EQ(combo.itemRect(1).h, 48);
    CHECK_EQ(combo.itemRect(1).y - combo.itemRect(0).y, 48);
    CHECK_EQ(combo.popup()->y, 48 + 3); // kListGap 2 * 1.5

    // A tab strip is as tall as its scaled tab height
    velo::TabControl tabs;
    tabs.addTab("First");
    velo::layoutTree(tabs, {0, 0, 300, 200}, fakeText(1.5f));
    CHECK_EQ(tabs.stripRect().h, 54); // kRegular.tabHeight 36
    CHECK_EQ(tabs.pageRect().y, 68);  // Inside the pane's 2 px border and 12 px padding (kPanePadding 8)
    tabs.setTabStyle(velo::TabControl::TabStyle::Selector);
    velo::layoutTree(tabs, {0, 0, 300, 200}, fakeText(1.5f));
    CHECK_EQ(tabs.pageRect().y, 56); // Below a 2 px line
}

TEST_CASE(title_bar_and_resize_edges_scale) {
    velo::TitleBar bar("Title");
    bar.measure(fakeText(1.5f));
    bar.layout({0, 0, 600, 10});
    CHECK_EQ(bar.bounds.h, 48);
    const int buttonsLeft = 600 - 3 * 69; // kButtonWidth 46 * 1.5
    CHECK(bar.isDragArea(buttonsLeft - 1, 20));
    CHECK(!bar.isDragArea(buttonsLeft, 20));
    CHECK(bar.getChildren()[0]->bounds.w == 69);

    // The 5 px resize border is 8 px wide at 150%
    CHECK_EQ(velo::chromeHitTest(bar, 7, 100, 600, 400, true), SDL_HITTEST_RESIZE_LEFT);
    CHECK_EQ(velo::chromeHitTest(bar, 8, 100, 600, 400, true), SDL_HITTEST_NORMAL);
    CHECK_EQ(velo::chromeHitTest(bar, 100, 20, 600, 400, true), SDL_HITTEST_DRAGGABLE);
}

TEST_CASE(windows_open_at_the_scale) {
    AppFixture f;
    f.app.setScaleFactor(1.5f);
    Window& window = f.app.createWindow(kMarkup);
    CHECK_EQ(window.scale(), 1.5f);
    CHECK_EQ(windowSize(window), std::string("450x348")); // (200 + 32) * 1.5
    CHECK_EQ(str(window.getById<velo::Button>("btn")->bounds), std::string("0,48 150x60"));

    // Input is in window pixels
    int clicks = 0;
    window.getById<velo::Button>("btn")->onClick = [&clicks]() { ++clicks; };
    click(window, 140, 100);
    f.app.processEvents();
    CHECK_EQ(clicks, 1);

    // Dialogs open at their parent's scale
    Window& dialog = window.openDialog(R"(
        <Window title="D" width="200" height="100" resizable="false"><StackPanel /></Window>)");
    CHECK_EQ(dialog.scale(), 1.5f);
    CHECK_EQ(windowSize(dialog), std::string("300x198"));
}

TEST_CASE(changing_the_scale_resizes_open_windows) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    CHECK_EQ(windowSize(window), std::string("300x232"));

    f.app.setScaleFactor(2.0f);
    f.app.processEvents();
    CHECK_EQ(window.scale(), 2.0f);
    CHECK_EQ(windowSize(window), std::string("600x464"));
    CHECK_EQ(str(window.getById<velo::Button>("btn")->bounds), std::string("0,64 200x80"));

    f.app.setScaleFactor(1.0f);
    f.app.processEvents();
    CHECK_EQ(windowSize(window), std::string("300x232"));
    CHECK_EQ(str(window.getById<velo::Button>("btn")->bounds), std::string("0,32 100x40"));

    // The display's scale is checked when SDL reports a change; the same scale changes nothing
    windowEvent(window, SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED);
    f.app.processEvents();
    CHECK_EQ(window.scale(), 1.0f);
    CHECK_EQ(windowSize(window), std::string("300x232"));
}

TEST_CASE(zoom_scales_what_windows_show_and_not_their_size) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="W" width="600" height="300">
            <StackPanel padding="0"><Button id="btn" text="x" width="100" height="40" halign="left" /></StackPanel>
        </Window>)");
    Window& fixed  = f.app.createWindow(
        R"(<Window title="F" width="200" height="100" resizable="false"><StackPanel /></Window>)");
    Window& held = f.app.createWindow(kMarkup);
    held.setFollowsZoom(false);
    int calls = 0;
    window.onScaleChanged = [&] { ++calls; };
    f.app.setZoom(1.5);
    f.app.processEvents();
    CHECK(window.scale() == 1.5f && window.zoom() == 1.5 && calls == 1);
    CHECK_EQ(windowSize(window), std::string("600x332"));
    CHECK_EQ(str(window.getById<velo::Button>("btn")->bounds), std::string("0,48 150x60"));
    CHECK_EQ(windowSize(fixed), std::string("300x198"));
    CHECK(held.scale() == 1.0f && held.zoom() == 1.0);
    f.app.setZoom(1.5); // No change: no call
    CHECK_EQ(calls, 1);

    // On top of the scale factor, which does resize them
    f.app.setScaleFactor(2.0f);
    f.app.processEvents();
    CHECK_EQ(window.scale(), 3.0f);
    CHECK_EQ(windowSize(window), std::string("1200x664"));
    CHECK_EQ(held.scale(), 2.0f);
    f.app.setScaleFactor(1.0f);
    held.setFollowsZoom(true); // From now on, and at once
    CHECK_EQ(held.scale(), 1.5f);

    f.app.setZoom(1.0);
    f.app.processEvents();
    CHECK_EQ(windowSize(window), std::string("600x332"));
    CHECK_EQ(windowSize(fixed), std::string("200x132"));
    f.app.setZoom(100);
    CHECK_EQ(f.app.zoom(), velo::Application::kMaxZoom);
    f.app.setZoom(0);
    f.app.setZoom(-1);
    CHECK_EQ(f.app.zoom(), velo::Application::kMaxZoom);
}

TEST_CASE(zoom_opens_dialogs_that_fit_the_display) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    SDL_Rect usable{};
    CHECK(SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window.sdlWindow()), &usable));
    f.app.setZoom(2);
    Window& small = window.openDialog(
        R"(<Window title="D" width="200" height="100" resizable="false"><StackPanel /></Window>)");
    CHECK(small.zoom() == 2.0 && windowSize(small) == "400x264");
    small.close();
    f.app.processEvents();

    // Two thirds of the display high: at twice that, too much
    const std::string high = std::to_string(usable.h * 2 / 3);
    Window& large = window.openDialog(R"(<Window title="D" width="200" height=")" + high +
                                      R"(" resizable="false"><StackPanel /></Window>)");
    int w = 0, h = 0;
    SDL_GetWindowSize(large.sdlWindow(), &w, &h);
    CHECK(large.zoom() > 1.2 && large.zoom() < 1.5 && h <= usable.h && h > usable.h * 9 / 10);
    f.app.setZoom(1.1); // Still follows, up to what fits
    CHECK_EQ(large.zoom(), 1.1);
    f.app.setZoom(3);
    CHECK(large.zoom() < 1.5);
}

TEST_CASE(zoom_draws_every_text_at_its_size_with_few_fonts) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    Window& other  = f.app.createWindow(kMarkup);
    const auto width = [](Window& of) { return of.getById<velo::Button>("auto")->bounds.w; };
    // As a window that opened at that scale shows it, whatever was shown before
    std::vector<int> fresh;
    const std::vector<double> zooms = {1.0, 1.25, 1.5, 2.0};
    for (const double zoom : zooms) {
        f.app.setZoom(zoom);
        Window& opened = f.app.createWindow(kMarkup);
        fresh.push_back(width(opened));
        opened.close();
        f.app.processEvents();
    }
    for (int round = 0; round < 2; ++round) {
        for (int percent = 80; percent <= 210; percent += 5) {
            f.app.setZoom(percent / 100.0);
            f.app.processEvents();
        }
        for (size_t i = 0; i < zooms.size(); ++i) {
            f.app.setZoom(zooms[i]);
            f.app.processEvents();
            CHECK_EQ(width(window), fresh[i]);
            CHECK_EQ(width(other), fresh[i]);
        }
    }
}

TEST_CASE(zoom_leaves_a_list_view_that_ignores_it) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Z" width="600" height="400">
            <ListView id="list" compact="true" ignorewindowzoom="true">
                <ListViewColumn header="Name" width="200" />
            </ListView>
        </Window>)");
    auto& list    = *window.getById<velo::ListView>("list");
    int asked     = 0;
    list.cellText = [](size_t, int) { return std::string_view("name"); };
    list.rowIcon  = [&](size_t, int pixels) {
        ++asked;
        CHECK_EQ(pixels, 16);
        return std::shared_ptr<const velo::Image>();
    };
    list.setItemCount(1000);
    f.app.processEvents();
    list.scrollTo(0, 5007);
    f.app.processEvents();
    asked = 0;
    for (int percent = 75; percent <= 150; ++percent) {
        f.app.setZoom(percent / 100.0);
        f.app.processEvents();
        CHECK(list.scale() == window.scale() && list.itemScale() == 1.0f);
        CHECK(list.rowRect(260).h == 20 && list.headerRect(0).w == 200 && list.offset().y == 5007);
    }
    CHECK(asked < 40); // The rows that came into view, not all of them each time
    list.rowIcon = nullptr;
    list.setZoom(1.5); // Its own
    CHECK(list.itemScale() == 1.5f && list.rowRect(252).h == 30);
    list.setIgnoresWindowZoom(false);
    f.app.processEvents();
    CHECK(std::abs(list.itemScale() - 2.25f) < 0.001f && list.rowRect(252).h == 45);
}

TEST_CASE(scroll_position_keeps_its_place_across_scales) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="S" width="200" height="100">
            <ScrollViewer id="sv"><StackPanel padding="0"><Button width="100" height="400" /></StackPanel></ScrollViewer>
        </Window>)");
    auto* viewer = window.getById<velo::ScrollViewer>("sv");
    viewer->scrollTo(0, 50);
    f.app.setScaleFactor(2.0f);
    f.app.processEvents();
    CHECK_EQ(viewer->offset().y, 100);
}

TEST_CASE(fonts_are_sized_for_the_scale) {
    // Text is rendered at the scaled size rather than stretched: an auto-sized
    // button (text plus padding) is about twice as wide at 200%, give or take
    // the hinting of each size. Without the font (another platform) the text
    // is empty and this still holds.
    AppFixture f;
    Window& small = f.app.createWindow(kMarkup);
    const int w1  = small.getById<velo::Button>("auto")->bounds.w;
    f.app.setScaleFactor(2.0f);
    f.app.processEvents();
    const int w2 = small.getById<velo::Button>("auto")->bounds.w;
    CHECK(std::abs(w2 - 2 * w1) <= w1 / 10);
}

TEST_CASE(scale_factor_comes_from_the_environment) {
    SDL_setenv_unsafe("VELO_SCALE", "2", 1);
    {
        AppFixture f;
        CHECK_EQ(f.app.scaleFactor(), 2.0f);
        f.app.setScaleFactor(10.0f);
        CHECK_EQ(f.app.scaleFactor(), 4.0f); // Clamped
    }
    SDL_setenv_unsafe("VELO_SCALE", "not a number", 1);
    {
        AppFixture f;
        CHECK_EQ(f.app.scaleFactor(), 1.0f);
    }
    SDL_unsetenv_unsafe("VELO_SCALE");
}
