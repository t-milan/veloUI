// ListView: reordering columns (setReorderableColumns(), columnOrder()): from
// code and by dragging headers. Indexes stay with their columns; only where
// they show changes.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ListView.h>

#include <check.h>
#include <sdl_events.h>

#include <string>
#include <utility>
#include <vector>

using velo::ListView;
using velo::Window;
using namespace sdltest;

namespace {

// Name 120, Size 90, Type 140: borders at x 120, 210 and 350 of the list's width
std::string markup(const char* attributes, int width) {
    return "<Window title=\"Files\" width=\"" + std::to_string(width) + "\" height=\"400\"><ListView id=\"list\" " +
           attributes + R"(>
            <ListViewColumn header="Name" width="120" />
            <ListViewColumn header="Size" width="90" align="right" />
            <ListViewColumn header="Type" width="140" />
        </ListView></Window>)";
}

struct Fixture {
    AppFixture f;
    Window& window;
    ListView& list;
    std::string text;
    std::string log;

    explicit Fixture(const char* attributes = "reorderablecolumns=\"true\"", int width = 500)
        : window(f.app.createWindow(markup(attributes, width))), list(*window.getById<ListView>("list")) {
        list.cellText = [this](size_t row, int column) -> std::string_view {
            text = std::to_string(row) + ":" + std::to_string(column);
            return text;
        };
        list.setItemCount(10);
        list.onHeaderClicked = [this](int column) { log += "click " + std::to_string(column) + ";"; };
        list.onColumnMoved   = [this](int column, int position) {
            log += "move " + std::to_string(column) + " to " + std::to_string(position) + ";";
        };
        run();
    }

    void run() { f.app.processEvents(); }
    std::string order() const {
        std::string out;
        for (const int column : list.columnOrder()) out += std::to_string(column);
        return out;
    }
    std::string takeLog() { return std::exchange(log, std::string()); }
    int left(int column) const { return list.headerRect(column).x - list.bounds.x; }
    int y() const { return list.bounds.y + 5; }
    void down(int x) { mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, list.bounds.x + x, y()); run(); }
    void move(int x) { mouseMove(window, list.bounds.x + x, y()); run(); }
    void up(int x) { mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, list.bounds.x + x, y()); run(); }
    void drag(int from, int to) {
        down(from);
        move((from + to) / 2);
        move(to);
        up(to);
    }
};

} // namespace

TEST_CASE(list_view_column_order_from_code) {
    Fixture t("");
    CHECK_EQ(t.order(), std::string("012"));
    CHECK(!t.list.reorderableColumns());
    t.list.setSortIndicator(1, true);
    CHECK(t.list.setColumnOrder({2, 0, 1}));
    t.run();
    CHECK_EQ(t.left(2), 0);
    CHECK_EQ(t.left(0), 140);
    CHECK_EQ(t.left(1), 260);
    CHECK_EQ(t.list.cellRect(0, 0).x, t.list.headerRect(0).x);
    CHECK_EQ(t.list.rowRect(0).w, 350);
    CHECK_EQ(t.list.sortColumn(), 1);
    CHECK(t.list.column(0)->header() == "Name");

    CHECK(!t.list.setColumnOrder({0, 1}));
    CHECK(!t.list.setColumnOrder({0, 1, 1}));
    CHECK(!t.list.setColumnOrder({0, 1, 3}));
    CHECK(!t.list.setColumnOrder({-1, 0, 1}));
    CHECK_EQ(t.order(), std::string("201"));

    t.list.moveColumn(2, 99);
    CHECK_EQ(t.order(), std::string("012"));
    t.list.moveColumn(1, -5);
    CHECK_EQ(t.order(), std::string("102"));
    t.list.moveColumn(7, 0);
    CHECK_EQ(t.order(), std::string("102"));
    CHECK_EQ(t.takeLog(), std::string());
}

