// Disabled widgets: the enabled attribute and its inheritance, then in windows
// (on SDL's offscreen video driver) that disabled widgets take no clicks, focus
// or Tab, that the focus leaves a widget when it is disabled, that disabling
// lets go of a press, and how radio groups, scroll viewers, combo boxes, tab
// controls and menus skip what is disabled; an open menu closes when disabled.
#include <velo/Application.h>
#include <velo/ComboBox.h>
#include <velo/Document.h>
#include <velo/Menu.h>
#include <velo/ScrollViewer.h>
#include <velo/TabControl.h>
#include <velo/TextBox.h>
#include <velo/ToggleButton.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>

using velo::Button;
using velo::RadioButton;
using velo::TabControl;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

// a, then b and c in a panel, then d
constexpr const char* kForm = R"(
    <Window title="Form" width="400" height="300" chrome="system">
        <StackPanel padding="0" spacing="0">
            <Button id="a" text="A" />
            <StackPanel id="panel" orientation="horizontal" padding="0">
                <Button id="b" text="B" />
                <Button id="c" text="C" />
            </StackPanel>
            <Button id="d" text="D" />
        </StackPanel>
    </Window>)";

Widget* byId(Window& window, const char* id) { return window.getById<Widget>(id); }

void tapKey(AppFixture& f, Window& window, SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
    tap(window, code, mod);
    f.app.processEvents();
}

void mouseAt(Window& window, Uint32 type, int x, int y) {
    SDL_Event e{};
    e.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION) {
        e.motion.windowID = idOf(window);
        e.motion.x        = static_cast<float>(x);
        e.motion.y        = static_cast<float>(y);
    } else {
        e.button.windowID = idOf(window);
        e.button.button   = SDL_BUTTON_LEFT;
        e.button.down     = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks   = 1;
        e.button.x        = static_cast<float>(x);
        e.button.y        = static_cast<float>(y);
    }
    push(e);
}

SDL_Point centerOf(const SDL_Rect& r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

void wheel(Window& window, int x, int y, float notchesUp) {
    SDL_Event e{};
    e.type            = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.windowID  = idOf(window);
    e.wheel.y         = notchesUp;
    e.wheel.integer_y = static_cast<Sint32>(notchesUp);
    e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    e.wheel.mouse_x   = static_cast<float>(x);
    e.wheel.mouse_y   = static_cast<float>(y);
    push(e);
}

} // namespace

// --- Markup and inheritance ---

TEST_CASE(enabled_is_parsed_and_inherited) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <StackPanel id="root">
                <StackPanel id="panel" enabled="false"><Button id="inner" text="In" /></StackPanel>
                <Button id="off" text="Off" enabled="FALSE" />
                <Button id="on" text="On" enabled="true" />
                <Button id="odd" text="Odd" enabled="maybe" />
            </StackPanel>
        </Window>)");
    auto* panel = doc.getById<Widget>("panel");
    auto* inner = doc.getById<Widget>("inner");
    CHECK(doc.getById<Widget>("root")->isEnabled());
    CHECK(!panel->isEnabled());
    CHECK(!inner->isEnabled()); // Disabled through its panel
    CHECK(!doc.getById<Widget>("off")->isEnabled());
    CHECK(doc.getById<Widget>("on")->isEnabled());
    CHECK(doc.getById<Widget>("odd")->isEnabled()); // Unparseable: the default

    panel->setEnabled(true);
    CHECK(inner->isEnabled());
    doc.getById<Widget>("root")->setEnabled(false);
    CHECK(!panel->isEnabled() && !inner->isEnabled());
}

TEST_CASE(menu_items_take_enabled_from_their_menu) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <Menu>
                <MenuItem id="file" header="_File"><MenuItem id="open" header="_Open" /></MenuItem>
            </Menu>
            <StackPanel />
        </Window>)");
    auto* file = doc.getById<velo::MenuItem>("file");
    auto* open = doc.getById<velo::MenuItem>("open");
    CHECK(open->isEnabled());
    file->setEnabled(false);
    CHECK(!open->isEnabled());
    file->setEnabled(true);
    open->setEnabled(false);
    CHECK(file->isEnabled() && !open->isEnabled());
}

