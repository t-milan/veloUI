// Long menus: a menu cut to its area scrolling with the wheel, the arrows at
// its ends and the keys; where a dropdown goes when it fits neither below nor
// above; typing to find an item; bold items and literal texts; replacing a
// menu's items; and in windows (on SDL's offscreen "dummy" video driver) a
// menu of 20,000 items. Bare menus are measured with a fake font (8 px per
// character, 20 px tall): an item is 28 px, with 4 px of padding and a 1 px
// border around them all.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Menu.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace sdltest;
using velo::ContextMenu;
using velo::MenuBar;
using velo::MenuItem;
using velo::MenuLevels;
using velo::Widget;
using velo::Window;

namespace {

constexpr int kItem = 28, kPad = 4, kBorder = 1, kArrow = MenuLevels::kScrollArrowHeight;
constexpr SDL_Rect kArea = {0, 0, 400, 300};

velo::LayoutContext fakeMetrics() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    return ctx;
}

SDL_Event motion(int x, int y) {
    SDL_Event e{};
    e.type     = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = static_cast<float>(x);
    e.motion.y = static_cast<float>(y);
    return e;
}

SDL_Event button(Uint32 type, int x, int y) {
    SDL_Event e{};
    e.type          = type;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x      = static_cast<float>(x);
    e.button.y      = static_cast<float>(y);
    return e;
}

// The wheel turned notches away from the user (negative: towards), with the pointer at x, y
SDL_Event wheelAt(int notches, int x = -1, int y = -1, SDL_MouseWheelDirection direction = SDL_MOUSEWHEEL_NORMAL) {
    SDL_Event e{};
    e.type            = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.y         = static_cast<float>(notches);
    e.wheel.integer_y = notches;
    e.wheel.direction = direction;
    e.wheel.mouse_x   = static_cast<float>(x);
    e.wheel.mouse_y   = static_cast<float>(y);
    return e;
}

// A key press, at a time in milliseconds for type-ahead
SDL_KeyboardEvent keyDown(SDL_Keycode code, Uint64 ms = 0, SDL_Keymod mod = SDL_KMOD_NONE) {
    SDL_KeyboardEvent e{};
    e.type      = SDL_EVENT_KEY_DOWN;
    e.key       = code;
    e.mod       = mod;
    e.down      = true;
    e.timestamp = ms * 1000000;
    return e;
}

// A context menu of count items named "Item 0"..., with a click counted per item
struct Long {
    ContextMenu menu;
    Widget target;
    velo::LayoutContext ctx = fakeMetrics();
    std::vector<int> clicked;

    explicit Long(int count) {
        for (int i = 0; i < count; ++i) {
            MenuItem* item = menu.addItem(std::make_unique<MenuItem>(""));
            item->setText("Item " + std::to_string(i));
            item->onClick = [this, i]() { clicked.push_back(i); };
        }
    }
    bool open(const SDL_Rect& anchor = {10, 20, 0, 0}, bool dropdown = false, bool byKeyboard = false) {
        return menu.open(target, anchor, kArea, ctx, byKeyboard, dropdown);
    }
    SDL_Rect rect() const { return menu.openRect() ? *menu.openRect() : SDL_Rect{-1, -1, 0, 0}; }
    SDL_Rect item(int index) const { return menu.items()[static_cast<size_t>(index)]->bounds; }
    void keys(SDL_Keycode code) { menu.handleKey(keyDown(code)); }
    // Whether the item shows whole, clear of the arrows at the ends that have more
    bool inView(int index) const {
        const SDL_Rect box = rect(), at = item(index);
        const int top    = box.y + kBorder + (menu.scrollOffset() > 0 ? kArrow : 0);
        const int bottom = box.y + box.h - kBorder - (menu.scrollOffset() < menu.maxScrollOffset() ? kArrow : 0);
        return at.y >= top && at.y + at.h <= bottom;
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

TEST_CASE(menu_that_fits_its_area_does_not_scroll) {
    Long t(5);
    CHECK(t.open());
    CHECK_EQ(t.rect().h, 5 * kItem + 2 * kPad + 2 * kBorder);
    CHECK_EQ(t.menu.maxScrollOffset(), 0);
    CHECK_EQ(t.menu.scrollOffset(), 0);
    CHECK(!t.menu.handleEvent(wheelAt(-1, 50, 60)));
    CHECK_EQ(t.item(0).y, 20 + kBorder + kPad);
    t.keys(SDLK_PAGEDOWN); // To the last and first, as End and Home
    CHECK_EQ(t.menu.highlightedItem(), 4);
    t.keys(SDLK_PAGEUP);
    CHECK_EQ(t.menu.highlightedItem(), 0);
    CHECK_EQ(t.menu.nextTick(), Uint64{0});
}

TEST_CASE(menu_taller_than_its_area_is_cut_and_scrolls_with_the_wheel) {
    Long t(100);
    CHECK(t.open());
    const int content = 100 * kItem + 2 * kPad + 2 * kBorder;
    CHECK_EQ(t.rect().y, 0); // Cut to the area
    CHECK_EQ(t.rect().h, kArea.h);
    CHECK_EQ(t.rect().x, 10);
    CHECK_EQ(t.menu.maxScrollOffset(), content - kArea.h);
    CHECK_EQ(t.menu.scrollOffset(), 0);
    CHECK_EQ(t.item(0).y, kBorder + kPad);

    // Three items a notch, the items moving with it
    CHECK(t.menu.handleEvent(wheelAt(-1, 50, 150)));
    CHECK_EQ(t.menu.scrollOffset(), MenuLevels::kWheelItems * kItem);
    CHECK_EQ(t.item(0).y, kBorder + kPad - 3 * kItem);
    CHECK_EQ(t.item(3).y, kBorder + kPad);
    CHECK(t.menu.handleEvent(wheelAt(-2))); // Away from the menu: it scrolls all the same
    CHECK_EQ(t.menu.scrollOffset(), 9 * kItem);
    CHECK(t.menu.handleEvent(wheelAt(1, 50, 150)));
    CHECK_EQ(t.menu.scrollOffset(), 6 * kItem);
    CHECK(t.menu.handleEvent(wheelAt(5)));
    CHECK_EQ(t.menu.scrollOffset(), 0); // No further than its top
    CHECK(!t.menu.handleEvent(wheelAt(1)));
    // Natural scrolling: the system has turned the amount around already
    CHECK(t.menu.handleEvent(wheelAt(-1, 50, 150, SDL_MOUSEWHEEL_FLIPPED)));
    CHECK_EQ(t.menu.scrollOffset(), 3 * kItem);
    CHECK(t.menu.handleEvent(wheelAt(1, 50, 150, SDL_MOUSEWHEEL_FLIPPED)));
    CHECK_EQ(t.menu.scrollOffset(), 0);
    CHECK(t.menu.handleEvent(wheelAt(-1000)));
    CHECK_EQ(t.menu.scrollOffset(), t.menu.maxScrollOffset()); // Nor than its end
    CHECK_EQ(t.item(99).y + kItem, kArea.h - kBorder - kPad);
    CHECK(!t.menu.handleEvent(wheelAt(-1)));

    // The highlight follows the pointer over what scrolls under it
    t.menu.handleEvent(wheelAt(1000));
    t.menu.handleEvent(motion(50, 150));
    const int under = t.menu.highlightedItem();
    CHECK_EQ(under, (150 - kBorder - kPad) / kItem);
    t.menu.handleEvent(wheelAt(-1, 50, 150));
    CHECK_EQ(t.menu.highlightedItem(), under + 3);
    // With the pointer elsewhere, a highlight set with the keys stays on its item
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.menu.highlightedItem(), under + 4);
    t.menu.handleEvent(wheelAt(-1, 390, 150));
    CHECK_EQ(t.menu.highlightedItem(), under + 4);
    t.menu.handleEvent(wheelAt(1, 390, 150));


    // An item scrolled into view is clicked where it shows
    const SDL_Rect at = t.item(under + 5);
    t.menu.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_DOWN, at.x + 10, at.y + 10));
    t.menu.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_UP, at.x + 10, at.y + 10));
    CHECK(!t.menu.isOpen());
    CHECK(t.menu.runPendingCommands());
    CHECK_EQ(t.clicked.size(), size_t{1});
    if (!t.clicked.empty()) CHECK_EQ(t.clicked[0], under + 5);

    // It opens at its top again
    CHECK(t.open());
    CHECK_EQ(t.menu.scrollOffset(), 0);
}

