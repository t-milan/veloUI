// ListView: the header's own context menu (setHeaderContextMenu(),
// <HeaderContextMenu>) and contextColumn(): a right-click anywhere on the
// header opens it in place of the list view's menu, for the column under the
// pointer (or the border at its right), leaving the rows as they were; rows
// and the background keep the list view's menu, as does the keyboard; without
// a header menu the header opens the list view's, as before.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ListView.h>
#include <velo/Menu.h>

#include <check.h>
#include <sdl_events.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

using velo::ContextMenu;
using velo::ListView;
using velo::MenuItem;
using velo::RowRange;
using velo::Window;
using namespace sdltest;

namespace {

// Name 120, Size 90, Type 140: the columns end at x 350 of 500 (plus the
// strip, with detailsinset), with blank header right of them
std::string markup(int inset) {
    return R"(
    <Window title="Files" width="500" height="400">
        <ListView id="list" detailsinset=")" +
           std::to_string(inset) + R"(">
            <ListViewColumn header="Name" width="120" />
            <ListViewColumn header="Size" width="90" align="right" />
            <ListViewColumn header="Type" width="140" />
            <ContextMenu id="menu">
                <MenuItem id="open" header="_Open" shortcut="F7" />
            </ContextMenu>
            <HeaderContextMenu id="headerMenu">
                <MenuItem id="fit" header="Size column to _fit" />
                <MenuItem id="fitAll" header="Size _all columns to fit" />
                <Separator />
                <MenuItem id="colName" header="Name" checkable="true" checked="true" />
            </HeaderContextMenu>
        </ListView>
    </Window>)";
}

std::string ranges(const std::vector<RowRange>& list) {
    std::string out;
    for (const RowRange& r : list) {
        if (!out.empty()) out += ",";
        out += std::to_string(r.first);
        if (r.last != r.first) out += "-" + std::to_string(r.last);
    }
    return out.empty() ? "(none)" : out;
}

std::string str(std::optional<int> column) { return column ? std::to_string(*column) : "none"; }
std::string str(std::optional<size_t> row) { return row ? std::to_string(*row) : "none"; }

struct Fixture {
    AppFixture f;
    Window& window;
    ListView& list;
    ContextMenu& menu;       // The list view's
    ContextMenu& headerMenu; // The header's
    std::string text;
    std::vector<std::string> log; // Menus opening, with the row or column; header clicks; commands

    explicit Fixture(int inset = 0)
        : window(f.app.createWindow(markup(inset))), list(*window.getById<ListView>("list")),
          menu(*window.getById<ContextMenu>("menu")), headerMenu(*window.getById<ContextMenu>("headerMenu")) {
        list.cellText = [this](size_t row, int column) -> std::string_view {
            text = column == 0 ? "File " + std::to_string(row) : column == 1 ? "1 KB" : "Text";
            return text;
        };
        list.setItemCount(10);
        menu.onOpening = [this](velo::Widget& target) {
            log.push_back("menu row " + str(list.contextRow()) + (&target == &list ? "" : " (other target)"));
        };
        headerMenu.onOpening = [this](velo::Widget& target) {
            log.push_back("header column " + str(list.contextColumn()) + (&target == &list ? "" : " (other target)"));
        };
        list.onHeaderClicked = [this](int column) { log.push_back("clicked " + std::to_string(column)); };
        window.getById<MenuItem>("fit")->onClick = [this] { log.push_back("fit " + str(list.contextColumn())); };
        window.getById<MenuItem>("open")->onClick = [this] { log.push_back("open " + str(list.contextRow())); };
        run();
    }

