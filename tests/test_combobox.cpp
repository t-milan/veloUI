// ComboBox: markup, size, keys while closed and open, mouse, list placement
// and scrolling with fake 8 px per byte text metrics, then in windows (on
// SDL's offscreen video driver) how the open list takes the input and keeps
// Enter and Esc from the default and cancel buttons.
#include <velo/Application.h>
#include <velo/ComboBox.h>
#include <velo/Document.h>
#include <velo/Menu.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>
#include <vector>

using velo::ComboBox;
using velo::Window;
using namespace sdltest;

namespace {

constexpr int kCharWidth = 8; // Fake metrics: every byte is 8 px wide, 16 px tall

velo::LayoutContext fakeMetrics() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kCharWidth, 16}; };
    return ctx;
}

// A combo box at (10, 100), 200x32, without a font
struct ComboFixture {
    ComboBox combo;
    int changes = 0;

    explicit ComboFixture(std::vector<std::string> items = {"Apple", "Banana", "Blueberry", "Cherry", "Date"}) {
        combo.setItems(std::move(items));
        combo.onSelectionChanged = [this]() { ++changes; };
        layOut();
    }

    void layOut() { velo::layoutTree(combo, {10, 100, 200, 32}, fakeMetrics()); }

    bool key(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_KeyboardEvent e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key  = code;
        e.mod  = mod;
        e.down = true;
        return combo.handleKey(e);
    }

    bool mouse(Uint32 type, int x, int y) {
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
        return combo.handleEvent(e);
    }

    bool wheel(int notches, SDL_MouseWheelDirection direction = SDL_MOUSEWHEEL_NORMAL) {
        SDL_Event e{};
        e.type            = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.integer_y = notches;
        e.wheel.y         = static_cast<float>(notches);
        e.wheel.direction = direction;
        return combo.handleEvent(e);
    }

    SDL_Point centerOf(int item) const {
        const SDL_Rect r = combo.itemRect(item);
        return {r.x + r.w / 2, r.y + r.h / 2};
    }
};

std::vector<std::string> numbered(int count) {
    std::vector<std::string> items;
    for (int i = 0; i < count; ++i) items.push_back("Item " + std::to_string(i));
    return items;
}

} // namespace

TEST_CASE(combo_is_built_from_markup) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window title="T">
            <StackPanel>
                <ComboBox id="size" placeholder="Size" selectedindex="1">
                    <Item text="Small" />
                    <Item text="Medium" />
                    <Item text="Large" />
                </ComboBox>
                <ComboBox id="empty" />
            </StackPanel>
        </Window>)");
    auto* size = doc.getById<ComboBox>("size");
    CHECK(size != nullptr);
    if (!size) return;
    CHECK_EQ(size->items().size(), size_t(3));
    CHECK_EQ(size->items()[2], std::string("Large"));
    CHECK_EQ(size->selectedIndex(), 1);
    CHECK_EQ(size->selectedText(), std::string("Medium"));
    CHECK_EQ(size->placeholder(), std::string("Size"));
    CHECK(size->getChildren().empty()); // Items aren't widgets

    auto* empty = doc.getById<ComboBox>("empty");
    CHECK_EQ(empty->selectedIndex(), -1);
    CHECK_EQ(empty->selectedText(), std::string());
}

TEST_CASE(combo_sizes_to_its_widest_item_and_the_arrow) {
    ComboFixture f;
    const SDL_Point size = f.combo.measure(fakeMetrics());
    CHECK_EQ(size.x, 9 * kCharWidth + ComboBox::kPaddingX + ComboBox::kArrowWidth); // "Blueberry"
    CHECK_EQ(size.y, ComboBox::kMinHeight);

    f.combo.setPlaceholder("Choose a fruit, please");
    CHECK_EQ(f.combo.measure(fakeMetrics()).x, 22 * kCharWidth + ComboBox::kPaddingX + ComboBox::kArrowWidth);
}