TEST_CASE(menu_keys_scroll_the_highlight_into_view) {
    Long t(100);
    CHECK(t.open());
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.menu.highlightedItem(), 0);
    CHECK_EQ(t.menu.scrollOffset(), 0);
    for (int i = 1; i <= 9; ++i) t.keys(SDLK_DOWN);
    CHECK_EQ(t.menu.highlightedItem(), 9); // The first to reach under the arrow at the bottom
    CHECK(t.menu.scrollOffset() > 0);
    CHECK(t.inView(9));
    CHECK_EQ(t.item(9).y + kItem, kArea.h - kBorder - kArrow);

    t.keys(SDLK_END);
    CHECK_EQ(t.menu.highlightedItem(), 99);
    CHECK_EQ(t.menu.scrollOffset(), t.menu.maxScrollOffset());
    CHECK(t.inView(99));
    t.keys(SDLK_DOWN); // Round to the first
    CHECK_EQ(t.menu.highlightedItem(), 0);
    CHECK_EQ(t.menu.scrollOffset(), 0);
    t.keys(SDLK_UP); // And back to the last
    CHECK_EQ(t.menu.highlightedItem(), 99);
    CHECK_EQ(t.menu.scrollOffset(), t.menu.maxScrollOffset());
    t.keys(SDLK_UP);
    t.keys(SDLK_UP);
    CHECK_EQ(t.menu.scrollOffset(), t.menu.maxScrollOffset()); // In view already
    t.keys(SDLK_HOME);
    CHECK_EQ(t.menu.highlightedItem(), 0);
    CHECK_EQ(t.menu.scrollOffset(), 0);

    // PgDn and PgUp move by what shows, and stop at the ends
    t.keys(SDLK_PAGEDOWN);
    const int page = t.menu.highlightedItem();
    CHECK(page >= 7 && page <= 9);
    CHECK(t.inView(page));
    t.keys(SDLK_PAGEDOWN);
    CHECK_EQ(t.menu.highlightedItem(), 2 * page);
    CHECK(t.inView(2 * page));
    CHECK(t.menu.scrollOffset() > 0);
    t.keys(SDLK_PAGEUP);
    const int back = t.menu.highlightedItem();
    CHECK(back >= page - 1 && back <= page + 1);
    CHECK(t.inView(back));
    t.keys(SDLK_PAGEUP);
    t.keys(SDLK_PAGEUP);
    CHECK_EQ(t.menu.highlightedItem(), 0);
    CHECK_EQ(t.menu.scrollOffset(), 0);
    t.keys(SDLK_END);
    t.keys(SDLK_PAGEDOWN);
    CHECK_EQ(t.menu.highlightedItem(), 99);
    t.keys(SDLK_PAGEUP);
    CHECK(t.menu.highlightedItem() <= 99 - page + 1 && t.menu.highlightedItem() >= 99 - page - 1);
    CHECK(t.inView(t.menu.highlightedItem()));

    // Separators and disabled items are passed over
    t.menu.insertItem(1, MenuItem::separator());
    t.menu.items()[2]->setEnabled(false);
    t.menu.relayout(t.ctx);
    t.keys(SDLK_HOME);
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.menu.highlightedItem(), 3);
    t.keys(SDLK_HOME);
    t.keys(SDLK_PAGEDOWN);
    CHECK(t.menu.items()[static_cast<size_t>(t.menu.highlightedItem())]->isEnabled());
    CHECK(t.inView(t.menu.highlightedItem()));

    // Enter chooses the highlighted item wherever the menu is scrolled to
    t.keys(SDLK_END);
    t.keys(SDLK_RETURN);
    CHECK(!t.menu.isOpen());
    t.menu.runPendingCommands();
    CHECK_EQ(t.clicked.size(), size_t{1});
    if (!t.clicked.empty()) CHECK_EQ(t.clicked[0], 99);
}

