#pragma once

#include "velo/Theme.h"
#include "velo/Window.h"

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace velo {

namespace detail {
class ZoomFonts;
} // namespace detail

// ============================================================================
// APPLICATION (SDL Lifetime, Shared Fonts + Demand-Driven Event Loop)
// ============================================================================
// One per process. The constructor initializes SDL and opens the fonts, and
// throws std::runtime_error if SDL can't start. Windows are created with
// createWindow() and live until they close; run() returns when the last
// top-level window has closed (unless setQuitWhenLastWindowCloses(false)) or
// quit() was called.
//
//   velo::Application app;
//   velo::Window& window = app.createWindow(markup);
//   window.getById<velo::Button>("ok")->onClick = [&] { window.close(); };
//   return app.run();
class Application {
public:
    // A null fontPath uses defaultFontPath(). A font that can't be loaded is
    // reported on stderr; the UI then runs without text. Text styles use the
    // font's variants if it is a variable font (see TextStyle). Without a theme, the
    // application follows the OS: Theme::dark() in dark mode, Theme::light()
    // otherwise, switching while it runs (see followSystemTheme()).
    explicit Application(const char* fontPath = nullptr, std::optional<Theme> theme = std::nullopt);
    Application(const Application&)            = delete;
    Application& operator=(const Application&) = delete;
    ~Application();

    // Creates, paints and shows a top-level window. Throws std::runtime_error
    // if the window can't be created, MarkupError if the markup has mistakes
    // (see UIFactory::loadFromMarkup()). Without a placement, it opens
    // centered on the primary display, its content at the document's width
    // and height; with one, it is sized, placed and maximized as that says
    // before it shows (see WindowPlacement), e.g. beside another window:
    //
    //   velo::WindowPlacement place = window.placement();
    //   place.position->x += 32;
    //   place.position->y += 32;
    //   app.createWindow(markup, place);
    Window& createWindow(std::string_view markup);
    Window& createWindow(UIDocument document);
    Window& createWindow(std::string_view markup, const WindowPlacement& placement);
    Window& createWindow(UIDocument document, const WindowPlacement& placement);

    // Runs the event loop, sleeping at 0% CPU until input or a window event
    // arrives, or a focused widget's tick() is due (a blinking caret). Returns
    // the process exit code.
    int run();

    // Handles all queued events, runs due ticks and menu commands and repaints
    // what changed, without waiting. Returns false once the application should quit. run() is
    // this in a loop; call it directly to drive VeloUI from another loop (or tests).
    bool processEvents();

    // Whether run() returns (and processEvents() returns false) once no
    // top-level window is open: true by default. false keeps the application
    // running with none, sleeping as run() does, until quit() is called: for
    // an app that waits in the background to open a window on a hotkey or a
    // later launch. post()ed functions and onSecondInstance still run then,
    // and can createWindow(). Set back to true while no top-level window is
    // open, the application quits as it would have when the last one closed:
    // run() returns after the current events, or the next processEvents()
    // returns false.
    void setQuitWhenLastWindowCloses(bool quit) { quitWhenLastWindowCloses_ = quit; }
    bool quitsWhenLastWindowCloses() const { return quitWhenLastWindowCloses_; }

    // Runs fn on the thread that runs the event loop (the UI thread), in run()
    // or the next processEvents(), after the events waiting then and before
    // the windows repaint, so what it changes shows. Safe to call from any
    // thread while the Application exists, e.g. from SDL_ShowOpenFileDialog's
    // callback, and from the UI thread itself to run something once the
    // current events are handled. Functions run in the order posted; those
    // still waiting when the application quits don't run.
    void post(std::function<void()> fn);

    // A later launch of the application handed its command line over (see
    // SingleInstance::claim()): its arguments (UTF-8, without argv[0]) and the
    // folder it was started in, to resolve relative paths against. Runs on
    // the UI thread, from run() or processEvents(), as a post()ed function
    // does, once per launch in the order they arrived. Launches that arrive
    // before it is set wait for it. Windows doesn't let the application take
    // the foreground on its own, but the launch lets it: call
    // Window::bringToFront() on the window that shows the result.
    std::function<void(std::vector<std::string> args, std::string workingDir)> onSecondInstance;

    // Makes run() return after the current events. run() then closes the
    // windows still open, newest first, without asking onCloseRequested;
    // each window's onClosed runs, though functions they post() don't. When
    // driving VeloUI with processEvents() instead, nothing is closed: the
    // windows go, without onClosed, when the Application is destroyed.
    void quit();
    bool quitRequested() const { return quitting_; }

    const Theme& theme() const { return theme_; }

    // Restyles every window, now and later, and stops following the OS
    void setTheme(const Theme& theme);

    // Uses Theme::system() and switches between dark and light whenever the OS
    // does. This is the default unless a theme was passed to the constructor.
    void followSystemTheme();
    bool followsSystemTheme() const { return followSystemTheme_; }

    // High DPI: every window scales its UI by its display's scale (the Windows
    // "Scale" setting, e.g. 150%), times this factor, which defaults to the
    // VELO_SCALE environment variable or 1. A factor of 2 doubles the UI on every
    // display, or previews a 200% display on a 100% one. Clamped to 0.5 to 4;
    // windows resize to keep their size in logical pixels.
    void setScaleFactor(float factor);
    float scaleFactor() const { return scaleFactor_; }

    // How large the user wants the UI, on top of that: like a browser's zoom,
    // windows keep their size and show their content larger or smaller in it.
    // Dialogs and other windows that can't be resized are as large as their
    // content, so they grow and shrink; one that wouldn't fit the display
    // opens at the zoom that does. Any value goes, cheaply enough for a slider
    // to set as it is dragged (see Window::setFollowsZoom() for the window it
    // is in). 1 by default, clamped to kMinZoom to kMaxZoom.
    static constexpr double kMinZoom = 0.5;
    static constexpr double kMaxZoom = 3.0;
    void setZoom(double zoom);
    double zoom() const { return zoom_; }

    // When tooltips show and go, in milliseconds (see Window)
    struct ToolTipTimes {
        Uint32 initialDelay = 500;   // The pointer has been over a widget this long
        Uint32 reshowDelay  = 100;   // Instead, moving on from a widget whose tooltip was up
        Uint32 duration     = 10000; // How long a tooltip stays up; 0 until the pointer leaves
    };
    void setToolTipTimes(const ToolTipTimes& times) { toolTipTimes_ = times; }
    const ToolTipTimes& toolTipTimes() const { return toolTipTimes_; }

    // Drag and drop (see docs/drag-and-drop.md): how long a drag is held, in
    // milliseconds, before what is under it reacts
    struct DragTimes {
        Uint32 scrollDelay = 250;  // Near an edge of a scroll viewer, before it starts to scroll
        Uint32 expandDelay = 1000; // Over a collapsed tree item, before it expands
    };
    void setDragTimes(const DragTimes& times) { dragTimes_ = times; }
    const DragTimes& dragTimes() const { return dragTimes_; }

    // True from the moment a list or tree view of this application starts a
    // drag (its onDragStarting gave data) until its onDragFinished has run
    bool isDragging() const;

    // Ends that drag without a drop, as Esc does. On Windows, where the
    // system runs the drag, it ends when the system next asks: at the next
    // key or button change.
    void cancelDrag();

    // While a drag, the application's own or another program's, is over one
    // of its windows: the widget it is over that takes drops (null over
    // none), the effect last answered there, which the cursor shows, and the
    // drag image's label, the message with its insert ("Move to Documents")
    Widget* dropTarget() const;
    DropEffect dropEffect() const;
    std::string dropLabel() const;

    // For tests, which run without the system's drag and drop: plays a drag
    // from another program. It enters window at a point (window coordinates)
    // holding data, moves (also on to another window, or with other modifier
    // keys), and is dropped where it is, or leaves. The drop targets' callbacks
    // run as for a real one, with DragOver::source null; the first two
    // return the effect answered, simulateDrop() what the target did. Only
    // one drag is over the application at a time.
    DropEffect simulateDragEnter(Window& window, DragData data, SDL_Point at, SDL_Keymod mods = SDL_KMOD_NONE,
                                 bool rightButton = false);
    DropEffect simulateDragOver(Window& window, SDL_Point at, SDL_Keymod mods = SDL_KMOD_NONE);
    void simulateDragLeave();
    DropResult simulateDrop();
    // Like simulateDrop(), replacing the payload right before onDrop runs, as
    // an external source (such as an archive manager) can return new CF_HDROP
    // paths when GetData is called during Drop()
    DropResult simulateDrop(DragData data);

    // For tests: the user moves window by its title bar, the pointer at a
    // point of the screen, then lets go of it there, or cancels with Esc. Over
    // the title bar of a window with tabs of the same group, its only tab goes
    // in there (see TabControl). The window itself isn't moved.
    void simulateWindowMove(Window& window, SDL_Point screen);
    void simulateWindowMoveEnd(Window& window, SDL_Point screen, bool cancelled = false);

    // Animations, such as smooth scrolling (see ScrollViewer). By default they
    // follow the system: on Windows, the "Animation effects" setting
    // (Settings > Accessibility > Visual effects). true or false overrides
    // it; std::nullopt follows the system again.
    void setAnimations(std::optional<bool> on) { animations_ = on; }

    // Whether animations run now: the override, or else the system's setting
    bool animations() const;

    // Shared system cursor cache (owned by Application, created lazily on first use)
    SDL_Cursor* systemCursor(SDL_SystemCursor id);

    // A system TTF font that exists on a stock install of the current platform
    static const char* defaultFontPath();

    // The GPU renderer for renderer="hardware", without vsync; null if none can
    // be created. SDL_RENDER_DRIVER, if set, picks the driver. Otherwise Windows
    // uses Direct3D 9, which creates as fast as SDL's default Direct3D 11 but
    // needs ~20 MB less memory, falling back to SDL's choice elsewhere and if
    // Direct3D 9 is unavailable.
    static SDL_Renderer* createGpuRenderer(SDL_Window* window);

private:
    friend class Window;
    friend class detail::TabDrag;
    friend class detail::DragSession;
    friend class ListView;

    static constexpr int kTextStyles = 6; // TextStyle's values

    // The fonts for a window scale, opened on first use. Those of a scale no
    // window has any more are resized for the next one asked for, so there
    // are few, however many scales a zoom goes through. Never closed before
    // the application ends: texts know them by address (detail::FontKey).
    struct Fonts {
        float scale           = 1.0f;
        TTF_Font* font        = nullptr; // TextStyle::Body
        TTF_Font* captionFont = nullptr; // Smaller font for window chrome and menus
        TTF_Font* styles[kTextStyles] = {}; // By TextStyle, opened by styleFont(); null for Body
        bool opened[kTextStyles]      = {}; // Tried already, whether or not it opened
        TTF_Font* italics[kTextStyles] = {}; // By TextStyle, opened by italicFont()
        bool italicOpened[kTextStyles] = {};
        std::vector<const Window*> users; // The windows at this scale
    };
    Fonts& fontsFor(float scale, const Window* user = nullptr); // user no longer uses those it had
    void releaseFonts(const Window* user);

    // The font for a text style at scale, opened on first use; null if there
    // is no font. The first call works out the style sources.
    TTF_Font* styleFont(Fonts& fonts, TextStyle style);
    TTF_Font* italicFont(Fonts& fonts, TextStyle style); // The same, italic

    // Where a text style's font comes from: a variant of the font (the named
    // instance of a variable font), another file of its family, or SDL_ttf's
    // bold and italic
    struct StyleSource {
        std::string path;
        long face   = 0; // TTF_PROP_FONT_CREATE_FACE_NUMBER
        bool bold   = false;
        bool italic = false;
    };
    // For a list view's zoom (detail::ZoomFonts): a font for style that is
    // nobody else's, to be resized at will; null if there is no font. The
    // size of the style's font at scale.
    TTF_Font* takeZoomFont(TextStyle style);
    static float fontSize(TextStyle style, float scale);
    std::shared_ptr<detail::ZoomFonts> zoomFonts_;

    void findStyleSources(); // Probes the font's variants, once
    std::vector<StyleSource> styleSources_;  // By TextStyle; empty until findStyleSources()
    std::vector<StyleSource> italicSources_; // Their italics, likewise

    Window& addWindow(UIDocument document, Window* parent, const WindowPlacement* placement);
    Window* findWindow(SDL_WindowID id) const; // Also finds a window by its dropdown popup
    Uint64 nextTick() const;                   // The earliest tick due in any window; 0 if none
    void applyTheme(const Theme& theme);       // To theme_ and every open window
    void handleEvent(const SDL_Event& event);
    void runPosted(); // The functions posted so far
    void runFrame();  // What follows the events: posted functions, ticks, painting and menu commands
    void windowClosed(Window& window);         // Quits after the last top-level window
    bool topLevelOpen() const;                 // Whether a top-level window is open
    void quitIfNoWindow();                     // quit()s if that is due with no top-level window open
    void destroyClosedWindows();

    static bool SDLCALL liveResizeWatch(void* data, SDL_Event* event);

    Theme theme_;
    bool followSystemTheme_ = true; // Theme::system(), switching along with the OS
    std::string fontPath_;
    bool fontFailed_        = false; // The font can't be loaded: no text at any scale
    std::deque<Fonts> fonts_;        // Pointer-stable: Window contexts reference their scale's entry directly
    float scaleFactor_      = 1.0f;
    double zoom_            = 1.0;
    ToolTipTimes toolTipTimes_;
    std::optional<bool> animations_; // Overrides the system's setting
    std::vector<std::unique_ptr<Window>> windows_;
    bool quitting_ = false;
    bool quitWhenLastWindowCloses_ = true;
    std::unique_ptr<detail::TabDrag> tabDrag_; // A tab dragged between windows; gets the mouse while it lasts
    std::unique_ptr<detail::DragSession> drag_; // Drag and drop; there from the constructor on
    DragTimes dragTimes_;
    Uint8 swallowRelease_ = 0; // The button whose release the system's drag took: SDL's made-up one isn't a click

    // Functions post()ed from any thread, and the event that wakes run() for them
    SDL_Mutex* postLock_ = nullptr;
    std::vector<std::function<void()>> posted_;
    Uint32 wakeEvent_ = 0;
    SDL_Cursor* cursors_[SDL_SYSTEM_CURSOR_COUNT] = {};
};

} // namespace velo
