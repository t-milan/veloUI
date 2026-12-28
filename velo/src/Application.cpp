#include "velo/Application.h"
#include "velo/SingleInstance.h"

#include "DragSession.h"
#include "ZoomFonts.h"
#include "PlatformChrome.h"
#include "TabDrag.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

namespace velo {

namespace {

// The text styles' sizes in logical pixels, weights and optical sizes, by
// TextStyle; see its comment
struct StyleSpec {
    float size;
    int weight;
    const char* opticalSize;
};
constexpr StyleSpec kStyleSpecs[] = {
    {16.0f, 400, "text"},    // Body
    {13.0f, 400, "small"},   // Caption
    {16.0f, 600, "text"},    // BodyStrong
    {20.0f, 600, "text"},    // Subtitle
    {28.0f, 600, "display"}, // Title
    {13.0f, 600, "small"},   // CaptionStrong
};

TTF_Font* openFont(const std::string& path, long face, float size) {
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, TTF_PROP_FONT_CREATE_FILENAME_STRING, path.c_str());
    SDL_SetFloatProperty(props, TTF_PROP_FONT_CREATE_SIZE_FLOAT, size);
    SDL_SetNumberProperty(props, TTF_PROP_FONT_CREATE_FACE_NUMBER, face);
    TTF_Font* font = TTF_OpenFontWithProperties(props);
    SDL_DestroyProperties(props);
    return font;
}

// A variant's style name in lowercase without spaces or dashes: "Semibold
// Small" becomes "semiboldsmall"
std::string normalized(const std::string& name) {
    std::string result;
    for (char c : name) {
        if (c != ' ' && c != '-' && c != '_') result += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return result;
}

// The weight a normalized style name stands for; names without one are regular
int weightOf(const std::string& name) {
    // Longer names first: "semibold" also contains "bold"
    static const std::pair<const char*, int> kWeights[] = {
        {"extralight", 200}, {"ultralight", 200}, {"semilight", 350}, {"light", 300},
        {"extrabold", 800},  {"ultrabold", 800},  {"semibold", 600},  {"demibold", 600},
        {"bold", 700},       {"thin", 100},       {"medium", 500},    {"black", 900},
        {"heavy", 900},
    };
    for (const auto& [word, weight] : kWeights) {
        if (name.find(word) != std::string::npos) return weight;
    }
    return 400;
}

// The face number of the variant with weight, preferring opticalSize, then a
// name without an optical size ("Regular" is Segoe UI Variable's Regular Text);
// -1 if no variant has the weight. Upright variants, or with italic, italic
// ones. variants holds the style names of named instances 1, 2...
long findVariant(const std::vector<std::string>& variants, int weight, const char* opticalSize, bool italic) {
    static const char* const kOpticalSizes[] = {"small", "text", "display"};
    long best      = -1;
    int bestScore  = -1;
    for (size_t i = 0; i < variants.size(); ++i) {
        const std::string name = normalized(variants[i]);
        const bool slanted     = name.find("italic") != std::string::npos || name.find("oblique") != std::string::npos;
        if (slanted != italic) continue;
        if (weightOf(name) != weight) continue;
        int score = 1;
        for (const char* size : kOpticalSizes) {
            if (name.find(size) != std::string::npos) score = 0;
        }
        if (name.find(opticalSize) != std::string::npos) score = 2;
        if (score > bestScore) {
            best      = static_cast<long>(i + 1) << 16; // FreeType takes the instance in the high 16 bits
            bestScore = score;
        }
    }
    return best;
}

// Another file of a static font's family with weight, in the font's folder;
// empty if there is none. Covers Segoe UI, the UI font of Windows 10, and its
// italics, which also go with Segoe UI Variable (Windows 11), which has none.
std::string familyFile(const std::string& fontPath, const char* family, int weight, bool italic) {
    if (!family) return {};
    const std::string name(family);
    const char* file = nullptr;
    if (italic && name.rfind("Segoe UI", 0) == 0) {
        file = weight == 400 ? "segoeuii.ttf" : weight == 600 ? "seguisbi.ttf" : weight == 700 ? "segoeuiz.ttf" : nullptr;
    } else if (!italic && name == "Segoe UI") {
        file = weight == 600 ? "seguisb.ttf" : weight == 700 ? "segoeuib.ttf" : nullptr;
    }
    if (!file) return {};
    const size_t slash = fontPath.find_last_of("/\\");
    const std::string path = (slash == std::string::npos ? std::string() : fontPath.substr(0, slash + 1)) + file;
    return SDL_GetPathInfo(path.c_str(), nullptr) ? path : std::string();
}

} // namespace

Application::Application(const char* fontPath, std::optional<Theme> theme)
    : theme_(theme.value_or(Theme{})), followSystemTheme_(!theme), fontPath_(fontPath ? fontPath : defaultFontPath()) {
    // SDL3 makes Windows processes per-monitor DPI aware (permonitorv2), and
    // VeloUI scales every window for its monitor. SDL_WINDOWS_DPI_AWARENESS=unaware
    // in the environment opts out: Windows then scales the windows as bitmaps.

    // VeloUI decides when to quit: SDL would also quit when the user closes the
    // last window while its onCloseRequested wants to keep it open
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    // SDL, made for games, keeps the screen on while its video is up: an app
    // lets the screensaver and the display timeout run, as any other does.
    // SDL_DisableScreenSaver() keeps the screen on, for a slideshow or a video.
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
    }
    if (!TTF_Init()) {
        std::string error = SDL_GetError();
        SDL_Quit();
        throw std::runtime_error("TTF_Init failed: " + error);
    }
    if (followSystemTheme_) theme_ = Theme::system(); // Needs SDL's video subsystem
    postLock_  = SDL_CreateMutex();
    wakeEvent_ = SDL_RegisterEvents(1);
    if (!wakeEvent_) wakeEvent_ = SDL_EVENT_USER; // Only wakes the loop; handleEvent() ignores it