    void run() { f.app.processEvents(); }
    std::string takeLog() {
        std::string out;
        for (const std::string& line : log) out += (out.empty() ? "" : "; ") + line;
        log.clear();
        return out.empty() ? "(nothing)" : out;
    }
    ContextMenu* open() const { return window.openContextMenu(); }
    int headerY() const { return list.bounds.y + (list.viewport().y - list.bounds.y) / 2; }
    SDL_Point header(int column) const {
        const SDL_Rect r = list.headerRect(column);
        return {r.x + r.w / 2, r.y + r.h / 2};
    }
    SDL_Point row(size_t index) const {
        const SDL_Rect cell = list.cellRect(index, 0);
        return {cell.x + cell.w / 2, cell.y + cell.h / 2};
    }
    void rightClickAt(SDL_Point at) {
        rightClick(window, at.x, at.y);
        run();
    }
    void escape() {
        tap(window, SDLK_ESCAPE);
        run();
    }
    void clickItem(const char* id) {
        const SDL_Rect r     = window.getById<MenuItem>(id)->bounds;
        const SDL_Point at = {r.x + r.w / 2, r.y + r.h / 2};
        mouseMove(window, at.x, at.y);
        click(window, at.x, at.y);
        run();
    }
    // Rows 3 and 5 selected by clicks, 5 focused, the anchor and the context row (its menu closed)
    void selectRows() {
        click(window, row(3).x, row(3).y);
        SDL_SetModState(SDL_KMOD_LCTRL);
        click(window, row(5).x, row(5).y);
        run();
        SDL_SetModState(SDL_KMOD_NONE);
        rightClickAt(row(5));
        escape();
        takeLog();
    }
};

} // namespace

TEST_CASE(list_view_header_menu_from_markup) {
    Fixture t;
    CHECK(t.list.headerContextMenu() == &t.headerMenu);
    CHECK(t.list.contextMenu() == &t.menu);
    CHECK(t.window.getById<MenuItem>("fit") != nullptr);
    CHECK(t.window.getById<MenuItem>("colName") != nullptr && t.window.getById<MenuItem>("colName")->isChecked());
    CHECK_EQ(t.headerMenu.items().size(), size_t{4});
    CHECK(!t.list.contextColumn());

    // Without one, and the errors
    velo::UIDocument plain = velo::UIFactory::loadFromMarkup(R"(<Window><ListView id="l" /></Window>)");
    CHECK(plain.getById<ListView>("l")->headerContextMenu() == nullptr);
    auto error = [](const char* text) {
        try {
            velo::UIFactory::loadFromMarkup(text);
        } catch (const velo::MarkupError& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    auto has = [&](const char* text, const char* message) { return error(text).find(message) != std::string::npos; };
    CHECK(has(R"(<Window><ListView><HeaderContextMenu /><HeaderContextMenu /></ListView></Window>)",
              "only one <HeaderContextMenu>"));
    CHECK(has(R"(<Window><Button text="b"><HeaderContextMenu /></Button></Window>)", "must be inside a <ListView>"));
    CHECK(has(R"(<Window><StackPanel><HeaderContextMenu /></StackPanel></Window>)", "must be inside a <ListView>"));
    CHECK(has(R"(<Window><ListView><HeaderContextMenu><Label text="x" /></HeaderContextMenu></ListView></Window>)",
              "can contain only <MenuItem>s and <Separator>s"));
    CHECK(has(R"(<Window><ListView><HeaderContextMenu foo="1" /></ListView></Window>)", "unknown attribute 'foo'"));
}

TEST_CASE(list_view_header_menu_opens_for_its_column) {
    Fixture t;
    t.selectRows();
    const SDL_Point at = t.header(2);
    t.rightClickAt(at);
    CHECK(t.open() == &t.headerMenu);
    CHECK(t.headerMenu.isOpen() && !t.menu.isOpen());
    CHECK(t.headerMenu.target() == &t.list);
    CHECK(t.headerMenu.invocation() == velo::MenuInvocation::Pointer);
    if (const SDL_Rect* rect = t.headerMenu.openRect()) { // At the pointer
        CHECK_EQ(rect->x, at.x);
        CHECK_EQ(rect->y, at.y);
    }
    CHECK_EQ(t.takeLog(), std::string("header column 2")); // Not the list view's onOpening, nor onHeaderClicked
    CHECK_EQ(str(t.list.contextColumn()), std::string("2"));
    // The rows are as they were
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("3,5"));
    CHECK_EQ(str(t.list.focusedRow()), std::string("5"));
    CHECK_EQ(str(t.list.contextRow()), std::string("5"));
    CHECK(t.window.focusedWidget() == &t.list);

    // An item's command sees the column, kept once the menu has closed
    t.clickItem("fit");
    CHECK(!t.open());
    CHECK_EQ(t.takeLog(), std::string("fit 2"));
    CHECK_EQ(str(t.list.contextColumn()), std::string("2"));

    // Shift-click to the rows: the anchor didn't move to a row either
    SDL_SetModState(SDL_KMOD_LSHIFT);
    click(t.window, t.row(7).x, t.row(7).y);
    t.run();
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("5-7"));

    // A left click on the header still clicks it
    click(t.window, t.header(0).x, t.header(0).y);
    t.run();
    CHECK_EQ(t.takeLog(), std::string("clicked 0"));
    CHECK(!t.open());
}

