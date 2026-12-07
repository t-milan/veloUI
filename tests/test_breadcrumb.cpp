// Breadcrumb bars: markup and its errors, the crumbs' layout, the overflow
// button as the bar narrows, then in windows (on SDL's offscreen "dummy" video
// driver) clicks, the chevrons' menus, editing the path, the keys, the context
// menu and drawing in every theme.
#include <velo/Application.h>
#include <velo/BreadcrumbBar.h>
#include <velo/Document.h>
#include <velo/TextBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace sdltest;
using velo::BreadcrumbBar;
using velo::ContextMenu;
using velo::Crumb;
using velo::MenuItem;
using velo::Widget;
using velo::Window;

namespace {

constexpr int kChar = 8; // The fake metrics' character width

velo::LayoutContext fakeMetrics() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kChar, 16}; };
    return ctx;
}

std::vector<Crumb> path(std::initializer_list<const char*> names) {
    std::vector<Crumb> crumbs;
    for (const char* name : names) crumbs.push_back({name, nullptr, true});
    return crumbs;
}

// A bar on its own, laid out width wide with the fake metrics
struct Bare {
    BreadcrumbBar bar;

    explicit Bare(std::vector<Crumb> crumbs, int width = 600) {
        bar.setCrumbs(std::move(crumbs));
        layOut(width);
    }
    void layOut(int width) { velo::layoutTree(bar, {10, 20, width, 32}, fakeMetrics()); }
};

// A part's rect by value: CHECK_EQ binds references, and a field read through a
// temporary optional's -> would dangle
SDL_Rect rectOf(const std::optional<SDL_Rect>& rect) { return rect.value_or(SDL_Rect{-1, -1, 0, 0}); }

// What a crumb of text takes: its text and the padding on each side
int crumbWidth(const char* text) { return static_cast<int>(std::string(text).size()) * kChar + BreadcrumbBar::kCrumbPadding * 2; }

constexpr const char* kMarkup = R"(
    <Window title="Crumbs" width="640" height="300">
        <Grid rows="auto,auto,*" columns="*,auto" padding="8" spacing="8">
            <BreadcrumbBar id="address" edittext="C:\Users\tom\Documents">
                <ContextMenu id="barMenu">
                    <MenuItem id="copy" header="_Copy address" />
                </ContextMenu>
            </BreadcrumbBar>
            <Button id="go" text="Go" column="1" width="60" height="32" />
            <TextBox id="other" row="1" />
            <Label id="blank" row="2" text="Nothing here takes the focus" />
        </Grid>
    </Window>)";

struct Fixture {
    AppFixture f;
    Window& window     = f.app.createWindow(kMarkup);
    BreadcrumbBar* bar = window.getById<BreadcrumbBar>("address");
    std::vector<size_t> clicked;
    std::vector<size_t> opened;      // The crumbs whose menus were filled
    std::vector<std::string> chosen; // Menu items clicked
    std::vector<std::string> submitted;
    int cancelled = 0;
    int folders   = 3; // Items onCrumbMenuOpening adds

    Fixture() {
        bar->setCrumbs(path({"C:", "Users", "tom", "Documents"}));
        bar->onCrumbClicked     = [this](size_t index) { clicked.push_back(index); };
        bar->onCrumbMenuOpening = [this](size_t index, ContextMenu& menu) {
            opened.push_back(index);
            for (int i = 0; i < folders; ++i) menu.addItem(folder(bar->crumbs()[index].text + " " + std::to_string(i)));
        };
        bar->onEditSubmitted = [this](const std::string& text) { submitted.push_back(text); };
        bar->onEditCancelled = [this]() { ++cancelled; };
        run();
    }

    std::unique_ptr<MenuItem> folder(const std::string& name) {
        auto item = std::make_unique<MenuItem>("");
        item->setText(name);
        item->onClick = [this, name]() { chosen.push_back(name); };
        return item;
    }