    if (const char* factor = SDL_getenv("VELO_SCALE")) setScaleFactor(static_cast<float>(SDL_atof(factor)));
    // Pre-open fonts at the primary display's actual scale rather than eagerly
    // opening 1.0x fonts that go unused on High-DPI displays (still validates
    // the font path at startup and reports errors immediately).
    const float displayScale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    const float initialScale = (displayScale > 0.0f ? displayScale : 1.0f) * scaleFactor_;
    fontsFor(initialScale);

    // Repaint while the user drags a window edge: Windows runs a modal loop during
    // resizing, so the event loop doesn't get control back until release. Wayland
    // and X11 have no such loop, and there SDL's surface still has the old size
    // when the watch runs: the frame would show stretched to the new one.
    const char* driver = SDL_GetCurrentVideoDriver();
    if (!driver || (std::strcmp(driver, "wayland") != 0 && std::strcmp(driver, "x11") != 0)) {
        SDL_AddEventWatch(&Application::liveResizeWatch, this);
    }
    SingleInstance::attach(this);
    drag_ = std::make_unique<detail::DragSession>(*this);
}

Application::~Application() {
    SingleInstance::detach(this);
    SDL_RemoveEventWatch(&Application::liveResizeWatch, this);
    tabDrag_.reset(); // Gives back the hints it changed
    // Newest first: dialogs go before the windows they belong to
    while (!windows_.empty()) windows_.pop_back();
    drag_.reset();
    posted_.clear(); // Not run
    SDL_DestroyMutex(postLock_);
    if (zoomFonts_) zoomFonts_->close();
    for (const Fonts& fonts : fonts_) {
        for (TTF_Font* font : fonts.styles) {
            if (font) TTF_CloseFont(font);
        }
        for (TTF_Font* font : fonts.italics) {
            if (font) TTF_CloseFont(font);
        }
        if (fonts.captionFont) TTF_CloseFont(fonts.captionFont);
        if (fonts.font) TTF_CloseFont(fonts.font);
    }
    for (SDL_Cursor*& cursor : cursors_) {
        if (cursor) {
            if (SDL_GetCursor() == cursor) SDL_SetCursor(SDL_GetDefaultCursor());
            SDL_DestroyCursor(cursor);
            cursor = nullptr;
        }
    }
    TTF_Quit();
    SDL_Quit();
}