TEST_CASE(menu_arrows_scroll_while_the_pointer_is_held_on_them) {
    Long t(100);
    CHECK(t.open());
    const int bottomArrow = kArea.h - kBorder - kArrow / 2, topArrow = kBorder + kArrow / 2;
    CHECK_EQ(t.menu.nextTick(), Uint64{0});

    // At the top there is no arrow there: the first item shows whole
    t.menu.handleEvent(motion(50, topArrow));
    CHECK_EQ(t.menu.highlightedItem(), 0);
    CHECK_EQ(t.menu.nextTick(), Uint64{0});

    // Over the arrow at the bottom: no item, and it scrolls an item a step
    t.menu.handleEvent(motion(50, bottomArrow));
    CHECK_EQ(t.menu.highlightedItem(), -1);
    const Uint64 due = t.menu.nextTick();
    CHECK(due != 0);
    CHECK(!t.menu.tick(due - 1)); // Not yet
    CHECK_EQ(t.menu.scrollOffset(), 0);
    CHECK(t.menu.tick(due));
    CHECK_EQ(t.menu.scrollOffset(), kItem);
    CHECK_EQ(t.menu.nextTick(), due + MenuLevels::kScrollInterval);
    CHECK(t.menu.tick(due + MenuLevels::kScrollInterval));
    CHECK_EQ(t.menu.scrollOffset(), 2 * kItem);
    t.menu.handleEvent(motion(60, bottomArrow + 2)); // Moving on it changes nothing
    CHECK_EQ(t.menu.nextTick(), due + 2 * MenuLevels::kScrollInterval);

    // Held longer, it goes faster: the step doubles
    CHECK(t.menu.tick(due + MenuLevels::kScrollSpeedUp));
    CHECK_EQ(t.menu.scrollOffset(), 4 * kItem);
    CHECK(t.menu.tick(due + 2 * MenuLevels::kScrollSpeedUp));
    CHECK_EQ(t.menu.scrollOffset(), 8 * kItem);

    // A release on the arrow chooses nothing, and a press scrolls a page
    t.menu.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_UP, 50, bottomArrow));
    CHECK(t.menu.isOpen());
    CHECK(t.menu.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, bottomArrow)));
    CHECK_EQ(t.menu.scrollOffset(), 8 * kItem + (kArea.h - 2 * kBorder - 2 * kArrow));
    CHECK(t.menu.isOpen());

    // Off the arrow, it stops, and the item there is highlighted
    t.menu.handleEvent(motion(50, 150));
    CHECK(t.menu.highlightedItem() >= 0);
    CHECK_EQ(t.menu.nextTick(), Uint64{0});
    const int kept = t.menu.scrollOffset();
    CHECK(!t.menu.tick(due + 100000));
    CHECK_EQ(t.menu.scrollOffset(), kept);

    // The arrow at the top scrolls back, to the top, where it goes
    t.menu.handleEvent(motion(50, topArrow));
    CHECK_EQ(t.menu.highlightedItem(), -1);
    Uint64 now = t.menu.nextTick();
    CHECK(now != 0);
    for (int i = 0; i < 200 && t.menu.nextTick() != 0; ++i) {
        now = t.menu.nextTick() + 5000; // Long held: big steps
        t.menu.tick(now);
    }
    CHECK_EQ(t.menu.scrollOffset(), 0);
    CHECK_EQ(t.menu.highlightedItem(), 0); // The first item, where the arrow was
    t.menu.handleEvent(motion(51, topArrow));
    CHECK_EQ(t.menu.nextTick(), Uint64{0});

    // Leaving the menu, or closing it, stops the scrolling too
    t.menu.handleEvent(motion(50, bottomArrow));
    CHECK(t.menu.nextTick() != 0);
    t.menu.handleEvent(motion(390, 150));
    CHECK_EQ(t.menu.nextTick(), Uint64{0});
    t.menu.handleEvent(motion(50, bottomArrow));
    t.menu.close();
    CHECK_EQ(t.menu.nextTick(), Uint64{0});
}

