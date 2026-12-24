// ListView: a tree with columns (rowNode, onExpandRequested). The app keeps
// the rows a flat list and changes it when asked to expand or collapse one.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ListView.h>

#include <check.h>
#include <sdl_events.h>

#include <set>
#include <string>
#include <utility>
#include <vector>

using velo::ListView;
using velo::Window;
using namespace sdltest;

namespace {

// Animals > (Birds > (Crow, Duck), Cats), Plants
struct Item {
    const char* name;
    int level;
    bool parent;
};
const std::vector<Item> kItems = {{"Animals", 0, true}, {"Birds", 1, true}, {"Crow", 2, false},
                                  {"Duck", 2, false},   {"Cats", 1, false}, {"Plants", 0, false}};

struct Fixture {
    AppFixture f;
    Window& window;
    ListView& list;
    std::set<std::string> expanded = {"Animals", "Birds"};
    std::vector<const Item*> rows;
    std::string log;
    bool apply = true; // Do what is asked

    explicit Fixture(const char* attributes = "singleselect=\"true\"")
        : window(f.app.createWindow(std::string("<Window title=\"Tree\" width=\"400\" height=\"300\"><ListView id=\"list\" ") +
                                    attributes + R"(>
            <ListViewColumn header="Name" width="200" />
            <ListViewColumn header="Size" width="80" align="right" />
        </ListView></Window>)")),
          list(*window.getById<ListView>("list")) {
        list.cellText = [this](size_t row, int column) -> std::string_view { return column == 0 ? rows[row]->name : "1"; };
        list.rowNode  = [this](size_t row) {
            return ListView::RowNode{rows[row]->level, rows[row]->parent, expanded.count(rows[row]->name) > 0};
        };
        list.onExpandRequested = [this](size_t row, bool expand) {
            log += (expand ? "+" : "-") + std::string(rows[row]->name) + ";";
            if (!apply) return;
            if (expand) {
                expanded.insert(rows[row]->name);
            } else {
                expanded.erase(rows[row]->name);
            }
            const auto selected = list.selectedRanges();
            fill();
            list.setSelection(selected);
        };
        list.onItemInvoked      = [this](size_t row) { log += "open " + std::string(rows[row]->name) + ";"; };
        list.onSelectionChanged = [this] { log += "select " + selected() + ";"; };
        fill();
        run();
    }

    void fill() {
        rows.clear();
        int hidden = 1000; // Items deeper than this are under a collapsed one
        for (const Item& item : kItems) {
            if (item.level > hidden) continue;
            hidden = item.parent && !expanded.count(item.name) ? item.level : 1000;
            rows.push_back(&item);
        }
        list.setItemCount(rows.size());
    }
    void run() { f.app.processEvents(); }
    std::string selected() const {
        const auto& ranges = list.selectedRanges();
        return ranges.empty() ? "none" : rows[ranges.front().first]->name;
    }
    std::string takeLog() { return std::exchange(log, std::string()); }
    void clickChevron(size_t row) {
        const SDL_Rect at = list.chevronRect(row);
        click(window, at.x + at.w / 2, at.y + at.h / 2);
        run();
    }
    void clickText(size_t row) {
        const SDL_Rect cell = list.cellRect(row, 0);
        click(window, cell.x + 150, cell.y + cell.h / 2);
        run();
    }
    void doubleClickText(size_t row) {
        const SDL_Rect cell = list.cellRect(row, 0);
        for (const Uint8 clicks : {1, 2}) { // SDL counts them
            SDL_Event e{};
            e.type            = SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.windowID = idOf(window);
            e.button.button   = SDL_BUTTON_LEFT;
            e.button.down     = true;
            e.button.clicks   = clicks;
            e.button.x        = static_cast<float>(cell.x + 150);
            e.button.y        = static_cast<float>(cell.y + cell.h / 2);
            push(e);
            mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, cell.x + 150, cell.y + cell.h / 2);
            run();
        }
    }
    void tapKey(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        tap(window, code, mod);
        run();
    }
};

} // namespace

