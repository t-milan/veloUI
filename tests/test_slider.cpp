// Sliders: markup and its errors, size, the value's range and snapping,
// dragging the thumb and pressing the track, keys, vertical sliders, then in a
// window (on SDL's offscreen video driver) a drag that leaves the slider and
// drawing in every theme.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Slider.h>

#include <check.h>
#include <sdl_events.h>

#include <string>

using velo::Slider;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

velo::LayoutContext fakeMetrics() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * 8, 16}; };
    return ctx;
}

bool mouse(Widget& widget, Uint32 type, int x, int y) {
    SDL_Event e{};
    e.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION) {
        e.motion.x = static_cast<float>(x);
        e.motion.y = static_cast<float>(y);
    } else {
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x      = static_cast<float>(x);
        e.button.y      = static_cast<float>(y);
    }
    return widget.handleEvent(e);
}

bool keyTo(Widget& widget, SDL_Keycode code) {
    SDL_KeyboardEvent e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key  = code;
    e.down = true;
    return widget.handleKey(e);
}

// A 0..100 slider, laid out 220 px wide: the thumb's center goes from 10 to
// 210, 2 px a step
struct Laid {
    Slider slider;
    int changes = 0;

    Laid() {
        slider.onValueChanged = [this]() { ++changes; };
        velo::layoutTree(slider, {0, 0, 220, 32}, fakeMetrics());
    }
};

std::string markupError(const std::string& markup) {
    try {
        velo::UIFactory::loadFromMarkup(markup);
    } catch (const velo::MarkupError& e) {
        return e.what();
    }
    return "none";
}

} // namespace

TEST_CASE(slider_is_built_from_markup) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <StackPanel>
                <Slider id="zoom" minimum="10" maximum="400" value="150" step="5" pagestep="50" ticks="100, 200"
                        tickfrequency="0.5" />
                <Slider id="plain" orientation="vertical" />
            </StackPanel>
        </Window>)");
    auto* zoom  = doc.getById<Slider>("zoom");
    auto* plain = doc.getById<Slider>("plain");
    CHECK(zoom && plain);
    if (!zoom || !plain) return;
    CHECK_EQ(zoom->minimum(), 10.0);
    CHECK_EQ(zoom->maximum(), 400.0);
    CHECK_EQ(zoom->value(), 150.0);
    CHECK_EQ(zoom->step(), 5.0);
    CHECK_EQ(zoom->pageStep(), 50.0);
    CHECK_EQ(zoom->tickFrequency(), 0.5);
    CHECK_EQ(zoom->ticks().size(), size_t(2));
    CHECK_EQ(zoom->ticks()[1], 200.0);
    CHECK(zoom->orientation() == Slider::Orientation::Horizontal);
    CHECK(plain->orientation() == Slider::Orientation::Vertical);
    CHECK_EQ(plain->minimum(), 0.0);
    CHECK_EQ(plain->maximum(), 100.0);
    CHECK_EQ(plain->value(), 0.0);
    CHECK(plain->acceptsFocus());
}

TEST_CASE(slider_markup_reports_values_that_dont_fit) {
    CHECK(markupError(R"(<Window><Slider minimum="5" maximum="1" /></Window>)")
              .find("invalid maximum=\"1\" on <Slider>: expected a number, 5 or more") != std::string::npos);
    CHECK(markupError(R"(<Window><Slider value="101" /></Window>)")
              .find("expected a number, 0 or more, up to 100") != std::string::npos);
    CHECK(markupError(R"(<Window><Slider step="-1" /></Window>)").find("invalid step") != std::string::npos);
    CHECK(markupError(R"(<Window><Slider value="half" /></Window>)").find("expected a number") != std::string::npos);
    CHECK(markupError(R"(<Window><Slider ticks="1,,2" /></Window>)").find("numbers separated by commas") !=
          std::string::npos);
    CHECK_EQ(markupError(R"(<Window><Slider minimum="-1.5" maximum="1e2" value=" 0.25 " /></Window>)"),
             std::string("none"));
}

TEST_CASE(slider_size_and_track) {
    Slider slider;
    CHECK_EQ(slider.measure(fakeMetrics()).x, Slider::kDefaultLength);
    CHECK_EQ(slider.measure(fakeMetrics()).y, Slider::kThickness);
    slider.setOrientation(Slider::Orientation::Vertical);
    CHECK_EQ(slider.measure(fakeMetrics()).x, Slider::kThickness);
    CHECK_EQ(slider.measure(fakeMetrics()).y, Slider::kDefaultLength);

    Laid laid;
    CHECK_EQ(laid.slider.positionOf(0), 10);
    CHECK_EQ(laid.slider.positionOf(100), 210);
    CHECK_EQ(laid.slider.positionOf(25), 60);
    CHECK_EQ(laid.slider.valueAt(110), 50.0);
    CHECK_EQ(laid.slider.valueAt(-50), 0.0);
    CHECK_EQ(laid.slider.thumbRect().w, Slider::kThumbSize);
    CHECK_EQ(laid.slider.thumbRect().x, 0);
    CHECK_EQ(laid.slider.thumbRect().y, (32 - Slider::kThumbSize) / 2);
}

