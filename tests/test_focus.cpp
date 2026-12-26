// Keyboard focus: Tab order, click to focus, focus rings, keyboard activation
// of buttons, default and cancel buttons, and how keys are routed between the
// focused widget, the menu bar and Window::onKeyDown. Uses real windows on
// SDL's offscreen video driver.
#include <velo/Application.h>
#include <velo/ListView.h>
#include <velo/MessageBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>

using velo::Button;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

// Tab order is markup order: a, b, c. Grid column 1 holds b, column 0 skip,
// which is no tab stop. The label doesn't take focus.
constexpr const char* kForm = R"(
    <Window title="Form" width="400" height="300">
        <StackPanel padding="0" spacing="0">
            <Label id="label" text="Name" />
            <Button id="a" text="A" />
            <Grid columns="*,*">
                <Button id="b" text="B" column="1" />
                <Button id="skip" text="Skip" tabstop="false" />
            </Grid>
            <StackPanel orientation="horizontal" padding="0">
                <Button id="c" text="C" />
            </StackPanel>
        </StackPanel>
    </Window>)";

constexpr const char* kWithMenu = R"(
    <Window title="Menu" width="400" height="300">
        <Menu>
            <MenuItem header="_File">
                <MenuItem id="save" header="_Save" shortcut="Ctrl+S" />
                <MenuItem id="space" header="S_pace" shortcut="Space" />
            </MenuItem>
        </Menu>
        <StackPanel padding="0"><Button id="a" text="A" /></StackPanel>
    </Window>)";

Widget* byId(Window& window, const char* id) { return window.getById<Widget>(id); }

void countClicks(Window& window, const char* id, int& counter) {
    window.getById<Button>(id)->onClick = [&counter]() { ++counter; };
}

void countKeys(Window& window, int& counter) {
    window.onKeyDown = [&counter](const SDL_KeyboardEvent&) {
        ++counter;
        return true;
    };
}

bool menuCaptures(Window& window) { return window.document().menu->capturesInput(); }

} // namespace

TEST_CASE(focus_top_level_window_starts_unfocused) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    CHECK(window.focusedWidget() == nullptr);
    CHECK(!window.focusVisible());
}

TEST_CASE(focus_tab_follows_markup_order_and_wraps) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    const char* expected[] = {"a", "b", "c", "a"};
    for (const char* id : expected) {
        tap(window, SDLK_TAB);
        f.app.processEvents();
        CHECK(window.focusedWidget() == byId(window, id));
    }
    CHECK(window.focusVisible());
    CHECK(byId(window, "a")->isFocused());
    CHECK(!byId(window, "c")->isFocused());

    tap(window, SDLK_TAB, SDL_KMOD_LSHIFT);
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "c"));
    tap(window, SDLK_TAB, SDL_KMOD_LSHIFT);
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "b"));
}

TEST_CASE(focus_shift_tab_from_nothing_starts_at_the_end) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    tap(window, SDLK_TAB, SDL_KMOD_LSHIFT);
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "c"));
}

TEST_CASE(focus_ctrl_tab_is_not_navigation) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int keys       = 0;
    countKeys(window, keys);
    tap(window, SDLK_TAB, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK(window.focusedWidget() == nullptr);
    CHECK_EQ(keys, 1);
}

TEST_CASE(focus_preview_key_comes_before_the_focused_widget) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(<Window title="T"><ListView id="list"><ListViewColumn header="A" /></ListView></Window>)");
    auto* list     = window.getById<velo::ListView>("list");
    list->setItemCount(100);
    list->selectRow(0);
    window.setFocus(list);
    int previewed           = 0;
    window.onPreviewKeyDown = [&](const SDL_KeyboardEvent& key) {
        ++previewed;
        return key.key == SDLK_PAGEDOWN && (key.mod & SDL_KMOD_CTRL);
    };
    int keys = 0;
    countKeys(window, keys);

    tap(window, SDLK_PAGEDOWN, SDL_KMOD_LCTRL); // Taken: neither the list nor onKeyDown gets it
    f.app.processEvents();
    CHECK_EQ(previewed, 1); // The press alone
    CHECK_EQ(keys, 0);
    CHECK(list->focusedRow() == size_t(0));

    tap(window, SDLK_PAGEDOWN); // Not taken: the list's, as ever
    f.app.processEvents();
    CHECK_EQ(previewed, 2);
    CHECK(list->focusedRow() > size_t(0));
}

TEST_CASE(focus_tab_without_tab_stops_reaches_on_key_down) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(<Window title="T"><StackPanel><Label text="Hi" /></StackPanel></Window>)");
    int keys       = 0;
    countKeys(window, keys);
    tap(window, SDLK_TAB);
    f.app.processEvents();
    CHECK(window.focusedWidget() == nullptr);
    CHECK_EQ(keys, 1);
}