TEST_CASE(list_view_tree_chevrons_are_indented_by_level) {
    Fixture t;
    const auto& size  = ListView::kRegular;
    const SDL_Rect r0 = t.list.chevronRect(0), r1 = t.list.chevronRect(1);
    CHECK_EQ(r0.x, t.list.cellRect(0, 0).x + size.cellPadding);
    CHECK_EQ(r0.w, size.chevronWidth);
    CHECK_EQ(r0.y, t.list.rowRect(0).y);
    CHECK_EQ(r0.h, size.rowHeight);
    CHECK_EQ(r1.x, r0.x + size.indent);
    CHECK_EQ(t.list.chevronRect(2).w, 0); // Nothing under it
    CHECK_EQ(t.list.chevronRect(99).w, 0);

    t.list.setCompact(true);
    t.run();
    CHECK_EQ(t.list.chevronRect(1).x, t.list.cellRect(1, 0).x + ListView::kCompact.cellPadding + ListView::kCompact.indent);

    t.list.column(0)->setWidth(32); // No room for it
    t.run();
    CHECK_EQ(t.list.chevronRect(1).w, 0);
}

TEST_CASE(list_view_tree_chevron_expands_without_selecting) {
    Fixture t;
    t.clickText(5);
    CHECK_EQ(t.takeLog(), std::string("select Plants;"));
    t.list.onItemPressed = [&](const ListView::ItemPress&) {
        t.log += "pressed;";
        return false;
    };
    t.clickChevron(1);
    CHECK_EQ(t.takeLog(), std::string("-Birds;"));
    CHECK_EQ(t.list.itemCount(), size_t{4});
    t.clickChevron(1);
    t.clickChevron(1);
    CHECK_EQ(t.takeLog(), std::string("+Birds;-Birds;"));
    // The list view itself changes nothing
    t.apply = false;
    t.clickChevron(1);
    CHECK_EQ(t.takeLog(), std::string("+Birds;"));
    CHECK_EQ(t.list.itemCount(), size_t{4});
}

TEST_CASE(list_view_tree_double_click_toggles_and_invokes) {
    Fixture t;
    t.doubleClickText(1);
    CHECK_EQ(t.takeLog(), std::string("select Birds;-Birds;open Birds;"));
    t.doubleClickText(2); // Cats: nothing under it
    CHECK_EQ(t.takeLog(), std::string("select Cats;open Cats;"));
}

TEST_CASE(list_view_tree_keys) {
    Fixture t;
    t.window.setFocus(&t.list);
    t.tapKey(SDLK_RIGHT); // The first key selects the first row
    CHECK_EQ(t.takeLog(), std::string("select Animals;"));
    t.tapKey(SDLK_RIGHT);
    t.tapKey(SDLK_RIGHT);
    CHECK_EQ(t.takeLog(), std::string("select Birds;select Crow;"));
    t.tapKey(SDLK_RIGHT); // Nothing under it
    CHECK_EQ(t.takeLog(), std::string());
    t.tapKey(SDLK_DOWN);
    t.tapKey(SDLK_LEFT); // To what Duck is under, past Crow
    CHECK_EQ(t.takeLog(), std::string("select Duck;select Birds;"));
    t.tapKey(SDLK_LEFT);
    t.tapKey(SDLK_LEFT);
    CHECK_EQ(t.takeLog(), std::string("-Birds;select Animals;"));
    t.tapKey(SDLK_KP_MINUS);
    t.tapKey(SDLK_KP_MINUS);
    t.tapKey(SDLK_LEFT); // Already at the top
    CHECK_EQ(t.takeLog(), std::string("-Animals;"));
    t.tapKey(SDLK_KP_PLUS);
    t.tapKey(SDLK_KP_PLUS);
    CHECK_EQ(t.takeLog(), std::string("+Animals;"));
    t.tapKey(SDLK_RIGHT, SDL_KMOD_CTRL);
    CHECK_EQ(t.takeLog(), std::string());
}

