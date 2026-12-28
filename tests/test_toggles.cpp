// Check boxes and radio buttons: markup, layout, mouse and Space, radio groups,
// then in windows (on SDL's offscreen video driver) the Tab order of radio
// groups, arrow keys between radio buttons, and Enter for the default button.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ToggleButton.h>

#include <check.h>
#include <sdl_events.h>

#include <string>

using velo::CheckBox;
using velo::RadioButton;
using velo::ToggleButton;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

constexpr int kCharWidth = 8; // Fake metrics: every byte is 8 px wide, 16 px tall

velo::LayoutContext fakeMetrics() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kCharWidth, 16}; };
    return ctx;
}

// Builds markup and lays it out in a 400x300 area
velo::UIDocument layOut(const char* markup) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(markup);
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeMetrics());
    return doc;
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

void clickOn(Widget& widget) {
    const int x = widget.bounds.x + 5, y = widget.bounds.y + widget.bounds.h / 2;
    mouse(widget, SDL_EVENT_MOUSE_BUTTON_DOWN, x, y);
    mouse(widget, SDL_EVENT_MOUSE_BUTTON_UP, x, y);
}

bool keyTo(Widget& widget, SDL_Keycode code, bool down = true, SDL_Keymod mod = SDL_KMOD_NONE) {
    SDL_KeyboardEvent e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key  = code;
    e.mod  = mod;
    e.down = down;
    return widget.handleKey(e);
}

constexpr const char* kOptions = R"(
    <Window title="Options">
        <StackPanel padding="0" spacing="0">
            <CheckBox id="wrap" text="Word wrap" checked="true" />
            <CheckBox id="bold" text="Bold" />
            <StackPanel padding="0" spacing="0">
                <RadioButton id="small" text="Small" />
                <RadioButton id="medium" text="Medium" checked="true" />
                <RadioButton id="large" text="Large" />
            </StackPanel>
            <StackPanel padding="0" spacing="0">
                <RadioButton id="left" text="Left" checked="true" />
                <RadioButton id="right" text="Right" />
            </StackPanel>
            <RadioButton id="red" text="Red" group="color" checked="true" />
            <StackPanel padding="0" spacing="0">
                <RadioButton id="green" text="Green" group="color" />
            </StackPanel>
        </StackPanel>
    </Window>)";

} // namespace

TEST_CASE(toggles_are_built_from_markup) {
    velo::UIDocument doc = layOut(kOptions);
    auto* wrap  = doc.getById<CheckBox>("wrap");
    auto* bold  = doc.getById<CheckBox>("bold");
    auto* green = doc.getById<RadioButton>("green");
    CHECK(wrap && bold && green);
    if (!wrap || !bold || !green) return;
    CHECK_EQ(wrap->getText(), std::string("Word wrap"));
    CHECK(wrap->isChecked());
    CHECK(!bold->isChecked());
    CHECK(doc.getById<RadioButton>("medium")->isChecked());
    CHECK_EQ(green->group, std::string("color"));
    CHECK(green->acceptsFocus());
}

TEST_CASE(toggles_size_to_mark_and_text_and_align_left) {
    velo::UIDocument doc = layOut(kOptions);
    auto* wrap = doc.getById<CheckBox>("wrap");
    // 20 px mark, 8 px gap, 9 characters; 32 px tall; not stretched across the panel
    CHECK_EQ(wrap->bounds.w, ToggleButton::kMarkSize + ToggleButton::kTextGap + 9 * kCharWidth);
    CHECK_EQ(wrap->bounds.h, ToggleButton::kMinHeight);
    CHECK_EQ(wrap->bounds.x, 0);

    CheckBox bare;
    CHECK_EQ(bare.measure(fakeMetrics()).x, ToggleButton::kMarkSize);
}

TEST_CASE(checkbox_click_toggles_and_reports) {
    velo::UIDocument doc = layOut(kOptions);
    auto* bold  = doc.getById<CheckBox>("bold");
    int changes = 0;
    bold->onChanged = [&]() { ++changes; };

    clickOn(*bold);
    CHECK(bold->isChecked());
    clickOn(*bold);
    CHECK(!bold->isChecked());
    CHECK_EQ(changes, 2);

    // Released outside: no click
    const SDL_Rect& b = bold->bounds;
    mouse(*bold, SDL_EVENT_MOUSE_BUTTON_DOWN, b.x + 5, b.y + 5);
    CHECK(bold->isPressed());
    mouse(*bold, SDL_EVENT_MOUSE_BUTTON_UP, b.x + b.w + 50, b.y + 5);
    CHECK(!bold->isChecked());
    CHECK_EQ(changes, 2);

    // From code: no callback
    bold->setChecked(true);
    CHECK(bold->isChecked());
    CHECK_EQ(changes, 2);
}

