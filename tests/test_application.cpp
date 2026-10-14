// Application and Window: event routing, dialogs, closing and quitting, and
// message boxes. Runs SDL's offscreen "dummy" video driver, so real windows
// and the software renderer work without anything appearing on screen.
#include <velo/Application.h>
#include <velo/MessageBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>
#include <vector>

using velo::Application;
using velo::Window;
using namespace sdltest;

namespace {

// A 100x40 button at (0, 32), below the 32 px title bar
constexpr const char* kMarkup = R"(
    <Window title="Main" width="300" height="200">
        <StackPanel padding="0" spacing="0">
            <Button id="btn" text="Go" width="100" height="40" />
        </StackPanel>
    </Window>)";

constexpr const char* kDialog = R"(<Window title="Dialog" width="200" height="100"><StackPanel /></Window>)";

void countClicks(Window& window, int& counter) {
    window.getById<velo::Button>("btn")->onClick = [&counter]() { ++counter; };
}

} // namespace

TEST_CASE(app_window_receives_its_input) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    int clicks     = 0;
    countClicks(window, clicks);
    click(window, 50, 50);
    CHECK(f.app.processEvents());
    CHECK_EQ(clicks, 1);
}

TEST_CASE(app_routes_events_to_their_window) {
    AppFixture f;
    Window& a = f.app.createWindow(kMarkup);
    Window& b = f.app.createWindow(kMarkup);
    int clicksA = 0, clicksB = 0;
    countClicks(a, clicksA);
    countClicks(b, clicksB);
    click(b, 50, 50);
    f.app.processEvents();
    CHECK_EQ(clicksA, 0);
    CHECK_EQ(clicksB, 1);
}

TEST_CASE(app_quits_once_the_last_top_level_window_closes) {
    AppFixture f;
    Window& a   = f.app.createWindow(kMarkup);
    Window& b   = f.app.createWindow(kMarkup);
    bool closed = false;
    a.onClosed  = [&closed]() { closed = true; };
    a.close();
    CHECK(closed);
    CHECK(!a.isOpen());
    CHECK(f.app.processEvents()); // b is still open
    b.close();
    CHECK(!f.app.processEvents());
}

TEST_CASE(app_close_request_can_be_refused) {
    AppFixture f;
    Window& window         = f.app.createWindow(kMarkup);
    bool allow             = false;
    int asked              = 0;
    window.onCloseRequested = [&]() {
        ++asked;
        return allow;
    };
    requestClose(window);
    CHECK(f.app.processEvents());
    CHECK(window.isOpen());
    allow = true;
    requestClose(window);
    CHECK(!f.app.processEvents());
    CHECK_EQ(asked, 2);
}

TEST_CASE(app_quit_closes_all_windows) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    bool closed    = false;
    window.onClosed = [&closed]() { closed = true; };
    f.app.quit();
    CHECK_EQ(f.app.run(), 0);
    CHECK(closed);
}

TEST_CASE(dialog_blocks_its_parent_until_closed) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    int clicks     = 0;
    countClicks(window, clicks);

    Window& dialog = window.openDialog(kDialog);
    CHECK(dialog.parent() == &window);
    CHECK(window.hasDialog());
    click(window, 50, 50);
    f.app.processEvents();
    CHECK_EQ(clicks, 0); // Modal

    dialog.close();
    CHECK(f.app.processEvents()); // Closing a dialog doesn't quit
    CHECK(!window.hasDialog());
    click(window, 50, 50);
    f.app.processEvents();
    CHECK_EQ(clicks, 1);
}

TEST_CASE(closing_a_window_closes_its_dialogs_first) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    Window& dialog = window.openDialog(kDialog);
    std::vector<std::string> order;
    dialog.onClosed = [&order]() { order.push_back("dialog"); };
    window.onClosed = [&order]() { order.push_back("window"); };
    window.close();
    CHECK_EQ(order.size(), size_t(2));
    if (order.size() == 2) {
        CHECK_EQ(order[0], std::string("dialog"));
        CHECK_EQ(order[1], std::string("window"));
    }
}

TEST_CASE(close_request_with_a_dialog_open_is_ignored) {
    AppFixture f;
    Window& window          = f.app.createWindow(kMarkup);
    bool asked              = false;
    window.onCloseRequested = [&asked]() { return asked = true; };
    window.openDialog(kDialog);
    requestClose(window);
    CHECK(f.app.processEvents());
    CHECK(window.isOpen());
    CHECK(!asked); // The dialog has to be dealt with first
}