TEST_CASE(menu_placement_cuts_a_dropdown_to_the_room_beside_its_anchor) {
    Long t(100);
    // A right-click's menu takes the whole area
    CHECK(t.open({200, 150, 0, 0}));
    CHECK_EQ(t.rect().y, 0);
    CHECK_EQ(t.rect().h, 300);

    // Dropped down from something, or opened below a widget by the keyboard:
    // the room below it, or above it, whichever is more
    CHECK(t.open({10, 100, 20, 30}, true));
    CHECK_EQ(t.rect().y, 130);
    CHECK_EQ(t.rect().h, 170);
    CHECK_EQ(t.menu.maxScrollOffset(), 100 * kItem + 10 - 170);
    CHECK(t.open({10, 100, 20, 30}, false, true));
    CHECK_EQ(t.rect().y, 130);
    CHECK_EQ(t.rect().h, 170);
    CHECK(t.open({10, 200, 20, 30}, true));
    CHECK_EQ(t.rect().y, 0);
    CHECK_EQ(t.rect().h, 200);
    CHECK_EQ(t.item(0).y, kBorder + kPad);

    // With next to no room on either side of it, the whole area after all
    CHECK(t.menu.open(t.target, {10, 40, 20, 30}, {0, 0, 400, 110}, t.ctx, false, true));
    CHECK_EQ(t.rect().y, 0);
    CHECK_EQ(t.rect().h, 110);

    // A menu that fits the area but neither side: a dropdown is cut and
    // scrolls beside its anchor, a context menu covers it, as low as it fits
    Long eight(8);
    const int height = 8 * kItem + 10;
    CHECK(eight.open({10, 100, 20, 30}, true));
    CHECK_EQ(eight.rect().y, 130);
    CHECK_EQ(eight.rect().h, 170);
    CHECK_EQ(eight.menu.maxScrollOffset(), height - 170);
    CHECK(eight.open({10, 100, 20, 30}, false));
    CHECK_EQ(eight.rect().y, 300 - height);
    CHECK_EQ(eight.rect().h, height);
    CHECK_EQ(eight.menu.maxScrollOffset(), 0);

    // Fitting below or above, a dropdown is whole, as any menu
    CHECK(eight.open({10, 10, 20, 30}, true));
    CHECK_EQ(eight.rect().y, 40);
    CHECK_EQ(eight.rect().h, height);
    CHECK(eight.open({10, 260, 20, 30}, true));
    CHECK_EQ(eight.rect().y, 260 - height);

    // Wider than the area: as wide as the area
    Long wide(2);
    wide.menu.items()[0]->setText(std::string(100, 'w'));
    CHECK(wide.open());
    CHECK_EQ(wide.rect().x, 0);
    CHECK_EQ(wide.rect().w, kArea.w);
}

TEST_CASE(menu_items_that_change_keep_a_scrolled_menu_in_bounds) {
    Long t(100);
    CHECK(t.open());
    t.keys(SDLK_END);
    CHECK_EQ(t.menu.scrollOffset(), t.menu.maxScrollOffset());

    // Fewer items: it stays at its new end, and then fits and scrolls no more
    for (int i = 0; i < 50; ++i) t.menu.removeItem(0);
    t.menu.relayout(t.ctx);
    CHECK_EQ(t.menu.maxScrollOffset(), 50 * kItem + 10 - 300);
    CHECK_EQ(t.menu.scrollOffset(), t.menu.maxScrollOffset());
    CHECK_EQ(t.menu.highlightedItem(), 49); // Still on its item
    CHECK(t.inView(49));
    for (int i = 0; i < 45; ++i) t.menu.removeItem(0);
    t.menu.relayout(t.ctx);
    CHECK_EQ(t.menu.maxScrollOffset(), 0);
    CHECK_EQ(t.menu.scrollOffset(), 0);
    CHECK_EQ(t.rect().h, 5 * kItem + 10);
    CHECK_EQ(t.item(0).y, t.rect().y + kBorder + kPad);
}

TEST_CASE(menu_set_items_replaces_them_and_keeps_the_menu_open) {
    Long t(3);
    CHECK(t.open({10, 20, 0, 0}, false, true));
    CHECK_EQ(t.menu.highlightedItem(), 0);
    const MenuItem* old = t.menu.items()[0].get();

    std::vector<std::unique_ptr<MenuItem>> items;
    int picked = 0;
    for (const char* name : {"Alpha", "Beta", "Gamma", "Delta"}) {
        items.push_back(std::make_unique<MenuItem>(name));
        items.back()->onClick = [&picked]() { ++picked; };
    }
    MenuItem* beta = items[1].get();
    t.menu.setItems(std::move(items));
    CHECK(t.menu.isOpen()); // Unlike clearItems() and adding them again
    CHECK_EQ(t.menu.items().size(), size_t{4});
    CHECK(t.menu.items()[0].get() != old);
    CHECK(beta->parent() == &t.menu);
    CHECK_EQ(t.menu.highlightedItem(), -1);
    t.menu.relayout(t.ctx);
    CHECK_EQ(t.rect().h, 4 * kItem + 10); // It grew where it is
    CHECK_EQ(t.rect().y, 20);
    t.keys(SDLK_DOWN);
    t.keys(SDLK_DOWN);
    t.keys(SDLK_RETURN);
    CHECK(t.menu.runPendingCommands());
    CHECK_EQ(picked, 1);
    CHECK(t.clicked.empty());

    // A command chosen from the old items no longer runs
    CHECK(t.open());
    t.keys(SDLK_DOWN);
    t.keys(SDLK_RETURN);
    t.menu.setItems({});
    CHECK(!t.menu.runPendingCommands());
    CHECK_EQ(picked, 1);
    CHECK(t.menu.items().empty());
    CHECK(!t.open()); // Nothing to show

    // Scrolled, it goes back to its top; emptied, it closes
    Long far(100);
    CHECK(far.open());
    far.keys(SDLK_END);
    std::vector<std::unique_ptr<MenuItem>> more;
    for (int i = 0; i < 60; ++i) more.push_back(std::make_unique<MenuItem>("More"));
    far.menu.setItems(std::move(more));
    far.menu.relayout(far.ctx);
    CHECK(far.menu.isOpen());
    CHECK_EQ(far.menu.scrollOffset(), 0);
    CHECK_EQ(far.menu.maxScrollOffset(), 60 * kItem + 10 - 300);
    far.menu.clearItems();
    CHECK(!far.menu.isOpen());
    CHECK(far.menu.items().empty());
}