TEST_CASE(checkbox_space_toggles_on_release_and_enter_is_left_alone) {
    CheckBox box("Option");
    int changes   = 0;
    box.onChanged = [&]() { ++changes; };
    CHECK(keyTo(box, SDLK_SPACE));
    CHECK(box.isPressed());
    CHECK(!box.isChecked());
    CHECK(keyTo(box, SDLK_SPACE, false));
    CHECK(box.isChecked());
    CHECK_EQ(changes, 1);

    CHECK(!keyTo(box, SDLK_RETURN));
    CHECK(!keyTo(box, SDLK_DOWN));
    CHECK(box.isChecked());
}

TEST_CASE(radio_click_checks_it_and_unchecks_its_group) {
    velo::UIDocument doc = layOut(kOptions);
    auto* small  = doc.getById<RadioButton>("small");
    auto* medium = doc.getById<RadioButton>("medium");
    auto* large  = doc.getById<RadioButton>("large");
    auto* left   = doc.getById<RadioButton>("left");
    int checks   = 0;
    small->onChecked  = [&]() { ++checks; };
    medium->onChecked = [&]() { ++checks; };

    clickOn(*small);
    CHECK(small->isChecked());
    CHECK(!medium->isChecked());
    CHECK(!large->isChecked());
    CHECK(left->isChecked()); // Another parent, another group
    CHECK_EQ(checks, 1);

    clickOn(*small); // Already checked: nothing happens
    CHECK(small->isChecked());
    CHECK_EQ(checks, 1);

    large->setChecked(true); // From code: the group still follows, without callbacks
    CHECK(!small->isChecked());
    CHECK(large->isChecked());
    CHECK_EQ(checks, 1);
}

TEST_CASE(radio_named_group_spans_panels) {
    velo::UIDocument doc = layOut(kOptions);
    auto* red   = doc.getById<RadioButton>("red");
    auto* green = doc.getById<RadioButton>("green");
    CHECK_EQ(red->groupMembers().size(), size_t(2));
    CHECK(green->groupMembers().front() == red);

    clickOn(*green);
    CHECK(green->isChecked());
    CHECK(!red->isChecked());
    CHECK(doc.getById<RadioButton>("medium")->isChecked()); // Unnamed groups are unaffected

    CHECK_EQ(doc.getById<RadioButton>("small")->groupMembers().size(), size_t(3));
    RadioButton alone;
    CHECK_EQ(alone.groupMembers().size(), size_t(1));
}

namespace {

constexpr const char* kForm = R"(
    <Window title="Form" width="400" height="400">
        <StackPanel padding="10" spacing="0">
            <CheckBox id="agree" text="Agree" />
            <RadioButton id="a" text="A" />
            <RadioButton id="b" text="B" checked="true" />
            <RadioButton id="c" text="C" />
            <StackPanel padding="0" spacing="0">
                <RadioButton id="x" text="X" />
                <RadioButton id="y" text="Y" />
            </StackPanel>
            <Button id="ok" text="OK" default="true" />
        </StackPanel>
    </Window>)";

Widget* byId(Window& window, const char* id) { return window.getById<Widget>(id); }

void tabTo(AppFixture& f, Window& window, SDL_Keymod mod = SDL_KMOD_NONE) {
    tap(window, SDLK_TAB, mod);
    f.app.processEvents();
}

} // namespace

TEST_CASE(radio_group_is_one_tab_stop_at_its_checked_button) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    // agree, b (the checked one), x (the first, none checked), ok
    const char* expected[] = {"agree", "b", "x", "ok", "agree"};
    for (const char* id : expected) {
        tabTo(f, window);
        CHECK(window.focusedWidget() == byId(window, id));
    }
    tabTo(f, window, SDL_KMOD_LSHIFT);
    CHECK(window.focusedWidget() == byId(window, "ok"));
    tabTo(f, window, SDL_KMOD_LSHIFT);
    CHECK(window.focusedWidget() == byId(window, "x"));
}

TEST_CASE(radio_arrow_keys_move_focus_and_check_within_the_group) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    auto* a    = window.getById<RadioButton>("a");
    auto* b    = window.getById<RadioButton>("b");
    auto* c    = window.getById<RadioButton>("c");
    int checks = 0;
    for (RadioButton* r : {a, b, c}) r->onChecked = [&]() { ++checks; };

    window.setFocus(b);
    tap(window, SDLK_DOWN);
    f.app.processEvents();
    CHECK(window.focusedWidget() == c);
    CHECK(c->isChecked());
    CHECK(!b->isChecked());
    CHECK(window.focusVisible());

    tap(window, SDLK_RIGHT); // Wraps around to the first
    f.app.processEvents();
    CHECK(window.focusedWidget() == a);
    CHECK(a->isChecked());

    tap(window, SDLK_UP); // And back
    tap(window, SDLK_LEFT);
    f.app.processEvents();
    CHECK(window.focusedWidget() == b);
    CHECK(b->isChecked());
    CHECK(!c->isChecked());
    CHECK_EQ(checks, 4);

    // Tab now leaves the group from b, the checked button
    tabTo(f, window);
    CHECK(window.focusedWidget() == byId(window, "x"));
}