TEST_CASE(list_view_column_order_follows_inserts_and_removes) {
    Fixture t("");
    t.list.setColumnOrder({2, 0, 1});
    t.list.insertColumn(0, "New"); // Left of Name, which had index 0
    CHECK_EQ(t.order(), std::string("3012"));
    t.list.addColumn("Last");
    CHECK_EQ(t.order(), std::string("30124"));
    t.list.removeColumn(1);
    CHECK_EQ(t.order(), std::string("2013"));
    t.run();
    t.list.clearColumns();
    CHECK_EQ(t.order(), std::string());
    t.list.addColumn("Again");
    CHECK_EQ(t.order(), std::string("0"));
    t.run();
}

TEST_CASE(list_view_header_drag_moves_column) {
    Fixture t;
    CHECK(t.list.reorderableColumns());
    t.down(60);
    t.move(62); // Not far enough yet
    CHECK_EQ(t.list.draggedColumn(), -1);
    t.move(170); // Past the middle of Size
    CHECK_EQ(t.list.draggedColumn(), 0);
    CHECK_EQ(t.order(), std::string("012")); // On release
    t.up(170);
    CHECK_EQ(t.list.draggedColumn(), -1);
    CHECK_EQ(t.order(), std::string("102"));
    CHECK_EQ(t.takeLog(), std::string("move 0 to 1;"));

    t.drag(300, 10); // Type to the front
    CHECK_EQ(t.order(), std::string("210"));
    CHECK_EQ(t.takeLog(), std::string("move 2 to 0;"));
    t.drag(10, 480); // And past the last one
    CHECK_EQ(t.order(), std::string("102"));
    CHECK_EQ(t.takeLog(), std::string("move 2 to 2;"));

    // Clicks and borders are of the columns where they show now
    t.down(10);
    t.up(10);
    CHECK_EQ(t.takeLog(), std::string("click 1;"));
    t.drag(90, 120); // Size's border
    CHECK_EQ(t.list.column(1)->width(), 120);
    CHECK_EQ(t.order(), std::string("102"));
}

TEST_CASE(list_view_header_drag_that_changes_nothing) {
    Fixture t;
    t.drag(60, 140); // Not to the middle of Size
    t.drag(60, 100);
    CHECK_EQ(t.order(), std::string("012"));
    CHECK_EQ(t.takeLog(), std::string()); // Nor a click
}

TEST_CASE(list_view_header_drag_off_by_default) {
    Fixture t("");
    t.drag(60, 300);
    CHECK_EQ(t.order(), std::string("012"));
    t.drag(60, 80); // Within its header it is a click, as ever
    CHECK_EQ(t.takeLog(), std::string("click 0;"));
}

TEST_CASE(list_view_header_drag_cancelled) {
    Fixture t;
    const auto start = [&t] {
        t.down(60);
        t.move(300);
        CHECK_EQ(t.list.draggedColumn(), 0);
    };
    const auto check = [&t] {
        CHECK_EQ(t.list.draggedColumn(), -1);
        t.move(310);
        CHECK_EQ(t.list.draggedColumn(), -1);
        t.up(310);
        CHECK_EQ(t.order(), std::string("012"));
        CHECK_EQ(t.takeLog(), std::string());
    };
    start();
    tap(t.window, SDLK_ESCAPE);
    t.run();
    check();
    start();
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, t.list.bounds.x + 300, t.y(), SDL_BUTTON_RIGHT);
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, t.list.bounds.x + 300, t.y(), SDL_BUTTON_RIGHT);
    t.run();
    check();
    start();
    t.list.setEnabled(false);
    t.run();
    check();
    t.list.setEnabled(true);
    t.run();
    start();
    t.list.setReorderableColumns(false);
    check();
    t.list.setReorderableColumns(true);
    start();
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    check();
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.run();
    start();
    t.list.removeColumn(0);
    CHECK_EQ(t.list.draggedColumn(), -1);
    t.up(300);
    CHECK_EQ(t.order(), std::string("01"));
    CHECK_EQ(t.takeLog(), std::string());
}

TEST_CASE(list_view_header_drag_with_hidden_columns) {
    Fixture t;
    t.list.column(2)->setVisible(false); // Shown: Name, Size
    t.run();
    t.drag(60, 200);
    CHECK_EQ(t.order(), std::string("102")); // The hidden one stays last
    t.list.column(2)->setVisible(true);
    t.list.column(0)->setVisible(false); // Size, (Name), Type
    t.run();
    t.drag(10, 220);
    CHECK_EQ(t.order(), std::string("021"));
}