TEST_CASE(combo_selection_from_code) {
    ComboFixture f;
    f.combo.setSelectedIndex(3);
    CHECK_EQ(f.combo.selectedText(), std::string("Cherry"));
    f.combo.setSelectedIndex(5);
    CHECK_EQ(f.combo.selectedIndex(), -1);
    f.combo.setSelectedIndex(2);
    f.combo.addItem("Elderberry");
    CHECK_EQ(f.combo.selectedIndex(), 2);
    f.combo.setItems({"One"});
    CHECK_EQ(f.combo.selectedIndex(), -1);
    f.combo.clearItems();
    CHECK(f.combo.items().empty());
    CHECK_EQ(f.changes, 0);
}

TEST_CASE(combo_closed_keys_select_without_opening) {
    ComboFixture f;
    CHECK(f.key(SDLK_DOWN));
    CHECK_EQ(f.combo.selectedIndex(), 0);
    f.key(SDLK_DOWN);
    CHECK_EQ(f.combo.selectedIndex(), 1);
    f.key(SDLK_UP);
    CHECK_EQ(f.combo.selectedIndex(), 0);
    CHECK(f.key(SDLK_UP)); // At the top: used, but nothing changes
    CHECK_EQ(f.combo.selectedIndex(), 0);
    f.key(SDLK_END);
    CHECK_EQ(f.combo.selectedIndex(), 4);
    f.key(SDLK_HOME);
    CHECK_EQ(f.combo.selectedIndex(), 0);
    f.key(SDLK_PAGEDOWN);
    CHECK_EQ(f.combo.selectedIndex(), 4);
    CHECK(!f.combo.isOpen());
    CHECK_EQ(f.changes, 6);

    CHECK(!f.key(SDLK_RETURN)); // Left to the default button
    CHECK(!f.key(SDLK_ESCAPE));
    CHECK(!f.key(SDLK_TAB));
    CHECK(!f.key(SDLK_DOWN, SDL_KMOD_LCTRL));
}

TEST_CASE(combo_letters_select_the_next_item_starting_with_them) {
    ComboFixture f;
    f.key(SDLK_B);
    CHECK_EQ(f.combo.selectedText(), std::string("Banana"));
    f.key(SDLK_B);
    CHECK_EQ(f.combo.selectedText(), std::string("Blueberry"));
    f.key(SDLK_B); // Wraps around
    CHECK_EQ(f.combo.selectedText(), std::string("Banana"));
    CHECK(!f.key(SDLK_Z)); // No item starts with it
    CHECK(!f.key(SDLK_D, SDL_KMOD_LALT)); // Menu access keys stay with the menu
    CHECK_EQ(f.combo.selectedText(), std::string("Banana"));
}

TEST_CASE(combo_open_list_moves_a_highlight_and_enter_picks_it) {
    ComboFixture f;
    f.combo.setSelectedIndex(1);
    CHECK(f.key(SDLK_F4));
    CHECK(f.combo.isOpen());
    CHECK_EQ(f.combo.highlightedIndex(), 1); // Starts on the selected item
    f.key(SDLK_DOWN);
    f.key(SDLK_DOWN);
    CHECK_EQ(f.combo.highlightedIndex(), 3);
    CHECK_EQ(f.combo.selectedIndex(), 1); // Not picked yet
    CHECK(f.key(SDLK_A)); // Plain keys stay with the open list
    CHECK_EQ(f.combo.highlightedIndex(), 0);
    f.key(SDLK_END);
    CHECK(f.key(SDLK_RETURN));
    CHECK(!f.combo.isOpen());
    CHECK_EQ(f.combo.selectedIndex(), 4);
    CHECK_EQ(f.changes, 1);
}