    void run() { f.app.processEvents(); }
    ContextMenu* open() const { return window.openContextMenu(); }
    static SDL_Point center(const SDL_Rect& r) { return {r.x + r.w / 2, r.y + r.h / 2}; }
    SDL_Point crumb(size_t index) const { return center(bar->crumbRect(index).value_or(SDL_Rect{-50, -50, 0, 0})); }
    SDL_Point chevron(size_t index) const { return center(bar->chevronRect(index).value_or(SDL_Rect{-50, -50, 0, 0})); }
    SDL_Point emptyRoom() const { return {bar->bounds.x + bar->bounds.w - 10, bar->bounds.y + bar->bounds.h / 2}; }
    void clickAt(SDL_Point at) {
        click(window, at.x, at.y);
        run();
    }
    void pressAt(SDL_Point at) {
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
        run();
    }
    void releaseAt(SDL_Point at) {
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y);
        run();
    }
    void moveTo(SDL_Point at) {
        mouseMove(window, at.x, at.y);
        run();
    }
    void keys(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        tap(window, code, mod);
        run();
    }
    void resize(int width) {
        SDL_SetWindowSize(window.sdlWindow(), width, 300);
        windowEvent(window, SDL_EVENT_WINDOW_RESIZED);
        run();
    }
    std::string menuText(size_t index) const { return bar->dropdownMenu()->items()[index]->getText(); }
    std::vector<std::string> menuTexts() const {

        std::vector<std::string> texts;
        for (const auto& item : bar->dropdownMenu()->items()) texts.push_back(item->getText());
        return texts;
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

TEST_CASE(breadcrumb_markup_builds_the_bar_and_its_crumbs) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <BreadcrumbBar id="address" edittext="C:\Users" monochromeicons="true" tooltip="Address">
                <Crumb text="C:" />
                <Crumb text="Users" hasmenu="false" />
                <ContextMenu id="menu"><MenuItem header="_Copy address" /></ContextMenu>
            </BreadcrumbBar>
        </Window>)");
    auto* bar = doc.getById<BreadcrumbBar>("address");
    CHECK(bar != nullptr);
    if (!bar) return;
    CHECK_EQ(bar->crumbs().size(), size_t{2});
    CHECK_EQ(bar->crumbs()[0].text, std::string("C:"));
    CHECK(bar->crumbs()[0].hasMenu);
    CHECK(!bar->crumbs()[1].hasMenu);
    CHECK_EQ(bar->editText(), std::string("C:\\Users"));
    CHECK(bar->monochromeIcons());
    CHECK(bar->contextMenu() == doc.getById<ContextMenu>("menu"));
    CHECK(bar->dropdownMenu() != nullptr);
    CHECK(bar->dropdownMenu() != bar->contextMenu());
    CHECK(!bar->isEditing());
    CHECK(bar->editBox() != nullptr);
    CHECK(bar->acceptsFocus());

    const auto has = [](const std::string& error, const char* text) { return error.find(text) != std::string::npos; };
    CHECK(has(markupError(R"(<Window><BreadcrumbBar><Label /></BreadcrumbBar></Window>)"),
              "<BreadcrumbBar> can contain only <Crumb>s and a <ContextMenu>, found <Label>"));
    CHECK(has(markupError(R"(<Window><StackPanel><Crumb text="C:" /></StackPanel></Window>)"),
              "<Crumb> must be inside a <BreadcrumbBar>"));
    CHECK(has(markupError(R"(<Window><BreadcrumbBar><Crumb name="C:" /></BreadcrumbBar></Window>)"),
              "unknown attribute 'name' on <Crumb>"));
    CHECK(has(markupError(R"(<Window><BreadcrumbBar><Crumb text="C:" icon="no-such.svg" /></BreadcrumbBar></Window>)"),
              "invalid icon=\"no-such.svg\" on <Crumb>"));
    CHECK(has(markupError(R"(<Window><BreadcrumbBar crumbs="C:" /></Window>)"), "unknown attribute 'crumbs'"));
}

TEST_CASE(breadcrumb_crumbs_lay_out_left_to_right_with_their_chevrons) {
    Bare t(path({"C:", "Users", "tom"}));
    BreadcrumbBar& bar = t.bar;
    CHECK_EQ(bar.bounds.h, 32); // As tall as a text box
    CHECK_EQ(bar.overflowCount(), size_t{0});
    CHECK(!bar.overflowRect());

    // Inside the border, each crumb followed by its chevron
    int x = bar.bounds.x + 1 + 2;
    for (size_t i = 0; i < 3; ++i) {
        const auto crumb = bar.crumbRect(i), chevron = bar.chevronRect(i);
        CHECK(crumb.has_value());
        CHECK(chevron.has_value());
        if (!crumb || !chevron) return;
        CHECK_EQ(crumb->x, x);
        CHECK_EQ(crumb->w, crumbWidth(bar.crumbs()[i].text.c_str()));
        CHECK_EQ(crumb->y, bar.bounds.y + 1);
        CHECK_EQ(crumb->h, 30);
        CHECK_EQ(chevron->x, crumb->x + crumb->w);
        CHECK_EQ(chevron->w, BreadcrumbBar::kChevronWidth);
        CHECK(!bar.isCrumbCut(i));
        x = chevron->x + chevron->w;
    }
    CHECK(!bar.crumbRect(3));
    CHECK(!bar.chevronRect(3));

    CHECK(bar.crumbAt(rectOf(bar.crumbRect(1)).x + 2, 30) == std::optional<size_t>(1));
    CHECK(!bar.crumbAt(rectOf(bar.chevronRect(1)).x + 2, 30)); // A chevron isn't its crumb
    CHECK(!bar.crumbAt(bar.bounds.x + bar.bounds.w - 5, 30));
    CHECK(!bar.crumbAt(0, 0));

    // A crumb without a menu: a separator that is no button, and after the last crumb, nothing
    std::vector<Crumb> crumbs = path({"This PC", "C:", "Users"});
    crumbs[0].hasMenu = false;
    crumbs[2].hasMenu = false;
    bar.setCrumbs(std::move(crumbs));
    t.layOut(600);
    CHECK(!bar.chevronRect(0));
    CHECK(bar.chevronRect(1).has_value());
    CHECK(!bar.chevronRect(2));
    CHECK_EQ(rectOf(bar.crumbRect(1)).x, rectOf(bar.crumbRect(0)).x + rectOf(bar.crumbRect(0)).w + BreadcrumbBar::kChevronWidth); // Room for the separator
    CHECK_EQ(rectOf(bar.crumbRect(2)).x, rectOf(bar.chevronRect(1)).x + BreadcrumbBar::kChevronWidth);

    bar.setCrumbs({});
    t.layOut(600);
    CHECK(!bar.crumbRect(0));
    CHECK(!bar.overflowRect());
}

