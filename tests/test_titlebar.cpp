#include <velo/Document.h>
#include <velo/Icon.h>
#include <velo/TitleBar.h>

#include <check.h>

#include <string>

using velo::TitleBar;
using velo::chromeHitTest;

namespace {

SDL_Event mouseButton(Uint32 type, int x, int y) {
    SDL_Event e{};
    e.type          = type;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x      = static_cast<float>(x);
    e.button.y      = static_cast<float>(y);
    return e;
}

void click(TitleBar& bar, int x, int y) {
    bar.handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y));
    bar.handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, x, y));
}

// 440px wide bar: caption buttons at x = 302 (minimize), 348 (maximize), 394 (close)
struct BarFixture {
    TitleBar bar{"Title"};
    int minimized = 0, toggled = 0, closed = 0;

    BarFixture() {
        bar.layout({0, 0, 440, 500});
        bar.onMinimize       = [this]() { ++minimized; };
        bar.onToggleMaximize = [this]() { ++toggled; };
        bar.onClose          = [this]() { ++closed; };
    }
};

uint32_t pixelAt(SDL_Surface* s, int x, int y) {
    return reinterpret_cast<Uint32*>(static_cast<Uint8*>(s->pixels) + y * s->pitch)[x];
}

} // namespace

TEST_CASE(title_bar_has_fixed_height_and_full_width) {
    BarFixture f;
    CHECK_EQ(f.bar.bounds.w, 440);
    CHECK_EQ(f.bar.bounds.h, TitleBar::kHeight); // Ignores the available height
}

TEST_CASE(drag_area_stops_at_caption_buttons) {
    BarFixture f;
    CHECK(f.bar.isDragArea(0, 0));
    CHECK(f.bar.isDragArea(301, 16));
    CHECK(!f.bar.isDragArea(302, 16)); // Minimize button
    CHECK(!f.bar.isDragArea(439, 16)); // Close button
    CHECK(!f.bar.isDragArea(100, TitleBar::kHeight)); // Below the bar
}

TEST_CASE(caption_buttons_invoke_their_callbacks) {
    BarFixture f;
    click(f.bar, 302 + 23, 16);
    click(f.bar, 348 + 23, 16);
    click(f.bar, 348 + 23, 16);
    click(f.bar, 394 + 23, 16);
    CHECK_EQ(f.minimized, 1);
    CHECK_EQ(f.toggled, 2);
    CHECK_EQ(f.closed, 1);

    click(f.bar, 100, 16); // Drag area: no button
    CHECK_EQ(f.minimized + f.toggled + f.closed, 4);
}

TEST_CASE(caption_buttons_follow_width_changes) {
    BarFixture f;
    f.bar.layout({0, 0, 600, 32});
    click(f.bar, 600 - 10, 16);
    CHECK_EQ(f.closed, 1);
    CHECK(f.bar.isDragArea(440, 16)); // Old button area is now draggable
}

TEST_CASE(dialog_title_bar_has_only_a_close_button) {
    TitleBar bar("Dialog", false, false);
    int closed = 0;
    bar.onClose = [&closed]() { ++closed; };
    bar.layout({0, 0, 300, 32});
    CHECK(bar.isDragArea(253, 16));  // Where the maximize button would be
    CHECK(!bar.isDragArea(254, 16)); // Close button
    click(bar, 280, 16);
    CHECK_EQ(closed, 1);
    bar.setMaximized(true); // No maximize button to update
    bar.setActive(false);
    CHECK(!bar.isActive());
}

TEST_CASE(title_bar_minimum_width_fits_title_and_buttons) {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    CHECK_EQ(TitleBar("Dialog", false, false).minimumWidth(ctx), 12 + 48 + 8 + 46);
    CHECK_EQ(TitleBar("Dialog").minimumWidth(ctx), 12 + 48 + 8 + 3 * 46);
}

TEST_CASE(maximized_and_active_state) {
    BarFixture f;
    CHECK(!f.bar.isMaximized());
    CHECK(f.bar.isActive());
    f.bar.setMaximized(true);
    f.bar.setActive(false);
    CHECK(f.bar.isMaximized());
    CHECK(!f.bar.isActive());
}

