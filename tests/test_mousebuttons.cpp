// The mouse's back and forward buttons: Window::onMouseBack, onMouseForward.
// Uses real windows on SDL's offscreen video driver.
#include <velo/Application.h>
#include <velo/ComboBox.h>
#include <velo/MessageBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

using namespace sdltest;

namespace {

constexpr const char* kMarkup = R"(
    <Window title="Places" width="400" height="300">
        <Menu>
            <MenuItem header="_File"><MenuItem header="_Save" /></MenuItem>
        </Menu>
        <StackPanel padding="10" spacing="10">
            <Button id="btn" text="Button" halign="left">
                <ContextMenu><MenuItem header="_Copy" /></ContextMenu>
            </Button>
            <TextBox id="box" text="hello" width="200" halign="left" />
            <ComboBox id="combo" width="200" halign="left"><Item text="One" /><Item text="Two" /></ComboBox>
        </StackPanel>
    </Window>)";

struct Fixture {
    AppFixture f;
    velo::Window& window = f.app.createWindow(kMarkup);
    int backs = 0, forwards = 0, clicks = 0;

    Fixture() {
        window.onMouseBack    = [this] { ++backs; };
        window.onMouseForward = [this] { ++forwards; };
        window.getById<velo::Button>("btn")->onClick = [this] { ++clicks; };
    }

    SDL_Point center(const char* id) const {
        const SDL_Rect& r = window.getById<velo::Widget>(id)->bounds;
        return {r.x + r.w / 2, r.y + r.h / 2};
    }
    void press(SDL_Point at, Uint8 button) {
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, button);
        f.app.processEvents();
    }
    void release(SDL_Point at, Uint8 button) {
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, button);
        f.app.processEvents();
    }
    void click(SDL_Point at, Uint8 button) {
        press(at, button);
        release(at, button);
    }
};

} // namespace

TEST_CASE(mousebuttons_back_and_forward_on_release) {
    Fixture t;
    const SDL_Point at = t.center("btn");
    t.window.setFocus(t.window.getById<velo::Widget>("box"));
    t.press(at, SDL_BUTTON_X1);
    CHECK_EQ(t.backs, 0);
    t.release(at, SDL_BUTTON_X1);
    CHECK_EQ(t.backs, 1);
    t.click(at, SDL_BUTTON_X2);
    CHECK_EQ(t.forwards, 1);
    t.click({390, 290}, SDL_BUTTON_X1); // The bare content too
    CHECK_EQ(t.backs, 2);
    // Nothing under the pointer is clicked, and the focus stays
    CHECK_EQ(t.clicks, 0);
    CHECK(t.window.focusedWidget() == t.window.getById<velo::Widget>("box"));
    t.click(at, SDL_BUTTON_MIDDLE);
    CHECK_EQ(t.backs + t.forwards, 3);

    // A release without its press, and no callbacks
    t.release(at, SDL_BUTTON_X1);
    CHECK_EQ(t.backs, 2);
    t.window.onMouseBack = nullptr;
    t.click(at, SDL_BUTTON_X1);
    CHECK_EQ(t.backs, 2);
}

TEST_CASE(mousebuttons_not_with_another_button_held) {
    Fixture t;
    const SDL_Point at = t.center("btn");
    t.press(at, SDL_BUTTON_LEFT);
    t.click(at, SDL_BUTTON_X1);
    t.release(at, SDL_BUTTON_LEFT);
    CHECK_EQ(t.backs, 0);
    CHECK_EQ(t.clicks, 1);
    // Another pressed meanwhile calls it off
    t.press(at, SDL_BUTTON_X1);
    t.press(at, SDL_BUTTON_X2);
    t.release(at, SDL_BUTTON_X1);
    t.release(at, SDL_BUTTON_X2);
    CHECK_EQ(t.backs + t.forwards, 0);
}

TEST_CASE(mousebuttons_closing_a_menu_do_only_that) {
    Fixture t;
    const SDL_Point at = t.center("btn"), away{390, 290};
    rightClick(t.window, at.x, at.y);
    t.f.app.processEvents();
    CHECK(t.window.openContextMenu() != nullptr);
    t.click(away, SDL_BUTTON_X1);
    CHECK(t.window.openContextMenu() == nullptr);
    CHECK_EQ(t.backs, 0);

    tap(t.window, SDLK_F10);
    t.f.app.processEvents();
    CHECK(t.window.document().menu->capturesInput());
    t.click(away, SDL_BUTTON_X1);
    CHECK(!t.window.document().menu->capturesInput());
    CHECK_EQ(t.backs, 0);

    const SDL_Point combo = t.center("combo");
    t.click(combo, SDL_BUTTON_LEFT);
    CHECK(t.window.getById<velo::ComboBox>("combo")->isOpen());
    t.click(away, SDL_BUTTON_X1);
    CHECK(!t.window.getById<velo::ComboBox>("combo")->isOpen());
    CHECK_EQ(t.backs, 0);

    t.click(away, SDL_BUTTON_X1);
    CHECK_EQ(t.backs, 1);
}

TEST_CASE(mousebuttons_not_behind_a_dialog) {
    Fixture t;
    const SDL_Point at = t.center("btn");
    t.window.onMouseBack = [&t] {
        ++t.backs;
        velo::showMessageBox(t.window, "Places", "Opened by the callback");
    };
    t.click(at, SDL_BUTTON_X1);
    CHECK_EQ(t.backs, 1);
    t.click(at, SDL_BUTTON_X1);
    CHECK_EQ(t.backs, 1);
}