TEST_CASE(breadcrumb_overflow_takes_crumbs_from_the_left_as_the_bar_narrows) {
    Bare t(path({"C:", "Users", "tom", "Documents"}));
    BreadcrumbBar& bar = t.bar;
    // The crumbs and their chevrons, and what the bar keeps around them:
    // borders, the inset and the empty room
    const int chevron = BreadcrumbBar::kChevronWidth;
    const int all     = crumbWidth("C:") + crumbWidth("Users") + crumbWidth("tom") + crumbWidth("Documents") + chevron * 4;
    const int around  = 2 + 2 + BreadcrumbBar::kEmptyRoom;

    t.layOut(all + around);
    CHECK_EQ(bar.overflowCount(), size_t{0});
    const SDL_Rect last = *bar.chevronRect(3);
    CHECK_EQ(last.x + last.w, bar.bounds.x + bar.bounds.w - 1 - BreadcrumbBar::kEmptyRoom); // The empty room stays

    t.layOut(all + around - 1); // A pixel short: the first crumb goes behind the overflow button
    CHECK_EQ(bar.overflowCount(), size_t{1});
    CHECK(bar.overflowRect().has_value());
    CHECK(!bar.crumbRect(0));
    CHECK(!bar.chevronRect(0));
    CHECK_EQ(rectOf(bar.overflowRect()).x, bar.bounds.x + 3);
    CHECK_EQ(rectOf(bar.overflowRect()).w, BreadcrumbBar::kOverflowWidth);
    CHECK_EQ(rectOf(bar.crumbRect(1)).x, rectOf(bar.overflowRect()).x + rectOf(bar.overflowRect()).w);

    // Narrower still, crumb by crumb; the last one always shows
    const int two = crumbWidth("tom") + crumbWidth("Documents") + chevron * 2 + BreadcrumbBar::kOverflowWidth;
    t.layOut(two + around);
    CHECK_EQ(bar.overflowCount(), size_t{2});
    t.layOut(two + around - 1);
    CHECK_EQ(bar.overflowCount(), size_t{3});
    CHECK(bar.crumbRect(3).has_value());
    CHECK(!bar.isCrumbCut(3));

    // Too narrow even for the last: its text is cut, and its chevron stays
    const int one = crumbWidth("Documents") + chevron + BreadcrumbBar::kOverflowWidth;
    t.layOut(one + around - 20);
    CHECK_EQ(bar.overflowCount(), size_t{3});
    CHECK(bar.isCrumbCut(3));
    CHECK_EQ(rectOf(bar.crumbRect(3)).w, crumbWidth("Documents") - 20);
    CHECK_EQ(rectOf(bar.chevronRect(3)).x + chevron, bar.bounds.x + bar.bounds.w - 1 - BreadcrumbBar::kEmptyRoom);
    Uint64 part = 0;
    CHECK_EQ(bar.toolTipAt(rectOf(bar.crumbRect(3)).x + 2, 30, part), std::string("Documents")); // The whole text
    CHECK(part != 0);
    CHECK_EQ(bar.toolTipAt(rectOf(bar.overflowRect()).x + 2, 30, part), std::string());
    CHECK_EQ(part, Uint64{0});

    t.layOut(60); // Next to nothing: the last crumb keeps a little
    CHECK(bar.crumbRect(3).has_value());
    CHECK_EQ(rectOf(bar.crumbRect(3)).w, BreadcrumbBar::kMinCrumbWidth);

    // And back
    bar.setToolTip("Address");
    t.layOut(all + around);
    CHECK_EQ(bar.overflowCount(), size_t{0});
    CHECK(!bar.isCrumbCut(3));
    CHECK_EQ(bar.toolTipAt(rectOf(bar.crumbRect(3)).x + 2, 30, part), std::string("Address")); // The bar's own
}

TEST_CASE(breadcrumb_single_crumb_shows_without_an_overflow_button) {
    Bare t(path({"A very long folder name indeed"}), 120);
    CHECK_EQ(t.bar.overflowCount(), size_t{0});
    CHECK(!t.bar.overflowRect());
    CHECK(t.bar.isCrumbCut(0));
    CHECK_EQ(rectOf(t.bar.crumbRect(0)).x, t.bar.bounds.x + 3);
}

TEST_CASE(breadcrumb_click_runs_the_callback_and_keeps_the_crumbs) {
    Fixture t;
    CHECK(t.bar->crumbRect(3).has_value());
    CHECK(t.bar->bounds.w > 300);
    t.clickAt(t.crumb(1));
    CHECK_EQ(t.clicked.size(), size_t{1});
    if (!t.clicked.empty()) CHECK_EQ(t.clicked[0], size_t{1});
    CHECK_EQ(t.bar->crumbs().size(), size_t{4}); // Until the app sets others
    CHECK(!t.bar->isEditing());
    CHECK(t.open() == nullptr);
    CHECK(t.window.focusedWidget() == t.bar);

    // Pressed on a crumb and released elsewhere: no click
    t.pressAt(t.crumb(2));
    t.releaseAt(t.crumb(0));
    CHECK_EQ(t.clicked.size(), size_t{1});
    t.pressAt(t.crumb(2));
    t.releaseAt(t.emptyRoom()); // Nor an edit
    CHECK_EQ(t.clicked.size(), size_t{1});
    CHECK(!t.bar->isEditing());

    // The app navigates from the callback
    t.bar->onCrumbClicked = [&t](size_t index) {
        std::vector<Crumb> crumbs(t.bar->crumbs().begin(), t.bar->crumbs().begin() + static_cast<std::ptrdiff_t>(index) + 1);
        t.bar->setCrumbs(std::move(crumbs));
    };
    t.clickAt(t.crumb(1));
    CHECK_EQ(t.bar->crumbs().size(), size_t{2});
    CHECK(!t.bar->crumbRect(2));

    // A disabled bar takes no clicks
    t.bar->onCrumbClicked = [&t](size_t index) { t.clicked.push_back(index); };
    t.bar->setEnabled(false);
    t.run();
    t.clickAt(t.crumb(0));
    t.clickAt(t.chevron(0));
    t.clickAt(t.emptyRoom());
    CHECK_EQ(t.clicked.size(), size_t{1});
    CHECK(t.open() == nullptr);
    CHECK(!t.bar->isEditing());
}

