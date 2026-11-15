// Menu item icons: what they keep, that they take no room, that they arrive
// while a menu is open without disturbing it, markup, and how they are drawn
// (software renderer). Text is measured with a fake font (8 px per character).
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Menu.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

using namespace sdltest;
using velo::ContextMenu;
using velo::Image;
using velo::MenuItem;

namespace {

// A w x h bitmap of one opaque color
std::shared_ptr<const Image> solid(SDL_Color color, int w = 16, int h = 16) {
    SDL_Surface* surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(surface, nullptr, SDL_MapSurfaceRGBA(surface, color.r, color.g, color.b, color.a));
    std::shared_ptr<const Image> image = Image::fromSurface(surface);
    SDL_DestroySurface(surface);
    return image;
}

velo::LayoutContext fakeMetrics(float scale = 1.0f) {
    velo::LayoutContext ctx;
    ctx.scale       = scale;
    ctx.measureText = [scale](const std::string& text) {
        return SDL_Point{static_cast<int>(text.size() * 8 * scale), static_cast<int>(20 * scale)};
    };
    return ctx;
}

SDL_Color pixelColor(SDL_Surface* surface, int x, int y) {
    Uint32 pixel = reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + y * surface->pitch)[x];
    SDL_Color c;
    SDL_GetRGBA(pixel, SDL_GetPixelFormatDetails(surface->format), nullptr, &c.r, &c.g, &c.b, &c.a);
    return c;
}

bool near(SDL_Color a, SDL_Color b, int tolerance = 2) {
    return std::abs(a.r - b.r) <= tolerance && std::abs(a.g - b.g) <= tolerance && std::abs(a.b - b.b) <= tolerance;
}

// c over background at alpha
SDL_Color blend(SDL_Color c, SDL_Color background, int alpha) {
    const auto mix = [alpha](int top, int bottom) { return static_cast<Uint8>((top * alpha + bottom * (255 - alpha)) / 255); };
    return {mix(c.r, background.r), mix(c.g, background.g), mix(c.b, background.b), 255};
}

constexpr SDL_Color kRed  = {220, 30, 30, 255};
constexpr SDL_Color kBlue = {30, 60, 220, 255};

// A context menu drawn into a surface, as a popup window draws it: its
// top-left at (0, 0)
struct Drawn {
    ContextMenu menu;
    velo::Label target{"t"};
    SDL_Surface* surface   = SDL_CreateSurface(400, 300, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(surface);
    float scale;

    explicit Drawn(float scale = 1.0f) : scale(scale) { SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND); }
    ~Drawn() {
        SDL_DestroyRenderer(renderer);
        SDL_DestroySurface(surface);
    }

    MenuItem* add(const char* text, std::shared_ptr<const Image> icon = nullptr) {
        MenuItem* item = menu.addItem(std::make_unique<MenuItem>(text));
        item->setIcon(std::move(icon));
        return item;
    }
    void open() { CHECK(menu.open(target, {0, 0, 0, 0}, {0, 0, 400, 300}, fakeMetrics(scale), false)); }
    void draw() {
        velo::RenderContext ctx;
        ctx.renderer = renderer;
        ctx.scale    = scale;
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
        menu.renderMenu(ctx, {menu.openRect()->x, menu.openRect()->y}, false);
        SDL_FlushRenderer(renderer);
    }
    // The pixel at an offset from the center of item's gutter, in window pixels
    SDL_Color gutter(const MenuItem& item, int dx = 0, int dy = 0) const {
        const int x = menu.openRect()->x + velo::scaled(16, scale), y = item.bounds.y + item.bounds.h / 2;
        return pixelColor(surface, x + dx - menu.openRect()->x, y + dy - menu.openRect()->y);
    }
};

// An SVG icon in the temp directory for the markup to load, removed afterwards
struct IconFile {
    std::string path = (std::filesystem::temp_directory_path() / "velo_test_menu_icon.svg").generic_string();

