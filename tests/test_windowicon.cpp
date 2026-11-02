// Window icons: icon="..." and smallicon="..." on <Window>, the small image
// taking sizes of 24 px and below, icon="resource:..." reading the program's
// own icon at each size it has (tests/support/test_icon.rc: 16, 24 and 48 px),
// the errors in markup, and the title bar drawing the icon for the scale.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Icon.h>

#include <check.h>
#include <sdl_events.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using velo::WindowIcon;
using namespace sdltest;

namespace {

// An SVG square of one color in the temp directory, w x h, removed afterwards
struct SvgFile {
    std::string path;

    SvgFile(const char* name, const char* color, int w = 16, int h = 16)
        : path((std::filesystem::temp_directory_path() / name).generic_string()) {
        const std::string size = "width=\"" + std::to_string(w) + "\" height=\"" + std::to_string(h) + "\"";
        std::ofstream(path) << "<svg xmlns=\"http://www.w3.org/2000/svg\" " << size << "><rect " << size
                            << " fill=\"" << color << "\" /></svg>";
    }
    ~SvgFile() { std::remove(path.c_str()); }
};

// Red, green, blue and alpha of a pixel, as text such as "255,0,0,255"
std::string rgba(SDL_Surface* surface, int x, int y) {
    Uint8 r = 0, g = 0, b = 0, a = 0;
    SDL_ReadSurfacePixel(surface, x, y, &r, &g, &b, &a);
    return std::to_string(r) + "," + std::to_string(g) + "," + std::to_string(b) + "," + std::to_string(a);
}

// The icon at size x size: its size, and the pixels at its center and its top-left corner
std::string drawn(const WindowIcon& icon, int size) {
    SDL_Surface* surface = icon.render(size);
    if (!surface) return "none";
    const std::string result = std::to_string(surface->w) + "x" + std::to_string(surface->h) + " " +
                               rgba(surface, size / 2, size / 2) + " " + rgba(surface, 0, 0);
    SDL_DestroySurface(surface);
    return result;
}

std::string markupError(const std::string& markup) {
    try {
        velo::UIFactory::loadFromMarkup(markup);
    } catch (const velo::MarkupError& e) {
        return e.what();
    }
    return "none";
}

bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

// The color at x, y of what the window shows
std::string shown(velo::Window& window, int x, int y) {
    SDL_Surface* frame = SDL_RenderReadPixels(SDL_GetRenderer(window.sdlWindow()), nullptr);
    if (!frame) return "none";
    const std::string result = rgba(frame, x, y);
    SDL_DestroySurface(frame);
    return result;
}

const std::string kRed = "255,0,0,255", kGreen = "0,255,0,255", kBlue = "0,0,255,255";

} // namespace

TEST_CASE(window_icon_draws_the_small_image_at_24_px_and_below) {
    SvgFile big("velo_test_app.svg", "#ff0000"), small("velo_test_app_small.svg", "#00ff00");
    const WindowIcon icon(velo::loadIcon(big.path), velo::loadIcon(small.path));
    CHECK(!icon.empty());
    CHECK_EQ(drawn(icon, 16), "16x16 " + kGreen + " " + kGreen);
    CHECK_EQ(drawn(icon, 24), "24x24 " + kGreen + " " + kGreen);
    CHECK_EQ(drawn(icon, 25), "25x25 " + kRed + " " + kRed);
    CHECK_EQ(drawn(icon, 48), "48x48 " + kRed + " " + kRed);
    CHECK_EQ(drawn(WindowIcon(velo::loadIcon(big.path)), 16), "16x16 " + kRed + " " + kRed);

    // An icon that isn't square is centered at its own aspect ratio
    SvgFile wide("velo_test_app_wide.svg", "#0000ff", 32, 16);
    CHECK_EQ(drawn(WindowIcon(velo::loadIcon(wide.path)), 32), "32x32 " + kBlue + " 0,0,0,0");

    CHECK(WindowIcon().empty());
    CHECK_EQ(drawn(WindowIcon(), 16), std::string("none"));
}

TEST_CASE(window_icon_and_small_icon_come_from_markup) {
    SvgFile big("velo_test_app.svg", "#ff0000"), small("velo_test_app_small.svg", "#00ff00");
    auto doc = velo::UIFactory::loadFromMarkup(R"(<Window icon=")" + big.path + R"(" smallicon=")" + small.path +
                                               R"("><StackPanel /></Window>)");
    CHECK(doc.icon.image() == velo::loadIcon(big.path)); // Shared, as other icons are
    CHECK(doc.icon.smallImage() == velo::loadIcon(small.path));
    CHECK_EQ(doc.icon.resource(), 0);

    doc = velo::UIFactory::loadFromMarkup(R"(<Window icon=")" + big.path + R"("><StackPanel /></Window>)");
    CHECK(doc.icon.image() != nullptr);
    CHECK(doc.icon.smallImage() == nullptr);
}