SDL_Cursor* Application::systemCursor(SDL_SystemCursor id) {
    const int index = static_cast<int>(id);
    if (index < 0 || index >= static_cast<int>(SDL_SYSTEM_CURSOR_COUNT)) return nullptr;
    if (!cursors_[index]) cursors_[index] = SDL_CreateSystemCursor(id);
    return cursors_[index];
}

const char* Application::defaultFontPath() {
#if defined(_WIN32)
    // Segoe UI Variable is Windows 11's UI font; Windows 10 has Segoe UI
    static const char* const kVariable = "C:/Windows/Fonts/SegUIVar.ttf";
    return SDL_GetPathInfo(kVariable, nullptr) ? kVariable : "C:/Windows/Fonts/segoeui.ttf";
#elif defined(__APPLE__)
    return "/System/Library/Fonts/Supplemental/Arial.ttf";
#else
    // Noto Sans is nearer to Segoe UI's widths than DejaVu Sans. Distributions
    // keep their fonts in different folders.
    static const char* const kFonts[] = {
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",          // Arch
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", // Debian, Ubuntu
        "/usr/share/fonts/TTF/DejaVuSans.ttf",                 // Arch
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",     // Debian, Ubuntu
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",   // Fedora
    };
    for (const char* font : kFonts) {
        if (SDL_GetPathInfo(font, nullptr)) return font;
    }
    return kFonts[0];
#endif
}

void Application::releaseFonts(const Window* user) {
    for (Fonts& fonts : fonts_) {
        fonts.users.erase(std::remove(fonts.users.begin(), fonts.users.end(), user), fonts.users.end());
    }
}

Application::Fonts& Application::fontsFor(float scale, const Window* user) {
    releaseFonts(user);
    Fonts* unused = nullptr;
    for (Fonts& fonts : fonts_) {
        if (fonts.scale == scale) {
            if (user) fonts.users.push_back(user);
            return fonts;
        }
        if (fonts.users.empty()) unused = &fonts;
    }
    if (unused) { // Much quicker than opening others
        unused->scale = scale;
        const auto resize = [scale](TTF_Font* font, TextStyle style) {
            if (font) TTF_SetFontSize(font, fontSize(style, scale));
        };
        resize(unused->font, TextStyle::Body);
        resize(unused->captionFont, TextStyle::Caption);
        for (int i = 0; i < kTextStyles; ++i) {
            resize(unused->styles[i], static_cast<TextStyle>(i));
            resize(unused->italics[i], static_cast<TextStyle>(i));
        }
        if (user) unused->users.push_back(user);
        return *unused;
    }
    // Text is 16 px and the chrome's 13 px in logical pixels; SDL_ttf takes
    // fractional sizes, so 150% gets a 24 px font rather than scaled-up text
    Fonts fonts;
    fonts.scale = scale;
    if (!fontFailed_) {
        fonts.font = TTF_OpenFont(fontPath_.c_str(), 16.0f * scale);
        if (!fonts.font) {
            fontFailed_ = true;
            std::cerr << "Warning: Could not load font at '" << fontPath_ << "'. Text will not render ("
                      << SDL_GetError() << ").\n";
        }
        fonts.captionFont = fonts.font ? TTF_OpenFont(fontPath_.c_str(), 13.0f * scale) : nullptr;
    }
    if (user) fonts.users.push_back(user);
    fonts_.push_back(fonts);
    return fonts_.back();
}

TTF_Font* Application::styleFont(Fonts& fonts, TextStyle style) {
    static_assert(sizeof(kStyleSpecs) / sizeof(kStyleSpecs[0]) == kTextStyles, "One spec per TextStyle");
    const auto index = static_cast<size_t>(style);
    if (style == TextStyle::Body || index >= static_cast<size_t>(kTextStyles)) return fonts.font;
    if (!fonts.opened[index]) {
        fonts.opened[index] = true;
        if (fonts.font) { // Not without the font itself
            if (styleSources_.empty()) findStyleSources();
            const StyleSource& source = styleSources_[index];
            fonts.styles[index] = openFont(source.path, source.face, kStyleSpecs[index].size * fonts.scale);
            if (fonts.styles[index] && source.bold) TTF_SetFontStyle(fonts.styles[index], TTF_STYLE_BOLD);
        }
    }
    return fonts.styles[index];
}

