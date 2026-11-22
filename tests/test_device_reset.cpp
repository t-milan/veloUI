// A GPU device that is reset or lost, as when a Remote Desktop session starts
// or ends: the window replaces its renderer, and its text, shapes, images and
// title bar icon are made again for the new one. The events are pushed by
// hand; the window's renderer is software, but is replaced all the same.
#include <velo/Application.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

using velo::Window;
using namespace sdltest;

namespace {

// A red SVG square in the temp directory, removed afterwards
struct SvgFile {
    std::string path = (std::filesystem::temp_directory_path() / "velo_test_reset.svg").generic_string();

    SvgFile() {
        std::ofstream(path) << R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">)"
                            << R"(<rect width="16" height="16" fill="#ff0000" /></svg>)";
    }
    ~SvgFile() { std::remove(path.c_str()); }
};

// Text, rounded corners, a check box's shape, an image and the title bar's icon
std::string markup(const SvgFile& svg) {
    return R"(
    <Window title="Reset" width="300" height="200">
        <StackPanel>
            <Border background="card" borderbrush="card" cornerradius="8" padding="8">
                <Label text="Some text" />
            </Border>
            <CheckBox text="Checked" checked="true" />
            <Button text="Go" />
            <IconButton icon=")" + svg.path + R"(" />
        </StackPanel>
    </Window>)";
}

SDL_Renderer* rendererOf(Window& window) { return SDL_GetRenderer(window.sdlWindow()); }

// What the window shows, as bytes; empty if it can't be read
std::string frame(Window& window) {
    SDL_Surface* shown = SDL_RenderReadPixels(rendererOf(window), nullptr);
    if (!shown) return {};
    std::string bytes;
    for (int y = 0; y < shown->h; ++y) {
        bytes.append(static_cast<const char*>(shown->pixels) + y * shown->pitch,
                     static_cast<size_t>(shown->w) * SDL_BYTESPERPIXEL(shown->format));
    }
    SDL_DestroySurface(shown);
    return bytes;
}

void pushRenderEvent(Window& window, Uint32 type, Uint64 timestamp = 0) {
    SDL_Event e{};
    e.type             = type;
    e.render.windowID  = idOf(window);
    e.render.timestamp = timestamp; // 0: SDL stamps it as it's pushed
    push(e);
}

// Handles the event, and repaints a window that replaced its renderer
void handle(velo::Application& app) { app.processEvents(); }

} // namespace

TEST_CASE(device_reset_replaces_the_renderer_and_draws_the_same) {
    SvgFile svg;
    AppFixture f;
    Window& window = f.app.createWindow(markup(svg));
    f.app.processEvents();
    const std::string before        = frame(window);
    const SDL_PropertiesID original = SDL_GetRendererProperties(rendererOf(window));
    CHECK(!before.empty());

    pushRenderEvent(window, SDL_EVENT_RENDER_DEVICE_RESET);
    handle(f.app);
    const SDL_PropertiesID replaced = SDL_GetRendererProperties(rendererOf(window));
    CHECK(replaced != 0 && replaced != original);
    CHECK(frame(window) == before); // Nothing drawn with the old renderer's textures

    pushRenderEvent(window, SDL_EVENT_RENDER_DEVICE_LOST);
    handle(f.app);
    CHECK(SDL_GetRendererProperties(rendererOf(window)) != replaced);
    CHECK(frame(window) == before);
}

TEST_CASE(device_reset_reaches_a_window_with_a_dialog_open) {
    SvgFile svg;
    AppFixture f;
    Window& window = f.app.createWindow(markup(svg));
    window.openDialog(R"(<Window title="Dialog" width="200" height="100"><StackPanel /></Window>)");
    f.app.processEvents();
    const SDL_PropertiesID original = SDL_GetRendererProperties(rendererOf(window));

    pushRenderEvent(window, SDL_EVENT_RENDER_DEVICE_RESET);
    handle(f.app);
    CHECK(SDL_GetRendererProperties(rendererOf(window)) != original);
}

TEST_CASE(device_reset_from_before_the_renderer_is_ignored) {
    SvgFile svg;
    AppFixture f;
    Window& window = f.app.createWindow(markup(svg));
    f.app.processEvents();
    const SDL_PropertiesID original = SDL_GetRendererProperties(rendererOf(window));

    // Queued for the renderer the window had before, e.g. a second reset
    pushRenderEvent(window, SDL_EVENT_RENDER_DEVICE_RESET, 1);
    handle(f.app);
    CHECK(SDL_GetRendererProperties(rendererOf(window)) == original);

    // Another window's reset leaves this one's renderer alone
    Window& other = f.app.createWindow(markup(svg));
    pushRenderEvent(other, SDL_EVENT_RENDER_DEVICE_RESET);
    handle(f.app);
    CHECK(SDL_GetRendererProperties(rendererOf(window)) == original);
}