TEST_CASE(focus_click_focuses_and_hides_focus_rings) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    tap(window, SDLK_TAB);
    f.app.processEvents();
    CHECK(window.focusVisible());

    clickCenter(window, "b");
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "b"));
    CHECK(!window.focusVisible());

    // Clicking something that doesn't take focus keeps it where it is
    clickCenter(window, "label");
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "b"));
}

TEST_CASE(focus_click_focuses_a_non_tab_stop_and_tab_moves_on_from_it) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    clickCenter(window, "skip");
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "skip"));
    tap(window, SDLK_TAB);
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "c")); // skip comes after b in markup order
}

TEST_CASE(focus_set_focus_rejects_widgets_that_dont_accept_it) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    CHECK(window.setFocus(byId(window, "a")));
    CHECK(!window.setFocus(byId(window, "label")));
    CHECK(window.focusedWidget() == byId(window, "a"));
    CHECK(window.setFocus(nullptr));
    CHECK(window.focusedWidget() == nullptr);
    CHECK(!byId(window, "a")->isFocused());
}

TEST_CASE(focus_space_clicks_on_release_and_enter_at_once) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int clicks     = 0;
    countClicks(window, "a", clicks);
    window.setFocus(byId(window, "a"));
    auto* a = window.getById<Button>("a");

    press(window, SDLK_SPACE);
    f.app.processEvents();
    CHECK(a->isPressed());
    CHECK_EQ(clicks, 0);
    key(window, SDLK_SPACE, false);
    f.app.processEvents();
    CHECK(!a->isPressed());
    CHECK_EQ(clicks, 1);

    press(window, SDLK_RETURN);
    f.app.processEvents();
    CHECK_EQ(clicks, 2);
    press(window, SDLK_KP_ENTER);
    f.app.processEvents();
    CHECK_EQ(clicks, 3);
}

TEST_CASE(focus_modified_enter_and_space_are_not_button_presses) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int clicks = 0, keys = 0;
    countClicks(window, "a", clicks);
    countKeys(window, keys);
    window.setFocus(byId(window, "a"));
    tap(window, SDLK_RETURN, SDL_KMOD_LCTRL);
    tap(window, SDLK_SPACE, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(clicks, 0);
    CHECK_EQ(keys, 2);
}

TEST_CASE(focus_used_keys_skip_on_key_down) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int keys       = 0;
    countKeys(window, keys);
    window.setFocus(byId(window, "a"));
    tap(window, SDLK_SPACE);
    tap(window, SDLK_TAB);
    f.app.processEvents();
    CHECK_EQ(keys, 0);
    tap(window, SDLK_X);
    f.app.processEvents();
    CHECK_EQ(keys, 1);
}

TEST_CASE(focus_moving_away_cancels_a_space_press) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int clicksA = 0, clicksB = 0;
    countClicks(window, "a", clicksA);
    countClicks(window, "b", clicksB);
    window.setFocus(byId(window, "a"));
    press(window, SDLK_SPACE);
    tap(window, SDLK_TAB);
    key(window, SDLK_SPACE, false);
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "b"));
    CHECK(!window.getById<Button>("a")->isPressed());
    CHECK_EQ(clicksA, 0);
    CHECK_EQ(clicksB, 0);
}

TEST_CASE(focus_is_suspended_while_the_window_is_inactive) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int clicks     = 0;
    countClicks(window, "a", clicks);
    window.setFocus(byId(window, "a"));
    press(window, SDLK_SPACE);
    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_LOST);
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "a")); // Remembered
    CHECK(!byId(window, "a")->isFocused());
    CHECK(!window.getById<Button>("a")->isPressed());

    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    key(window, SDLK_SPACE, false); // Released after switching back: no click
    f.app.processEvents();
    CHECK(byId(window, "a")->isFocused());
    CHECK_EQ(clicks, 0);
}

TEST_CASE(focus_dialog_starts_on_its_first_tab_stop) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    Window& dialog = window.openDialog(R"(
        <Window title="Dialog" width="auto" height="auto">
            <StackPanel>
                <Label text="Sure?" />
                <Button id="yes" text="Yes" />
                <Button id="no" text="No" />
            </StackPanel>
        </Window>)");
    CHECK(dialog.focusedWidget() == byId(dialog, "yes"));
    CHECK(!dialog.focusVisible());
    tap(dialog, SDLK_TAB);
    f.app.processEvents();
    CHECK(dialog.focusedWidget() == byId(dialog, "no"));
}