TEST_CASE(menu_set_items_refills_an_open_submenu) {
    ContextMenu menu;
    Widget target;
    const velo::LayoutContext ctx = fakeMetrics();
    menu.addItem(std::make_unique<MenuItem>("_Plain"));
    MenuItem* recent = menu.addItem(std::make_unique<MenuItem>("_Recent"));
    recent->addItem(std::make_unique<MenuItem>("Loading..."));
    CHECK(menu.open(target, {10, 20, 0, 0}, kArea, ctx, true));
    menu.handleKey(keyDown(SDLK_DOWN));
    menu.handleKey(keyDown(SDLK_RIGHT));
    CHECK_EQ(menu.openLevels(), 2);
    CHECK_EQ(menu.highlightedItem(1), 0);

    std::vector<std::unique_ptr<MenuItem>> files;
    for (const char* name : {"a.txt", "b.txt", "c.txt"}) files.push_back(std::make_unique<MenuItem>(name));
    recent->setItems(std::move(files));
    menu.relayout(ctx);
    CHECK_EQ(menu.openLevels(), 2); // Still open, with the new items
    CHECK_EQ(recent->items().size(), size_t{3});
    CHECK_EQ(menu.highlightedItem(1), -1);
    CHECK_EQ(menu.highlightedItem(0), 1);
    CHECK_EQ(menu.levelRect(1)->h, 3 * kItem + 10);

    recent->clearItems(); // No submenu any more
    CHECK_EQ(menu.openLevels(), 1);
    CHECK(!recent->hasSubmenu());
    CHECK(menu.isOpen());
}

TEST_CASE(menu_item_text_is_literal_and_bold_is_a_flag) {
    MenuItem item("my_file");
    CHECK_EQ(item.getText(), std::string("myfile")); // A header: the underscore marks an access key
    CHECK_EQ(item.accessKey(), 'f');
    item.setText("my_file");
    CHECK_EQ(item.getText(), std::string("my_file"));
    CHECK_EQ(item.accessKey(), char{0});
    item.setText("R&D __notes__");
    CHECK_EQ(item.getText(), std::string("R&D __notes__"));
    item.setHeader("_Open");
    CHECK_EQ(item.accessKey(), 'o');

    CHECK(!item.isBold());
    item.setBold(true);
    CHECK(item.isBold());

    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <Menu>
                <MenuItem header="_Go">
                    <MenuItem id="home" header="_Home" bold="true" />
                    <MenuItem id="up" header="_Up" />
                </MenuItem>
            </Menu>
            <StackPanel />
        </Window>)");
    CHECK(doc.getById<MenuItem>("home")->isBold());
    CHECK(!doc.getById<MenuItem>("up")->isBold());
    CHECK(markupError(R"(<Window><Menu><MenuItem header="A"><MenuItem header="B" bold="yes" /></MenuItem></Menu></Window>)")
              .find("invalid bold=\"yes\"") != std::string::npos);
}

TEST_CASE(menu_typing_finds_an_item_where_none_has_an_access_key) {
    ContextMenu menu;
    Widget target;
    const velo::LayoutContext ctx = fakeMetrics();
    int chosen = -1;
    const char* const names[] = {"Apple", "Banana", "Blueberry", "cherry", "Date palm", "my_file", "Off"};
    for (int i = 0; i < 7; ++i) {
        MenuItem* item = menu.addItem(std::make_unique<MenuItem>(""));
        item->setText(names[i]);
        item->onClick = [&chosen, i]() { chosen = i; };
    }
    menu.items()[6]->setEnabled(false);
    CHECK(menu.open(target, {10, 20, 0, 0}, kArea, ctx, false));

    menu.handleKey(keyDown(SDLK_B, 1000));
    CHECK_EQ(menu.highlightedItem(), 1);
    CHECK(menu.isOpen()); // Highlighted, not chosen
    menu.handleKey(keyDown(SDLK_L, 1200)); // "bl", within the time: more of the same search
    CHECK_EQ(menu.highlightedItem(), 2);
    menu.handleKey(keyDown(SDLK_B, 3000)); // A new search goes on from the next item, round the end
    CHECK_EQ(menu.highlightedItem(), 1);
    menu.handleKey(keyDown(SDLK_B, 3100)); // The same letter again: the next item starting with it
    CHECK_EQ(menu.highlightedItem(), 2);
    menu.handleKey(keyDown(SDLK_B, 3200));
    CHECK_EQ(menu.highlightedItem(), 1);
    menu.handleKey(keyDown(SDLK_C, 5000)); // Whatever the case
    CHECK_EQ(menu.highlightedItem(), 3);

    // Space is part of a name being typed
    for (const SDL_Keycode code : {SDLK_D, SDLK_A, SDLK_T, SDLK_E, SDLK_SPACE, SDLK_P}) {
        static Uint64 at = 7000;
        menu.handleKey(keyDown(code, at += 100));
    }
    CHECK_EQ(menu.highlightedItem(), 4);
    CHECK(menu.isOpen());
    menu.handleKey(keyDown(SDLK_M, 10000));
    menu.handleKey(keyDown(SDLK_Y, 10100));
    menu.handleKey(keyDown(SDLK_UNDERSCORE, 10200)); // No access key marker in a text
    CHECK_EQ(menu.highlightedItem(), 5);
    menu.handleKey(keyDown(SDLK_X, 12000)); // Nothing starts with it: the highlight stays
    CHECK_EQ(menu.highlightedItem(), 5);
    menu.handleKey(keyDown(SDLK_O, 14000)); // A disabled item isn't found
    CHECK_EQ(menu.highlightedItem(), 5);
    menu.handleKey(keyDown(SDLK_A, 16000, SDL_KMOD_LCTRL)); // Not with Ctrl
    CHECK_EQ(menu.highlightedItem(), 5);

    // Long after, Space chooses again, as Enter does
    menu.handleKey(keyDown(SDLK_SPACE, 20000));
    CHECK(!menu.isOpen());
    menu.runPendingCommands();
    CHECK_EQ(chosen, 5);

    // In a long menu the found item scrolls into view
    Long many(100);
    many.menu.items()[70]->setText("Zebra");
    CHECK(many.open());
    many.menu.handleKey(keyDown(SDLK_Z, 1000));
    CHECK_EQ(many.menu.highlightedItem(), 70);
    CHECK(many.inView(70));

    // With access keys, a letter chooses its item as before
    ContextMenu commands;
    int saved = 0;
    commands.addItem(std::make_unique<MenuItem>("_Open"));
    commands.addItem(std::make_unique<MenuItem>("_Save"))->onClick = [&saved]() { ++saved; };
    commands.addItem(std::make_unique<MenuItem>("Print")); // None of its own
    CHECK(commands.open(target, {10, 20, 0, 0}, kArea, ctx, false));
    commands.handleKey(keyDown(SDLK_P, 1000)); // Not found by typing here
    CHECK(commands.isOpen());
    CHECK_EQ(commands.highlightedItem(), -1);
    commands.handleKey(keyDown(SDLK_S, 2000));
    CHECK(!commands.isOpen());
    commands.runPendingCommands();
    CHECK_EQ(saved, 1);
}