TEST_CASE(combo_esc_closes_without_picking_and_other_keys_open_and_pick) {
    ComboFixture f;
    f.key(SDLK_DOWN, SDL_KMOD_LALT);
    CHECK(f.combo.isOpen());
    CHECK_EQ(f.combo.highlightedIndex(), -1); // Nothing selected, nothing highlighted
    f.key(SDLK_DOWN);
    CHECK_EQ(f.combo.highlightedIndex(), 0);
    CHECK(f.key(SDLK_ESCAPE));
    CHECK(!f.combo.isOpen());
    CHECK_EQ(f.combo.selectedIndex(), -1);

    f.key(SDLK_SPACE);
    CHECK(f.combo.isOpen());
    f.key(SDLK_DOWN);
    f.key(SDLK_DOWN);
    f.key(SDLK_UP, SDL_KMOD_LALT); // Alt+Up picks and closes
    CHECK(!f.combo.isOpen());
    CHECK_EQ(f.combo.selectedIndex(), 1);

    f.key(SDLK_F4);
    f.key(SDLK_DOWN);
    CHECK(!f.key(SDLK_TAB)); // Picks, then Tab moves on
    CHECK(!f.combo.isOpen());
    CHECK_EQ(f.combo.selectedIndex(), 2);

    f.key(SDLK_F4);
    CHECK(!f.key(SDLK_S, SDL_KMOD_LCTRL)); // Shortcuts close the list and go on
    CHECK(!f.combo.isOpen());
    CHECK_EQ(f.changes, 2);
}

TEST_CASE(combo_without_items_does_not_open) {
    ComboFixture f(std::vector<std::string>{});
    CHECK(f.key(SDLK_F4));
    CHECK(!f.combo.isOpen());
    CHECK(!f.key(SDLK_DOWN));
    CHECK(!f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 110));
    CHECK(f.combo.popup() == nullptr);
}

TEST_CASE(combo_mouse_press_opens_and_release_on_an_item_picks) {
    ComboFixture f;
    CHECK(f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 110));
    CHECK(f.combo.isOpen());
    CHECK(f.combo.popup() != nullptr);
    CHECK(!f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, 50, 110)); // Released on the box: stays open

    const SDL_Point third = f.centerOf(2);
    CHECK(f.mouse(SDL_EVENT_MOUSE_MOTION, third.x, third.y));
    CHECK_EQ(f.combo.highlightedIndex(), 2);
    CHECK(!f.mouse(SDL_EVENT_MOUSE_MOTION, 500, 500)); // Leaving the list keeps the highlight
    CHECK_EQ(f.combo.highlightedIndex(), 2);

    CHECK(!f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, third.x, third.y)); // Items act on release
    CHECK(f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, third.x, third.y));
    CHECK(!f.combo.isOpen());
    CHECK_EQ(f.combo.selectedIndex(), 2);
    CHECK_EQ(f.changes, 1);
}

TEST_CASE(combo_press_outside_or_on_the_box_closes_without_picking) {
    ComboFixture f;
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 110);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, 50, 110);
    CHECK(f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 300, 20));
    CHECK(!f.combo.isOpen());
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, 300, 20);

    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 110);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, 50, 110);
    CHECK(f.combo.isOpen());
    CHECK(f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 110)); // Toggles closed
    CHECK(!f.combo.isOpen());
    CHECK(!f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, 50, 110));
    CHECK(!f.combo.isOpen());
    CHECK_EQ(f.changes, 0);
}

TEST_CASE(combo_list_opens_below_the_box) {
    ComboFixture f;
    f.combo.setPopupArea({0, 0, 800, 600});
    f.combo.open();
    // 5 items of 32 px, 4 px padding and a 1 px border each above and below
    const SDL_Rect list = *f.combo.popup();
    CHECK_EQ(list.x, 10);
    CHECK_EQ(list.y, 100 + 32 + ComboBox::kListGap);
    CHECK_EQ(list.w, 200);
    CHECK_EQ(list.h, 5 * ComboBox::kItemHeight + 10);
    CHECK_EQ(f.combo.visibleItemCount(), 5);
    const SDL_Rect first = f.combo.itemRect(0);
    CHECK_EQ(first.y, list.y + 5);
    CHECK_EQ(first.x, 11);
    CHECK_EQ(first.w, 198);
}