TEST_CASE(checkbox_in_window_toggles_with_click_and_space_while_enter_clicks_default) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    auto* agree = window.getById<CheckBox>("agree");
    int oks     = 0;
    window.getById<velo::Button>("ok")->onClick = [&]() { ++oks; };

    clickCenter(window, "agree");
    f.app.processEvents();
    CHECK(window.focusedWidget() == agree);
    CHECK(agree->isChecked());

    tap(window, SDLK_SPACE);
    f.app.processEvents();
    CHECK(!agree->isChecked());

    tap(window, SDLK_RETURN);
    f.app.processEvents();
    CHECK(!agree->isChecked());
    CHECK_EQ(oks, 1);
}

TEST_CASE(toggles_render_in_every_theme) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    window.getById<CheckBox>("agree")->setChecked(true);
    tabTo(f, window); // Focus ring on the check box
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        f.app.setTheme(theme);
        f.app.processEvents(); // Draws without crashing
    }
    CHECK(window.isOpen());
}

TEST_CASE(checkbox_as_a_switch_measures_and_toggles) {
    velo::UIDocument doc = layOut(R"(
        <Window><StackPanel padding="0" spacing="0">
            <CheckBox id="bare" switch="true" />
            <CheckBox id="text" switch="true" text="Wrap" checked="true" />
        </StackPanel></Window>)");
    auto* bare = doc.getById<CheckBox>("bare");
    auto* text = doc.getById<CheckBox>("text");
    CHECK(bare->isSwitch() && !bare->isChecked() && text->isChecked() && !CheckBox().isSwitch());
    CHECK_EQ(bare->bounds.w, CheckBox::kSwitchWidth);
    CHECK_EQ(bare->bounds.h, ToggleButton::kMinHeight);
    CHECK_EQ(text->bounds.w, CheckBox::kSwitchWidth + ToggleButton::kTextGap + 4 * kCharWidth);

    int changes     = 0;
    bare->onChanged = [&] { ++changes; };
    clickOn(*bare);
    CHECK(bare->isChecked());
    keyTo(*bare, SDLK_SPACE);
    keyTo(*bare, SDLK_SPACE, false);
    CHECK(!bare->isChecked());
    CHECK_EQ(changes, 2);
}

TEST_CASE(checkbox_as_a_switch_draws_its_knob_at_its_side) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Switch" width="200" height="120">
            <StackPanel padding="20"><CheckBox id="s" switch="true" /></StackPanel>
        </Window>)");
    auto* s       = window.getById<CheckBox>("s");
    const auto at = [&](int x) { // Along the middle of the track
        SDL_Color c{};
        if (SDL_Surface* frame = SDL_RenderReadPixels(SDL_GetRenderer(window.sdlWindow()), nullptr)) {
            SDL_ReadSurfacePixel(frame, s->bounds.x + x, s->bounds.y + s->bounds.h / 2, &c.r, &c.g, &c.b, &c.a);
            SDL_DestroySurface(frame);
        }
        return c;
    };
    const auto is = [](SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; };
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(), velo::Theme::nord()}) {
        f.app.setTheme(theme);
        s->setChecked(false);
        f.app.processEvents();
        CHECK(is(at(10), theme.textSecondary) && is(at(30), theme.toggleBg));
        s->setChecked(true);
        f.app.processEvents();
        CHECK(is(at(30), theme.accentText) && is(at(10), theme.accentNormal));
        s->setEnabled(false);
        f.app.processEvents();
        CHECK(is(at(30), theme.accentTextDisabled) && is(at(10), theme.accentDisabled));
        s->setEnabled(true);
    }

    // Toggled by the user with animations on, the knob slides there, then all is still
    f.app.setAnimations(true);
    s->setChecked(false);
    f.app.processEvents();
    clickCenter(window, "s");
    f.app.processEvents();
    CHECK(s->isChecked() && s->nextTick() != 0);
    for (int i = 0; i < 200 && s->nextTick(); ++i) {
        f.app.processEvents();
        SDL_Delay(5);
    }
    CHECK_EQ(s->nextTick(), Uint64{0});
    mouseMove(window, 1, 100); // Off it: it is drawn as it was
    f.app.processEvents();
    CHECK(is(at(30), f.app.theme().accentText));
    // From code it is there at once
    s->setChecked(false);
    CHECK_EQ(s->nextTick(), Uint64{0});
}