TEST_CASE(menu_callbacks_for_the_pointer_outside_and_unused_keys) {
    Long t(3);
    std::vector<SDL_Point> outside;
    std::vector<SDL_Keycode> unused;
    bool take = false;
    t.menu.onPointerOutside = [&](int x, int y) {
        outside.push_back({x, y});
        return take;
    };
    t.menu.onUnusedKey = [&](const SDL_KeyboardEvent& key) {
        unused.push_back(key.key);
        return true;
    };
    t.menu.handleEvent(motion(300, 200)); // Closed: nothing
    CHECK(outside.empty());
    CHECK(t.open());
    const SDL_Rect first = t.item(0);

    t.menu.handleEvent(motion(first.x + 5, first.y + 5)); // Over the menu: its own
    CHECK(outside.empty());
    CHECK_EQ(t.menu.highlightedItem(), 0);
    t.menu.handleEvent(motion(300, 200));
    CHECK_EQ(outside.size(), size_t{1});
    if (!outside.empty()) CHECK_EQ(outside[0].x, 300);
    CHECK_EQ(t.menu.highlightedItem(), -1); // Not taken: leaving the menu clears the highlight as ever
    t.menu.handleEvent(motion(first.x + 5, first.y + 5));
    take = true;
    t.menu.handleEvent(motion(300, 210)); // Taken: the menu is left as the callback left it
    CHECK_EQ(outside.size(), size_t{2});
    CHECK_EQ(t.menu.highlightedItem(), 0);

    // Keys the menu uses don't reach the callback; Left, Right and others do
    t.keys(SDLK_DOWN);
    t.keys(SDLK_HOME);
    t.keys(SDLK_PAGEDOWN);
    CHECK(unused.empty());
    t.keys(SDLK_LEFT);
    t.keys(SDLK_RIGHT);
    t.keys(SDLK_TAB);
    CHECK_EQ(unused.size(), size_t{3});
    if (unused.size() == 3) {
        CHECK_EQ(unused[0], static_cast<SDL_Keycode>(SDLK_LEFT));
        CHECK_EQ(unused[1], static_cast<SDL_Keycode>(SDLK_RIGHT));
    }
    CHECK(t.menu.isOpen());
    t.keys(SDLK_ESCAPE); // Closes the menu, as ever
    CHECK(!t.menu.isOpen());
    CHECK_EQ(unused.size(), size_t{3});

    // The callback may open the menu elsewhere from inside the event
    CHECK(t.open());
    t.menu.onPointerOutside = [&t](int x, int) {
        t.menu.open(t.target, {x, 50, 0, 0}, kArea, t.ctx, false);
        return true;
    };
    CHECK(t.menu.handleEvent(motion(200, 250)));
    CHECK(t.menu.isOpen());
    CHECK_EQ(t.rect().x, 200);
}