TEST_CASE(slider_value_stays_in_range_without_callbacks_from_code) {
    Laid laid;
    Slider& s = laid.slider;
    s.setValue(150);
    CHECK_EQ(s.value(), 100.0);
    s.setValue(33.3); // Not snapped
    CHECK_EQ(s.value(), 33.3);
    s.setRange(50, 80);
    CHECK_EQ(s.value(), 50.0);
    s.setRange(10, 5); // Maximum below minimum
    CHECK_EQ(s.maximum(), 10.0);
    CHECK_EQ(s.value(), 10.0);
    CHECK_EQ(laid.changes, 0);
}

TEST_CASE(slider_track_press_jumps_and_drags_while_thumb_press_keeps_its_offset) {
    Laid laid;
    Slider& s = laid.slider;
    CHECK(mouse(s, SDL_EVENT_MOUSE_BUTTON_DOWN, 111, 16)); // 101 px along: 50.5, snapped to 51
    CHECK(s.isDragging());
    CHECK_EQ(s.value(), 51.0);
    CHECK_EQ(laid.changes, 1);
    mouse(s, SDL_EVENT_MOUSE_MOTION, 150, 300); // Far below, still dragging
    CHECK_EQ(s.value(), 70.0);
    mouse(s, SDL_EVENT_MOUSE_MOTION, 500, 16); // Past the end
    CHECK_EQ(s.value(), 100.0);
    CHECK(mouse(s, SDL_EVENT_MOUSE_BUTTON_UP, 500, 16));
    CHECK(!s.isDragging());
    CHECK_EQ(laid.changes, 3);
    mouse(s, SDL_EVENT_MOUSE_MOTION, 10, 16); // No longer dragging
    CHECK_EQ(s.value(), 100.0);

    // Pressing the thumb 6 px right of its center doesn't move it; dragging moves it by as much as the pointer
    s.setValue(50);
    const int center = s.positionOf(50);
    mouse(s, SDL_EVENT_MOUSE_BUTTON_DOWN, center + 6, 16);
    CHECK_EQ(s.value(), 50.0);
    mouse(s, SDL_EVENT_MOUSE_MOTION, center + 6 + 20, 16);
    CHECK_EQ(s.value(), 60.0);
    mouse(s, SDL_EVENT_MOUSE_BUTTON_UP, center + 26, 16);

    // A press outside the slider doesn't start a drag
    CHECK(!mouse(s, SDL_EVENT_MOUSE_BUTTON_DOWN, 300, 16));
    CHECK(!s.isDragging());
}

TEST_CASE(slider_thumb_hover) {
    Laid laid;
    Slider& s = laid.slider;
    const SDL_Rect thumb = s.thumbRect();
    CHECK(mouse(s, SDL_EVENT_MOUSE_MOTION, thumb.x + 10, thumb.y + 10));
    CHECK(s.isThumbHovered());
    CHECK(!mouse(s, SDL_EVENT_MOUSE_MOTION, thumb.x + 11, thumb.y + 10)); // No change to draw
    CHECK(mouse(s, SDL_EVENT_MOUSE_MOTION, 150, 16));
    CHECK(!s.isThumbHovered());
}

TEST_CASE(slider_snaps_to_step_from_the_minimum) {
    Laid laid;
    Slider& s = laid.slider;
    s.setRange(3, 23);
    s.setStep(5); // 3, 8, 13, 18, 23
    mouse(s, SDL_EVENT_MOUSE_BUTTON_DOWN, s.positionOf(11), 16);
    CHECK_EQ(s.value(), 13.0);
    mouse(s, SDL_EVENT_MOUSE_MOTION, s.positionOf(9.5), 16);
    CHECK_EQ(s.value(), 8.0);
    mouse(s, SDL_EVENT_MOUSE_BUTTON_UP, 0, 0);

    s.setStep(0); // Any value the pixels allow
    s.setRange(0, 200);
    mouse(s, SDL_EVENT_MOUSE_BUTTON_DOWN, 111, 16);
    CHECK_EQ(s.value(), 101.0);
}

TEST_CASE(slider_keys_step_page_and_jump_to_the_ends) {
    Laid laid;
    Slider& s = laid.slider;
    s.setValue(50);
    CHECK(keyTo(s, SDLK_RIGHT));
    CHECK_EQ(s.value(), 51.0);
    CHECK(keyTo(s, SDLK_UP));
    CHECK_EQ(s.value(), 52.0);
    CHECK(keyTo(s, SDLK_LEFT));
    CHECK(keyTo(s, SDLK_DOWN));
    CHECK_EQ(s.value(), 50.0);
    CHECK(keyTo(s, SDLK_PAGEUP));
    CHECK_EQ(s.value(), 60.0);
    CHECK(keyTo(s, SDLK_PAGEDOWN));
    CHECK(keyTo(s, SDLK_PAGEDOWN));
    CHECK_EQ(s.value(), 40.0);
    CHECK(keyTo(s, SDLK_END));
    CHECK_EQ(s.value(), 100.0);
    CHECK(keyTo(s, SDLK_RIGHT)); // At the end: used, nothing changes
    CHECK_EQ(s.value(), 100.0);
    CHECK(keyTo(s, SDLK_HOME));
    CHECK_EQ(s.value(), 0.0);
    CHECK_EQ(laid.changes, 9);
    CHECK(!keyTo(s, SDLK_TAB));

    s.setStep(0); // Arrows: a hundredth of the range
    s.setRange(0, 400);
    CHECK(keyTo(s, SDLK_RIGHT));
    CHECK_EQ(s.value(), 4.0);
}