TEST_CASE(focus_menu_shortcuts_still_work_with_a_focused_button) {
    AppFixture f;
    Window& window = f.app.createWindow(kWithMenu);
    int saves      = 0;
    window.getById<velo::MenuItem>("save")->onClick = [&saves]() { ++saves; };
    window.setFocus(byId(window, "a"));
    tap(window, SDLK_S, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(saves, 1);
}

TEST_CASE(focus_focused_widget_takes_keys_before_menu_shortcuts) {
    AppFixture f;
    Window& window = f.app.createWindow(kWithMenu);
    int shortcut = 0, clicks = 0;
    window.getById<velo::MenuItem>("space")->onClick = [&shortcut]() { ++shortcut; };
    countClicks(window, "a", clicks);

    tap(window, SDLK_SPACE); // Nothing focused: the menu's shortcut
    f.app.processEvents();
    CHECK_EQ(shortcut, 1);

    window.setFocus(byId(window, "a"));
    tap(window, SDLK_SPACE); // The focused button uses Space itself
    f.app.processEvents();
    CHECK_EQ(shortcut, 1);
    CHECK_EQ(clicks, 1);
}

TEST_CASE(focus_alt_tap_focuses_the_menu_bar_with_a_focused_button) {
    AppFixture f;
    Window& window = f.app.createWindow(kWithMenu);
    window.setFocus(byId(window, "a"));
    press(window, SDLK_LALT, SDL_KMOD_LALT);
    key(window, SDLK_LALT, false);
    f.app.processEvents();
    CHECK(menuCaptures(window));

    // While the menu has the keyboard, the button gets nothing
    int clicks = 0;
    countClicks(window, "a", clicks);
    tap(window, SDLK_SPACE);
    f.app.processEvents();
    CHECK_EQ(clicks, 0);
}

TEST_CASE(focus_key_used_by_the_button_while_alt_is_held_is_no_alt_tap) {
    AppFixture f;
    Window& window = f.app.createWindow(kWithMenu);
    int clicks     = 0;
    countClicks(window, "a", clicks);
    window.setFocus(byId(window, "a"));
    press(window, SDLK_SPACE);
    press(window, SDLK_LALT, SDL_KMOD_LALT);
    key(window, SDLK_SPACE, false, SDL_KMOD_LALT); // The button clicks
    key(window, SDLK_LALT, false);
    f.app.processEvents();
    CHECK_EQ(clicks, 1);
    CHECK(!menuCaptures(window));
}

TEST_CASE(focus_alt_space_is_left_to_the_menu_bar) {
    AppFixture f;
    Window& window = f.app.createWindow(kWithMenu);
    int clicks     = 0;
    countClicks(window, "a", clicks);
    window.setFocus(byId(window, "a"));
    press(window, SDLK_LALT, SDL_KMOD_LALT);
    tap(window, SDLK_SPACE, SDL_KMOD_LALT);
    key(window, SDLK_LALT, false);
    f.app.processEvents();
    CHECK_EQ(clicks, 0);
    CHECK(!menuCaptures(window)); // Alt with another key isn't a tap
}

TEST_CASE(focus_enter_and_esc_click_the_default_and_cancel_buttons) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Dialog-like" width="400" height="300">
            <StackPanel>
                <Button id="other" text="Other" />
                <Button id="ok" text="OK" default="true" />
                <Button id="cancel" text="Cancel" cancel="true" />
            </StackPanel>
        </Window>)");
    int other = 0, ok = 0, cancel = 0, keys = 0;
    countClicks(window, "other", other);
    countClicks(window, "ok", ok);
    countClicks(window, "cancel", cancel);
    countKeys(window, keys);
    CHECK(window.getById<Button>("ok")->isDefault());
    CHECK(window.getById<Button>("cancel")->isCancel());

    tap(window, SDLK_RETURN); // Nothing focused
    tap(window, SDLK_ESCAPE);
    f.app.processEvents();
    CHECK_EQ(ok, 1);
    CHECK_EQ(cancel, 1);

    // A focused button takes Enter itself; Esc still cancels
    window.setFocus(byId(window, "other"));
    tap(window, SDLK_RETURN);
    tap(window, SDLK_ESCAPE);
    f.app.processEvents();
    CHECK_EQ(other, 1);
    CHECK_EQ(ok, 1);
    CHECK_EQ(cancel, 2);

    // With modifiers, Enter is someone else's
    window.setFocus(nullptr);
    tap(window, SDLK_RETURN, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(ok, 1);
    CHECK_EQ(keys, 1);
}

TEST_CASE(focus_enter_and_esc_reach_on_key_down_without_such_buttons) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int keys       = 0;
    countKeys(window, keys);
    tap(window, SDLK_RETURN);
    tap(window, SDLK_ESCAPE);
    f.app.processEvents();
    CHECK_EQ(keys, 2);
}

TEST_CASE(focus_message_box_tab_then_enter_picks_the_focused_button) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int result     = -2;
    Window& box    = velo::showMessageBox(window, "Question", "Save?", {"Save", "Discard", "Cancel"},
                                          [&result](int button) { result = button; });
    CHECK(box.focusedWidget() == byId(box, "button0"));
    CHECK(box.getById<Button>("button0")->isDefault());
    tap(box, SDLK_TAB);
    tap(box, SDLK_RETURN);
    f.app.processEvents();
    CHECK_EQ(result, 1);
    CHECK(!window.hasDialog());
}