TEST_CASE(menu_bar_dropdown_taller_than_its_area_scrolls) {
    MenuBar bar;
    MenuItem* go = bar.addMenu(std::make_unique<MenuItem>("_Go"));
    bar.addMenu(std::make_unique<MenuItem>("_Help"))->addItem(std::make_unique<MenuItem>("_About"));
    int picked = -1;
    for (int i = 0; i < 60; ++i) {
        MenuItem* item = go->addItem(std::make_unique<MenuItem>(""));
        item->setText("Place " + std::to_string(i));
        item->onClick = [&picked, i]() { picked = i; };
    }
    velo::layoutTree(bar, {0, 100, 400, 28}, fakeMetrics());

    // Without an area, as when drawn inside the window: all of it, below the bar
    bar.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_DOWN, go->bounds.x + 5, 110));
    CHECK(bar.isOpen());
    CHECK_EQ(bar.openDropdown()->y, 128);
    CHECK_EQ(bar.openDropdown()->h, 60 * kItem + 10);
    CHECK_EQ(bar.maxScrollOffset(), 0);
    bar.close();

    // With one: cut to the room below the bar, the roomier side
    bar.setDropdownArea({0, 0, 400, 500});
    bar.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_DOWN, go->bounds.x + 5, 110));
    bar.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_UP, go->bounds.x + 5, 110));
    CHECK(bar.isOpen());
    CHECK_EQ(bar.openDropdown()->y, 128);
    CHECK_EQ(bar.openDropdown()->h, 500 - 128);
    CHECK_EQ(bar.maxScrollOffset(), 60 * kItem + 10 - (500 - 128));
    CHECK_EQ(bar.scrollOffset(), 0);

    CHECK(bar.handleEvent(wheelAt(-1, 50, 300)));
    CHECK_EQ(bar.scrollOffset(), 3 * kItem);
    SDL_Event end{};
    end.type    = SDL_EVENT_KEY_DOWN;
    end.key.key = SDLK_END;
    bar.handleEvent(end);
    CHECK_EQ(bar.highlightedItem(), 59);
    CHECK_EQ(bar.scrollOffset(), bar.maxScrollOffset());
    const SDL_Rect last = go->items()[59]->bounds;
    CHECK_EQ(last.y + last.h, 500 - kBorder - kPad);
    SDL_Event letter = end; // No access keys in it: typing finds a place
    letter.key.key       = SDLK_P;
    letter.key.timestamp = Uint64{5} * 1000000000;
    bar.handleEvent(letter);
    CHECK_EQ(bar.highlightedItem(), 0);
    CHECK_EQ(bar.scrollOffset(), 0);

    // The arrow at the bottom, then a click on an item
    bar.handleEvent(motion(50, 500 - kBorder - 4));
    const Uint64 due = bar.nextTick();
    CHECK(due != 0);
    CHECK(bar.tick(due));
    CHECK_EQ(bar.scrollOffset(), kItem);
    const SDL_Rect fifth = go->items()[5]->bounds;
    bar.handleEvent(motion(50, fifth.y + 5));
    bar.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, fifth.y + 5));
    bar.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_UP, 50, fifth.y + 5));
    CHECK(!bar.isOpen());
    bar.runPendingCommands();
    CHECK_EQ(picked, 5);

    // Hovering the other header while scrolled switches, and coming back starts at the top
    bar.handleEvent(button(SDL_EVENT_MOUSE_BUTTON_DOWN, go->bounds.x + 5, 110));
    bar.handleEvent(wheelAt(-5));
    CHECK(bar.scrollOffset() > 0);
    bar.handleEvent(motion(bar.menus()[1]->bounds.x + 5, 110));
    CHECK_EQ(bar.openIndex(), 1);
    CHECK_EQ(bar.maxScrollOffset(), 0);
    bar.handleEvent(motion(go->bounds.x + 5, 110));
    CHECK_EQ(bar.openIndex(), 0);
    CHECK_EQ(bar.scrollOffset(), 0);
}

// --- In a window ---

namespace {

constexpr const char* kWindow = R"(
    <Window title="Long menus" width="420" height="360">
        <StackPanel padding="10">
            <Button id="btn" text="Places" halign="left">
                <ContextMenu id="places" />
            </Button>
        </StackPanel>
    </Window>)";

struct WindowFixture {
    AppFixture f;
    Window& window    = f.app.createWindow(kWindow);
    Widget* button    = window.getById<Widget>("btn");
    ContextMenu* menu = window.getById<ContextMenu>("places");
    int chosen        = -1;

    void run() { f.app.processEvents(); }
    void keys(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        tap(window, code, mod);
        run();
    }
    std::unique_ptr<MenuItem> place(int index, const std::string& name) {
        auto item = std::make_unique<MenuItem>("");
        item->setText(name);
        item->onClick = [this, index]() { chosen = index; };
        return item;
    }
    void fill(int count) {
        std::vector<std::unique_ptr<MenuItem>> items;
        items.reserve(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i) items.push_back(place(i, "Folder " + std::to_string(i)));
        menu->setItems(std::move(items));
    }
    SDL_Rect item(int index) const { return menu->items()[static_cast<size_t>(index)]->bounds; }
};

} // namespace

TEST_CASE(menu_of_20000_items_opens_at_once_and_scrolls_to_its_end) {
    WindowFixture t;
    constexpr int kCount = 20000;
    t.menu->onOpening = [&t](Widget&) {
        t.menu->clearItems();
        for (int i = 0; i < kCount; ++i) t.menu->addItem(t.place(i, "Folder " + std::to_string(i)));
    };

    // Filled, opened and drawn in a fraction of the time measuring them all
    // would take (some 100 ms here), let alone drawing them all
    const Uint64 before = SDL_GetTicks();
    CHECK(t.window.showContextMenu(*t.button));
    t.run();
    const Uint64 took = SDL_GetTicks() - before;
    CHECK(took < 400);
    CHECK(t.window.openContextMenu() == t.menu);
    CHECK_EQ(t.menu->items().size(), size_t{kCount});

    // Cut to the window, where menus go on this driver, and scrolling
    int w = 0, h = 0;
    SDL_GetWindowSize(t.window.sdlWindow(), &w, &h);
    const SDL_Rect box = *t.menu->openRect();
    CHECK(box.y >= 0 && box.y + box.h <= h);
    CHECK(box.h > 100);
    CHECK(t.menu->maxScrollOffset() > 500000);
    CHECK_EQ(t.menu->scrollOffset(), 0);

    // The wheel, all the way
    mouseMove(t.window, box.x + 40, box.y + box.h / 2);
    t.run();
    const int under = t.menu->highlightedItem();
    CHECK(under > 0);
    wheelAt(t.window, -1, box.x + 40, box.y + box.h / 2);

    t.run();
    CHECK(t.menu->scrollOffset() > 0);
    CHECK_EQ(t.menu->highlightedItem(), under + MenuLevels::kWheelItems); // What scrolled under the pointer
    for (int i = 0; i < 100 && t.menu->scrollOffset() < t.menu->maxScrollOffset(); ++i) {
        wheel(t.window, -500);
        t.run();
    }
    CHECK_EQ(t.menu->scrollOffset(), t.menu->maxScrollOffset());
    const SDL_Rect last = t.item(kCount - 1);
    CHECK(last.y > box.y && last.y + last.h < box.y + box.h); // The last item shows
    wheel(t.window, 100000);
    t.run();
    CHECK_EQ(t.menu->scrollOffset(), 0);

    // End and Home, and a click on the last item
    t.keys(SDLK_END);
    CHECK_EQ(t.menu->highlightedItem(), kCount - 1);
    CHECK_EQ(t.menu->scrollOffset(), t.menu->maxScrollOffset());
    t.keys(SDLK_HOME);
    CHECK_EQ(t.menu->highlightedItem(), 0);
    CHECK_EQ(t.menu->scrollOffset(), 0);
    t.keys(SDLK_PAGEDOWN);
    CHECK(t.menu->highlightedItem() > 3);
    t.keys(SDLK_END);
    const SDL_Rect at = t.item(kCount - 1);
    click(t.window, at.x + 20, at.y + at.h / 2);
    t.run();
    CHECK(t.window.openContextMenu() == nullptr);
    CHECK_EQ(t.chosen, kCount - 1);

    // Typing a name finds it among them all
    CHECK(t.window.showContextMenu(*t.button));
    t.run();
    for (const SDL_Keycode code : {SDLK_F, SDLK_O, SDLK_L, SDLK_D, SDLK_E, SDLK_R, SDLK_SPACE, SDLK_1, SDLK_9, SDLK_9,
                                   SDLK_9, SDLK_9}) {
        press(t.window, code);
    }
    t.run();
    CHECK_EQ(t.menu->highlightedItem(), 19999);
    const SDL_Rect found = t.item(19999);
    CHECK(found.y >= box.y && found.y + found.h <= box.y + box.h);
}