TEST_CASE(breadcrumb_overflow_menu_lists_the_hidden_crumbs_nearest_first) {
    Fixture t;
    t.resize(260);
    CHECK(t.bar->overflowCount() >= size_t{2});
    CHECK(t.bar->overflowRect().has_value());
    CHECK(t.bar->crumbRect(3).has_value());
    if (!t.bar->overflowRect()) return;
    const size_t hidden = t.bar->overflowCount();

    t.pressAt(Fixture::center(*t.bar->overflowRect()));
    CHECK(t.open() == t.bar->dropdownMenu());
    CHECK(t.bar->isOverflowMenuOpen());
    CHECK(!t.bar->openMenuCrumb());
    const std::vector<std::string> texts = t.menuTexts();
    CHECK_EQ(texts.size(), hidden);
    for (size_t i = 0; i < texts.size(); ++i) CHECK_EQ(texts[i], t.bar->crumbs()[hidden - 1 - i].text);
    CHECK(t.opened.empty()); // The app isn't asked to fill it
    if (const SDL_Rect* rect = t.open() ? t.open()->openRect() : nullptr) {
        CHECK_EQ(rect->x, rectOf(t.bar->overflowRect()).x);
        CHECK_EQ(rect->y, t.bar->bounds.y + t.bar->bounds.h);
    }
    t.releaseAt(Fixture::center(*t.bar->overflowRect()));
    CHECK(t.bar->isOverflowMenuOpen());

    // Choosing one clicks its crumb
    t.clickAt(Fixture::center(t.bar->dropdownMenu()->items()[0]->bounds));
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.clicked.size(), size_t{1});
    if (!t.clicked.empty()) CHECK_EQ(t.clicked[0], hidden - 1);

    t.resize(640);
    CHECK_EQ(t.bar->overflowCount(), size_t{0});
    CHECK(!t.bar->openOverflowMenu()); // No button, no menu
}

TEST_CASE(breadcrumb_cut_crumb_shows_its_text_as_a_tooltip) {
    Fixture t;
    t.f.app.setToolTipTimes({0, 0, 0});
    t.bar->setCrumbs(path({"C:", "A folder with quite a long name, longer than the bar"}));
    t.resize(250);
    CHECK_EQ(t.bar->overflowCount(), size_t{1});
    CHECK(t.bar->isCrumbCut(1));
    t.moveTo(t.crumb(1));
    t.run();
    CHECK(t.window.toolTipWidget() == t.bar);
    t.moveTo(Fixture::center(*t.bar->overflowRect())); // Another part: none of its own
    t.run();
    CHECK(t.window.toolTipWidget() == nullptr);
}

TEST_CASE(breadcrumb_chevron_opens_a_menu_the_app_fills) {
    Fixture t;
    const SDL_Rect chevron = *t.bar->chevronRect(1);
    t.pressAt(t.chevron(1));
    CHECK(t.open() == t.bar->dropdownMenu());
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(1));
    CHECK(!t.bar->isOverflowMenuOpen());
    CHECK_EQ(t.opened.size(), size_t{1});
    CHECK_EQ(t.menuTexts().size(), size_t{3});
    CHECK_EQ(t.menuText(0), std::string("Users 0"));
    if (const SDL_Rect* rect = t.open() ? t.open()->openRect() : nullptr) {
        CHECK_EQ(rect->x, chevron.x); // Below the bar, from the chevron's left edge
        CHECK_EQ(rect->y, t.bar->bounds.y + t.bar->bounds.h);
    }
    CHECK_EQ(t.open()->highlightedItem(), -1);
    t.releaseAt(t.chevron(1));
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(1)); // Released over the chevron: stays open

    // An item's own onClick runs
    t.clickAt(Fixture::center(t.bar->dropdownMenu()->items()[2]->bounds));
    CHECK(t.open() == nullptr);
    CHECK(!t.bar->openMenuCrumb());
    CHECK_EQ(t.chosen.size(), size_t{1});
    if (!t.chosen.empty()) CHECK_EQ(t.chosen[0], std::string("Users 2"));
    CHECK(t.clicked.empty());

    // Press, drag to an item and release picks it; the menu was emptied and filled again
    t.pressAt(t.chevron(2));
    CHECK_EQ(t.menuTexts().size(), size_t{3});
    CHECK_EQ(t.menuText(1), std::string("tom 1"));
    const SDL_Point item = Fixture::center(t.bar->dropdownMenu()->items()[1]->bounds);
    t.moveTo(item);
    t.releaseAt(item);
    CHECK_EQ(t.chosen.size(), size_t{2});
    if (t.chosen.size() == 2) CHECK_EQ(t.chosen[1], std::string("tom 1"));

    // A second press on the chevron of the open menu closes it
    t.clickAt(t.chevron(1));
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(1));
    t.clickAt(t.chevron(1));
    CHECK(t.open() == nullptr);
    CHECK(!t.bar->openMenuCrumb());
    CHECK(!t.bar->isEditing());

    // Nothing to show: it stays closed
    t.folders = 0;
    t.clickAt(t.chevron(1));
    CHECK(t.open() == nullptr);
    CHECK(!t.bar->openMenuCrumb());
    t.folders = 3;

    // From code
    CHECK(t.bar->openCrumbMenu(3));
    t.run();
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(3));
    t.bar->closeMenu();
    t.run();
    CHECK(t.open() == nullptr);
    CHECK(!t.bar->openCrumbMenu(7));
}