TEST_CASE(list_view_tree_keypad_signs_are_not_typed) {
    Fixture t;
    t.window.setFocus(&t.list);
    t.list.onFindPrefix = [&](std::string_view text, size_t) -> std::optional<size_t> {
        t.log += "find " + std::string(text) + ";";
        return std::nullopt;
    };
    t.tapKey(SDLK_HOME);
    t.takeLog();
    press(t.window, SDLK_KP_MINUS);
    typeText(t.window, "-");
    t.run();
    CHECK_EQ(t.takeLog(), std::string("-Animals;"));
    press(t.window, SDLK_P);
    typeText(t.window, "p");
    t.run();
    CHECK_EQ(t.takeLog(), std::string("find p;"));
}

TEST_CASE(list_view_tree_keeps_the_scroll_position) {
    Fixture t;
    t.list.arrange({0, 0, 300, 32 + 64}); // Two rows in view
    t.list.scrollTo(0, 32, velo::ScrollViewer::Scroll::Jump);
    const int before = t.list.offset().y;
    CHECK_EQ(before, 32);
    t.clickChevron(1);
    CHECK_EQ(t.list.itemCount(), size_t{4});
    CHECK_EQ(t.list.offset().y, before);
}

TEST_CASE(list_view_tree_draws_and_tells_cells_the_indent) {
    Fixture t;
    std::vector<int> indents(2 * kItems.size(), -1);
    t.list.cellRender = [&](const ListView::CellDraw& draw) {
        indents[draw.row * 2 + static_cast<size_t>(draw.column)] = draw.indent;
        return false;
    };
    t.list.refresh();
    t.run();
    const auto& size = ListView::kRegular;
    CHECK_EQ(indents[0], size.chevronWidth);
    CHECK_EQ(indents[1], 0); // The Size column
    CHECK_EQ(indents[4], 2 * size.indent + size.chevronWidth);
}

TEST_CASE(list_view_tree_is_flat_in_other_views_and_without_a_node) {
    Fixture t;
    t.window.setFocus(&t.list);
    t.list.setViewMode(velo::ListViewMode::List); // Icons as large as in details
    t.run();
    CHECK_EQ(t.list.chevronRect(0).w, 0);
    t.list.selectRow(0);
    t.tapKey(SDLK_LEFT);
    CHECK_EQ(t.takeLog(), std::string());

    int indent        = -1;
    t.list.cellRender = [&](const ListView::CellDraw& draw) {
        if (draw.row == 1 && draw.column == 0) indent = draw.indent;
        return false;
    };
    t.list.setViewMode(velo::ListViewMode::Details); // Its levels are back
    t.run();
    CHECK(t.list.chevronRect(0).w > 0);
    CHECK_EQ(indent, ListView::kRegular.indent + ListView::kRegular.chevronWidth);

    t.list.rowNode = nullptr;
    t.list.refresh();
    t.run();
    CHECK_EQ(t.list.chevronRect(0).w, 0);
    CHECK_EQ(indent, 0);
}

TEST_CASE(list_view_tree_auto_size_and_edit_box_leave_room) {
    Fixture t;
    t.list.autoSizeColumn(0);
    const int with = t.list.column(0)->width();
    t.list.beginEdit(2, 0);
    t.run();
    const int boxWith = t.list.editBox().bounds.x;
    t.list.cancelEdit();

    t.list.rowNode = nullptr;
    t.list.refresh();
    t.list.autoSizeColumn(0);
    t.list.beginEdit(2, 0);
    t.run();
    const auto& size = ListView::kRegular;
    CHECK(with > t.list.column(0)->width());
    CHECK_EQ(boxWith - t.list.editBox().bounds.x, 2 * size.indent + size.chevronWidth);
}
