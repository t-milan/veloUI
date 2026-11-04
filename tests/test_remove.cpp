// Widget::removeChild(): the widget leaves the tree and its window lets go of
// it: the focus, tooltips, context menus and ids. Windows run on SDL's
// offscreen "dummy" video driver.
#include <velo/Application.h>
#include <velo/Menu.h>
#include <velo/TextBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace sdltest;
using velo::ContextMenu;
using velo::Widget;
using velo::Window;

namespace {

constexpr const char* kMarkup = R"(
    <Window title="Remove" width="400" height="300" chrome="system">
        <StackPanel id="panel" padding="10" spacing="10">
            <ContextMenu id="panelMenu"><MenuItem id="refresh" header="_Refresh" /></ContextMenu>
            <StackPanel id="group" spacing="4">
                <TextBox id="box" />
                <Button id="btn" text="Button" halign="left" tooltip="Button tip" />
                <Label id="lbl" text="Label">
                    <ContextMenu id="lblMenu"><MenuItem header="_Hello" /></ContextMenu>
                </Label>
            </StackPanel>
            <Button id="after" text="After" halign="left" />
        </StackPanel>
    </Window>)";

struct Fixture {
    AppFixture f;
    Window& window = create(f);

    static Window& create(AppFixture& f) {
        f.app.setToolTipTimes({0, 0, 0}); // At once
        return f.app.createWindow(kMarkup);
    }
    void run() { f.app.processEvents(); }
    Widget* widget(const char* id) const { return window.getById<Widget>(id); }
    SDL_Point center(const char* id) const {
        const SDL_Rect& r = widget(id)->bounds;
        return {r.x + r.w / 2, r.y + r.h / 2};
    }
    std::unique_ptr<Widget> removeGroup() { return widget("panel")->removeChild(*widget("group")); }
};

} // namespace

TEST_CASE(remove_child_takes_it_out_and_lays_out_again) {
    Fixture t;
    Widget* group      = t.widget("group");
    const int afterTop = t.widget("after")->bounds.y;
    std::unique_ptr<Widget> removed = t.removeGroup();
    CHECK(removed.get() == group);
    CHECK(removed->parent() == nullptr);
    CHECK_EQ(t.widget("panel")->getChildren().size(), size_t{1});
    CHECK(t.widget("group") == nullptr); // Its ids and those inside it are gone
    CHECK(t.widget("btn") == nullptr);
    t.run();
    CHECK(t.widget("after")->bounds.y < afterTop);

    // Not a child: nothing happens
    CHECK(t.widget("panel")->removeChild(*removed) == nullptr);
    velo::Label stray("Stray");
    CHECK(t.widget("panel")->removeChild(stray) == nullptr);

    // Taken out, it can be changed without a window
    static_cast<velo::Button*>(removed->getChildren()[1].get())->setText("Changed");
}

TEST_CASE(remove_child_moves_the_focus_out) {
    Fixture t;
    CHECK(t.window.setFocus(t.widget("box")));
    t.removeGroup();
    CHECK(t.window.focusedWidget() == nullptr); // Nothing around it takes the focus
    t.run();
}

TEST_CASE(remove_child_leaves_the_focus_elsewhere) {
    Fixture t;
    CHECK(t.window.setFocus(t.widget("after")));
    t.removeGroup();
    CHECK(t.window.focusedWidget() == t.widget("after"));
}

TEST_CASE(remove_child_puts_its_tooltip_away) {
    Fixture t;
    mouseMove(t.window, t.center("btn").x, t.center("btn").y);
    t.run();
    CHECK(t.window.toolTipWidget() == t.widget("btn"));
    t.removeGroup();
    CHECK(t.window.toolTipWidget() == nullptr);
    t.run();
}

TEST_CASE(remove_child_closes_the_context_menus_open_for_it) {
    Fixture t;
    rightClick(t.window, t.center("lbl").x, t.center("lbl").y);
    t.run();
    CHECK(t.window.openContextMenu() == t.window.getById<ContextMenu>("lblMenu"));
    t.removeGroup();
    CHECK(t.window.openContextMenu() == nullptr);
    t.run();

    // A menu around it that opened for a widget in it closes too, and targets its own widget
    ContextMenu* panelMenu = t.window.getById<ContextMenu>("panelMenu");
    rightClick(t.window, t.center("after").x, t.center("after").y);
    t.run();
    CHECK(t.window.openContextMenu() == panelMenu);
    auto* after = t.widget("after");
    t.widget("panel")->removeChild(*after);
    CHECK(t.window.openContextMenu() == nullptr);
    CHECK(panelMenu->target() == t.widget("panel"));
}