    IconFile() {
        std::ofstream(path) << R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">)"
                               R"(<path d="M2 2h12v12H2z" fill="currentColor" /></svg>)";
    }
    ~IconFile() { std::remove(path.c_str()); }
};

std::string markupError(const std::string& markup) {
    try {
        velo::UIFactory::loadFromMarkup(markup);
    } catch (const std::exception& e) {
        return e.what();
    }
    return "";
}

} // namespace

TEST_CASE(menu_item_icon_is_kept_and_shared) {
    MenuItem item("_Open");
    CHECK(item.icon() == nullptr);
    std::shared_ptr<const Image> icon = solid(kRed);
    item.setIcon(icon);
    CHECK(item.icon() == icon);
    CHECK_EQ(icon.use_count(), 2L);
    CHECK(!item.isIconMonochrome());
    item.setIconMonochrome(true);
    CHECK(item.isIconMonochrome());
    item.setIcon(nullptr);
    CHECK(item.icon() == nullptr);
    CHECK_EQ(icon.use_count(), 1L);
}

TEST_CASE(menu_item_icon_takes_no_room) {
    // The same items with and without icons: the same menu, item for item
    for (const float scale : {1.0f, 1.5f}) {
        Drawn plain(scale), icons(scale);
        for (Drawn* d : {&plain, &icons}) {
            const bool withIcons = d == &icons;
            d->add("Notepad", withIcons ? solid(kRed) : nullptr);
            d->add("Notepad++", withIcons ? solid(kBlue, 48, 48) : nullptr); // Larger than shown
            d->add("Paint");
            d->menu.addItem(MenuItem::separator());
            MenuItem* more = d->add("More", withIcons ? solid(kRed) : nullptr);
            more->addItem(std::make_unique<MenuItem>("Sub"));
            d->open();
        }
        CHECK_EQ(icons.menu.openRect()->w, plain.menu.openRect()->w);
        CHECK_EQ(icons.menu.openRect()->h, plain.menu.openRect()->h);
        for (size_t i = 0; i < plain.menu.items().size(); ++i) {
            CHECK_EQ(icons.menu.items()[i]->bounds.y, plain.menu.items()[i]->bounds.y);
            CHECK_EQ(icons.menu.items()[i]->bounds.h, plain.menu.items()[i]->bounds.h);
        }
    }
}

TEST_CASE(menu_item_icon_draws_in_its_own_colors_in_the_gutter) {
    Drawn d;
    MenuItem* notepad = d.add("Notepad", solid(kRed));
    MenuItem* paint   = d.add("Paint");
    d.open();
    d.draw();
    const velo::Theme theme;
    CHECK(near(d.gutter(*notepad), kRed));
    CHECK(near(d.gutter(*notepad, -7, -7), kRed)); // 16 px, centered
    CHECK(near(d.gutter(*notepad, 7, 7), kRed));
    CHECK(near(d.gutter(*notepad, -9, 0), theme.menuBg));
    CHECK(near(d.gutter(*notepad, 9, 0), theme.menuBg));
    CHECK(near(d.gutter(*paint), theme.menuBg)); // No icon, no check: nothing

    // Disabled: dimmed, as its text is
    notepad->setEnabled(false);
    d.draw();
    CHECK(near(d.gutter(*notepad), blend(kRed, theme.menuBg, 100), 4));

    // Monochrome: a mask in the text's color
    notepad->setEnabled(true);
    notepad->setIconMonochrome(true);
    d.draw();
    CHECK(near(d.gutter(*notepad), theme.menuText));
    notepad->setEnabled(false);
    d.draw();
    CHECK(near(d.gutter(*notepad), theme.menuTextDisabled));
}