TEST_CASE(window_icon_markup_errors) {
    SvgFile big("velo_test_app.svg", "#ff0000");
    const std::string missing = (std::filesystem::temp_directory_path() / "velo_no_such_icon.svg").generic_string();
    auto window = [](const std::string& attributes) { return "<Window " + attributes + "><StackPanel /></Window>"; };

    std::string error = markupError(window("icon=\"" + missing + "\""));
    CHECK(contains(error, "invalid icon=\"" + missing + "\" on <Window>"));
    error = markupError(window("icon=\"" + big.path + "\" smallicon=\"" + missing + "\""));
    CHECK(contains(error, "invalid smallicon=\"" + missing + "\" on <Window>"));
    error = markupError(window("smallicon=\"" + big.path + "\""));
    CHECK(contains(error, "needs an icon"));

    for (const char* id : {"resource:", "resource:0", "resource:-1", "resource:65536", "resource:one", "resource:1x"}) {
        error = markupError(window(std::string("icon=\"") + id + "\""));
        CHECK(contains(error, "'resource:' and an ID from 1 to 65535"));
    }
    error = markupError(window("icon=\"resource:7\" smallicon=\"" + big.path + "\""));
    CHECK(contains(error, "can't go with a resource icon"));
#if defined(_WIN32)
    error = markupError(window("icon=\"resource:1\""));
    CHECK(contains(error, "the program has no icon resource 1"));
#else
    CHECK(velo::UIFactory::loadFromMarkup(window("icon=\"resource:1\"")).icon.empty()); // The built-in icon
#endif
}

#if defined(_WIN32)
TEST_CASE(resource_icon_is_drawn_from_the_image_of_each_size) {
    const auto doc = velo::UIFactory::loadFromMarkup(R"(<Window icon="Resource: 7"><StackPanel /></Window>)");
    const WindowIcon& icon = doc.icon;
    CHECK_EQ(icon.resource(), 7);
    CHECK(icon.image() == nullptr);

    // Its own images, as they are: alpha isn't premultiplied, and an image
    // without alpha takes it from its mask
    CHECK_EQ(drawn(icon, 16), "16x16 " + kRed + " 0,0,255,128");
    CHECK_EQ(drawn(icon, 24), "24x24 " + kGreen + " 0,255,0,0");
    CHECK_EQ(drawn(icon, 48), "48x48 " + kBlue + " " + kBlue);

    // Other sizes: the next larger image scaled down (its transparent corner
    // pixel averaged in), or else the largest
    CHECK_EQ(drawn(icon, 20), "20x20 " + kGreen + " 0,255,0,92");
    CHECK_EQ(drawn(icon, 32), "32x32 " + kBlue + " " + kBlue);
    CHECK_EQ(drawn(icon, 64), "64x64 " + kBlue + " " + kBlue);
}
#endif

TEST_CASE(title_bar_draws_the_icon_for_the_scale) {
    // The 16 px icon is 12 px from the left, centered in the 32 px title bar:
    // the small image at 100% and 150% (24 px), the icon at 200%
    SvgFile big("velo_test_app.svg", "#ff0000"), small("velo_test_app_small.svg", "#00ff00");
    AppFixture f;
    velo::Window& window = f.app.createWindow(R"(<Window title="Icon" icon=")" + big.path + R"(" smallicon=")" +
                                              small.path + R"(" width="300" height="100"><StackPanel /></Window>)");
    f.app.processEvents();
    CHECK_EQ(shown(window, 12, 8), kGreen);
    CHECK_EQ(shown(window, 27, 23), kGreen);
    CHECK(shown(window, 28, 16) != kGreen); // Right of it

    f.app.setScaleFactor(1.5f);
    f.app.processEvents();
    CHECK_EQ(shown(window, 18, 12), kGreen);
    CHECK_EQ(shown(window, 41, 35), kGreen);

    f.app.setScaleFactor(2.0f);
    f.app.processEvents();
    CHECK_EQ(shown(window, 24, 16), kRed);
    CHECK_EQ(shown(window, 55, 47), kRed);
    CHECK(shown(window, 56, 32) != kRed);
}

TEST_CASE(title_bar_draws_the_built_in_icon_without_one) {
    AppFixture f;
    velo::Window& window = f.app.createWindow(R"(<Window title="Icon" width="300" height="100"><StackPanel /></Window>)");
    f.app.processEvents();
    const SDL_Color accent = f.app.theme().accentNormal;
    CHECK_EQ(shown(window, 15, 16), std::to_string(accent.r) + "," + std::to_string(accent.g) + "," +
                                        std::to_string(accent.b) + ",255");
}