TEST_CASE(window_sizes_to_its_content) {
    AppFixture f;
    Window& fitted = f.app.createWindow(R"(
        <Window title="T" width="auto" height="auto" resizable="false">
            <StackPanel padding="10"><Button width="200" height="50" /></StackPanel>
        </Window>)");
    int w, h;
    SDL_GetWindowSize(fitted.sdlWindow(), &w, &h);
    CHECK_EQ(w, 220);
    CHECK_EQ(h, 70 + velo::TitleBar::kHeight);

    // Never narrower than the title bar needs
    Window& tiny = f.app.createWindow(R"(
        <Window title="A rather long window title" width="auto" height="auto">
            <StackPanel padding="0"><Button width="10" height="10" /></StackPanel>
        </Window>)");
    SDL_GetWindowSize(tiny.sdlWindow(), &w, &h);
    CHECK(w > 3 * velo::TitleBar::kButtonWidth + 100);
}

TEST_CASE(set_title_updates_the_window) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    window.setTitle("Renamed");
    CHECK_EQ(window.title(), std::string("Renamed"));
    CHECK_EQ(std::string(SDL_GetWindowTitle(window.sdlWindow())), std::string("Renamed"));
}

TEST_CASE(message_box_reports_the_chosen_button) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    std::vector<int> results;
    auto record = [&results](int button) { results.push_back(button); };

    Window& box = velo::showMessageBox(window, "Question", "Line one\nLine two", {"Yes", "No"}, record);
    CHECK(window.hasDialog());
    CHECK(box.getById<velo::Button>("button1") != nullptr);
    clickCenter(box, "button1");
    f.app.processEvents();

    Window& enter = velo::showMessageBox(window, "Question", "Enter picks the first button", {"Yes", "No"}, record);
    press(enter, SDLK_RETURN);
    f.app.processEvents();

    Window& escape = velo::showMessageBox(window, "Question", "Esc dismisses", {"Yes", "No"}, record);
    press(escape, SDLK_ESCAPE);
    f.app.processEvents();

    Window& closed = velo::showMessageBox(window, "Question", "So does the close button", {"Yes", "No"}, record);
    requestClose(closed);
    CHECK(f.app.processEvents());

    CHECK_EQ(results.size(), size_t(4));
    if (results.size() == 4) {
        CHECK_EQ(results[0], 1);
        CHECK_EQ(results[1], 0);
        CHECK_EQ(results[2], -1);
        CHECK_EQ(results[3], -1);
    }
    CHECK(!window.hasDialog());
}

namespace {

bool sameColor(SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

} // namespace

TEST_CASE(app_follows_the_system_theme_by_default) {
    AppFixture f; // The dummy video driver can't tell dark mode: light
    CHECK(f.app.followsSystemTheme());
    CHECK(sameColor(f.app.theme().windowBg, velo::Theme::light().windowBg));
}

TEST_CASE(app_uses_a_given_theme_and_stops_following_the_system) {
    OffscreenVideo video;
    Application app(nullptr, velo::Theme::nord());
    CHECK(!app.followsSystemTheme());
    CHECK(sameColor(app.theme().windowBg, velo::Theme::nord().windowBg));

    // A theme change is ignored while a theme is set explicitly
    SDL_Event changed{};
    changed.type = SDL_EVENT_SYSTEM_THEME_CHANGED;
    SDL_PushEvent(&changed);
    app.processEvents();
    CHECK(sameColor(app.theme().windowBg, velo::Theme::nord().windowBg));
}

TEST_CASE(app_set_theme_restyles_open_and_new_windows) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    f.app.setTheme(velo::Theme::dark());
    CHECK(!f.app.followsSystemTheme());
    CHECK(sameColor(window.theme().windowBg, velo::Theme::dark().windowBg));
    CHECK(window.theme().isDark);

    Window& dialog = window.openDialog(kDialog);
    CHECK(sameColor(dialog.theme().accentNormal, velo::Theme::dark().accentNormal));

    f.app.followSystemTheme();
    CHECK(f.app.followsSystemTheme());
    CHECK(sameColor(window.theme().windowBg, velo::Theme::light().windowBg));
    CHECK(sameColor(dialog.theme().windowBg, velo::Theme::light().windowBg));
}

TEST_CASE(built_in_themes_differ_where_they_should) {
    const velo::Theme light = velo::Theme::light(), dark = velo::Theme::dark();
    const velo::Theme classic = velo::Theme::classic(), nord = velo::Theme::nord();
    CHECK(!light.isDark);
    CHECK(dark.isDark && classic.isDark && nord.isDark);
    CHECK(sameColor(light.windowBg, velo::Theme{}.windowBg));
    CHECK_EQ(classic.cornerRadius, 0);
    CHECK(light.cornerRadius > 0 && dark.cornerRadius > 0 && nord.cornerRadius > 0);
    // Classic's default button looks like the others apart from its border
    CHECK(sameColor(classic.accentNormal, classic.btnNormal));
    CHECK(!sameColor(light.accentNormal, light.btnNormal));
}