TEST_CASE(menu_item_icon_of_a_checked_item_shows_in_a_frame) {
    Drawn d;
    MenuItem* wrap  = d.add("Word Wrap", solid(kRed));
    MenuItem* plain = d.add("Status Bar");
    wrap->checkable = plain->checkable = true;
    wrap->setChecked(true);
    plain->setChecked(true);
    d.open();
    d.draw();
    const velo::Theme theme;
    CHECK(near(d.gutter(*wrap), kRed));                          // The icon, not a check mark
    CHECK(!near(d.gutter(*wrap, -10, 0), theme.menuBg));         // Its frame, 3 px out
    CHECK(near(d.gutter(*wrap, -10, 0), d.gutter(*wrap, 0, -10)));
    CHECK(near(d.gutter(*wrap, -13, 0), theme.menuBg));          // Past it
    CHECK(near(d.gutter(*wrap, -6, 0), kRed));

    // Unchecked, the frame goes
    wrap->setChecked(false);
    d.draw();
    CHECK(near(d.gutter(*wrap, -10, 0), theme.menuBg));
    CHECK(near(d.gutter(*wrap), kRed));
}

TEST_CASE(menu_item_icon_scales_with_the_window) {
    Drawn d(1.5f);
    MenuItem* item = d.add("Notepad", solid(kRed, 32, 32));
    d.open();
    d.draw();
    const velo::Theme theme;
    CHECK(near(d.gutter(*item, -11, -11), kRed)); // 24 px at 150%
    CHECK(near(d.gutter(*item, 11, 11), kRed));
    CHECK(near(d.gutter(*item, -13, 0), theme.menuBg));
    CHECK(near(d.gutter(*item, 13, 0), theme.menuBg));
}

TEST_CASE(menu_item_icon_set_while_a_context_menu_is_open) {
    AppFixture f;
    velo::Window& window = f.app.createWindow(R"(
        <Window title="Icons" width="400" height="320">
            <StackPanel padding="10">
                <Button id="btn" text="Button" halign="left">
                    <ContextMenu id="menu">
                        <MenuItem id="notepad" header="_Notepad" />
                        <MenuItem id="paint" header="_Paint" />
                        <MenuItem id="more" header="_More">
                            <MenuItem id="vscode" header="_VS Code" />
                            <MenuItem id="terminal" header="_Terminal" />
                        </MenuItem>
                    </ContextMenu>
                </Button>
            </StackPanel>
        </Window>)");
    auto* menu     = window.getById<ContextMenu>("menu");
    auto* button   = window.getById<velo::Widget>("btn");
    auto item      = [&](const char* id) { return window.getById<MenuItem>(id); };
    const SDL_Rect& b = button->bounds;
    rightClick(window, b.x + b.w / 2, b.y + b.h / 2);
    f.app.processEvents();
    CHECK(window.openContextMenu() == menu);

    // Highlight Paint, then give Notepad its icon as a worker would
    const SDL_Rect paint = item("paint")->bounds;
    mouseMove(window, paint.x + paint.w / 2, paint.y + paint.h / 2);
    f.app.processEvents();
    CHECK_EQ(menu->highlightedItem(), 1);
    const SDL_Rect before = *menu->openRect();
    item("notepad")->setIcon(solid(kRed));
    f.app.processEvents();
    CHECK(window.openContextMenu() == menu);
    CHECK(menu->isOpen());
    CHECK_EQ(menu->highlightedItem(), 1);
    CHECK_EQ(menu->openRect()->x, before.x);
    CHECK_EQ(menu->openRect()->y, before.y);
    CHECK_EQ(menu->openRect()->w, before.w);
    CHECK_EQ(menu->openRect()->h, before.h);

    // In an open submenu too
    tap(window, SDLK_DOWN); // More
    tap(window, SDLK_RIGHT);
    f.app.processEvents();
    CHECK_EQ(menu->openLevels(), 2);
    CHECK_EQ(menu->highlightedItem(1), 0);
    const SDL_Rect sub = *menu->levelRect(1);
    item("terminal")->setIcon(solid(kBlue));
    item("vscode")->setIcon(solid(kRed));
    f.app.processEvents();
    CHECK_EQ(menu->openLevels(), 2);
    CHECK_EQ(menu->highlightedItem(1), 0);
    CHECK_EQ(menu->levelRect(1)->w, sub.w);
    CHECK_EQ(menu->levelRect(1)->h, sub.h);
    item("vscode")->setIcon(nullptr); // And taken away again
    f.app.processEvents();
    CHECK_EQ(menu->openLevels(), 2);
}