TEST_CASE(slider_wheel_changes_it_by_wheelstep) {
    Laid l;
    l.slider.setValue(50);
    const auto wheel = [&](float y, int atX = 100, float x = 0) {
        SDL_Event e{};
        e.type          = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.y       = y;
        e.wheel.x       = x;
        e.wheel.mouse_x = static_cast<float>(atX);
        e.wheel.mouse_y = 16;
        return l.slider.handleEvent(e);
    };
    CHECK(!wheel(1)); // Not unless asked for: left to what it is in
    CHECK(l.slider.value() == 50 && l.changes == 0);

    l.slider.setWheelStep(2);
    CHECK(wheel(1));
    CHECK_EQ(l.slider.value(), 52.0);
    CHECK(wheel(-3)); // Three notches at once
    CHECK(l.slider.value() == 46 && l.changes == 2);
    CHECK(wheel(0, 100, 1)); // Sideways
    CHECK_EQ(l.slider.value(), 48.0);
    CHECK(!wheel(1, 500)); // Not over it
    CHECK_EQ(l.slider.value(), 48.0);

    // Parts of a notch add up
    l.changes = 0;
    for (int i = 0; i < 4; ++i) CHECK(wheel(0.25f));
    CHECK(l.slider.value() == 50 && l.changes == 1);

    // Kept at the end, without a change to tell of
    l.slider.setValue(99);
    CHECK(wheel(1) && wheel(1));
    CHECK(l.slider.value() == 100 && l.changes == 2);

    // Not while the thumb is held
    CHECK(mouse(l.slider, SDL_EVENT_MOUSE_BUTTON_DOWN, l.slider.positionOf(100), 16));
    CHECK(wheel(-1));
    CHECK_EQ(l.slider.value(), 100.0);
    mouse(l.slider, SDL_EVENT_MOUSE_BUTTON_UP, l.slider.positionOf(100), 16);

    auto doc = velo::UIFactory::loadFromMarkup(R"(<Window><Slider id="s" wheelstep="0.5" /></Window>)");
    CHECK_EQ(doc.getById<Slider>("s")->wheelStep(), 0.5);
}

TEST_CASE(vertical_slider_has_its_minimum_at_the_bottom) {
    Slider s;
    s.setOrientation(Slider::Orientation::Vertical);
    velo::layoutTree(s, {0, 0, 32, 220}, fakeMetrics());
    CHECK_EQ(s.positionOf(0), 210);
    CHECK_EQ(s.positionOf(100), 10);
    CHECK_EQ(s.thumbRect().y, 200);
    mouse(s, SDL_EVENT_MOUSE_BUTTON_DOWN, 16, 60);
    CHECK_EQ(s.value(), 75.0);
    mouse(s, SDL_EVENT_MOUSE_BUTTON_UP, 16, 60);
    CHECK(keyTo(s, SDLK_UP));
    CHECK_EQ(s.value(), 76.0);
}

TEST_CASE(slider_drags_in_a_window_and_stops_when_disabled) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window width="300" height="100">
            <StackPanel padding="10"><Slider id="s" /></StackPanel>
        </Window>)");
    auto* s = window.getById<Slider>("s");
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, s->positionOf(20), s->bounds.y + s->bounds.h / 2);
    f.app.processEvents();
    CHECK(window.focusedWidget() == s);
    CHECK(s->isDragging());
    CHECK_EQ(s->value(), 20.0);
    mouseMove(window, s->positionOf(80), 5000); // Far outside the window
    f.app.processEvents();
    CHECK_EQ(s->value(), 80.0);

    s->setEnabled(false); // Lets go of the thumb
    CHECK(!s->isDragging());
    mouseMove(window, s->positionOf(10), 0);
    f.app.processEvents();
    CHECK_EQ(s->value(), 80.0);
}

TEST_CASE(sliders_render_in_every_theme) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window width="300" height="200">
            <StackPanel padding="10">
                <Slider id="s" value="40" tickfrequency="10" ticks="55" />
                <Slider value="40" enabled="false" />
                <Slider orientation="vertical" height="80" value="60" />
            </StackPanel>
        </Window>)");
    tap(window, SDLK_TAB); // Focus ring
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        f.app.setTheme(theme);
        f.app.processEvents(); // Draws without crashing
    }
    CHECK(window.focusedWidget() == window.getById<Slider>("s"));
}