TEST_CASE(combo_list_opens_above_without_room_below) {
    ComboFixture f;
    f.combo.setPopupArea({0, -400, 800, 550}); // Ends at y = 150
    f.combo.open();
    const SDL_Rect list = *f.combo.popup();
    CHECK_EQ(list.y + list.h, 100 - ComboBox::kListGap);
    CHECK_EQ(f.combo.visibleItemCount(), 5);
}

TEST_CASE(combo_list_takes_the_roomier_side_and_scrolls_when_neither_fits) {
    ComboFixture f(numbered(30));
    f.combo.setPopupArea({0, 0, 800, 250}); // 3 items fit below, 2 above
    f.combo.open();
    CHECK_EQ(f.combo.visibleItemCount(), 3);
    CHECK_EQ(f.combo.popup()->y, 100 + 32 + ComboBox::kListGap);

    f.combo.close();
    f.combo.setPopupArea({0, 0, 800, 600}); // Room for all, but at most kMaxVisibleItems show
    f.combo.open();
    CHECK_EQ(f.combo.visibleItemCount(), ComboBox::kMaxVisibleItems);
}

TEST_CASE(combo_list_stays_inside_the_area_horizontally) {
    ComboFixture f({"An item with a very long text indeed"}); // 36 characters, wider than the box
    f.combo.setPopupArea({0, 0, 800, 600});
    f.combo.open();
    CHECK_EQ(f.combo.popup()->w, 36 * kCharWidth + ComboBox::kPaddingX * 2 + 2);

    f.combo.setPopupArea({0, 0, 150, 600}); // Re-placed while open
    CHECK_EQ(f.combo.popup()->x, 0);
    CHECK_EQ(f.combo.popup()->w, 150);
}

TEST_CASE(combo_long_list_scrolls_with_the_highlight_and_the_wheel) {
    ComboFixture f(numbered(30));
    f.combo.setSelectedIndex(25);
    f.combo.open();
    CHECK_EQ(f.combo.highlightedIndex(), 25);
    CHECK_EQ(f.combo.firstVisibleIndex(), 16); // The selected item is in view
    CHECK(f.combo.itemRect(15).w == 0);        // Scrolled out
    CHECK(f.combo.itemRect(16).w > 0);

    f.key(SDLK_END);
    CHECK_EQ(f.combo.firstVisibleIndex(), 20);
    f.key(SDLK_PAGEUP);
    CHECK_EQ(f.combo.highlightedIndex(), 20);
    f.key(SDLK_UP);
    CHECK_EQ(f.combo.firstVisibleIndex(), 19);

    CHECK(f.wheel(1)); // Up 3 items
    CHECK_EQ(f.combo.firstVisibleIndex(), 16);
    CHECK(f.wheel(-10)); // Down, stopping at the end
    CHECK_EQ(f.combo.firstVisibleIndex(), 20);
    CHECK(!f.wheel(-1));
    // Natural scrolling: the system has turned the amount around already
    CHECK(f.wheel(1, SDL_MOUSEWHEEL_FLIPPED));
    CHECK_EQ(f.combo.firstVisibleIndex(), 17);
    CHECK(f.wheel(-1, SDL_MOUSEWHEEL_FLIPPED));
    CHECK_EQ(f.combo.firstVisibleIndex(), 20);

    // Picking with the mouse after scrolling
    const SDL_Point last = f.centerOf(29);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, last.x, last.y);
    CHECK_EQ(f.combo.selectedIndex(), 29);
}

namespace {

constexpr const char* kForm = R"(
    <Window title="Combo" width="400" height="300">
        <Menu>
            <MenuItem header="_File">
                <MenuItem id="save" header="_Save" shortcut="Ctrl+S" />
            </MenuItem>
        </Menu>
        <StackPanel padding="10" spacing="10">
            <ComboBox id="size" selectedindex="1" width="150" halign="left">
                <Item text="Small" />
                <Item text="Medium" />
                <Item text="Large" />
            </ComboBox>
            <Button id="ok" text="OK" default="true" halign="right" />
            <Button id="cancel" text="Cancel" cancel="true" />
        </StackPanel>
    </Window>)";