TEST_CASE(menu_item_icon_set_while_a_menu_bar_dropdown_is_open) {
    AppFixture f;
    velo::Window& window = f.app.createWindow(R"(
        <Window title="Icons" width="400" height="320">
            <Menu>
                <MenuItem header="_File">
                    <MenuItem id="open" header="_Open" />
                    <MenuItem id="save" header="_Save" />
                </MenuItem>
            </Menu>
            <StackPanel />
        </Window>)");
    velo::MenuBar& bar = *window.document().menu;
    tap(window, SDLK_F10);
    tap(window, SDLK_DOWN); // Opens File with Open highlighted
    f.app.processEvents();
    CHECK(bar.isOpen());
    tap(window, SDLK_DOWN);
    f.app.processEvents();
    CHECK_EQ(bar.highlightedItem(), 1);
    const SDL_Rect before = *bar.openDropdown();
    window.getById<MenuItem>("open")->setIcon(solid(kRed));
    f.app.processEvents();
    CHECK(bar.isOpen());
    CHECK_EQ(bar.highlightedItem(), 1);
    CHECK_EQ(bar.openDropdown()->w, before.w);
    CHECK_EQ(bar.openDropdown()->h, before.h);
}

TEST_CASE(menu_item_icon_in_markup) {
    IconFile icon;
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window title="Icons">
            <Menu>
                <MenuItem header="_File">
                    <MenuItem id="open" header="_Open" icon=")" + icon.path + R"(" />
                    <MenuItem id="save" header="_Save" icon=")" + icon.path + R"(" monochrome="true" />
                    <MenuItem id="exit" header="E_xit" />
                </MenuItem>
            </Menu>
            <StackPanel>
                <ContextMenu>
                    <MenuItem id="copy" header="_Copy" icon=")" + icon.path + R"(" />
                </ContextMenu>
            </StackPanel>
        </Window>)");
    const MenuItem* open = doc.getById<MenuItem>("open");
    const MenuItem* save = doc.getById<MenuItem>("save");
    CHECK(open->icon() != nullptr);
    CHECK(open->icon() == save->icon()); // Loaded once
    CHECK(!open->isIconMonochrome());
    CHECK(save->isIconMonochrome());
    CHECK(doc.getById<MenuItem>("exit")->icon() == nullptr);
    CHECK(doc.getById<MenuItem>("copy")->icon() == open->icon());

    const std::string missing = markupError(R"(<Window><Menu><MenuItem header="_File">)"
                                            R"(<MenuItem header="_Open" icon="no/such/icon.svg" />)"
                                            R"(</MenuItem></Menu><StackPanel /></Window>)");
    CHECK(missing.find("invalid icon=\"no/such/icon.svg\" on <MenuItem>") != std::string::npos);
    const std::string topLevel = markupError(R"(<Window><Menu><MenuItem header="_File" icon=")" + icon.path +
                                             R"("><MenuItem header="_Open" /></MenuItem></Menu><StackPanel /></Window>)");
    CHECK(topLevel.find("a top-level <MenuItem> can't have 'icon'") != std::string::npos);
}

TEST_CASE(menu_item_icons_render_in_every_theme) {
    Drawn d;
    d.add("Notepad", solid(kRed))->setIconMonochrome(true);
    MenuItem* checked = d.add("Wrap", solid(kBlue));
    checked->checkable = true;
    checked->setChecked(true);
    d.add("Off", solid(kRed))->setEnabled(false);
    d.open();
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        velo::RenderContext ctx;
        ctx.renderer = d.renderer;
        ctx.theme    = theme;
        d.menu.renderMenu(ctx, {0, 0}, true);
        SDL_FlushRenderer(d.renderer);
        CHECK(near(d.gutter(*checked), kBlue));
    }
}