TEST_CASE(breadcrumb_menu_is_filled_again_while_open) {
    Fixture t;
    // "Loading..." now, the names when the worker has them
    t.bar->onCrumbMenuOpening = [](size_t, ContextMenu& menu) {
        auto loading = std::make_unique<MenuItem>("Loading...");
        loading->setEnabled(false);
        menu.addItem(std::move(loading));
    };
    t.clickAt(t.chevron(0));
    ContextMenu* menu = t.bar->dropdownMenu();
    CHECK(t.open() == menu);
    CHECK_EQ(menu->items().size(), size_t{1});
    const SDL_Rect before = *menu->openRect();

    std::vector<std::unique_ptr<MenuItem>> names;
    for (const char* name : {"Program Files", "Users", "Windows", "A folder with a name wider than the menu was"}) {
        names.push_back(t.folder(name));
    }
    names[1]->setBold(true); // The one on the path
    menu->setItems(std::move(names));
    t.run();
    CHECK(t.open() == menu); // Still open, and for the same crumb
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(0));
    CHECK_EQ(menu->items().size(), size_t{4});
    CHECK(menu->items()[1]->isBold());
    const SDL_Rect after = *menu->openRect();
    CHECK_EQ(after.x, before.x);
    CHECK_EQ(after.y, before.y);
    CHECK(after.h > before.h); // It grew to fit
    CHECK(after.w > before.w);
    CHECK_EQ(menu->highlightedItem(), -1);

    t.clickAt(Fixture::center(menu->items()[1]->bounds));
    CHECK_EQ(t.chosen.size(), size_t{1});
    if (!t.chosen.empty()) CHECK_EQ(t.chosen[0], std::string("Users"));
}

TEST_CASE(breadcrumb_hovering_and_arrow_keys_move_between_open_menus) {
    Fixture t;
    t.clickAt(t.chevron(1));
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(1));

    // Hovering a crumb changes nothing; another chevron takes the menu over
    t.moveTo(t.crumb(2));
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(1));
    t.moveTo(t.chevron(2));
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(2));
    CHECK_EQ(t.menuText(0), std::string("tom 0"));
    CHECK_EQ(t.open()->openRect()->x, rectOf(t.bar->chevronRect(2)).x);
    t.moveTo(t.chevron(2)); // Its own: nothing opens again
    CHECK_EQ(t.opened.size(), size_t{2});
    // Into the menu and back out over the bar's empty room: it stays
    t.moveTo(Fixture::center(t.bar->dropdownMenu()->items()[0]->bounds));
    CHECK_EQ(t.open()->highlightedItem(), 0);
    t.moveTo(t.emptyRoom());
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(2));

    // Right and Left go to the next and previous chevron's menu, round the ends
    t.keys(SDLK_RIGHT);
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(3));
    CHECK_EQ(t.open()->highlightedItem(), 0); // Opened by the keyboard
    t.keys(SDLK_RIGHT);
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(0));
    t.keys(SDLK_LEFT);
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(3));
    t.keys(SDLK_LEFT);
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(2));
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.open()->highlightedItem(), 1); // The menu's own keys still work
    t.keys(SDLK_RETURN);
    CHECK(t.open() == nullptr);
    CHECK_EQ(t.chosen.size(), size_t{1});
    if (!t.chosen.empty()) CHECK_EQ(t.chosen[0], std::string("tom 1"));

    // The overflow button's menu is one of them
    t.resize(260);
    const size_t first = t.bar->overflowCount();
    CHECK(first > 0 && first < 4);
    t.clickAt(t.chevron(3));
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(3));
    t.moveTo(Fixture::center(*t.bar->overflowRect()));
    CHECK(t.bar->isOverflowMenuOpen());
    t.keys(SDLK_RIGHT);
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(first));
    t.keys(SDLK_LEFT);
    CHECK(t.bar->isOverflowMenuOpen());
    t.keys(SDLK_ESCAPE);
    CHECK(t.open() == nullptr);
}

TEST_CASE(breadcrumb_set_crumbs_closes_an_open_menu) {
    Fixture t;
    t.clickAt(t.chevron(1));
    CHECK(t.open() != nullptr);
    t.bar->setCrumbs(path({"D:", "Music"}));
    t.run();
    CHECK(t.open() == nullptr);
    CHECK(!t.bar->openMenuCrumb());
    CHECK_EQ(t.bar->crumbs().size(), size_t{2});
    CHECK(t.bar->crumbRect(1).has_value());
    CHECK(!t.bar->crumbRect(2));

    // But ends no edit
    t.bar->beginEdit();
    t.run();
    t.bar->setCrumbs(path({"D:", "Music", "Albums"}));
    t.run();
    CHECK(t.bar->isEditing());
    CHECK(t.window.focusedWidget() == t.bar->editBox());
    CHECK_EQ(t.cancelled, 0);
}