float Application::fontSize(TextStyle style, float scale) {
    return kStyleSpecs[static_cast<size_t>(style)].size * scale;
}

TTF_Font* Application::takeZoomFont(TextStyle style) {
    if (!zoomFonts_) zoomFonts_ = std::make_shared<detail::ZoomFonts>();
    for (detail::ZoomFonts::Lent& lent : zoomFonts_->fonts) {
        if (lent.style != style || lent.taken) continue;
        lent.taken = true;
        return lent.font;
    }
    if (fontFailed_) return nullptr;
    if (styleSources_.empty()) findStyleSources();
    // The body font is the file's own, as fontsFor() opens it
    const StyleSource source = style == TextStyle::Body ? StyleSource{fontPath_, 0, false}
                                                        : styleSources_[static_cast<size_t>(style)];
    TTF_Font* font = openFont(source.path, source.face, fontSize(style, 1.0f));
    if (!font) return nullptr;
    if (source.bold) TTF_SetFontStyle(font, TTF_STYLE_BOLD);
    zoomFonts_->fonts.push_back({style, font, true});
    return font;
}

TTF_Font* Application::italicFont(Fonts& fonts, TextStyle style) {
    const auto index = static_cast<size_t>(style);
    if (index >= static_cast<size_t>(kTextStyles)) return nullptr;
    if (!fonts.italicOpened[index]) {
        fonts.italicOpened[index] = true;
        if (fonts.font) {
            if (styleSources_.empty()) findStyleSources();
            const StyleSource& source = italicSources_[index];
            TTF_Font* font            = openFont(source.path, source.face, kStyleSpecs[index].size * fonts.scale);
            if (font && (source.bold || source.italic)) {
                TTF_SetFontStyle(font, (source.bold ? TTF_STYLE_BOLD : 0) | (source.italic ? TTF_STYLE_ITALIC : 0));
            }
            fonts.italics[index] = font;
        }
    }
    return fonts.italics[index];
}

void Application::findStyleSources() {
    // Named instances 1, 2... of a variable font, until one doesn't open;
    // a static font has none. Read the file into memory once so probing doesn't
    // reopen the font file from disk ~20 times.
    std::vector<std::string> variants;
    size_t fileSize = 0;
    void* fileData  = SDL_LoadFile(fontPath_.c_str(), &fileSize);
    for (long i = 1; i < 256; ++i) {
        TTF_Font* font = nullptr;
        if (fileData && fileSize > 0) {
            SDL_IOStream* io = SDL_IOFromConstMem(fileData, fileSize);
            if (io) {
                const SDL_PropertiesID props = SDL_CreateProperties();
                SDL_SetPointerProperty(props, TTF_PROP_FONT_CREATE_IOSTREAM_POINTER, io);
                SDL_SetBooleanProperty(props, TTF_PROP_FONT_CREATE_IOSTREAM_AUTOCLOSE_BOOLEAN, true);
                SDL_SetFloatProperty(props, TTF_PROP_FONT_CREATE_SIZE_FLOAT, 12.0f);
                SDL_SetNumberProperty(props, TTF_PROP_FONT_CREATE_FACE_NUMBER, i << 16);
                font = TTF_OpenFontWithProperties(props);
                SDL_DestroyProperties(props);
            }
        } else {
            font = openFont(fontPath_, i << 16, 12.0f);
        }
        if (!font) break;
        const char* name = TTF_GetFontStyleName(font);
        variants.emplace_back(name ? name : "");
        TTF_CloseFont(font);
    }
    if (fileData) SDL_free(fileData);
    SDL_ClearError(); // The variant that doesn't exist

    const char* family = fonts_.front().font ? TTF_GetFontFamilyName(fonts_.front().font) : nullptr;
    styleSources_.clear();
    italicSources_.clear();
    for (const StyleSpec& spec : kStyleSpecs) {
        StyleSource source{fontPath_, 0, false};
        if (const long face = findVariant(variants, spec.weight, spec.opticalSize, false); face >= 0) {
            source.face = face;
        } else if (spec.weight != 400) {
            source.path = familyFile(fontPath_, family, spec.weight, false);
            source.bold = source.path.empty();
            if (source.bold) source.path = fontPath_;
        }
        styleSources_.push_back(source);

        // Its italic: a variant, a file of the family, or else the upright font slanted by SDL_ttf
        StyleSource italic{fontPath_, 0, false};
        if (const long face = findVariant(variants, spec.weight, spec.opticalSize, true); face >= 0) {
            italic.face = face;
        } else if (std::string path = familyFile(fontPath_, family, spec.weight, true); !path.empty()) {
            italic.path = std::move(path);
        } else {
            italic        = source;
            italic.italic = true;
        }
        italicSources_.push_back(italic);
    }
}

