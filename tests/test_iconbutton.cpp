// Icon buttons: markup (icon files, errors), size and alignment, clicks and
// keys, checkable buttons and exclusive groups, then in windows (on SDL's
// offscreen video driver) a group's single tab stop, the arrow keys and drawing
// in every theme.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/IconButton.h>

#include <check.h>
#include <sdl_events.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using velo::IconButton;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

velo::LayoutContext fakeMetrics() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * 8, 16}; };
    return ctx;
}

// An SVG icon in the temp directory for the markup to load, removed afterwards
struct IconFile {
    std::string path = (std::filesystem::temp_directory_path() / "velo_test_icon.svg").generic_string();

    IconFile() {
        std::ofstream(path) << R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">)"
                               R"(<path d="M2 2h12v12H2z" fill="currentColor" /></svg>)";
    }
    ~IconFile() { std::remove(path.c_str()); }
};

std::string toolbar(const IconFile& icon) {
    return R"(<Window title="Toolbar">
        <StackPanel orientation="horizontal" padding="0" spacing="0" height="40">
            <IconButton id="bold" icon=")" + icon.path + R"(" checkable="true" monochrome="true" />
            <IconButton id="single" icon=")" + icon.path + R"(" group="view" />
            <IconButton id="double" icon=")" + icon.path + R"(" group="view" checked="true" />
            <IconButton id="wide" icon=")" + icon.path + R"(" group="view" iconsize="24" />
            <IconButton id="plain" />
        </StackPanel>
    </Window>)";
}

velo::UIDocument layOut(const std::string& markup) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(markup);
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeMetrics());
    return doc;
}

void clickOn(Widget& widget) {
    SDL_Event e{};
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x      = static_cast<float>(widget.bounds.x + widget.bounds.w / 2);
    e.button.y      = static_cast<float>(widget.bounds.y + widget.bounds.h / 2);
    e.type          = SDL_EVENT_MOUSE_BUTTON_DOWN;
    widget.handleEvent(e);
    e.type = SDL_EVENT_MOUSE_BUTTON_UP;
    widget.handleEvent(e);
}

bool keyTo(Widget& widget, SDL_Keycode code, bool down = true) {
    SDL_KeyboardEvent e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key  = code;
    e.down = down;
    return widget.handleKey(e);
}

std::string markupError(const std::string& markup) {
    try {
        velo::UIFactory::loadFromMarkup(markup);
    } catch (const velo::MarkupError& e) {
        return e.what();
    }
    return "none";
}

} // namespace

TEST_CASE(icon_buttons_are_built_from_markup_and_share_their_icon) {
    IconFile icon;
    velo::UIDocument doc = layOut(toolbar(icon));
    auto* bold   = doc.getById<IconButton>("bold");
    auto* single = doc.getById<IconButton>("single");
    auto* wide   = doc.getById<IconButton>("wide");
    auto* plain  = doc.getById<IconButton>("plain");
    CHECK(bold && single && wide && plain);
    if (!bold || !single || !wide || !plain) return;
    CHECK(bold->icon() != nullptr);
    CHECK(bold->icon() == single->icon()); // Loaded once
    CHECK(bold->isMonochrome());
    CHECK(!single->isMonochrome());
    CHECK(bold->isCheckable());
    CHECK(!bold->isChecked());
    CHECK(single->isCheckable()); // Implied by the group
    CHECK_EQ(single->group, std::string("view"));
    CHECK(doc.getById<IconButton>("double")->isChecked());
    CHECK(plain->icon() == nullptr);
    CHECK(!plain->isCheckable());
    CHECK(bold->acceptsFocus());
}

TEST_CASE(icon_button_markup_reports_icons_that_dont_load) {
    const std::string error = markupError(R"(<Window><IconButton icon="no/such/icon.svg" /></Window>)");
    CHECK(error.find("invalid icon=\"no/such/icon.svg\" on <IconButton>") != std::string::npos);
    CHECK(error.find("line 1") != std::string::npos);
    CHECK(markupError(R"(<Window><IconButton iconsize="0" /></Window>)").find("iconsize") != std::string::npos);
    CHECK(markupError(R"(<Window><IconButton text="Bold" /></Window>)").find("unknown attribute 'text'") !=
          std::string::npos);
}

TEST_CASE(icon_button_is_its_icon_plus_padding_and_centered_vertically) {
    IconFile icon;
    velo::UIDocument doc = layOut(toolbar(icon));
    auto* bold = doc.getById<IconButton>("bold");
    auto* wide = doc.getById<IconButton>("wide");
    const int side = IconButton::kIconSize + IconButton::kPadding * 2;
    CHECK_EQ(bold->bounds.w, side);
    CHECK_EQ(bold->bounds.h, side);
    CHECK_EQ(bold->bounds.y, (40 - side) / 2); // Not stretched to the panel's height
    CHECK_EQ(wide->bounds.w, 24 + IconButton::kPadding * 2);

    // Scaled with the window
    IconButton scaled;
    velo::LayoutContext ctx = fakeMetrics();
    ctx.scale               = 1.5f;
    CHECK_EQ(scaled.measure(ctx).x, 36);
}