TEST_CASE(list_view_name_column_stays_when_moved) {
    Fixture t;
    t.list.setColumnOrder({1, 2, 0});
    t.run();
    CHECK(t.list.beginEdit(0));
    CHECK_EQ(t.list.editingColumn(), 0);
    CHECK(t.list.editBox().bounds.x >= t.list.headerRect(0).x);
    t.list.moveColumn(0, 0); // The box goes along
    CHECK(t.list.isEditing());
    CHECK(t.list.editBox().bounds.x < t.list.bounds.x + 120);
}

TEST_CASE(list_view_header_drag_scrolls_past_the_edge) {
    Fixture t("reorderablecolumns=\"true\"", 200);
    CHECK(t.list.maxOffset().x > 0);
    t.down(60);
    t.move(100);
    CHECK_EQ(t.list.nextTick(), Uint64(0));
    t.move(260);
    CHECK(t.list.nextTick() != 0);
    for (int i = 0; i < 1000 && t.list.nextTick(); ++i) t.list.tick(t.list.nextTick() + 50);
    CHECK_EQ(t.list.offset().x, t.list.maxOffset().x);
    CHECK_EQ(t.list.offset().y, 0);
    t.up(260);
    CHECK_EQ(t.order(), std::string("120"));
}

TEST_CASE(list_view_header_drag_previews_the_drop) {
    Fixture t;
    std::vector<int> drawn(3); // Where row 0's cells are drawn
    size_t asked = 0;
    t.list.cellRender = [&](const ListView::CellDraw& draw) {
        if (draw.row == 0) drawn[draw.column] = draw.rect.x - t.list.bounds.x;
        return false;
    };
    const auto text = t.list.cellText;
    t.list.cellText = [&](size_t row, int column) { ++asked; return text(row, column); };
    const auto at = [&](int name, int size, int type) {
        t.run();
        return drawn == std::vector<int>{name, size, type};
    };
    t.list.refresh();
    CHECK(at(0, 120, 210));
    asked = 0;

    // Without animations, at once; the layout stays
    t.down(60);
    t.move(170);
    CHECK(at(110, 0, 210));
    CHECK_EQ(t.left(1), 120);
    t.move(300);
    CHECK(at(240, 0, 90));
    t.move(80);
    CHECK(at(20, 120, 210));
    tap(t.window, SDLK_ESCAPE);
    CHECK(at(0, 120, 210));
    t.up(80);
    CHECK_EQ(t.list.nextTick(), Uint64(0));

    // With them, on their way there, and still once there
    t.f.app.setAnimations(true);
    const auto settle = [&] {
        for (int i = 0; i < 200 && t.list.nextTick(); ++i) t.list.tick(t.list.nextTick());
        CHECK_EQ(t.list.nextTick(), Uint64(0));
        t.list.setGridLines(!t.list.gridLines()); // Repaints
        t.run();
    };
    t.down(300); // Type, to the front
    t.move(200);
    t.move(10);
    CHECK(t.list.nextTick() != 0);
    t.list.tick(t.list.nextTick());
    t.run();
    CHECK(drawn[0] > 0 && drawn[0] < 140);
    settle();
    CHECK(at(140, 260, -80));
    t.up(10);
    CHECK_EQ(t.order(), std::string("201"));
    CHECK_EQ(t.left(2), 0);
    CHECK(t.list.nextTick() != 0); // It slides into place
    settle();
    CHECK(at(140, 260, 0));

    CHECK_EQ(asked, size_t(0)); // Sliding asks for nothing again

    // Removed while they slide
    t.down(10);
    t.move(300);
    t.list.removeColumn(2);
    CHECK_EQ(t.list.nextTick(), Uint64(0));
    t.up(300);
    t.run();
    CHECK_EQ(t.order(), std::string("01"));
    t.drag(10, 180);
    t.list.clearColumns(); // While it slides into place
    t.run();
    CHECK_EQ(t.list.nextTick(), Uint64(0));
}