void Application::setScaleFactor(float factor) {
    if (!(factor > 0.0f)) factor = 1.0f; // Also NaN, e.g. an unparseable VELO_SCALE
    scaleFactor_ = SDL_clamp(factor, 0.5f, 4.0f);
    for (const auto& window : windows_) {
        if (window->open_) window->updateScale(true);
    }
}

void Application::setZoom(double zoom) {
    if (!(zoom > 0)) return; // Nor NaN
    zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
    if (zoom == zoom_) return;
    zoom_ = zoom;
    // By index: a window's onScaleChanged may open another
    for (size_t i = 0; i < windows_.size(); ++i) {
        if (windows_[i]->open_) windows_[i]->updateScale(true);
    }
}

SDL_Renderer* Application::createGpuRenderer(SDL_Window* window) {
    SDL_Renderer* renderer = nullptr;
#if defined(_WIN32)
    if (!SDL_GetHint(SDL_HINT_RENDER_DRIVER)) renderer = SDL_CreateRenderer(window, "direct3d");
#endif
    if (!renderer) renderer = SDL_CreateRenderer(window, nullptr); // SDL's choice, or SDL_RENDER_DRIVER
    return renderer;
}

Window& Application::createWindow(std::string_view markup) {
    return createWindow(UIFactory::loadFromMarkup(markup));
}

Window& Application::createWindow(UIDocument document) {
    return addWindow(std::move(document), nullptr, nullptr);
}

Window& Application::createWindow(std::string_view markup, const WindowPlacement& placement) {
    return createWindow(UIFactory::loadFromMarkup(markup), placement);
}

Window& Application::createWindow(UIDocument document, const WindowPlacement& placement) {
    return addWindow(std::move(document), nullptr, &placement);
}

Window& Application::addWindow(UIDocument document, Window* parent, const WindowPlacement* placement) {
    windows_.push_back(std::unique_ptr<Window>(new Window(*this, std::move(document), parent, placement)));
    return *windows_.back();
}

int Application::run() {
    // Demand-driven loop: sleeps at 0% CPU until an input or window event arrives,
    // or a widget's timed state (a caret blink) is due
    while (processEvents()) {
        const Uint64 due = nextTick();
        const Uint64 now = SDL_GetTicks();
        if (!due) {
            SDL_WaitEvent(nullptr);
        } else if (due > now) {
            const Uint64 waitMs = due - now;
            if (waitMs <= 50) {
                // Active smooth scroll / animation: use high-resolution timer on Windows
                // to avoid 15.6 ms timer granularity while keeping 0% CPU when idle.
                detail::waitEventHighRes(waitMs * 1'000'000ULL);
            } else {
                SDL_WaitEventTimeout(nullptr, static_cast<Sint32>(std::min<Uint64>(waitMs, SDL_MAX_SINT32)));
            }
        }
    }

    // After quit(), close what is still open, so every onClosed runs
    for (size_t i = windows_.size(); i-- > 0;) {
        if (i < windows_.size() && windows_[i]->open_) windows_[i]->close();
    }
    destroyClosedWindows();
    SingleInstance::detach(this); // A launch from now on starts the next instance
    return 0;
}

bool Application::processEvents() {
    // Nothing to run (e.g. run() without a window), unless the app waits without one
    quitIfNoWindow();

    SDL_Event event;
    while (!quitting_ && SDL_PollEvent(&event)) {
        handleEvent(event);
        // A press was dragged far enough: the drag starts now that the event
        // is dealt with. On Windows the system runs it, and this returns once
        // it is dropped; the windows keep running through runFrame().
        if (drag_->pending()) drag_->start();
    }
    runFrame();
    destroyClosedWindows();
    // setQuitWhenLastWindowCloses(true) from these events, with no window
    // open: quits now, rather than run() sleeping until the next event
    quitIfNoWindow();
    return !quitting_;
}