// --- Focus and clicks ---

TEST_CASE(disabled_widgets_take_no_clicks_or_focus) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int clicks     = 0;
    window.getById<Button>("a")->onClick = [&] { ++clicks; };
    byId(window, "a")->setEnabled(false);
    f.app.processEvents();

    clickCenter(window, "a");
    f.app.processEvents();
    CHECK_EQ(clicks, 0);
    CHECK(window.focusedWidget() == nullptr);
    CHECK(!window.setFocus(byId(window, "a")));
    CHECK(window.focusedWidget() == nullptr);

    byId(window, "a")->setEnabled(true);
    f.app.processEvents();
    clickCenter(window, "a");
    f.app.processEvents();
    CHECK_EQ(clicks, 1);
    CHECK(window.focusedWidget() == byId(window, "a"));
}

TEST_CASE(tab_skips_disabled_widgets_and_panels) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    byId(window, "panel")->setEnabled(false);
    f.app.processEvents();
    const char* expected[] = {"a", "d", "a"};
    for (const char* id : expected) {
        tapKey(f, window, SDLK_TAB);
        CHECK(window.focusedWidget() == byId(window, id));
    }

    byId(window, "panel")->setEnabled(true);
    byId(window, "c")->setEnabled(false);
    f.app.processEvents();
    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == byId(window, "b"));
    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == byId(window, "d"));
}

TEST_CASE(disabling_the_focused_widget_moves_the_focus_on) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    CHECK(window.setFocus(byId(window, "b")));
    byId(window, "b")->setEnabled(false);
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "c"));
    CHECK(!byId(window, "b")->isFocused());

    // From inside a panel that is disabled: past the panel
    byId(window, "panel")->setEnabled(false);
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "d"));

    // With nothing else to go to, the focus goes
    byId(window, "a")->setEnabled(false);
    byId(window, "d")->setEnabled(false);
    f.app.processEvents();
    CHECK(window.focusedWidget() == nullptr);
}

TEST_CASE(a_button_that_disables_itself_lets_go_and_passes_the_focus_on) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    auto* a        = window.getById<Button>("a");
    int clicks     = 0;
    a->onClick     = [&] {
        ++clicks;
        a->setEnabled(false);
    };
    clickCenter(window, "a");
    f.app.processEvents();
    CHECK_EQ(clicks, 1);
    CHECK(!a->isPressed());
    CHECK(!a->isHovered());
    CHECK(window.focusedWidget() == byId(window, "b"));

    // Space and Enter on the newly focused button are its own
    int bClicks = 0;
    window.getById<Button>("b")->onClick = [&] { ++bClicks; };
    tapKey(f, window, SDLK_RETURN);
    CHECK_EQ(clicks, 1);
    CHECK_EQ(bClicks, 1);
}

TEST_CASE(disabling_lets_go_of_a_press) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    auto* a        = window.getById<Button>("a");
    int clicks     = 0;
    a->onClick     = [&] { ++clicks; };
    const SDL_Point at = centerOf(a->bounds);
    mouseAt(window, SDL_EVENT_MOUSE_MOTION, at.x, at.y);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
    f.app.processEvents();
    CHECK(a->isPressed());

    a->setEnabled(false);
    CHECK(!a->isPressed());
    CHECK(!a->isHovered());
    a->setEnabled(true);
    mouseAt(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y); // The press was let go: no click
    f.app.processEvents();
    CHECK_EQ(clicks, 0);
}

TEST_CASE(disabling_the_focused_widget_between_events_stops_its_keys) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    auto* a        = window.getById<Button>("a");
    int clicks     = 0;
    a->onClick     = [&] { ++clicks; };
    window.setFocus(a);
    f.app.processEvents();

    // Disabled while the key is already queued, before any repaint
    tap(window, SDLK_RETURN);
    a->setEnabled(false);
    f.app.processEvents();
    CHECK_EQ(clicks, 0);
    CHECK(window.focusedWidget() == byId(window, "b"));
}