TEST_CASE(remove_child_drops_the_commands_of_its_menus) {
    Fixture t;
    bool hello = false;
    t.window.getById<ContextMenu>("lblMenu")->items()[0]->onClick = [&] { hello = true; };
    rightClick(t.window, t.center("lbl").x, t.center("lbl").y);
    t.run();
    tap(t.window, SDLK_H);                  // Hello, queued until the repaint
    t.f.app.post([&] { t.removeGroup(); }); // Runs after the key, before the repaint
    t.run();
    CHECK(!hello);
}

// --- Menu items: MenuItem::removeItem() and clearItems() ---

namespace {

// File > Open Recent, rebuilt by code as documents open: newest first, each
// with Ctrl+1, Ctrl+2..., or "No recent files"; then Clear Recent Files
struct RecentFiles {
    velo::MenuItem* menu;
    std::vector<std::string> files, opened;

    void open(const std::string& file) {
        opened.push_back(file);
        files.erase(std::remove(files.begin(), files.end(), file), files.end());
        files.insert(files.begin(), file);
        rebuild();
    }
    void rebuild() {
        menu->clearItems();
        if (files.empty()) {
            auto none = std::make_unique<velo::MenuItem>("No recent files");
            none->setEnabled(false);
            menu->addItem(std::move(none));
        }
        for (size_t i = 0; i < files.size(); ++i) {
            const std::string number = std::to_string(i + 1);
            auto item                = std::make_unique<velo::MenuItem>("_" + number + " " + files[i]);
            item->setShortcut("Ctrl+" + number);
            item->onClick = [this, file = files[i]]() { open(file); }; // Removes this item
            menu->addItem(std::move(item));
        }
        menu->addItem(velo::MenuItem::separator());
        auto clear     = std::make_unique<velo::MenuItem>("_Clear Recent Files");
        clear->onClick = [this]() {
            files.clear();
            rebuild();
        };
        menu->addItem(std::move(clear));
    }
};

std::vector<std::string> headers(const velo::MenuItem& menu) {
    std::vector<std::string> out;
    for (const auto& item : menu.items()) out.push_back(item->isSeparator() ? "-" : item->getText());
    return out;
}

} // namespace

TEST_CASE(remove_menu_items_open_recent) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Recent" width="400" height="300">
            <Menu>
                <MenuItem header="_File">
                    <MenuItem id="recent" header="Open _Recent">
                        <MenuItem id="none" header="No recent files" enabled="false" />
                        <Separator />
                        <MenuItem header="_Clear Recent Files" />
                    </MenuItem>
                </MenuItem>
            </Menu>
            <StackPanel />
        </Window>)");
    velo::MenuBar& bar = *window.document().menu;
    RecentFiles recent{window.getById<velo::MenuItem>("recent"), {}, {}};
    auto run    = [&]() { f.app.processEvents(); };
    auto ctrl   = [&](SDL_Keycode digit) {
        tap(window, digit, SDL_KMOD_LCTRL);
        run();
    };
    // Alt+F, R opens File > Open Recent on its first item; then a key there
    auto inRecent = [&](SDL_Keycode sym) {
        press(window, SDLK_LALT, SDL_KMOD_LALT);
        tap(window, 'f', SDL_KMOD_LALT);
        key(window, SDLK_LALT, false);
        tap(window, 'r');
        run();
        CHECK_EQ(bar.openLevels(), 2);
        tap(window, sym);
        run();
    };

    recent.open("a.txt");
    recent.open("b.txt");
    CHECK(window.getById<velo::MenuItem>("none") == nullptr); // Removed, so no longer found
    CHECK(headers(*recent.menu) == (std::vector<std::string>{"1 b.txt", "2 a.txt", "-", "Clear Recent Files"}));

    // Choosing a file from the submenu moves it to the top, rebuilding the
    // submenu from that item's own command
    inRecent('2');
    CHECK(!bar.isOpen());
    CHECK(recent.opened.back() == "a.txt");
    CHECK(headers(*recent.menu) == (std::vector<std::string>{"1 a.txt", "2 b.txt", "-", "Clear Recent Files"}));

    // The new items' shortcuts work, and no removed item's does
    ctrl('2');
    CHECK(recent.opened.back() == "b.txt");
    recent.files.resize(1);
    recent.rebuild();
    const size_t opened = recent.opened.size();
    ctrl('2');
    CHECK_EQ(recent.opened.size(), opened);

    // Clear Recent Files clears the list, itself included, while the submenu stays usable
    inRecent(SDLK_END);
    CHECK_EQ(bar.highlightedItem(1), 2);
    tap(window, SDLK_RETURN);
    run();
    CHECK(headers(*recent.menu) == (std::vector<std::string>{"No recent files", "-", "Clear Recent Files"}));
    inRecent(SDLK_ESCAPE);
    CHECK_EQ(bar.openLevels(), 1);
    CHECK_EQ(bar.highlightedItem(0), 0);
}
