// Application and Window: event routing, dialogs, closing and quitting,
// post() from other threads, dropped files and message boxes. Runs SDL's
// offscreen "dummy" video driver, so real windows and the software renderer
// work without anything appearing on screen.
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

// SDL keeps the screen on by default, for games; an app lets it time out
TEST_CASE(app_lets_the_screen_saver_and_display_timeout_run) {
    AppFixture f;
    CHECK(SDL_ScreenSaverEnabled());
    f.app.createWindow(kMarkup);
    f.app.processEvents();
    CHECK(SDL_ScreenSaverEnabled());
}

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

TEST_CASE(app_post_runs_functions_on_the_ui_thread_in_order) {
    AppFixture f;
    f.app.createWindow(kMarkup);
    struct Shared {
        Application* app;
        std::vector<int> order;
        SDL_ThreadID ranOn[3] = {};
    } shared{&f.app, {}, {}};
    SDL_Thread* thread = SDL_CreateThread(
        [](void* data) {
            auto* s = static_cast<Shared*>(data);
            for (int i = 0; i < 3; ++i) {
                s->app->post([s, i] {
                    s->order.push_back(i);
                    s->ranOn[i] = SDL_GetCurrentThreadID();
                });
            }
            return 0;
        },
        "poster", &shared);
    SDL_WaitThread(thread, nullptr);
    CHECK(shared.order.empty()); // Not until the event loop runs
    f.app.processEvents();
    CHECK_EQ(shared.order.size(), size_t{3});
    if (shared.order.size() == 3) {
        CHECK(shared.order[0] == 0 && shared.order[1] == 1 && shared.order[2] == 2);
        for (SDL_ThreadID id : shared.ranOn) CHECK(id == SDL_GetCurrentThreadID());
    }

    // From the UI thread: after the current events; one posted while they run waits for the next round
    int runs = 0;
    f.app.post([&] {
        ++runs;
        f.app.post([&] { ++runs; });
    });
    CHECK_EQ(runs, 0);
    f.app.processEvents();
    CHECK_EQ(runs, 1);
    f.app.processEvents();
    CHECK_EQ(runs, 2);
}

TEST_CASE(app_post_wakes_the_event_loop) {
    AppFixture f;
    f.app.createWindow(kMarkup);
    // run() sleeps in SDL_WaitEvent until the posted function wakes it; a
    // timer quits after a few seconds if it never does
    bool ran = false;
    SDL_TimerID timeout = SDL_AddTimer(
        5000,
        [](void*, SDL_TimerID, Uint32) -> Uint32 {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
            return 0;
        },
        nullptr);
    struct Shared {
        Application* app;
        bool* ran;
    } shared{&f.app, &ran};
    SDL_Thread* thread = SDL_CreateThread(
        [](void* data) {
            auto* s = static_cast<Shared*>(data);
            SDL_Delay(100); // Until run() sleeps
            Application* app = s->app;
            bool* ran        = s->ran;
            app->post([app, ran] {
                *ran = true;
                app->quit();
            });
            return 0;
        },
        "poster", &shared);
    const Uint64 start = SDL_GetTicks();
    f.app.run();
    SDL_WaitThread(thread, nullptr);
    SDL_RemoveTimer(timeout);
    CHECK(ran);
    CHECK(SDL_GetTicks() - start < 4000);
}

TEST_CASE(app_post_skips_functions_left_when_quitting) {
    AppFixture f;
    f.app.createWindow(kMarkup);
    int runs = 0;
    f.app.post([&] {
        ++runs;
        f.app.quit();
    });
    f.app.post([&] { ++runs; });
    CHECK(!f.app.processEvents());
    CHECK_EQ(runs, 1);
}

TEST_CASE(app_can_keep_running_with_no_window_open) {
    AppFixture f;
    CHECK(f.app.quitsWhenLastWindowCloses()); // The default
    f.app.setQuitWhenLastWindowCloses(false);
    CHECK(!f.app.quitsWhenLastWindowCloses());
    Window& window = f.app.createWindow(kMarkup);
    window.close();
    CHECK(f.app.processEvents());
    CHECK(f.app.processEvents());

    // A posted function runs with no window, and can open one
    Window* opened = nullptr;
    f.app.post([&] { opened = &f.app.createWindow(kMarkup); });
    CHECK(f.app.processEvents());
    CHECK(opened != nullptr);
    if (opened) {
        CHECK(opened->isOpen());
        requestClose(*opened); // The close button
    }
    CHECK(f.app.processEvents());

    // Back to true with none open: quits as the last window's closing would have
    f.app.setQuitWhenLastWindowCloses(true);
    CHECK(!f.app.processEvents());
}

TEST_CASE(app_kept_running_with_no_window_still_quits_on_quit) {
    AppFixture f;
    f.app.setQuitWhenLastWindowCloses(false);
    CHECK(f.app.processEvents()); // Never had a window
    f.app.quit();
    CHECK(!f.app.processEvents());
}

