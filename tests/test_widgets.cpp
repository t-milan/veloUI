#include <velo/Document.h>
#include <velo/Widgets.h>

#include <check.h>

using velo::Button;

namespace {

SDL_Event motion(int x, int y) {
    SDL_Event e{};
    e.type     = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = static_cast<float>(x);
    e.motion.y = static_cast<float>(y);
    return e;
}

SDL_Event mouseButton(Uint32 type, int x, int y, Uint8 button = SDL_BUTTON_LEFT) {
    SDL_Event e{};
    e.type          = type;
    e.button.button = button;
    e.button.x      = static_cast<float>(x);
    e.button.y      = static_cast<float>(y);
    return e;
}

// 100x40 button at (10, 10) that counts its clicks
struct ButtonFixture {
    Button b{"OK", 100, 40};
    int clicks = 0;

    ButtonFixture() {
        b.layout({10, 10, 100, 40});
        b.onClick = [this]() { ++clicks; };
    }
};

} // namespace

TEST_CASE(hover_only_reports_dirty_on_transition) {
    ButtonFixture f;
    Button& b = f.b;

    CHECK(b.handleEvent(motion(50, 30)));   // enter -> redraw
    CHECK(b.isHovered());
    CHECK(!b.handleEvent(motion(51, 31)));  // still inside -> no redraw
    CHECK(b.handleEvent(motion(200, 200))); // leave -> redraw
    CHECK(!b.isHovered());
    CHECK(!b.handleEvent(motion(201, 201)));
}

TEST_CASE(press_and_release_inside_clicks_once) {
    ButtonFixture f;
    Button& b = f.b;

    CHECK(b.handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 30)));
    CHECK(b.isPressed());
    CHECK(b.handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, 50, 30)));
    CHECK(!b.isPressed());
    CHECK_EQ(f.clicks, 1);
}

TEST_CASE(dragging_off_cancels_click) {
    ButtonFixture f;
    Button& b = f.b;

    b.handleEvent(motion(50, 30));
    b.handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 30));
    b.handleEvent(motion(300, 300));
    CHECK(!b.isPressed());
    CHECK(!b.handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, 300, 300)));
    CHECK_EQ(f.clicks, 0);
}

TEST_CASE(press_outside_or_with_other_button_is_ignored) {
    ButtonFixture f;
    Button& b = f.b;

    CHECK(!b.handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, 500, 500)));
    CHECK(!b.handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 30, SDL_BUTTON_RIGHT)));
    CHECK(!b.isPressed());
    CHECK(!b.handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, 50, 30)));
    CHECK_EQ(f.clicks, 0);
}

TEST_CASE(events_route_through_container_to_button) {
    auto doc = velo::UIFactory::loadFromMarkup(R"xaml(
        <Window width="300" height="200">
            <StackPanel padding="10" spacing="5">
                <Label text="title" />
                <Button id="b" width="100" height="40" />
            </StackPanel>
        </Window>
    )xaml", velo::Theme{});
    velo::layoutTree(*doc.root, {0, 0, 300, 200}, velo::LayoutContext{});

    int clicks = 0;
    auto* b    = doc.getById<Button>("b");
    b->onClick = [&clicks]() { ++clicks; };

    // Button sits at y = 10 + 26 + 5 = 41
    CHECK(doc.root->handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 50)));
    CHECK(doc.root->handleEvent(mouseButton(SDL_EVENT_MOUSE_BUTTON_UP, 20, 50)));
    CHECK_EQ(clicks, 1);
}