TEST_CASE(menu_measures_the_rest_of_a_long_menu_while_it_is_open) {
    WindowFixture t;
    constexpr int kCount = 5000;
    t.menu->onOpening = [&t](Widget&) {
        t.menu->clearItems();
        for (int i = 0; i < kCount; ++i) t.menu->addItem(t.place(i, "Folder " + std::to_string(i)));
        // Far down, a name much wider than the first ones
        t.menu->items()[4000]->setText("A folder with a name much, much wider than any of the folders before it");
    };
    CHECK(t.window.showContextMenu(*t.button));
    const int narrow = t.menu->openRect()->w; // From the first items alone
    CHECK(t.menu->nextTick() != 0);           // More to measure

    // A batch with each frame; it widens once the wide one is reached
    int frames = 0;
    for (; frames < 50 && t.menu->nextTick() != 0; ++frames) t.run();
    CHECK(frames >= 3 && frames < 50);
    CHECK(t.menu->openRect()->w > narrow + 100);
    CHECK(t.window.openContextMenu() == t.menu);
    const int wide = t.menu->openRect()->w;

    // Replaced while open, as when a worker thread has read the folder: the
    // menu stays, at its top, sized for the new items
    t.keys(SDLK_END);
    CHECK(t.menu->scrollOffset() > 0);
    t.fill(40);
    t.run();
    CHECK(t.window.openContextMenu() == t.menu);
    CHECK_EQ(t.menu->items().size(), size_t{40});
    CHECK_EQ(t.menu->scrollOffset(), 0);
    CHECK(t.menu->openRect()->w < wide);
    CHECK_EQ(t.menu->nextTick(), Uint64{0}); // Nothing left to measure

    t.keys(SDLK_DOWN);
    t.keys(SDLK_RETURN);
    CHECK_EQ(t.chosen, 0);
}

TEST_CASE(menu_submenu_of_an_item_far_down_a_long_menu_opens_measured) {
    WindowFixture t;
    for (int i = 0; i < 700; ++i) t.menu->addItem(t.place(i, "Folder " + std::to_string(i)));
    MenuItem* deep = t.menu->items()[650].get();
    for (int i = 0; i < 3; ++i) deep->addItem(t.place(1000 + i, "Inside " + std::to_string(i)));
    CHECK(t.window.showContextMenu(*t.button));
    t.run();
    t.keys(SDLK_END);
    for (int i = 0; i < 49; ++i) press(t.window, SDLK_UP);
    t.run();
    CHECK_EQ(t.menu->highlightedItem(), 650);
    t.keys(SDLK_RIGHT);
    CHECK_EQ(t.menu->openLevels(), 2);
    const SDL_Rect* sub = t.menu->levelRect(1);
    CHECK(sub != nullptr);
    if (!sub) return;
    CHECK(sub->w >= 160); // Measured although its item was past those measured at first
    CHECK(sub->h > 3 * 20);
    CHECK_EQ(t.menu->highlightedItem(1), 0);
    t.keys(SDLK_DOWN);
    t.keys(SDLK_RETURN);
    CHECK_EQ(t.chosen, 1001);
}

TEST_CASE(menu_long_and_bold_renders_in_every_theme) {
    WindowFixture t;
    t.fill(300);
    t.menu->items()[2]->setBold(true);
    t.menu->items()[5]->setShortcut("Ctrl+5");
    t.menu->insertItem(7, MenuItem::separator());
    CHECK(t.window.showContextMenu(*t.button));
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        t.f.app.setTheme(theme);
        t.run();
        wheel(t.window, -7); // Both arrows show
        t.run();
        const SDL_Rect* box = t.menu->openRect();
        mouseMove(t.window, box->x + 30, box->y + box->h - 5); // On the arrow at the bottom
        t.run();
        t.keys(SDLK_HOME);
    }
    CHECK(t.window.openContextMenu() == t.menu);
    t.f.app.setScaleFactor(1.5f); // Closes it: its place was for the old scale
    t.run();
    CHECK(t.window.showContextMenu(*t.button));
    t.run();
    CHECK_EQ(t.item(1).h, 42);
    t.keys(SDLK_END);
    CHECK_EQ(t.menu->scrollOffset(), t.menu->maxScrollOffset());
}