TEST_CASE(enter_and_esc_skip_disabled_default_and_cancel_buttons) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Dialog" width="300" height="200" chrome="system">
            <StackPanel>
                <TextBox id="text" />
                <Button id="ok" text="OK" default="true" />
                <Button id="cancel" text="Cancel" cancel="true" />
            </StackPanel>
        </Window>)");
    int ok = 0, cancel = 0, keys = 0;
    window.getById<Button>("ok")->onClick     = [&] { ++ok; };
    window.getById<Button>("cancel")->onClick = [&] { ++cancel; };
    window.onKeyDown = [&](const SDL_KeyboardEvent&) {
        ++keys;
        return true;
    };
    window.setFocus(byId(window, "text"));
    byId(window, "ok")->setEnabled(false);
    byId(window, "cancel")->setEnabled(false);
    f.app.processEvents();
    tapKey(f, window, SDLK_RETURN);
    tapKey(f, window, SDLK_ESCAPE);
    CHECK_EQ(ok, 0);
    CHECK_EQ(cancel, 0);
    CHECK_EQ(keys, 2); // Left to the window

    byId(window, "ok")->setEnabled(true);
    byId(window, "cancel")->setEnabled(true);
    f.app.processEvents();
    tapKey(f, window, SDLK_RETURN);
    tapKey(f, window, SDLK_ESCAPE);
    CHECK_EQ(ok, 1);
    CHECK_EQ(cancel, 1);
}

TEST_CASE(a_dialog_starts_on_its_first_enabled_tab_stop) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    Window& dialog = window.openDialog(R"(
        <Window title="Dialog" width="300" height="200">
            <StackPanel>
                <Button id="first" text="First" enabled="false" />
                <Button id="second" text="Second" />
            </StackPanel>
        </Window>)");
    f.app.processEvents();
    CHECK(dialog.focusedWidget() == byId(dialog, "second"));
}

TEST_CASE(a_disabled_text_box_takes_no_typing) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Text" width="300" height="200" chrome="system">
            <StackPanel><TextBox id="text" text="Hi" /><Button id="b" text="B" /></StackPanel>
        </Window>)");
    auto* text = window.getById<velo::TextBox>("text");
    window.setFocus(text);
    f.app.processEvents();
    text->setEnabled(false);
    typeText(window, "x");
    f.app.processEvents();
    CHECK_EQ(text->getText(), std::string("Hi"));
    clickCenter(window, "text");
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "b"));
}

// --- Widgets that skip disabled parts ---

TEST_CASE(radio_groups_skip_disabled_buttons) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Radios" width="300" height="200" chrome="system">
            <StackPanel>
                <Button id="before" text="Before" />
                <RadioButton id="r1" text="One" checked="true" enabled="false" />
                <RadioButton id="r2" text="Two" />
                <RadioButton id="r3" text="Three" enabled="false" />
                <RadioButton id="r4" text="Four" />
            </StackPanel>
        </Window>)");
    auto* r2 = window.getById<RadioButton>("r2");
    auto* r4 = window.getById<RadioButton>("r4");
    window.setFocus(byId(window, "before"));
    f.app.processEvents();

    // The checked button is disabled: Tab reaches the group at its first enabled one
    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == r2);
    tapKey(f, window, SDLK_DOWN); // Past r3
    CHECK(window.focusedWidget() == r4);
    CHECK(r4->isChecked());
    CHECK(!window.getById<RadioButton>("r3")->isChecked());
    tapKey(f, window, SDLK_DOWN); // Wraps past r1
    CHECK(window.focusedWidget() == r2);
    CHECK(r2->isChecked());
    CHECK(!window.getById<RadioButton>("r1")->isChecked());
}