TEST_CASE(breadcrumb_click_on_the_empty_room_edits_the_path) {
    Fixture t;
    velo::TextBox* box = t.bar->editBox();
    CHECK(!box->isVisible());
    t.clickAt(t.emptyRoom());
    CHECK(t.bar->isEditing());
    CHECK(box->isVisible());
    CHECK(t.window.focusedWidget() == box);
    CHECK(box->isFocused());
    CHECK_EQ(box->getText(), std::string("C:\\Users\\tom\\Documents"));
    CHECK_EQ(box->selectedText(), box->getText()); // All of it selected
    CHECK_EQ(box->bounds.x, t.bar->bounds.x);      // In the crumbs' place
    CHECK_EQ(box->bounds.w, t.bar->bounds.w);
    CHECK_EQ(box->bounds.h, t.bar->bounds.h);
    CHECK(t.clicked.empty());

    // Typing replaces the selection; clicks in the box are the box's
    typeText(t.window, "D:\\Music");
    t.run();
    CHECK_EQ(box->getText(), std::string("D:\\Music"));
    t.clickAt(t.crumb(1));
    CHECK(t.bar->isEditing());
    CHECK(t.clicked.empty());
    CHECK(!t.bar->crumbAt(t.crumb(1).x, t.crumb(1).y));

    // Enter submits and stays in the box
    t.keys(SDLK_RETURN);
    CHECK_EQ(t.submitted.size(), size_t{1});
    if (!t.submitted.empty()) CHECK_EQ(t.submitted[0], std::string("D:\\Music"));
    CHECK(t.bar->isEditing());
    CHECK(t.window.focusedWidget() == box);
    CHECK_EQ(t.cancelled, 0);

    // The app ends the edit once the path leads somewhere: no callback
    t.bar->endEdit();
    t.run();
    CHECK(!t.bar->isEditing());
    CHECK(!box->isVisible());
    CHECK(t.window.focusedWidget() == t.bar);
    CHECK_EQ(t.cancelled, 0);
    t.clickAt(t.crumb(1)); // The crumbs are back
    CHECK_EQ(t.clicked.size(), size_t{1});
}

TEST_CASE(breadcrumb_begin_edit_from_code_takes_the_edit_text) {
    Fixture t;
    velo::TextBox* box = t.bar->editBox();
    t.bar->setEditText("\\\\server\\share");
    t.bar->beginEdit(); // As the app's F4, Ctrl+L or Alt+D
    t.run();
    CHECK(t.bar->isEditing());
    CHECK(t.window.focusedWidget() == box);
    CHECK_EQ(box->getText(), std::string("\\\\server\\share"));
    CHECK_EQ(box->selectedText(), box->getText());

    // Again while editing: the typed text stays, selected again
    typeText(t.window, "C:\\Win");
    t.run();
    box->select(2, 2);
    t.bar->setEditText("elsewhere"); // For the next edit
    t.bar->beginEdit();
    CHECK_EQ(box->getText(), std::string("C:\\Win"));
    CHECK_EQ(box->selectedText(), std::string("C:\\Win"));

    // The app may refuse a path from onEditSubmitted, or accept it there
    t.bar->onEditSubmitted = [&t](const std::string& text) {
        t.submitted.push_back(text);
        if (text == "C:\\Windows") t.bar->endEdit();
    };
    t.keys(SDLK_RETURN);
    CHECK(t.bar->isEditing());
    typeText(t.window, "C:\\Windows");
    t.keys(SDLK_RETURN);
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.submitted.size(), size_t{2});
    CHECK(t.window.focusedWidget() == t.bar);
    CHECK_EQ(t.cancelled, 0);

    t.bar->beginEdit();
    CHECK_EQ(box->getText(), std::string("elsewhere"));
    t.bar->endEdit();

    // An open menu closes when the edit begins
    t.clickAt(t.chevron(0));
    CHECK(t.open() != nullptr);
    t.bar->beginEdit();
    t.run();
    CHECK(t.open() == nullptr);
    CHECK(t.bar->isEditing());
}

TEST_CASE(breadcrumb_esc_a_click_elsewhere_and_tab_cancel_the_edit) {
    Fixture t;
    velo::TextBox* box = t.bar->editBox();
    auto* other        = t.window.getById<velo::TextBox>("other");

    // Esc: the crumbs come back with the focus on the bar
    t.bar->beginEdit();
    t.run();
    typeText(t.window, "dropped");
    t.keys(SDLK_ESCAPE);
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 1);
    CHECK(t.submitted.empty());
    CHECK(t.window.focusedWidget() == t.bar);
    CHECK(t.window.focusVisible());
    t.bar->beginEdit();
    CHECK_EQ(box->getText(), std::string("C:\\Users\\tom\\Documents")); // The typed text was dropped
    t.run();

    // A click on a widget that takes the focus
    t.clickAt(Fixture::center(other->bounds));
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 2);
    CHECK(t.window.focusedWidget() == other);

    // A click where nothing takes the focus
    t.bar->beginEdit();
    t.run();
    t.clickAt(Fixture::center(t.window.getById<Widget>("blank")->bounds));
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 3);
    CHECK(t.window.focusedWidget() == t.bar);

    // Tab and Shift+Tab move on from the box, not onto the bar behind it
    t.bar->beginEdit();
    t.run();
    t.keys(SDLK_TAB);
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 4);
    CHECK(t.window.focusedWidget() == t.window.getById<Widget>("go"));
    t.bar->beginEdit();
    t.run();
    t.keys(SDLK_TAB, SDL_KMOD_LSHIFT);
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 5);
    CHECK(t.window.focusedWidget() != t.bar);
    CHECK(t.window.focusedWidget() != box);

    // The app moving the focus
    t.bar->beginEdit();
    t.run();
    t.window.setFocus(other);
    t.run();
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 6);

    // Disabling the bar
    t.bar->beginEdit();
    t.run();
    t.bar->setEnabled(false);
    t.run();
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 7);
    t.bar->setEnabled(true);
}