TEST_CASE(hit_test_edges_resize_when_not_maximized) {
    BarFixture f;
    const int w = 440, h = 262;
    CHECK_EQ(chromeHitTest(f.bar, 0, 0, w, h, true), SDL_HITTEST_RESIZE_TOPLEFT);
    CHECK_EQ(chromeHitTest(f.bar, 0, 8, w, h, true), SDL_HITTEST_RESIZE_TOPLEFT); // Corner zone along edge
    CHECK_EQ(chromeHitTest(f.bar, 439, 0, w, h, true), SDL_HITTEST_RESIZE_TOPRIGHT);
    CHECK_EQ(chromeHitTest(f.bar, 0, 261, w, h, true), SDL_HITTEST_RESIZE_BOTTOMLEFT);
    CHECK_EQ(chromeHitTest(f.bar, 439, 261, w, h, true), SDL_HITTEST_RESIZE_BOTTOMRIGHT);
    CHECK_EQ(chromeHitTest(f.bar, 200, 0, w, h, true), SDL_HITTEST_RESIZE_TOP);
    CHECK_EQ(chromeHitTest(f.bar, 200, 261, w, h, true), SDL_HITTEST_RESIZE_BOTTOM);
    CHECK_EQ(chromeHitTest(f.bar, 0, 100, w, h, true), SDL_HITTEST_RESIZE_LEFT);
    CHECK_EQ(chromeHitTest(f.bar, 439, 100, w, h, true), SDL_HITTEST_RESIZE_RIGHT);
}

TEST_CASE(hit_test_title_bar_drags_and_buttons_stay_clickable) {
    BarFixture f;
    const int w = 440, h = 262;
    CHECK_EQ(chromeHitTest(f.bar, 200, 16, w, h, true), SDL_HITTEST_DRAGGABLE);
    CHECK_EQ(chromeHitTest(f.bar, 420, 16, w, h, true), SDL_HITTEST_NORMAL); // Close button
    CHECK_EQ(chromeHitTest(f.bar, 200, 100, w, h, true), SDL_HITTEST_NORMAL); // Content
}

TEST_CASE(hit_test_maximized_window_has_no_resize_edges) {
    BarFixture f;
    const int w = 440, h = 262;
    CHECK_EQ(chromeHitTest(f.bar, 0, 0, w, h, false), SDL_HITTEST_DRAGGABLE);
    CHECK_EQ(chromeHitTest(f.bar, 0, 100, w, h, false), SDL_HITTEST_NORMAL);
    CHECK_EQ(chromeHitTest(f.bar, 439, 261, w, h, false), SDL_HITTEST_NORMAL);
}

TEST_CASE(window_chrome_markup_attributes) {
    velo::Theme theme;
    auto defaults = velo::UIFactory::loadFromMarkup(R"(<Window><StackPanel /></Window>)", theme);
    CHECK(defaults.customChrome);
    CHECK(defaults.iconPath.empty());

    auto system = velo::UIFactory::loadFromMarkup(R"(<Window chrome="system" icon="app.bmp"><StackPanel /></Window>)", theme);
    CHECK(!system.customChrome);
    CHECK_EQ(system.iconPath, std::string("app.bmp"));
}

TEST_CASE(default_icon_is_rounded_square_with_transparent_corners) {
    SDL_Surface* icon = velo::createDefaultIcon(32, {59, 130, 246, 255});
    CHECK(icon != nullptr);
    if (!icon) return;
    CHECK_EQ(icon->w, 32);
    CHECK_EQ(icon->h, 32);

    const SDL_PixelFormatDetails* format = SDL_GetPixelFormatDetails(icon->format);
    Uint8 r, g, b, a;
    SDL_GetRGBA(pixelAt(icon, 0, 0), format, nullptr, &r, &g, &b, &a);
    CHECK_EQ(int(a), 0); // Rounded corner
    SDL_GetRGBA(pixelAt(icon, 3, 16), format, nullptr, &r, &g, &b, &a);
    CHECK_EQ(int(a), 255); // Body, accent colored
    CHECK_EQ(int(b), 246);
    SDL_GetRGBA(pixelAt(icon, 16, 22), format, nullptr, &r, &g, &b, &a);
    CHECK_EQ(int(r), 255); // Bottom of the white "V"
    SDL_DestroySurface(icon);
}