void Application::runFrame() {
    if (!quitting_) runPosted();
    if (!quitting_ && onSecondInstance && SingleInstance::hasLaunches()) SingleInstance::deliver(*this);

    // Indexed loops: windows may open (dialogs) while these run
    const Uint64 now = SDL_GetTicks();
    if (!quitting_) {
        const Uint64 due = drag_->nextTick(); // Scrolls and expands under a drag held in place
        if (due && now >= due) drag_->tick(now);
    }
    for (size_t i = 0; i < windows_.size() && !quitting_; ++i) {
        Window& window = *windows_[i];
        if (!window.open_) continue;
        window.tick(now);
        window.syncPopup();
        window.paint();
    }

    // Menu commands run once the closed menu is on screen, so a command that
    // blocks (e.g. a native message box) doesn't leave a stale dropdown behind it
    for (size_t i = 0; i < windows_.size() && !quitting_; ++i) {
        Window& window = *windows_[i];
        if (window.open_ && window.runPendingCommands()) {
            for (size_t j = 0; j < windows_.size(); ++j) {
                if (windows_[j]->open_) windows_[j]->paint();
            }
        }
    }
}

bool Application::isDragging() const { return drag_->sourcing(); }

void Application::cancelDrag() { drag_->cancel(); }

Widget* Application::dropTarget() const { return drag_->target(); }

DropEffect Application::dropEffect() const { return drag_->effect(); }

std::string Application::dropLabel() const { return drag_->label(); }

DropEffect Application::simulateDragEnter(Window& window, DragData data, SDL_Point at, SDL_Keymod mods, bool rightButton) {
    if (!window.open_ || drag_->sourcing()) return DropEffect::None;
    return drag_->simulateEnter(window, std::move(data), at, mods, rightButton);
}

DropEffect Application::simulateDragOver(Window& window, SDL_Point at, SDL_Keymod mods) {
    return window.open_ ? drag_->simulateOver(window, at, mods) : DropEffect::None;
}

void Application::simulateDragLeave() { drag_->simulateLeave(); }

DropResult Application::simulateDrop() { return drag_->simulateDrop(); }

DropResult Application::simulateDrop(DragData data) { return drag_->simulateDrop(std::move(data)); }

void Application::simulateWindowMove(Window& window, SDL_Point screen) {
    detail::TabDrag::windowMoved(window, detail::WindowMove::Moving, screen);
    detail::TabDrag::windowMoved(window, detail::WindowMove::Tick, screen);
}

void Application::simulateWindowMoveEnd(Window& window, SDL_Point screen, bool cancelled) {
    detail::TabDrag::windowMoved(window, cancelled ? detail::WindowMove::Cancelled : detail::WindowMove::Released, screen);
}

bool Application::animations() const {
    return animations_ ? *animations_ : detail::systemAnimates();
}

void Application::quit() {
    quitting_ = true;
}

void Application::post(std::function<void()> fn) {
    if (!fn) return;
    SDL_LockMutex(postLock_);
    const bool first = posted_.empty();
    posted_.push_back(std::move(fn));
    SDL_UnlockMutex(postLock_);
    if (first) {
        // Wakes run() from SDL_WaitEvent(); later ones run along with this one
        SDL_Event wake{};
        wake.type = wakeEvent_;
        SDL_PushEvent(&wake);
    }
}

void Application::runPosted() {
    std::vector<std::function<void()>> due;
    SDL_LockMutex(postLock_);
    due.swap(posted_); // Functions posted while these run wait for the next call
    SDL_UnlockMutex(postLock_);
    for (const auto& fn : due) {
        if (quitting_) break;
        fn();
    }
}

void Application::setTheme(const Theme& theme) {
    followSystemTheme_ = false;
    applyTheme(theme);
}

void Application::followSystemTheme() {
    followSystemTheme_ = true;
    applyTheme(Theme::system());
}

void Application::applyTheme(const Theme& theme) {
    theme_ = theme;
    for (const auto& window : windows_) {
        if (window->open_) window->applyTheme(theme_);
    }
}