TEST_CASE(breadcrumb_deactivating_the_window_keeps_the_edit) {
    Fixture t;
    velo::TextBox* box = t.bar->editBox();
    t.bar->beginEdit();
    t.run();
    typeText(t.window, "C:\\Wind");
    t.run();
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK(t.bar->isEditing());
    CHECK(!box->isFocused());
    CHECK(t.window.focusedWidget() == box);
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.run();
    CHECK(t.bar->isEditing());
    CHECK(box->isFocused());
    CHECK_EQ(box->getText(), std::string("C:\\Wind"));
    CHECK_EQ(t.cancelled, 0);

    // Deactivated, and the focus moved on meanwhile: the edit is over
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    t.window.setFocus(t.window.getById<Widget>("other"));
    t.run();
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 1);
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.run();
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 1);
}

TEST_CASE(breadcrumb_edit_box_is_a_text_box_the_app_can_reach) {
    Fixture t;
    velo::TextBox* box = t.bar->editBox();
    t.bar->beginEdit();
    t.run();
    // Following a renamed folder, as the app does while the box has the focus
    box->setText("C:\\Users\\tom\\Papers");
    box->selectAll();
    CHECK_EQ(box->selectedText(), std::string("C:\\Users\\tom\\Papers"));
    CHECK(t.bar->isEditing());

    // Its keys and its menu work as everywhere
    t.keys(SDLK_HOME);
    CHECK_EQ(box->caret(), size_t{0});
    t.keys(SDLK_A, SDL_KMOD_LCTRL);
    CHECK_EQ(box->selectedText(), box->getText());
    rightClick(t.window, box->bounds.x + 20, box->bounds.y + box->bounds.h / 2);
    t.run();
    CHECK(t.open() != nullptr);
    CHECK(t.open() != t.bar->contextMenu()); // The box's own Cut, Copy, Paste
    CHECK(t.open() != t.bar->dropdownMenu());
    CHECK(t.bar->isEditing());
    t.keys(SDLK_ESCAPE); // Closes the menu, not the edit
    CHECK(t.open() == nullptr);
    CHECK(t.bar->isEditing());
    CHECK_EQ(t.cancelled, 0);

    // Removing the bar mid-edit drops the edit's callback
    auto* grid = t.bar->parent();
    std::unique_ptr<Widget> removed = grid->removeChild(*t.bar);
    t.run();
    CHECK(removed.get() == t.bar);
    CHECK(t.window.focusedWidget() != box);
    CHECK_EQ(t.cancelled, 0);
}

TEST_CASE(breadcrumb_keys_move_a_focus_ring_through_the_buttons) {
    Fixture t;
    auto* other = t.window.getById<Widget>("other");
    CHECK(t.window.setFocus(other));
    t.keys(SDLK_TAB, SDL_KMOD_LSHIFT); // other <- go <- the bar: one tab stop
    t.keys(SDLK_TAB, SDL_KMOD_LSHIFT);
    CHECK(t.window.focusedWidget() == t.bar);
    CHECK(t.window.focusVisible());

    // It starts on the last crumb: Enter clicks it
    t.keys(SDLK_RETURN);
    CHECK_EQ(t.clicked.size(), size_t{1});
    if (!t.clicked.empty()) CHECK_EQ(t.clicked.back(), size_t{3});
    t.keys(SDLK_LEFT); // The chevron before it
    t.keys(SDLK_LEFT); // The crumb before that
    t.keys(SDLK_SPACE);
    CHECK_EQ(t.clicked.size(), size_t{2});
    if (t.clicked.size() == 2) CHECK_EQ(t.clicked.back(), size_t{2});

    // Home and End; Left and Right stop at the ends
    t.keys(SDLK_HOME);
    t.keys(SDLK_LEFT);
    t.keys(SDLK_RETURN);
    CHECK_EQ(t.clicked.back(), size_t{0});
    t.keys(SDLK_END); // The last crumb's chevron
    t.keys(SDLK_RIGHT);
    t.keys(SDLK_RETURN);
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(3));
    CHECK_EQ(t.open()->highlightedItem(), 0); // As from the keyboard
    t.keys(SDLK_ESCAPE);
    CHECK(t.open() == nullptr);
    CHECK(t.window.focusedWidget() == t.bar);
    CHECK_EQ(t.clicked.size(), size_t{3});

    // A chevron opens with Space, Down and Alt+Down too
    for (const auto& [code, mod] : {std::pair<SDL_Keycode, SDL_Keymod>{SDLK_SPACE, SDL_KMOD_NONE},
                                    {SDLK_DOWN, SDL_KMOD_NONE}, {SDLK_DOWN, SDL_KMOD_LALT}}) {
        t.keys(code, mod);
        CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(3));
        t.keys(SDLK_ESCAPE);
        CHECK(t.open() == nullptr);
    }

    // On a crumb, Down opens its chevron's menu
    t.keys(SDLK_HOME);
    t.keys(SDLK_DOWN);
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(0));
    t.keys(SDLK_ESCAPE);
    t.keys(SDLK_RIGHT); // From that chevron on to the next crumb
    t.keys(SDLK_RETURN);
    CHECK_EQ(t.clicked.back(), size_t{1});

    // Up, letters and keys with Ctrl are not the bar's
    const size_t clicks = t.clicked.size();
    int unused = 0;
    t.window.onKeyDown = [&unused](const SDL_KeyboardEvent&) {
        ++unused;
        return true;
    };
    t.keys(SDLK_UP);
    t.keys(SDLK_L, SDL_KMOD_LCTRL);
    t.keys(SDLK_F4);
    CHECK_EQ(unused, 3);
    CHECK_EQ(t.clicked.size(), clicks);
    CHECK(!t.bar->isEditing());

    // With the overflow button showing, Home is on it
    t.resize(260);
    CHECK(t.bar->overflowRect().has_value());
    t.keys(SDLK_HOME);
    t.keys(SDLK_RETURN);
    CHECK(t.bar->isOverflowMenuOpen());
    t.keys(SDLK_ESCAPE);

    // Tab moves on from the bar
    t.keys(SDLK_TAB);
    CHECK(t.window.focusedWidget() == t.window.getById<Widget>("go"));
}