TEST_CASE(a_disabled_scroll_viewer_leaves_the_wheel_to_the_one_around_it) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Scroll" width="300" height="200" chrome="system">
            <ScrollViewer id="outer">
                <StackPanel padding="0">
                    <ScrollViewer id="inner" height="100">
                        <StackPanel padding="0"><Label text="1" height="400" /></StackPanel>
                    </ScrollViewer>
                    <Label text="2" height="400" />
                </StackPanel>
            </ScrollViewer>
        </Window>)");
    auto* outer = window.getById<velo::ScrollViewer>("outer");
    auto* inner = window.getById<velo::ScrollViewer>("inner");
    f.app.processEvents();
    SDL_Point at = centerOf(inner->bounds);
    wheel(window, at.x, at.y, -1);
    f.app.processEvents();
    CHECK(inner->offset().y > 0);
    CHECK_EQ(outer->offset().y, 0);

    inner->setEnabled(false);
    at = centerOf(inner->bounds);
    wheel(window, at.x, at.y, -1);
    f.app.processEvents();
    const int innerOffset = inner->offset().y;
    CHECK(outer->offset().y > 0);
    CHECK_EQ(inner->offset().y, innerOffset);

    // Disabled itself, it doesn't scroll either
    outer->setEnabled(false);
    const int outerOffset = outer->offset().y;
    wheel(window, 150, 100, -1);
    f.app.processEvents();
    CHECK_EQ(outer->offset().y, outerOffset);
}

TEST_CASE(disabling_a_focused_combo_box_closes_its_list) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Combo" width="300" height="200" chrome="system">
            <StackPanel>
                <ComboBox id="combo"><Item text="One" /><Item text="Two" /></ComboBox>
                <Button id="b" text="B" />
            </StackPanel>
        </Window>)");
    auto* combo = window.getById<velo::ComboBox>("combo");
    window.setFocus(combo);
    combo->open();
    f.app.processEvents();
    CHECK(combo->isOpen());
    combo->setEnabled(false);
    f.app.processEvents();
    CHECK(!combo->isOpen());
    CHECK(window.focusedWidget() == byId(window, "b"));

    clickCenter(window, "combo"); // Doesn't open it
    f.app.processEvents();
    CHECK(!combo->isOpen());
}

TEST_CASE(disabled_tabs_cant_be_picked_but_code_can_select_them) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Tabs" chrome="system" width="400" height="240">
            <TabControl id="tabs" allowrename="true">
                <TabItem header="One"><StackPanel><Button id="b0" text="Zero" /></StackPanel></TabItem>
                <TabItem id="t1" header="Two" enabled="false">
                    <StackPanel><Button id="b1" text="One" /></StackPanel>
                </TabItem>
                <TabItem header="Three"><StackPanel><Button id="b2" text="Two" /></StackPanel></TabItem>
                <TabItem header="Four" enabled="false" />
            </TabControl>
        </Window>)");
    TabControl& tabs = *window.getById<TabControl>("tabs");
    f.app.processEvents();

    // A click on a disabled tab doesn't select it or focus the tab control
    const SDL_Point at = centerOf(tabs.tabRect(1));
    click(window, at.x, at.y);
    f.app.processEvents();
    CHECK_EQ(tabs.selectedIndex(), 0);
    CHECK(window.focusedWidget() == nullptr);

    // The keys skip it; End goes to the last enabled tab
    window.setFocus(&tabs);
    tapKey(f, window, SDLK_RIGHT);
    CHECK_EQ(tabs.selectedIndex(), 2);
    tapKey(f, window, SDLK_RIGHT); // Nothing enabled further on
    CHECK_EQ(tabs.selectedIndex(), 2);
    tapKey(f, window, SDLK_LEFT);
    CHECK_EQ(tabs.selectedIndex(), 0);
    tapKey(f, window, SDLK_END);
    CHECK_EQ(tabs.selectedIndex(), 2);
    tapKey(f, window, SDLK_TAB, SDL_KMOD_LCTRL); // Wraps past the last tab
    CHECK_EQ(tabs.selectedIndex(), 0);
    tapKey(f, window, SDLK_TAB, SDL_KMOD_LCTRL);
    CHECK_EQ(tabs.selectedIndex(), 2);

    // Code selects it: its page shows, disabled, and it can't be renamed
    tabs.setSelectedIndex(1);
    f.app.processEvents();
    CHECK_EQ(tabs.selectedIndex(), 1);
    CHECK(window.getById<Button>("b1")->bounds.w > 0);
    CHECK(!byId(window, "b1")->isEnabled());
    CHECK(!window.setFocus(byId(window, "b1")));
    CHECK(!tabs.startRename(1));
    tapKey(f, window, SDLK_F2);
    CHECK(!tabs.isRenaming());
    tapKey(f, window, SDLK_RIGHT); // Moves on from it
    CHECK_EQ(tabs.selectedIndex(), 2);

    // Enabled again, it is a tab like the others
    byId(window, "t1")->setEnabled(true);
    tapKey(f, window, SDLK_LEFT);
    CHECK_EQ(tabs.selectedIndex(), 1);
}