TEST_CASE(icon_button_click_space_and_enter_call_on_click) {
    IconButton button;
    int clicks     = 0;
    button.onClick = [&]() { ++clicks; };
    velo::layoutTree(button, {0, 0, 100, 100}, fakeMetrics());
    clickOn(button);
    CHECK_EQ(clicks, 1);
    CHECK(keyTo(button, SDLK_SPACE));
    CHECK_EQ(clicks, 1); // On release
    CHECK(keyTo(button, SDLK_SPACE, false));
    CHECK_EQ(clicks, 2);
    CHECK(keyTo(button, SDLK_RETURN));
    CHECK_EQ(clicks, 3);
    CHECK(!keyTo(button, SDLK_RIGHT)); // No group: the arrows go on
    CHECK(!button.isChecked());        // Not checkable
}

TEST_CASE(checkable_icon_button_toggles_before_on_click) {
    IconFile icon;
    velo::UIDocument doc = layOut(toolbar(icon));
    auto* bold    = doc.getById<IconButton>("bold");
    bool seen     = false;
    bold->onClick = [&]() { seen = bold->isChecked(); };
    clickOn(*bold);
    CHECK(bold->isChecked());
    CHECK(seen);
    clickOn(*bold);
    CHECK(!bold->isChecked());
    CHECK(!seen);
}

TEST_CASE(icon_button_group_is_exclusive) {
    IconFile icon;
    velo::UIDocument doc = layOut(toolbar(icon));
    auto* single = doc.getById<IconButton>("single");
    auto* dbl    = doc.getById<IconButton>("double");
    auto* wide   = doc.getById<IconButton>("wide");
    auto* bold   = doc.getById<IconButton>("bold");
    int clicks   = 0;
    for (IconButton* b : {single, dbl, wide}) b->onClick = [&]() { ++clicks; };
    CHECK_EQ(single->groupMembers().size(), size_t(3));
    CHECK_EQ(bold->groupMembers().size(), size_t(1));

    clickOn(*single);
    CHECK(single->isChecked());
    CHECK(!dbl->isChecked());
    CHECK_EQ(clicks, 1);
    clickOn(*single); // Already checked: nothing happens
    CHECK(single->isChecked());
    CHECK_EQ(clicks, 1);

    wide->setChecked(true); // From code too, without onClick
    CHECK(!single->isChecked());
    CHECK_EQ(clicks, 1);
    bold->setChecked(true); // Not in the group
    CHECK(wide->isChecked());
}

TEST_CASE(icon_button_group_is_one_tab_stop_with_arrow_keys) {
    IconFile icon;
    AppFixture f;
    Window& window = f.app.createWindow(toolbar(icon));
    auto* bold   = window.getById<IconButton>("bold");
    auto* single = window.getById<IconButton>("single");
    auto* dbl    = window.getById<IconButton>("double");
    auto* wide   = window.getById<IconButton>("wide");
    auto* plain  = window.getById<IconButton>("plain");
    CHECK(!single->inTabOrder());
    CHECK(dbl->inTabOrder());
    CHECK(!wide->inTabOrder());

    // Tab: bold, the group's checked button, plain
    for (IconButton* expected : {bold, dbl, plain}) {
        tap(window, SDLK_TAB);
        f.app.processEvents();
        CHECK(window.focusedWidget() == expected);
    }

    window.setFocus(dbl);
    tap(window, SDLK_RIGHT);
    f.app.processEvents();
    CHECK(window.focusedWidget() == wide);
    CHECK(wide->isChecked());
    CHECK(!dbl->isChecked());
    tap(window, SDLK_RIGHT); // Wraps around
    f.app.processEvents();
    CHECK(window.focusedWidget() == single);
    CHECK(single->isChecked());

    // A disabled button is skipped
    dbl->setEnabled(false);
    tap(window, SDLK_RIGHT);
    f.app.processEvents();
    CHECK(window.focusedWidget() == wide);
}

TEST_CASE(icon_buttons_render_in_every_theme) {
    IconFile icon;
    AppFixture f;
    Window& window = f.app.createWindow(toolbar(icon));
    window.getById<IconButton>("bold")->setChecked(true);
    window.getById<IconButton>("single")->setEnabled(false);
    tap(window, SDLK_TAB); // Focus ring
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        f.app.setTheme(theme);
        f.app.processEvents(); // Draws without crashing
    }
    CHECK(window.isOpen());
}
