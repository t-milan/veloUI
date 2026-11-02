#pragma once

#include <string>
#include <vector>

namespace velo {

class Application;

// ============================================================================
// SINGLE INSTANCE (Later Launches Hand Their Arguments to the First)
// ============================================================================
// Lets an application run once per user session: a later launch passes its
// command line to the running one and exits, e.g. so that opening a file
// from Explorer adds a tab to the open window rather than starting a second
// copy. Call claim() at the top of main(), before creating the Application,
// on the thread that will run it:
//
//   int main(int argc, char* argv[]) {
//       const std::vector<std::string> args(argv + 1, argv + argc);
//       if (!velo::SingleInstance::claim("veloPDF", args)) return 0; // Handed over
//       velo::Application app;
//       velo::Window& window = app.createWindow(markup);
//       app.onSecondInstance = [&](std::vector<std::string> args, std::string workingDir) {
//           for (const std::string& file : args) openTab(window, workingDir, file);
//           window.bringToFront();
//       };
//       for (const std::string& file : args) openTab(window, "", file);
//       return app.run();
//   }
//
// The first process listens until its Application's run() returns or the
// Application is destroyed; launches that arrive then wait until the next
// one has claimed the name. Launches that arrive before the Application
// exists, or before onSecondInstance is set, wait for it (see
// Application::onSecondInstance).
//
// Windows only for now: elsewhere claim() always returns true.
class SingleInstance {
public:
    // True if this process is the first instance of name in the user's
    // session and now listens for later ones: it carries on. False if one
    // already runs and has received args (UTF-8, without argv[0]) and the
    // folder this process was started in: the caller should exit. Several
    // processes launched at once (opening a selection of files) all reach
    // the one that wins; one that finds the winner not listening yet (still
    // starting) or quitting retries for up to 10 seconds, after which it
    // carries on as an instance of its own, so its files still open. Before
    // handing over, it lets the first process take the foreground (see
    // Window::bringToFront()). Cheap enough to call before the Application:
    // a launch that hands over opens no window and doesn't start SDL.
    //
    // Names are compared exactly; pick one per application, e.g. its name.
    // Calling claim() again on the thread that won returns true.
    static bool claim(const std::string& name, const std::vector<std::string>& args);

    // True while this process listens for later launches
    static bool listening();

private:
    friend class Application;

    static void attach(Application* app);  // The Application whose event loop gets the launches
    static void detach(Application* app);  // Stops listening, if it was app's
    static bool hasLaunches();             // Some wait for onSecondInstance
    static void deliver(Application& app); // Runs onSecondInstance for those
};

} // namespace velo