TEST_CASE(breadcrumb_context_menu_knows_its_crumb) {
    Fixture t;
    ContextMenu* menu = t.window.getById<ContextMenu>("barMenu");
    CHECK(!t.bar->contextCrumb());

    rightClick(t.window, t.crumb(2).x, t.crumb(2).y);
    t.run();
    CHECK(t.open() == menu);
    CHECK(menu->target() == t.bar);
    CHECK(t.bar->contextCrumb() == std::optional<size_t>(2));
    CHECK(!t.bar->openMenuCrumb()); // Not a crumb's menu
    t.keys(SDLK_ESCAPE);
    CHECK(t.bar->contextCrumb() == std::optional<size_t>(2)); // Kept for the command

    rightClick(t.window, t.chevron(1).x, t.chevron(1).y); // A crumb's chevron is its crumb's
    t.run();
    CHECK(t.open() == menu);
    CHECK(t.bar->contextCrumb() == std::optional<size_t>(1));
    t.keys(SDLK_ESCAPE);

    rightClick(t.window, t.emptyRoom().x, t.emptyRoom().y); // Beside the crumbs: none
    t.run();
    CHECK(t.open() == menu);
    CHECK(!t.bar->contextCrumb());
    CHECK(!t.bar->isEditing());
    t.keys(SDLK_ESCAPE);

    // Shift+F10: the crumb with the focus ring, the menu below it
    CHECK(t.window.setFocus(t.bar));
    t.keys(SDLK_HOME);
    t.keys(SDLK_F10, SDL_KMOD_LSHIFT);
    CHECK(t.open() == menu);
    CHECK(t.bar->contextCrumb() == std::optional<size_t>(0));
    if (t.open()) CHECK_EQ(t.open()->openRect()->x, rectOf(t.bar->crumbRect(0)).x);
}

TEST_CASE(breadcrumb_renders_in_every_theme_and_scale) {
    Fixture t;
    std::vector<Crumb> crumbs = path({"This PC", "C:", "Users"});
    crumbs[0].icon    = velo::Image::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16"><path d="M2 3h12v8H2z" fill="currentColor"/></svg>)");
    crumbs[0].hasMenu = false;
    t.bar->setCrumbs(std::move(crumbs));
    t.run();
    const int plain = rectOf(t.bar->crumbRect(1)).x;
    CHECK(rectOf(t.bar->crumbRect(0)).w > BreadcrumbBar::kIconSize + BreadcrumbBar::kCrumbPadding * 2); // Room for the icon

    CHECK(t.window.setFocus(t.bar));
    t.keys(SDLK_LEFT); // The focus ring shows
    t.moveTo(t.crumb(1));
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        t.f.app.setTheme(theme);
        t.bar->setMonochromeIcons(!t.bar->monochromeIcons());
        t.run();
        t.clickAt(t.chevron(1)); // With a menu open, the chevron pointing down
        t.run();
        t.keys(SDLK_ESCAPE);
        t.bar->setEnabled(false);
        t.run();
        t.bar->setEnabled(true);
        t.bar->beginEdit();
        t.run();
        t.bar->endEdit();
        t.run();
    }
    CHECK_EQ(rectOf(t.bar->crumbRect(1)).x, plain);

    // As tall as a text box, at 150% too, where the parts are half as large again
    auto* other = t.window.getById<Widget>("other");
    CHECK_EQ(t.bar->bounds.h, other->bounds.h);
    t.f.app.setScaleFactor(1.5f);
    t.run();
    CHECK_EQ(t.bar->bounds.h, other->bounds.h);
    CHECK_EQ(rectOf(t.bar->chevronRect(1)).w, 24);

    t.resize(300);
    CHECK(t.bar->overflowRect().has_value());
    if (t.bar->overflowRect()) CHECK_EQ(rectOf(t.bar->overflowRect()).w, 33);
    t.clickAt(t.chevron(2));
    CHECK(t.bar->openMenuCrumb() == std::optional<size_t>(2));
    if (t.open()) CHECK_EQ(t.open()->openRect()->y, t.bar->bounds.y + t.bar->bounds.h);
}