struct FormFixture {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    ComboBox* combo = window.getById<ComboBox>("size");
    int oks = 0, cancels = 0, saves = 0;

    FormFixture() {
        window.getById<velo::Button>("ok")->onClick     = [this]() { ++oks; };
        window.getById<velo::Button>("cancel")->onClick = [this]() { ++cancels; };
        window.getById<velo::MenuItem>("save")->onClick = [this]() { ++saves; };
    }

    void run() { f.app.processEvents(); }
};

} // namespace

TEST_CASE(combo_in_window_keeps_enter_and_esc_while_open) {
    FormFixture t;
    t.window.setFocus(t.combo);
    tap(t.window, SDLK_F4);
    t.run();
    CHECK(t.combo->isOpen());
    tap(t.window, SDLK_DOWN);
    tap(t.window, SDLK_RETURN);
    t.run();
    CHECK(!t.combo->isOpen());
    CHECK_EQ(t.combo->selectedIndex(), 2);
    CHECK_EQ(t.oks, 0);

    tap(t.window, SDLK_F4);
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK(!t.combo->isOpen());
    CHECK_EQ(t.cancels, 0);

    tap(t.window, SDLK_RETURN); // Closed, Enter and Esc reach the buttons
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK_EQ(t.oks, 1);
    CHECK_EQ(t.cancels, 1);
}

TEST_CASE(combo_in_window_tab_picks_and_moves_on) {
    FormFixture t;
    tap(t.window, SDLK_TAB);
    t.run();
    CHECK(t.window.focusedWidget() == t.combo);
    tap(t.window, SDLK_SPACE);
    tap(t.window, SDLK_UP);
    tap(t.window, SDLK_TAB);
    t.run();
    CHECK(!t.combo->isOpen());
    CHECK_EQ(t.combo->selectedIndex(), 0);
    CHECK(t.window.focusedWidget() == t.window.getById<velo::Widget>("ok"));
}

TEST_CASE(combo_in_window_click_opens_and_takes_the_next_click) {
    FormFixture t;
    clickCenter(t.window, "size");
    t.run();
    CHECK(t.window.focusedWidget() == t.combo);
    CHECK(t.combo->isOpen());

    // While open, a click elsewhere, such as on a button, only closes the list
    auto* ok           = t.window.getById<velo::Widget>("ok");
    const SDL_Point at = {ok->bounds.x + 5, ok->bounds.y + 5};
    CHECK(!SDL_PointInRect(&at, t.combo->popup()));
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
    t.run();
    CHECK(!t.combo->isOpen());
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y);
    t.run();
    CHECK_EQ(t.oks, 0);
    CHECK(t.window.focusedWidget() == t.combo);
}

TEST_CASE(combo_in_window_closes_for_menus_shortcuts_and_focus_loss) {
    FormFixture t;
    t.window.setFocus(t.combo);
    tap(t.window, SDLK_F4);
    tap(t.window, SDLK_S, SDL_KMOD_LCTRL);
    t.run();
    CHECK(!t.combo->isOpen());
    CHECK_EQ(t.saves, 1);

    tap(t.window, SDLK_F4);
    press(t.window, SDLK_LALT, SDL_KMOD_LALT);
    tap(t.window, SDLK_F, SDL_KMOD_LALT); // Opens the File menu
    key(t.window, SDLK_LALT, false);
    t.run();
    CHECK(!t.combo->isOpen());
    CHECK(t.window.document().menu->isOpen());
    tap(t.window, SDLK_ESCAPE);
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK(!t.window.document().menu->capturesInput());

    tap(t.window, SDLK_F4);
    t.run();
    CHECK(t.combo->isOpen());
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK(!t.combo->isOpen());
    CHECK_EQ(t.combo->selectedIndex(), 1);
}

TEST_CASE(combo_in_window_renders_open_in_every_theme) {
    FormFixture t;
    t.window.setFocus(t.combo);
    tap(t.window, SDLK_F4);
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        t.f.app.setTheme(theme);
        t.run(); // Draws the box and the list without crashing
    }
    CHECK(t.combo->isOpen());
}
