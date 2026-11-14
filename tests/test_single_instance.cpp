// SingleInstance: a later launch hands its arguments and working directory
// to the first, which gets them through Application::onSecondInstance.
// Other threads play the later launches (a mutex is owned per thread, so
// they lose to this one as another process would). SDL's dummy video driver
// pumps no Windows messages, so the tests pump them as SDL's Windows driver
// does in its event loop.
#include <velo/Application.h>
#include <velo/SingleInstance.h>

#include <check.h>
#include <sdl_events.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

using velo::Application;
using velo::SingleInstance;
using namespace sdltest;

namespace {

constexpr const char* kMarkup = R"(<Window title="Main" width="300" height="200"><StackPanel /></Window>)";

// A name no other test or run uses
std::string uniqueName() {
    static int counter = 0;
    return "velo_tests." + std::to_string(GetCurrentProcessId()) + "." + std::to_string(++counter);
}

void pumpMessages() {
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

std::string workingDir() {
    return std::filesystem::current_path().u8string();
}

// A later launch, on a thread of its own
struct Launcher {
    std::string name;
    std::vector<std::string> args;
    SDL_AtomicInt done{};
    bool claimed      = true;
    SDL_Thread* thread = nullptr;

    Launcher(std::string name_, std::vector<std::string> args_) : name(std::move(name_)), args(std::move(args_)) {}

    void start() {
        thread = SDL_CreateThread(
            [](void* data) {
                auto* self    = static_cast<Launcher*>(data);
                self->claimed = SingleInstance::claim(self->name, self->args);
                SDL_SetAtomicInt(&self->done, 1);
                return 0;
            },
            "launch", this);
    }
    bool finished() { return SDL_GetAtomicInt(&done) != 0; }
    void join() {
        if (thread) SDL_WaitThread(thread, nullptr);
        thread = nullptr;
    }
};

// Pumps and runs the event loop until every launcher is done, at most a few seconds
bool runUntilDone(Application* app, std::vector<Launcher*> launchers) {
    const Uint64 start = SDL_GetTicks();
    for (;;) {
        bool all = true;
        for (Launcher* launcher : launchers) all = all && launcher->finished();
        if (all) break;
        if (SDL_GetTicks() - start > 8000) return false;
        pumpMessages();
        if (app) app->processEvents();
        SDL_Delay(1);
    }
    pumpMessages();
    if (app) app->processEvents();
    for (Launcher* launcher : launchers) launcher->join();
    return true;
}

struct Received {
    std::vector<std::vector<std::string>> args;
    std::vector<std::string> dirs;
    bool onUiThread = true;
};

void collect(Application& app, Received& received) {
    const SDL_ThreadID ui = SDL_GetCurrentThreadID();
    app.onSecondInstance  = [&received, ui](std::vector<std::string> args, std::string dir) {
        received.args.push_back(std::move(args));
        received.dirs.push_back(std::move(dir));
        received.onUiThread = received.onUiThread && SDL_GetCurrentThreadID() == ui;
    };
}

} // namespace

TEST_CASE(single_instance_hands_a_later_launch_to_the_first) {
    const std::string name = uniqueName();
    CHECK(SingleInstance::claim(name, {}));
    CHECK(SingleInstance::listening());
    CHECK(SingleInstance::claim(name, {})); // Again on the winning thread

    AppFixture f;
    f.app.createWindow(kMarkup);
    Received received;
    collect(f.app, received);

    // Arguments kept as they are: UTF-8, spaces, empty
    const std::vector<std::string> args = {"a.pdf", "C:\\Some folder\\\xC3\xBC\xE2\x82\xAC.pdf", ""};
    Launcher later(name, args);
    later.start();
    CHECK(runUntilDone(&f.app, {&later}));
    CHECK(!later.claimed); // It should exit
    CHECK_EQ(received.args.size(), size_t{1});
    if (received.args.size() == 1) {
        CHECK(received.args[0] == args);
        CHECK_EQ(received.dirs[0], workingDir());
    }
    CHECK(received.onUiThread);
}

TEST_CASE(single_instance_keeps_launches_until_there_is_a_callback) {
    const std::string name = uniqueName();
    OffscreenVideo video;
    CHECK(SingleInstance::claim(name, {}));

    // Before the Application exists: the launch is taken and kept
    Launcher early(name, {"early.pdf"});
    early.start();
    CHECK(runUntilDone(nullptr, {&early}));
    CHECK(!early.claimed);

    Application app;
    app.createWindow(kMarkup);
    Launcher beforeCallback(name, {"second.pdf"});
    beforeCallback.start();
    CHECK(runUntilDone(&app, {&beforeCallback}));
    CHECK(!beforeCallback.claimed);

    // Both once there is a callback, in the order they came
    Received received;
    collect(app, received);
    app.processEvents();
    CHECK_EQ(received.args.size(), size_t{2});
    if (received.args.size() == 2) {
        CHECK(received.args[0] == std::vector<std::string>{"early.pdf"});
        CHECK(received.args[1] == std::vector<std::string>{"second.pdf"});
    }
}

TEST_CASE(single_instance_hands_a_launch_to_an_app_running_with_no_window) {
    const std::string name = uniqueName();
    CHECK(SingleInstance::claim(name, {}));
    AppFixture f;
    f.app.setQuitWhenLastWindowCloses(false); // Waits in the background
    CHECK(f.app.processEvents());
    std::vector<std::string> got;
    f.app.onSecondInstance = [&](std::vector<std::string> args, std::string) {
        got = std::move(args);
        f.app.createWindow(kMarkup).bringToFront();
    };
    Launcher later(name, {"open.pdf"});
    later.start();
    CHECK(runUntilDone(&f.app, {&later}));
    CHECK(!later.claimed);
    CHECK(got == std::vector<std::string>{"open.pdf"});
    CHECK(f.app.processEvents());
}

TEST_CASE(single_instance_gets_every_launch_of_several_at_once) {
    const std::string name = uniqueName();
    CHECK(SingleInstance::claim(name, {}));
    AppFixture f;
    f.app.createWindow(kMarkup);
    Received received;
    collect(f.app, received);

    Launcher a(name, {"1.pdf"}), b(name, {"2.pdf"}), c(name, {"3.pdf"}), d(name, {"4.pdf", "5.pdf"});
    for (Launcher* launcher : {&a, &b, &c, &d}) launcher->start();
    CHECK(runUntilDone(&f.app, {&a, &b, &c, &d}));
    for (Launcher* launcher : {&a, &b, &c, &d}) CHECK(!launcher->claimed);
    std::vector<std::string> files;
    for (const auto& args : received.args) files.insert(files.end(), args.begin(), args.end());
    std::sort(files.begin(), files.end());
    CHECK(files == (std::vector<std::string>{"1.pdf", "2.pdf", "3.pdf", "4.pdf", "5.pdf"}));
}

TEST_CASE(single_instance_stops_listening_with_the_application) {
    const std::string name = uniqueName();
    CHECK(SingleInstance::claim(name, {}));
    {
        AppFixture f;
        f.app.createWindow(kMarkup);
        CHECK(SingleInstance::listening());
    }
    CHECK(!SingleInstance::listening());
    // The name is free again: the next instance takes it
    CHECK(SingleInstance::claim(name, {}));
    CHECK(SingleInstance::listening());
    AppFixture f; // Lets go of it at the end
}

TEST_CASE(single_instance_passes_a_launch_refused_while_quitting_to_the_next_instance) {
    const std::string name = uniqueName();
    CHECK(SingleInstance::claim(name, {}));
    OffscreenVideo video;
    auto first = std::make_unique<Application>();
    first->createWindow(kMarkup);
    Received lost;
    collect(*first, lost);
    first->quit();

    // Refused while the first quits: it keeps trying
    Launcher later(name, {"late.pdf"});
    later.start();
    const Uint64 until = SDL_GetTicks() + 300;
    while (SDL_GetTicks() < until) {
        pumpMessages();
        SDL_Delay(5);
    }
    CHECK(!later.finished());
    first.reset();

    // The next instance, started meanwhile, gets it
    CHECK(SingleInstance::claim(name, {}));
    Application next;
    next.createWindow(kMarkup);
    Received received;
    collect(next, received);
    CHECK(runUntilDone(&next, {&later}));
    CHECK(!later.claimed);
    CHECK(lost.args.empty());
    CHECK_EQ(received.args.size(), size_t{1});
}

TEST_CASE(bring_to_front_is_safe_with_dialogs_and_once_closed) {
    AppFixture f;
    velo::Window& window = f.app.createWindow(kMarkup);
    velo::Window& dialog = window.openDialog(kMarkup);
    window.bringToFront(); // No effect to see under the dummy driver; mustn't fail
    dialog.bringToFront();
    dialog.close();
    window.bringToFront();
    window.close();
    window.bringToFront(); // Closed: nothing
    CHECK(!window.isOpen());
}

#endif