TEST_CASE(list_view_header_menu_column_at_borders_and_blank_header) {
    Fixture t;
    const int y = t.headerY();
    auto columnAt = [&](int x) {
        t.rightClickAt({x, y});
        const bool header = t.open() == &t.headerMenu;
        t.escape();
        t.takeLog();
        return header ? str(t.list.contextColumn()) : std::string("not the header's menu");
    };
    const SDL_Rect name = t.list.headerRect(0), size = t.list.headerRect(1), type = t.list.headerRect(2);
    CHECK_EQ(columnAt(name.x + 5), std::string("0"));
    CHECK_EQ(columnAt(size.x + size.w - 2), std::string("1")); // On the border at column 1's right
    CHECK_EQ(columnAt(size.x + size.w + 2), std::string("1")); // Past it, still on the border
    CHECK_EQ(columnAt(type.x + 10), std::string("2"));         // Off the border
    CHECK_EQ(columnAt(type.x + type.w + 2), std::string("2")); // The last column's border
    CHECK_EQ(columnAt(type.x + type.w + 40), std::string("none")); // Blank header right of the last
    CHECK_EQ(columnAt(t.list.bounds.x + t.list.bounds.w - 3), std::string("none"));

    // A non-resizable column's border isn't one: the column under the pointer
    t.list.column(1)->setResizable(false);
    t.run();
    CHECK_EQ(columnAt(size.x + size.w + 2), std::string("2"));
}

TEST_CASE(list_view_header_menu_over_the_inset_strip) {
    Fixture t(20);
    const SDL_Rect name = t.list.headerRect(0);
    CHECK_EQ(name.x, t.list.bounds.x + 20);
    t.rightClickAt({t.list.bounds.x + 8, t.headerY()});
    CHECK(t.open() == &t.headerMenu);
    CHECK_EQ(str(t.list.contextColumn()), std::string("none"));
    CHECK_EQ(t.takeLog(), std::string("header column none"));
    t.escape();
    t.rightClickAt({name.x + 5, t.headerY()});
    CHECK_EQ(str(t.list.contextColumn()), std::string("0"));
}

TEST_CASE(list_view_header_menu_counts_hidden_columns) {
    Fixture t;
    t.list.column(1)->setVisible(false);
    t.run();
    const SDL_Rect type = t.list.headerRect(2);
    CHECK_EQ(type.x, t.list.headerRect(0).x + t.list.headerRect(0).w); // Shown right after Name
    t.rightClickAt(t.header(2));
    CHECK(t.open() == &t.headerMenu);
    CHECK_EQ(str(t.list.contextColumn()), std::string("2"));
    t.escape();

    // Columns added and removed keep it on its column
    t.list.insertColumn(0, "Tag", 50);
    CHECK_EQ(str(t.list.contextColumn()), std::string("3"));
    t.list.removeColumn(1);
    CHECK_EQ(str(t.list.contextColumn()), std::string("2"));
    t.list.removeColumn(2);
    CHECK_EQ(str(t.list.contextColumn()), std::string("none"));
}