Uint64 Application::nextTick() const {
    Uint64 due = drag_->nextTick();
    for (const auto& window : windows_) {
        const Uint64 next = window->nextTick();
        if (next && (!due || next < due)) due = next;
    }
    return due;
}

Window* Application::findWindow(SDL_WindowID id) const {
    if (!id) return nullptr;
    for (const auto& window : windows_) {
        if (!window->open_) continue;
        // Its own events, and those of its popups: the dropdown's and each submenu's
        if (SDL_GetWindowID(window->window_) == id || (window->popup_ && window->popupRectOf(id))) {
            return window.get();
        }
    }
    return nullptr;
}

void Application::handleEvent(const SDL_Event& event) {
    // A tab dragged between windows takes the mouse and Esc, whichever window they are for
    if (tabDrag_) {
        const bool used = tabDrag_->handleEvent(event);
        if (tabDrag_ && tabDrag_->done()) tabDrag_.reset();
        if (used) return;
    }

    // So does a drag of rows that VeloUI drives itself, with the modifier keys
    if (drag_->active() && drag_->handleEvent(event)) return;

    // After a drag the system ran, SDL reports the release it never saw when
    // the pointer next moves: it mustn't click, or choose a menu item
    if (swallowRelease_ && (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
        event.button.button == swallowRelease_) {
        swallowRelease_ = 0;
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) return;
    }

    SDL_WindowID id = 0;
    if (event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST) {
        id = event.window.windowID;
    } else {
        switch (event.type) {
        case SDL_EVENT_QUIT: // E.g. the user logs off
            quit();
            return;
        case SDL_EVENT_SYSTEM_THEME_CHANGED: // The user switched between dark and light mode
            if (followSystemTheme_) applyTheme(Theme::system());
            return;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:            id = event.key.windowID; break;
        case SDL_EVENT_MOUSE_MOTION:      id = event.motion.windowID; break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:   id = event.button.windowID; break;
        case SDL_EVENT_MOUSE_WHEEL:       id = event.wheel.windowID; break;
        case SDL_EVENT_TEXT_INPUT:        id = event.text.windowID; break;
        case SDL_EVENT_DROP_FILE:         id = event.drop.windowID; break;
        // The GPU device was reset or lost, e.g. as a Remote Desktop session starts or ends
        case SDL_EVENT_RENDER_DEVICE_RESET:
        case SDL_EVENT_RENDER_DEVICE_LOST: id = event.render.windowID; break;
        default:                          return;
        }
    }
    if (Window* window = findWindow(id)) window->handleEvent(event);
}

void Application::windowClosed(Window& window) {
    drag_->windowClosed(window);
    if (!window.parent_) quitIfNoWindow();
}

bool Application::topLevelOpen() const {
    return std::any_of(windows_.begin(), windows_.end(), [](const auto& w) { return w->open_ && !w->parent_; });
}

void Application::quitIfNoWindow() {
    if (!quitting_ && quitWhenLastWindowCloses_ && !topLevelOpen()) quit();
}

void Application::destroyClosedWindows() {
    // Dialogs before the windows they belong to: SDL destroys a window's child
    // windows along with it
    for (bool removed = true; removed;) {
        removed = false;
        for (auto it = windows_.begin(); it != windows_.end(); ++it) {
            Window* window = it->get();
            const bool hasChildren = std::any_of(windows_.begin(), windows_.end(), [window](const auto& w) {
                return w->parent_ == window;
            });
            if (!window->open_ && !hasChildren) {
                windows_.erase(it);
                removed = true;
                break;
            }
        }
    }
}

bool SDLCALL Application::liveResizeWatch(void* data, SDL_Event* event) {
    if (event->type == SDL_EVENT_WINDOW_RESIZED) {
        auto* self     = static_cast<Application*>(data);
        Window* window = self->findWindow(event->window.windowID);
        // Not for the dropdown popup, which has its own size
        if (window && SDL_GetWindowID(window->window_) == event->window.windowID) {
            window->layoutWindow(event->window.data1, event->window.data2);
            window->renderFrame();
            window->dirty_      = false;
            window->popupDirty_ = false;
        }
    }
    return true; // Event watches can't drop events; the value is ignored
}

} // namespace velo