TEST_CASE(a_disabled_tab_control_takes_no_clicks) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Tabs" chrome="system" width="400" height="240">
            <TabControl id="tabs" enabled="false">
                <TabItem header="One"><StackPanel><Button id="b0" text="Zero" /></StackPanel></TabItem>
                <TabItem header="Two" />
            </TabControl>
        </Window>)");
    TabControl& tabs = *window.getById<TabControl>("tabs");
    f.app.processEvents();
    const SDL_Point at = centerOf(tabs.tabRect(1));
    click(window, at.x, at.y);
    clickCenter(window, "b0");
    f.app.processEvents();
    CHECK_EQ(tabs.selectedIndex(), 0);
    CHECK(window.focusedWidget() == nullptr);
}

TEST_CASE(disabling_an_open_menu_closes_it_before_the_next_key) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Menu" width="400" height="300" chrome="system">
            <Menu>
                <MenuItem id="file" header="_File"><MenuItem id="open" header="_Open" /></MenuItem>
            </Menu>
            <StackPanel padding="0"><Button id="a" text="A" /></StackPanel>
        </Window>)");
    velo::MenuBar& menu = *window.document().menu;
    Widget* file        = byId(window, "file");
    int opens           = 0;
    window.getById<velo::MenuItem>("open")->onClick = [&opens]() { ++opens; };
    auto openFile = [&]() {
        key(window, SDLK_LALT, true, SDL_KMOD_LALT);
        tap(window, 'f', SDL_KMOD_LALT);
        key(window, SDLK_LALT, false);
        f.app.processEvents();
        CHECK(menu.isOpen());
        CHECK_EQ(menu.highlightedItem(), 0);
    };

    // Keys already queued go to the window, not to the menu that was open
    openFile();
    file->setEnabled(false);
    tap(window, SDLK_TAB);
    tap(window, SDLK_RETURN);
    f.app.processEvents();
    CHECK(!menu.capturesInput());
    CHECK(window.focusedWidget() == byId(window, "a"));
    CHECK_EQ(opens, 0);

    // Without any input, it closes before the next repaint
    file->setEnabled(true);
    openFile();
    file->setEnabled(false);
    f.app.processEvents();
    CHECK(!menu.isOpen());
}

// --- Drawing ---

TEST_CASE(disabled_widgets_render_in_every_theme) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Disabled" chrome="system" width="500" height="400">
            <StackPanel id="all" enabled="false">
                <Label text="Label" />
                <Button text="Button" />
                <Button text="Default" default="true" />
                <TextBox text="Text" />
                <TextBox placeholder="Placeholder" />
                <CheckBox text="Unchecked" />
                <CheckBox text="Checked" checked="true" />
                <RadioButton text="Radio" checked="true" />
                <ComboBox selectedindex="0"><Item text="Item" /></ComboBox>
                <ScrollViewer height="40"><Label text="Tall" height="200" /></ScrollViewer>
                <TabControl><TabItem header="One" /><TabItem header="Two" enabled="false" /></TabControl>
            </StackPanel>
        </Window>)");
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        f.app.setTheme(theme);
        f.app.processEvents();
        byId(window, "all")->setEnabled(true); // The disabled tab alone
        f.app.processEvents();
        byId(window, "all")->setEnabled(false);
    }
    CHECK(!byId(window, "all")->isEnabled());
}