TEST_CASE(list_view_rows_and_background_keep_the_list_menu) {
    Fixture t;
    t.rightClickAt(t.header(1));
    t.escape();
    t.takeLog();

    t.rightClickAt(t.row(4));
    CHECK(t.open() == &t.menu);
    CHECK_EQ(t.takeLog(), std::string("menu row 4"));
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("4"));
    t.escape();

    const SDL_Rect view = t.list.viewport();
    t.rightClickAt({view.x + 40, view.y + view.h - 10}); // Below the rows
    CHECK(t.open() == &t.menu);
    CHECK_EQ(t.takeLog(), std::string("menu row none"));
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("(none)"));
    t.escape();

    t.rightClickAt({view.x + 420, t.row(1).y}); // Right of the last column
    CHECK(t.open() == &t.menu);
    CHECK_EQ(t.takeLog(), std::string("menu row none"));
    t.escape();

    // The press decides: pressed on the header and released on a row, the
    // header's; pressed on a row and released on the header, the list view's
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, t.header(0).x, t.header(0).y, SDL_BUTTON_RIGHT);
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, t.row(2).x, t.row(2).y, SDL_BUTTON_RIGHT);
    t.run();
    CHECK(t.open() == &t.headerMenu);
    CHECK_EQ(t.takeLog(), std::string("header column 0"));
    t.escape();
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, t.row(2).x, t.row(2).y, SDL_BUTTON_RIGHT);
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, t.header(0).x, t.header(0).y, SDL_BUTTON_RIGHT);
    t.run();
    CHECK(t.open() == &t.menu);
    CHECK_EQ(t.takeLog(), std::string("menu row 2"));
    t.escape();
}

TEST_CASE(list_view_without_a_header_menu_opens_its_own_on_the_header) {
    Fixture t;
    t.list.setHeaderContextMenu(nullptr);
    CHECK(t.list.headerContextMenu() == nullptr);
    t.selectRows();
    t.rightClickAt(t.header(1));
    CHECK(t.open() == &t.menu);
    CHECK_EQ(t.takeLog(), std::string("menu row none")); // As on the background
    CHECK_EQ(str(t.list.contextColumn()), std::string("none"));
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("3,5"));
    t.escape();

    // One set from code
    auto menu = std::make_unique<ContextMenu>();
    menu->addItem(std::make_unique<MenuItem>("Columns"));
    ContextMenu* given = menu.get();
    std::optional<int> seen;
    given->onOpening = [&](velo::Widget&) { seen = t.list.contextColumn(); };
    t.list.setHeaderContextMenu(std::move(menu));
    CHECK(t.list.headerContextMenu() == given);
    t.rightClickAt(t.header(1));
    CHECK(t.open() == given);
    CHECK_EQ(str(seen), std::string("1"));
    CHECK_EQ(t.takeLog(), std::string("(nothing)"));

    // Replaced while open: the open one goes with it
    t.list.setHeaderContextMenu(nullptr);
    t.run();
    CHECK(!t.open());
}

TEST_CASE(list_view_keyboard_opens_the_list_menu_not_the_headers) {
    Fixture t;
    t.selectRows();
    t.rightClickAt(t.header(2));
    CHECK(t.open() == &t.headerMenu);
    t.clickItem("fit");
    CHECK_EQ(t.takeLog(), std::string("header column 2; fit 2"));

    tap(t.window, SDLK_F10, SDL_KMOD_LSHIFT);
    t.run();
    CHECK(t.open() == &t.menu);
    CHECK_EQ(t.takeLog(), std::string("menu row 5"));
    t.escape();

    t.rightClickAt(t.header(0));
    t.escape();
    t.takeLog();
    tap(t.window, SDLK_APPLICATION);
    t.run();
    CHECK(t.open() == &t.menu);
    CHECK_EQ(t.takeLog(), std::string("menu row 5"));
    t.escape();

    // The list view's shortcuts are for the focused row, the header's none
    tap(t.window, SDLK_F7);
    t.run();
    CHECK_EQ(t.takeLog(), std::string("menu row 5; open 5"));
}

TEST_CASE(list_view_header_menu_ends_an_edit) {
    Fixture t;
    CHECK(t.list.beginEdit(2, 0));
    t.run();
    CHECK(t.list.isEditing());
    t.rightClickAt(t.header(1));
    CHECK(!t.list.isEditing());
    CHECK(t.open() == &t.headerMenu);
    CHECK_EQ(str(t.list.contextColumn()), std::string("1"));
}

TEST_CASE(list_view_header_menu_not_in_other_views) {
    Fixture t;
    t.list.setViewMode(velo::ListViewMode::List);
    t.run();
    CHECK_EQ(t.list.viewport().y, t.list.bounds.y); // No header
    t.rightClickAt({t.list.bounds.x + 3, t.list.bounds.y + 3}); // Where it was
    CHECK(t.open() == &t.menu);
    t.escape();
    t.rightClickAt(t.row(0));
    CHECK(t.open() == &t.menu);
    CHECK_EQ(t.takeLog(), std::string("menu row none; menu row 0"));
}