TEST_CASE(app_setting_quit_back_with_a_window_open_waits_for_it) {
    AppFixture f;
    f.app.setQuitWhenLastWindowCloses(false);
    Window& window = f.app.createWindow(kMarkup);
    f.app.setQuitWhenLastWindowCloses(true);
    CHECK(f.app.processEvents());
    window.close();
    CHECK(!f.app.processEvents());
}

namespace {

// Quits run() after a few seconds if nothing else does
SDL_TimerID quitLater() {
    return SDL_AddTimer(
        5000,
        [](void*, SDL_TimerID, Uint32) -> Uint32 {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
            return 0;
        },
        nullptr);
}

} // namespace

TEST_CASE(app_run_with_no_window_waits_for_posted_functions) {
    AppFixture f;
    f.app.setQuitWhenLastWindowCloses(false);
    // run() sleeps with no window until another thread's post() wakes it
    struct Shared {
        Application* app;
        bool ran = false;
        Uint64 at = 0;
    } shared{&f.app};
    SDL_TimerID timeout = quitLater();
    SDL_Thread* thread  = SDL_CreateThread(
        [](void* data) {
            auto* s = static_cast<Shared*>(data);
            SDL_Delay(200); // Until run() sleeps
            s->app->post([s] {
                s->ran = true;
                s->at  = SDL_GetTicks();
                s->app->quit();
            });
            return 0;
        },
        "poster", &shared);
    const Uint64 start = SDL_GetTicks();
    CHECK_EQ(f.app.run(), 0);
    const Uint64 end = SDL_GetTicks();
    SDL_WaitThread(thread, nullptr);
    SDL_RemoveTimer(timeout);
    CHECK(shared.ran);
    CHECK(shared.at - start >= 150); // run() didn't return at once
    CHECK(end - start < 4000);       // The post woke it
}

TEST_CASE(app_run_returns_once_quitting_with_no_window_is_set_again) {
    AppFixture f;
    f.app.setQuitWhenLastWindowCloses(false);
    Window& window = f.app.createWindow(kMarkup);
    bool closed    = false;
    window.onClosed = [&] { closed = true; };
    // Close the window, then (from a posted function) turn quitting back on:
    // run() returns without quit()
    f.app.post([&] { window.close(); });
    f.app.post([&] { f.app.post([&] { f.app.setQuitWhenLastWindowCloses(true); }); });
    SDL_TimerID timeout = quitLater();
    const Uint64 start  = SDL_GetTicks();
    CHECK_EQ(f.app.run(), 0);
    SDL_RemoveTimer(timeout);
    CHECK(closed);
    CHECK(SDL_GetTicks() - start < 4000);
}

TEST_CASE(window_on_file_dropped_gets_each_file) {
    AppFixture f;
    Window& window = f.app.createWindow(kMarkup);
    std::vector<std::string> files;
    SDL_Point at = {0, 0};
    window.onFileDropped = [&](const std::string& path, SDL_Point where) {
        files.push_back(path);
        at = where;
    };
    auto drop = [&](Window& target, const char* path) {
        SDL_Event e{};
        e.type          = SDL_EVENT_DROP_FILE;
        e.drop.windowID = idOf(target);
        e.drop.x        = 60.5f;
        e.drop.y        = 70.0f;
        e.drop.data     = path;
        push(e);
    };
    drop(window, "C:/Docs/a.pdf");
    drop(window, "C:/Docs/b.pdf");
    f.app.processEvents();
    CHECK_EQ(files.size(), size_t{2});
    if (files.size() == 2) {
        CHECK_EQ(files[0], std::string("C:/Docs/a.pdf"));
        CHECK_EQ(files[1], std::string("C:/Docs/b.pdf"));
    }
    CHECK(at.x == 60 && at.y == 70);

    // Not while a dialog is open
    Window& dialog = window.openDialog(kDialog);
    drop(window, "C:/Docs/c.pdf");
    f.app.processEvents();
    CHECK_EQ(files.size(), size_t{2});
    dialog.close();
    f.app.processEvents();
}

TEST_CASE(window_always_on_top_from_markup_and_code) {
    AppFixture f;
    Window& normal = f.app.createWindow(kMarkup);
    CHECK(!normal.isAlwaysOnTop());
    normal.setAlwaysOnTop(true);
    CHECK(normal.isAlwaysOnTop());
    normal.setAlwaysOnTop(false);
    CHECK(!normal.isAlwaysOnTop());

    Window& floating = f.app.createWindow(R"(
        <Window title="Float" width="240" height="160" alwaysontop="true">
            <Label text="Floating" />
        </Window>)");
    CHECK(floating.isAlwaysOnTop());

    // No effect on a modal dialog
    Window& dialog = normal.openDialog(R"(
        <Window title="Dialog" width="200" height="100" alwaysontop="true">
            <Label text="Modal" />
        </Window>)");
    CHECK(!dialog.isAlwaysOnTop());
    dialog.setAlwaysOnTop(true);
    CHECK(!dialog.isAlwaysOnTop());
    dialog.close();
    f.app.processEvents();
}
