// ListView: the set of selected rows, markup and its errors, columns and the
// header (resizing, fitting, hiding, clicks), selecting with the mouse and
// the keys, type-ahead, scrolling, a million rows and more, then in windows:
// asking only for the rows in view, context menus and tooltips, editing a
// cell in place, and selecting by dragging a rectangle from the background.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ListView.h>
#include <velo/Menu.h>
#include <velo/TextBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <functional>
#include <set>
#include <string>
#include <vector>

using velo::ListView;
using velo::ListViewColumn;
using velo::RowRange;
using velo::RowSelection;
using velo::Window;
using namespace sdltest;

namespace {

constexpr int kCharWidth = 8; // Fake metrics: every byte is 8 px wide, 16 px tall
constexpr int kRow       = ListView::kRegular.rowHeight;
constexpr int kHeader    = ListView::kRegular.headerHeight;
constexpr Uint64 kMs     = 1000000; // Key timestamps are in nanoseconds

std::string ranges(const std::vector<RowRange>& list) {
    std::string out;
    for (const RowRange& r : list) {
        if (!out.empty()) out += ",";
        out += std::to_string(r.first);
        if (r.last != r.first) out += "-" + std::to_string(r.last);
    }
    return out.empty() ? "(none)" : out;
}

// Name (200), Size (80, right-aligned), Type (100), with `count` rows named
// "Item <row>", laid out at (10, 100), 400 wide, the header and ten rows tall
struct ListFixture {
    ListView list;
    float scale = 1.0f;
    std::function<std::string(size_t)> name = [](size_t row) { return "Item " + std::to_string(row); };
    std::string text;         // What cellText returned last
    std::vector<size_t> asked; // The rows cellText was called for
    int selections = 0;
    std::vector<std::string> log; // Invoked rows, header clicks, resized columns

    explicit ListFixture(size_t count = 100, float atScale = 1.0f) : scale(atScale) {
        list.addColumn("Name", 200);
        list.addColumn("Size", 80).setAlignment(ListViewColumn::Alignment::Right);
        list.addColumn("Type", 100);
        list.cellText = [this](size_t row, int column) -> std::string_view {
            asked.push_back(row);
            text = column == 0 ? name(row) : column == 1 ? std::to_string(row) + " KB" : std::string("File");
            return text;
        };
        list.onSelectionChanged = [this] { ++selections; };
        list.onItemInvoked      = [this](size_t row) { log.push_back("!" + std::to_string(row)); };
        list.onHeaderClicked    = [this](int column) { log.push_back("header " + std::to_string(column)); };
        list.onColumnResized    = [this](int column, int width) {
            log.push_back("resized " + std::to_string(column) + " to " + std::to_string(width));
        };
        list.setItemCount(count);
        layOut();
    }

    ~ListFixture() { SDL_SetModState(SDL_KMOD_NONE); }

    void layOut(int width = 400, int height = kHeader + 10 * kRow) {
        velo::LayoutContext ctx;
        ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kCharWidth, 16}; };
        ctx.scale       = scale;
        list.measure(ctx);
        list.arrange({10, 100, static_cast<int>(width * scale), static_cast<int>(height * scale)});
    }

    bool key(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE, Uint64 at = 0) {
        SDL_KeyboardEvent e{};
        e.type      = SDL_EVENT_KEY_DOWN;
        e.timestamp = at ? at : ++clock * 5000 * kMs; // Far apart unless a test says when
        e.key       = code;
        e.mod       = mod;
        e.down      = true;
        return list.handleKey(e);
    }
    Uint64 clock = 0;
    // A key press and the text it types after it, as SDL sends them: true if
    // either was used
    bool type(SDL_Keycode code, std::string_view utf8, SDL_Keymod mod = SDL_KMOD_NONE, Uint64 at = 0) {
        const bool used = key(code, mod, at);
        return list.handleTextInput(utf8) || used;
    }

    bool button(Uint32 type, int x, int y, Uint8 which = SDL_BUTTON_LEFT, int clicks = 1) {
        SDL_Event e{};
        e.type          = type;
        e.button.button = which;
        e.button.down   = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks = static_cast<Uint8>(clicks);
        e.button.x      = static_cast<float>(x);
        e.button.y      = static_cast<float>(y);
        return list.handleEvent(e);
    }
    bool press(int x, int y, int clicks = 1) { return button(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y, SDL_BUTTON_LEFT, clicks); }
    bool release(int x, int y) { return button(SDL_EVENT_MOUSE_BUTTON_UP, x, y); }
    bool move(int x, int y) {
        SDL_Event e{};
        e.type     = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = static_cast<float>(x);
        e.motion.y = static_cast<float>(y);
        return list.handleEvent(e);
    }
    void wheel(float notches, float sideways = 0.0f) {
        SDL_Event e{};
        e.type          = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.x       = sideways;
        e.wheel.y       = notches;
        e.wheel.mouse_x = 100.0f;
        e.wheel.mouse_y = 200.0f;
        list.handleEvent(e);
    }

    // The middle of a row that is in view
    SDL_Point at(size_t row) const {
        const SDL_Rect r = list.rowRect(row);
        return {list.viewport().x + 50, r.y + r.h / 2};
    }
    // A click on a row, with Ctrl and/or Shift held
    void click(size_t row, SDL_Keymod mod = SDL_KMOD_NONE, int clicks = 1) {
        SDL_SetModState(mod);
        const SDL_Point p = at(row);
        press(p.x, p.y, clicks);
        release(p.x, p.y);
        SDL_SetModState(SDL_KMOD_NONE);
    }
    void rightPress(int x, int y) { button(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y, SDL_BUTTON_RIGHT); }

    std::string selected() const { return ranges(list.selectedRanges()); }
    std::string focused() const { return list.focusedRow() ? std::to_string(*list.focusedRow()) : "(none)"; }
    std::string visible() const { return list.visibleRows() ? ranges({*list.visibleRows()}) : "(none)"; }
    std::string logged() {
        std::string out;
        for (const auto& entry : log) out += (out.empty() ? "" : "; ") + entry;
        log.clear();
        return out;
    }
};

} // namespace

// --- The set of selected rows ---

TEST_CASE(row_selection_keeps_ranges) {
    RowSelection s;
    CHECK(s.empty());
    CHECK(s.add({5, 9}));
    CHECK(s.add({20, 20}));
    CHECK(!s.add({6, 8})); // In it already
    CHECK_EQ(ranges(s.ranges()), std::string("5-9,20"));
    CHECK_EQ(s.count(), size_t{6});
    CHECK(s.contains(5) && s.contains(9) && s.contains(20));
    CHECK(!s.contains(4) && !s.contains(10) && !s.contains(21));

    // Ranges that touch or overlap become one
    CHECK(s.add({10, 12}));
    CHECK_EQ(ranges(s.ranges()), std::string("5-12,20"));
    CHECK(s.add({0, 3}));
    CHECK(s.add({4, 4}));
    CHECK_EQ(ranges(s.ranges()), std::string("0-12,20"));
    CHECK(s.add({11, 30}));
    CHECK_EQ(ranges(s.ranges()), std::string("0-30"));
    CHECK_EQ(s.count(), size_t{31});

    // Removing splits and trims
    CHECK(s.remove({10, 14}));
    CHECK_EQ(ranges(s.ranges()), std::string("0-9,15-30"));
    CHECK(s.remove({0, 0}));
    CHECK(s.remove({28, 40}));
    CHECK(!s.remove({10, 14}));
    CHECK_EQ(ranges(s.ranges()), std::string("1-9,15-27"));
    CHECK_EQ(s.count(), size_t{22});
    CHECK(s.remove({5, 20}));
    CHECK_EQ(ranges(s.ranges()), std::string("1-4,21-27"));
    CHECK(s.toggle(4));
    CHECK(s.toggle(10));
    CHECK_EQ(ranges(s.ranges()), std::string("1-3,10,21-27"));
    CHECK_EQ(s.count(), size_t{11});

    CHECK(s.clampTo(23));
    CHECK_EQ(ranges(s.ranges()), std::string("1-3,10,21-22"));
    CHECK(!s.clampTo(23));
    CHECK(s.set({7, 8}));
    CHECK(!s.set({7, 8}));
    CHECK_EQ(s.count(), size_t{2});
    CHECK(s.clear());
    CHECK(!s.clear());
    CHECK_EQ(s.count(), size_t{0});
}

TEST_CASE(row_selection_of_a_million_alternate_rows_stays_exact) {
    RowSelection s;
    s.set({0, 999999});
    for (size_t row = 1; row < 2000; row += 2) s.toggle(row);
    CHECK_EQ(s.count(), size_t{999000});
    CHECK_EQ(s.ranges().size(), size_t{1001}); // 0, 2... 1998, and 2000 on
    CHECK(s.contains(0) && !s.contains(1) && s.contains(1998) && !s.contains(1999) && s.contains(2000));
    s.add({0, 5000});
    CHECK_EQ(s.ranges().size(), size_t{1});
    CHECK_EQ(s.count(), size_t{1000000});
}

// --- Markup ---

TEST_CASE(list_view_is_built_from_markup) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window title="T">
            <ListView id="files" compact="true" singleselect="true" scrollstep="60" smoothscroll="true" tooltip="Files">
                <ListViewColumn header="Name" width="320" minwidth="80" />
                <ListViewColumn header="Date modified" />
                <ListViewColumn header="Size" width="90" align="right" resizable="false" visible="false" />
                <ContextMenu><MenuItem header="_Open" /></ContextMenu>
            </ListView>
        </Window>)");
    auto* list = doc.getById<ListView>("files");
    CHECK(list != nullptr);
    if (!list) return;
    CHECK(list->isCompact());
    CHECK(list->isSingleSelect());
    CHECK_EQ(list->scrollStep(), 60);
    CHECK(list->smoothScrolling());
    CHECK(list->contextMenu() != nullptr);
    CHECK_EQ(list->toolTip(), std::string("Files"));
    CHECK(list->getChildren().empty()); // Columns aren't widgets
    CHECK_EQ(list->columnCount(), 3);
    CHECK_EQ(list->column(0)->header(), std::string("Name"));
    CHECK_EQ(list->column(0)->width(), 320);
    CHECK_EQ(list->column(0)->minWidth(), 80);
    CHECK(list->column(0)->isResizable() && list->column(0)->isVisible());
    CHECK(list->column(0)->alignment() == ListViewColumn::Alignment::Left);
    CHECK_EQ(list->column(1)->width(), ListViewColumn::kDefaultWidth);
    CHECK(list->column(2)->alignment() == ListViewColumn::Alignment::Right);
    CHECK(!list->column(2)->isResizable() && !list->column(2)->isVisible());
    CHECK(list->column(3) == nullptr);
    CHECK_EQ(list->itemCount(), size_t{0});
    CHECK(list->horizontalScrollBar() == velo::ScrollViewer::ScrollBar::Auto);
}

TEST_CASE(list_view_markup_errors) {
    auto error = [](const char* markup) {
        try {
            velo::UIFactory::loadFromMarkup(markup);
        } catch (const velo::MarkupError& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK(error(R"(<Window><ListView><Label text="x" /></ListView></Window>)").find("can contain only <ListViewColumn>s") !=
          std::string::npos);
    CHECK(error(R"(<Window><ListViewColumn header="x" /></Window>)").find("must be inside a <ListView>") != std::string::npos);
    CHECK(error(R"(<Window><ListView><ListViewColumn header="x" align="top" /></ListView></Window>)").find("'left', 'center' or 'right'") !=
          std::string::npos);
    CHECK(error(R"(<Window><ListView><ListViewColumn header="x" width="0" /></ListView></Window>)").find("invalid width") !=
          std::string::npos);
    CHECK(error(R"(<Window><ListView><ListViewColumn text="x" /></ListView></Window>)").find("unknown attribute 'text'") !=
          std::string::npos);
    CHECK(error(R"(<Window><ListView rows="3" /></Window>)").find("unknown attribute 'rows'") != std::string::npos);
}

// --- Layout, columns and the header ---

TEST_CASE(list_view_lays_out_its_header_and_rows) {
    ListFixture t;
    CHECK_EQ(t.list.desiredSize().x, 380); // Its columns
    CHECK_EQ(t.list.desiredSize().y, kHeader + ListView::kDefaultRows * kRow);
    // 100 rows don't fit: a vertical bar beside the rows, below the header
    CHECK_EQ(t.list.viewport().y, 100 + kHeader);
    CHECK_EQ(t.list.viewport().h, 10 * kRow);
    CHECK_EQ(t.list.viewport().w, 400 - ListView::kBarSize);
    CHECK_EQ(t.list.extent().y, 100 * kRow);
    CHECK_EQ(t.list.extent().x, 400 - ListView::kBarSize); // The columns fit: no bar across
    CHECK_EQ(t.visible(), std::string("0-9"));

    const SDL_Rect name = t.list.headerRect(0), size = t.list.headerRect(1);
    CHECK(name.x == 10 && name.y == 100 && name.w == 200 && name.h == kHeader);
    CHECK(size.x == 210 && size.w == 80);
    const SDL_Rect row = t.list.rowRect(3);
    CHECK(row.x == 10 && row.y == 100 + kHeader + 3 * kRow && row.h == kRow);
    const SDL_Rect cell = t.list.cellRect(3, 2);
    CHECK(cell.x == 290 && cell.y == row.y && cell.w == 100 && cell.h == kRow);
    CHECK_EQ(t.list.rowRect(10).h, 0); // Out of view
    CHECK(t.list.rowAt(50, row.y + 5) == std::optional<size_t>(3));
    CHECK(!t.list.rowAt(50, 100 + 5)); // The header

    // Few rows: no bar, and nothing below them
    t.list.setItemCount(4);
    CHECK_EQ(t.list.viewport().w, 400);
    CHECK_EQ(t.visible(), std::string("0-3"));
    CHECK(!t.list.rowAt(50, 100 + kHeader + 4 * kRow + 5));
    t.list.setItemCount(0);
    CHECK_EQ(t.visible(), std::string("(none)"));

    // Compact rows and header
    t.list.setItemCount(100);
    t.list.setCompact(true);
    t.layOut();
    CHECK_EQ(t.list.viewport().y, 100 + ListView::kCompact.headerHeight);
    CHECK_EQ(t.list.rowRect(1).h, ListView::kCompact.rowHeight);
    CHECK_EQ(t.list.extent().y, 100 * ListView::kCompact.rowHeight);
}

TEST_CASE(list_view_setting_the_count_asks_for_nothing) {
    ListFixture t(0);
    t.asked.clear();
    t.list.setItemCount(1000000);
    t.list.refresh();
    t.list.refreshRows(0, 999999);
    t.list.selectAll();
    t.list.scrollToRow(500000);
    t.list.setFocusedRow(999999);
    CHECK(t.asked.empty());
    CHECK_EQ(t.list.selectedCount(), size_t{1000000});
    CHECK_EQ(t.list.selectedRanges().size(), size_t{1});
}

TEST_CASE(list_view_columns_resize_by_dragging_their_border) {
    ListFixture t;
    const int border = 10 + 200, y = 100 + kHeader / 2;
    t.move(border + 2, y);
    t.press(border + 2, y);
    t.move(border + 42, y);
    CHECK_EQ(t.list.column(0)->width(), 240);
    CHECK_EQ(t.list.headerRect(1).x, 250); // The columns after it move
    CHECK(t.log.empty());                  // Reported when the drag ends
    t.move(border - 500, y);
    CHECK_EQ(t.list.column(0)->width(), ListViewColumn::kDefaultMinWidth);
    t.move(border + 62, y);
    t.release(border + 62, y);
    CHECK_EQ(t.list.column(0)->width(), 260);
    CHECK_EQ(t.logged(), std::string("resized 0 to 260"));
    t.move(border + 100, y); // The drag is over
    CHECK_EQ(t.list.column(0)->width(), 260);

    // A press and release without moving reports nothing, nor does it click the header
    t.press(270 + 80 - 1, y);
    t.release(270 + 80 - 1, y);
    CHECK(t.log.empty());

    // A column wider than the view: a bar across, and the header scrolls with the rows
    t.list.column(0)->setWidth(500);
    CHECK_EQ(t.list.extent().x, 680);
    CHECK_EQ(t.list.viewport().h, 10 * kRow - ListView::kBarSize);
    t.list.scrollTo(100, 0);
    CHECK_EQ(t.list.headerRect(0).x, -90);
    CHECK_EQ(t.list.headerRect(0).y, 100);
    CHECK_EQ(t.list.rowRect(0).x, -90);

    // A column that isn't resizable keeps its width; from code it still changes
    t.list.scrollTo(0, 0);
    t.list.column(0)->setWidth(200);
    t.list.column(0)->setResizable(false);
    t.press(border, y);
    t.move(border + 40, y);
    t.release(border + 40, y);
    CHECK_EQ(t.list.column(0)->width(), 200);
    t.list.column(0)->setMinWidth(220);
    CHECK_EQ(t.list.column(0)->width(), 220);
    t.list.column(0)->setWidth(10);
    CHECK_EQ(t.list.column(0)->width(), 220);
    t.logged();
}

TEST_CASE(list_view_double_click_on_a_border_fits_the_column) {
    ListFixture t;
    t.name = [](size_t row) { return row == 7 ? std::string("A much longer name than the others") : "Item"; };
    t.list.refresh();
    const int y = 100 + kHeader / 2;
    t.press(210, y, 1);
    t.release(210, y);
    t.press(210, y, 2);
    t.release(210, y);
    // 34 characters and the padding either side
    CHECK_EQ(t.list.column(0)->width(), 34 * kCharWidth + 2 * ListView::kRegular.cellPadding);
    CHECK_EQ(t.logged(), std::string("resized 0 to 296"));

    // Only the rows in view count: row 7 has scrolled out. The header still fits.
    t.list.scrollToRow(30);
    t.list.scrollToRow(40);
    t.list.autoSizeColumn(0);
    const int header = 4 * kCharWidth + 6 + ListView::kRegular.sortArrow; // "Name" and room for the arrow
    CHECK_EQ(t.list.column(0)->width(), std::max(4 * kCharWidth, header) + 2 * ListView::kRegular.cellPadding);
    CHECK(t.log.empty()); // From code: no callback

    // With icons, the first column holds one before its text
    t.list.rowIcon = [](size_t, int) -> std::shared_ptr<const velo::Image> { return nullptr; };
    t.list.scrollToRow(0);
    t.list.autoSizeColumn(0);
    CHECK_EQ(t.list.column(0)->width(),
             34 * kCharWidth + 2 * ListView::kRegular.cellPadding + ListView::kIconSize + ListView::kRegular.iconGap);
}

// A fast run of presses on a border pairs as on rows: 1 and 2, 3 and 4...
TEST_CASE(list_view_double_clicks_on_a_border_pair_the_presses_of_a_run) {
    ListFixture t;
    t.name = [](size_t row) { return row == 7 ? std::string("A much longer name than the others") : "Item"; };
    t.list.refresh();
    const int y = 100 + kHeader / 2;
    auto click = [&](int x, int clicks) {
        t.press(x, y, clicks);
        t.release(x, y);
    };
    click(210, 1);
    click(210, 2);
    CHECK_EQ(t.list.column(0)->width(), 296);
    t.list.column(0)->setWidth(200); // From code: the border is back under the pointer
    click(210, 3);
    CHECK_EQ(t.list.column(0)->width(), 200);
    click(210, 4);
    CHECK_EQ(t.list.column(0)->width(), 296);
    CHECK_EQ(t.logged(), std::string("resized 0 to 296; resized 0 to 296"));

    // A press on a row and then on the border, or the other way round, is no double-click
    t.list.column(0)->setWidth(200);
    const SDL_Point row = t.at(0);
    t.press(row.x, row.y, 1);
    t.release(row.x, row.y);
    click(210, 2);
    CHECK_EQ(t.list.column(0)->width(), 200);
    t.press(row.x, row.y, 3);
    t.release(row.x, row.y);
    CHECK(t.log.empty());
    t.press(row.x, row.y, 4);
    t.release(row.x, row.y);
    CHECK_EQ(t.logged(), std::string("!0"));

    // Nor are two presses on different borders
    click(210, 1);
    click(210 + 80, 2);
    CHECK_EQ(t.list.column(0)->width(), 200);
    CHECK_EQ(t.list.column(1)->width(), 80);
    CHECK(t.log.empty());
}

TEST_CASE(list_view_header_clicks_and_sort_arrow) {
    ListFixture t;
    const int y = 100 + kHeader / 2;
    t.press(250, y);
    t.release(250, y);
    CHECK_EQ(t.logged(), std::string("header 1"));
    t.press(250, y);
    t.release(50, y); // Released over another header: no click
    t.press(250, y);
    t.release(250, y + 100); // Or over the rows
    CHECK(t.log.empty());
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.selections, 0);

    CHECK_EQ(t.list.sortColumn(), -1);
    t.list.setSortIndicator(1, false);
    CHECK_EQ(t.list.sortColumn(), 1);
    CHECK(!t.list.sortAscending());
    t.list.setSortIndicator(7, true); // No such column
    CHECK_EQ(t.list.sortColumn(), -1);

    // Columns come and go; the arrow stays with its column
    t.list.setSortIndicator(2, true);
    t.list.insertColumn(0, "Icon", 40);
    CHECK_EQ(t.list.sortColumn(), 3);
    CHECK_EQ(t.list.headerRect(1).x, 50);
    t.list.removeColumn(0);
    CHECK_EQ(t.list.sortColumn(), 2);
    t.list.removeColumn(2);
    CHECK_EQ(t.list.sortColumn(), -1);
    CHECK_EQ(t.list.columnCount(), 2);
    CHECK_EQ(t.list.desiredSize().x, 380); // Until the next layout
    t.layOut();
    CHECK_EQ(t.list.desiredSize().x, 280);

    // A hidden column takes no room and keeps its index
    t.list.column(0)->setVisible(false);
    CHECK_EQ(t.list.headerRect(0).w, 0);
    CHECK_EQ(t.list.headerRect(1).x, 10);
    t.press(50, y);
    t.release(50, y);
    CHECK_EQ(t.logged(), std::string("header 1"));
    t.list.clearColumns();
    CHECK_EQ(t.list.columnCount(), 0);
    t.press(50, y);
    t.release(50, y);
    CHECK(t.log.empty());
}

// --- Selecting with the mouse ---

TEST_CASE(list_view_mouse_selects_like_explorer) {
    ListFixture t;
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.focused(), std::string("(none)"));
    t.click(2);
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK_EQ(t.focused(), std::string("2"));
    CHECK_EQ(t.selections, 1);
    t.click(2); // Selected already
    CHECK_EQ(t.selections, 1);

    t.click(5, SDL_KMOD_LCTRL); // Toggles
    CHECK_EQ(t.selected(), std::string("2,5"));
    t.click(2, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("5"));
    CHECK_EQ(t.focused(), std::string("2"));
    CHECK_EQ(t.selections, 3);

    t.click(4);
    t.click(7, SDL_KMOD_LSHIFT); // From the anchor
    CHECK_EQ(t.selected(), std::string("4-7"));
    CHECK_EQ(t.focused(), std::string("7"));
    t.click(1, SDL_KMOD_LSHIFT); // The anchor stays
    CHECK_EQ(t.selected(), std::string("1-4"));
    t.click(9, SDL_KMOD_LCTRL);
    t.click(7, static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT)); // Adds from the new anchor
    CHECK_EQ(t.selected(), std::string("1-4,7-9"));
    CHECK_EQ(t.list.selectedCount(), size_t{7});
    CHECK(t.list.isSelected(8) && !t.list.isSelected(5));

    // A press on a selected row keeps the selection until the release
    t.selections      = 0;
    const SDL_Point p = t.at(3);
    t.press(p.x, p.y);
    CHECK_EQ(t.selected(), std::string("1-4,7-9"));
    CHECK_EQ(t.focused(), std::string("3"));
    CHECK_EQ(t.selections, 0);
    t.release(p.x, p.y);
    CHECK_EQ(t.selected(), std::string("3"));
    CHECK_EQ(t.selections, 1);

    // Released elsewhere (a drag): it stays
    t.click(5, SDL_KMOD_LSHIFT);
    t.press(p.x, p.y);
    t.release(p.x, p.y + 3 * kRow);
    CHECK_EQ(t.selected(), std::string("3-5"));

    // Double-click
    t.click(6);
    t.click(6, SDL_KMOD_NONE, 2);
    CHECK_EQ(t.logged(), std::string("!6"));
    t.click(7, SDL_KMOD_NONE, 2); // The second press of a double-click landed on another row
    CHECK(t.log.empty());

    // Other buttons and presses outside do nothing
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, p.x, p.y, SDL_BUTTON_MIDDLE);
    t.press(p.x, 5);
    CHECK_EQ(t.selected(), std::string("7"));
}

TEST_CASE(list_view_press_below_the_rows_clears_the_selection) {
    ListFixture t(4);
    t.click(1);
    t.click(2, SDL_KMOD_LCTRL);
    const int below = 100 + kHeader + 6 * kRow;
    SDL_SetModState(SDL_KMOD_LCTRL); // Not with Ctrl or Shift held
    t.press(50, below);
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK_EQ(t.selected(), std::string("1-2"));
    t.selections = 0;
    t.press(50, below);
    t.release(50, below);
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.focused(), std::string("2")); // The focused row stays
    CHECK_EQ(t.selections, 1);
    t.press(50, below);
    CHECK_EQ(t.selections, 1);
}

TEST_CASE(list_view_right_press_selects_for_the_context_menu) {
    ListFixture t(6);
    t.click(1);
    t.click(3, SDL_KMOD_LSHIFT);
    t.selections = 0;

    SDL_Point p = t.at(2); // A selected row: the selection stays
    t.rightPress(p.x, p.y);
    CHECK_EQ(t.selected(), std::string("1-3"));
    CHECK(t.list.contextRow() == std::optional<size_t>(2));
    CHECK_EQ(t.focused(), std::string("2"));
    CHECK_EQ(t.selections, 0);

    p = t.at(5); // Another row: only it
    t.rightPress(p.x, p.y);
    CHECK_EQ(t.selected(), std::string("5"));
    CHECK(t.list.contextRow() == std::optional<size_t>(5));
    CHECK_EQ(t.selections, 1);

    t.rightPress(50, 100 + kHeader + 8 * kRow); // Below the rows: none
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK(!t.list.contextRow());
    CHECK_EQ(t.selections, 2);

    // A key makes it the focused row's again, for Shift+F10 and shortcuts
    t.key(SDLK_F5);
    CHECK(t.list.contextRow() == std::optional<size_t>(5));
}

// --- Selecting with the keys ---

TEST_CASE(list_view_keys_move_the_focused_row_and_select_it) {
    ListFixture t;
    CHECK(t.key(SDLK_DOWN)); // Nothing focused yet: the first row
    CHECK_EQ(t.selected(), std::string("0"));
    t.key(SDLK_DOWN);
    t.key(SDLK_DOWN);
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK_EQ(t.focused(), std::string("2"));
    t.key(SDLK_UP);
    CHECK_EQ(t.selected(), std::string("1"));
    t.key(SDLK_PAGEDOWN); // Ten rows in view: a page is nine
    CHECK_EQ(t.selected(), std::string("10"));
    CHECK_EQ(t.visible(), std::string("1-10")); // Scrolled into view
    t.key(SDLK_PAGEUP);
    CHECK_EQ(t.selected(), std::string("1"));
    t.key(SDLK_END);
    CHECK_EQ(t.selected(), std::string("99"));
    CHECK_EQ(t.visible(), std::string("90-99"));
    CHECK(t.key(SDLK_DOWN)); // At the end: used all the same
    t.key(SDLK_PAGEDOWN);
    CHECK_EQ(t.selected(), std::string("99"));
    t.key(SDLK_HOME);
    CHECK_EQ(t.selected(), std::string("0"));
    CHECK_EQ(t.visible(), std::string("0-9"));
    t.key(SDLK_UP);
    t.key(SDLK_PAGEUP);
    CHECK_EQ(t.selected(), std::string("0"));
    CHECK_EQ(t.selections, 8);

    // Shift selects from the anchor
    t.key(SDLK_DOWN);
    t.key(SDLK_DOWN);
    t.key(SDLK_DOWN, SDL_KMOD_LSHIFT);
    t.key(SDLK_DOWN, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("2-4"));
    t.key(SDLK_UP, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("2-3"));
    t.key(SDLK_HOME, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("0-2"));
    t.key(SDLK_END, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("2-99"));
    CHECK_EQ(t.focused(), std::string("99"));

    // Ctrl moves the focused row only; Ctrl+Space toggles it, Space selects it
    t.key(SDLK_HOME);
    t.selections = 0;
    t.key(SDLK_DOWN, SDL_KMOD_LCTRL);
    t.key(SDLK_DOWN, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("0"));
    CHECK_EQ(t.focused(), std::string("2"));
    CHECK_EQ(t.selections, 0);
    t.key(SDLK_SPACE, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("0,2"));
    t.key(SDLK_SPACE, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("0"));
    t.key(SDLK_DOWN, SDL_KMOD_LCTRL);
    t.key(SDLK_SPACE);
    CHECK_EQ(t.selected(), std::string("3"));
    t.key(SDLK_END, SDL_KMOD_LCTRL);
    CHECK_EQ(t.focused(), std::string("99"));
    CHECK_EQ(t.visible(), std::string("90-99"));
    t.key(SDLK_UP, SDL_KMOD_LSHIFT); // From the anchor, where Space left it
    CHECK_EQ(t.selected(), std::string("3-98"));

    // Ctrl+A
    t.selections = 0;
    CHECK(t.key(SDLK_A, SDL_KMOD_LCTRL));
    CHECK_EQ(t.selected(), std::string("0-99"));
    t.key(SDLK_A, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selections, 1);

    // Enter invokes the focused row; keys with Alt are left alone
    CHECK(t.key(SDLK_RETURN));
    CHECK_EQ(t.logged(), std::string("!98"));
    CHECK(!t.key(SDLK_DOWN, SDL_KMOD_LALT));
    t.list.onItemInvoked = nullptr;
    CHECK(!t.key(SDLK_RETURN)); // Left for the default button

    ListFixture empty(0);
    CHECK(!empty.key(SDLK_DOWN));
    CHECK(!empty.key(SDLK_A, SDL_KMOD_LCTRL));
}

TEST_CASE(list_view_selection_over_a_million_rows_is_a_single_range) {
    ListFixture t(1000000);
    t.asked.clear();
    t.key(SDLK_DOWN);
    t.key(SDLK_END, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("0-999999"));
    CHECK_EQ(t.list.selectedCount(), size_t{1000000});
    CHECK_EQ(t.visible(), std::string("999990-999999"));
    t.key(SDLK_HOME);
    t.key(SDLK_A, SDL_KMOD_LCTRL);
    CHECK_EQ(t.list.selectedRanges().size(), size_t{1});
    t.click(4, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("0-3,5-999999"));
    CHECK(t.asked.empty()); // Selecting asks for no texts
}

TEST_CASE(list_view_single_select_keeps_one_row) {
    ListFixture t;
    t.list.selectRange(2, 5);
    t.list.setSingleSelect(true);
    CHECK_EQ(t.selected(), std::string("2"));
    t.click(4);
    t.click(7, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("7"));
    t.click(9, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("9"));
    t.click(9, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.click(3);
    t.key(SDLK_DOWN, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("4"));
    CHECK(!t.key(SDLK_A, SDL_KMOD_LCTRL));
    CHECK_EQ(t.selected(), std::string("4"));
    t.list.selectAll();
    CHECK_EQ(t.selected(), std::string("0"));
    t.list.setSelection({{5, 8}, {20, 30}});
    CHECK_EQ(t.selected(), std::string("5"));
}

TEST_CASE(list_view_selection_from_code_runs_no_callbacks) {
    ListFixture t;
    t.list.selectRow(40);
    CHECK_EQ(t.selected(), std::string("40"));
    CHECK_EQ(t.focused(), std::string("40"));
    CHECK_EQ(t.visible(), std::string("31-40")); // Scrolled to
    t.list.selectRange(50, 45);
    CHECK_EQ(t.selected(), std::string("45-50"));
    t.list.selectRange(10, 12, true);
    t.list.selectRange(98, 500, true); // Cut off at the last row
    t.list.selectRange(200, 300, true);
    CHECK_EQ(t.selected(), std::string("10-12,45-50,98-99"));
    t.list.setSelection({{90, 95}, {3, 1}, {99, 2000}, {4, 4}});
    CHECK_EQ(t.selected(), std::string("1-4,90-95,99"));
    t.list.setFocusedRow(12);
    CHECK_EQ(t.focused(), std::string("12"));
    t.list.setFocusedRow(100);
    CHECK_EQ(t.focused(), std::string("(none)"));
    t.list.selectAll();
    CHECK_EQ(t.list.selectedCount(), size_t{100});
    t.list.clearSelection();
    t.list.selectRow(100); // No such row
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.selections, 0);
}

TEST_CASE(list_view_changed_data_clears_the_selection) {
    ListFixture t;
    t.list.scrollToRow(60);
    t.list.selectRange(55, 58);
    t.list.setFocusedRow(57);
    const int offset = t.list.offset().y;

    t.list.refreshRows(0, 99); // Rows changed: the selection stays
    CHECK_EQ(t.selected(), std::string("55-58"));

    t.list.refresh();
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.focused(), std::string("57"));
    CHECK_EQ(t.list.offset().y, offset); // Where it was

    t.list.selectRange(55, 58);
    t.list.setItemCount(200);
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.list.offset().y, offset);
    CHECK_EQ(t.list.extent().y, 200 * kRow);

    // Fewer rows than the scroll position: the last page, and no focused row past the end
    int scrolls        = 0;
    t.list.onScrolled = [&] { ++scrolls; };
    t.list.setItemCount(30);
    CHECK_EQ(t.visible(), std::string("20-29"));
    CHECK_EQ(t.focused(), std::string("(none)"));
    CHECK_EQ(scrolls, 1);
    CHECK_EQ(t.selections, 0);
}

// --- Type-ahead ---

TEST_CASE(list_view_typing_selects_the_next_row_starting_with_it) {
    ListFixture t(8);
    const std::vector<std::string> names = {"Alpha", "apple", "Banana", "beta", "Cherry", "alps", "Bob 2", "bob's"};
    t.name = [&](size_t row) { return names[row]; };

    CHECK(t.type(SDLK_B, "b"));
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK_EQ(t.selections, 1);
    t.type(SDLK_B, "b"); // Long after: the next one
    CHECK_EQ(t.selected(), std::string("3"));
    t.type(SDLK_A, "a"); // Wraps around, whatever the case
    CHECK_EQ(t.selected(), std::string("5"));
    t.type(SDLK_A, "A", SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("0"));
    CHECK(t.type(SDLK_Z, "z")); // Nothing starts with it: used, and nothing changes
    CHECK_EQ(t.selected(), std::string("0"));
    CHECK(!t.key(SDLK_F2));
    CHECK(!t.key(SDLK_BACKSPACE));
    CHECK(!t.key(SDLK_DELETE));

    // The key is taken, so that menu shortcuts and onKeyDown don't see it;
    // the text after it is what types
    CHECK(t.key(SDLK_B));
    CHECK_EQ(t.selected(), std::string("0"));
    CHECK(t.list.handleTextInput("b"));
    CHECK_EQ(t.selected(), std::string("2"));

    // Characters typed within a second add up
    Uint64 now = 100000 * kMs;
    t.type(SDLK_A, "a", SDL_KMOD_NONE, now);
    CHECK_EQ(t.selected(), std::string("5"));
    t.type(SDLK_L, "l", SDL_KMOD_NONE, now += 300 * kMs);
    CHECK_EQ(t.selected(), std::string("5")); // "al": Alps, still
    t.type(SDLK_P, "p", SDL_KMOD_NONE, now += 900 * kMs);
    t.type(SDLK_H, "h", SDL_KMOD_NONE, now += 900 * kMs);
    CHECK_EQ(t.selected(), std::string("0")); // "alph"
    t.type(SDLK_B, "b", SDL_KMOD_NONE, now += 1100 * kMs); // Too late: starts again
    CHECK_EQ(t.selected(), std::string("2"));

    // The same letter again goes on to the next row, as there is no "bb"
    t.type(SDLK_B, "b", SDL_KMOD_NONE, now += 200 * kMs);
    CHECK_EQ(t.selected(), std::string("3"));
    t.type(SDLK_B, "B", SDL_KMOD_LSHIFT, now += 200 * kMs);
    CHECK_EQ(t.selected(), std::string("6"));

    // A space or other character in a name being typed
    now += 5000 * kMs;
    t.type(SDLK_B, "b", SDL_KMOD_NONE, now);
    t.type(SDLK_O, "o", SDL_KMOD_NONE, now += 100 * kMs);
    t.type(SDLK_B, "b", SDL_KMOD_NONE, now += 100 * kMs);
    CHECK_EQ(t.selected(), std::string("7")); // "bob", from Bob's on
    t.type(SDLK_SPACE, " ", SDL_KMOD_NONE, now += 100 * kMs);
    CHECK_EQ(t.selected(), std::string("6")); // "bob "
    t.key(SDLK_HOME);
    t.type(SDLK_B, "b", SDL_KMOD_NONE, now += 5000 * kMs);
    t.type(SDLK_O, "o", SDL_KMOD_NONE, now += 100 * kMs);
    t.type(SDLK_B, "b", SDL_KMOD_NONE, now += 100 * kMs);
    t.type(SDLK_APOSTROPHE, "'", SDL_KMOD_NONE, now += 100 * kMs);
    CHECK_EQ(t.selected(), std::string("7"));

    // With the first column hidden, the first one that shows is searched
    t.list.column(0)->setVisible(false);
    t.type(SDLK_5, "5", SDL_KMOD_NONE, now += 5000 * kMs); // "5 KB"
    CHECK_EQ(t.selected(), std::string("5"));
}

TEST_CASE(list_view_type_ahead_asks_the_app_when_it_can) {
    ListFixture t(1000000);
    std::vector<std::string> searches;
    t.list.onFindPrefix = [&](std::string_view text, size_t start) -> std::optional<size_t> {
        searches.push_back(std::string(text) + "@" + std::to_string(start));
        if (text == "q") return std::nullopt;
        if (text == "x") return 5000000; // No such row: ignored
        return 700000 + text.size();
    };
    t.asked.clear();
    Uint64 now = 100000 * kMs;
    t.type(SDLK_I, "i", SDL_KMOD_NONE, now);
    CHECK_EQ(t.selected(), std::string("700001"));
    CHECK_EQ(t.visible(), std::string("699992-700001"));
    t.type(SDLK_T, "t", SDL_KMOD_NONE, now += 100 * kMs);
    CHECK_EQ(t.selected(), std::string("700002"));
    t.type(SDLK_Q, "q", SDL_KMOD_NONE, now += 5000 * kMs);
    t.type(SDLK_X, "x", SDL_KMOD_NONE, now += 5000 * kMs);
    CHECK_EQ(t.selected(), std::string("700002"));
    t.list.setFocusedRow(999999);
    t.type(SDLK_I, "i", SDL_KMOD_NONE, now += 5000 * kMs); // After the last row: from the first
    CHECK_EQ(searches.size(), size_t{5});
    if (searches.size() == 5) {
        CHECK_EQ(searches[0], std::string("i@0"));
        CHECK_EQ(searches[1], std::string("it@700001"));
        CHECK_EQ(searches[2], std::string("q@700003"));
        CHECK_EQ(searches[4], std::string("i@0"));
    }
    CHECK(t.asked.empty()); // No texts read
}

namespace {

constexpr SDL_Keycode kOKey = 0xF6; // The key of a Swedish keyboard that types ö
const char* const kO       = "\xC3\xB6"; // ö, two bytes in UTF-8
const char* const kBigO    = "\xC3\x96"; // Ö
constexpr SDL_Keymod kAltGr = static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_RALT); // As Windows reports it

// The searches onFindPrefix is asked for ("text@startRow"), answered from
// names as the list view would without it
struct Searches {
    std::vector<std::string> names;
    std::vector<std::string> asked;

    void attach(ListFixture& t) {
        t.name = [this](size_t row) { return names[row]; };
        t.list.onFindPrefix = [this](std::string_view text, size_t start) -> std::optional<size_t> {
            asked.push_back(std::string(text) + "@" + std::to_string(start));
            for (size_t i = 0; i < names.size(); ++i) {
                const size_t row = (start + i) % names.size();
                std::string name = names[row];
                for (char& c : name) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
                if (name.compare(0, text.size(), text) == 0) return row;
            }
            return std::nullopt;
        };
    }
    std::string all() {
        std::string out;
        for (const auto& entry : asked) out += (out.empty() ? "" : "; ") + entry;
        asked.clear();
        return out.empty() ? "(none)" : out;
    }
};

} // namespace

TEST_CASE(list_view_type_ahead_takes_the_characters_typed_not_the_keys) {
    ListFixture t(8);
    const std::vector<std::string> names = {"-minus", "_build", "1 one", "!bang", "9 nine", "(paren", "__pycache__", "Zeta"};
    t.name = [&](size_t row) { return names[row]; };

    // Shift+minus types "_", Shift+1 "!" and Shift+9 "(" on a US keyboard
    CHECK(t.type(SDLK_MINUS, "_", SDL_KMOD_LSHIFT));
    CHECK_EQ(t.selected(), std::string("1"));
    CHECK(t.type(SDLK_1, "!", SDL_KMOD_LSHIFT));
    CHECK_EQ(t.selected(), std::string("3"));
    CHECK(t.type(SDLK_9, "(", SDL_KMOD_RSHIFT));
    CHECK_EQ(t.selected(), std::string("5"));
    t.type(SDLK_MINUS, "-");
    CHECK_EQ(t.selected(), std::string("0"));
    t.type(SDLK_1, "1");
    CHECK_EQ(t.selected(), std::string("2"));

    // They add up as letters do: "__p"
    Uint64 now = 100000 * kMs;
    t.key(SDLK_HOME, SDL_KMOD_NONE, now);
    t.type(SDLK_MINUS, "_", SDL_KMOD_LSHIFT, now += 5000 * kMs);
    CHECK_EQ(t.selected(), std::string("1"));
    t.type(SDLK_MINUS, "_", SDL_KMOD_LSHIFT, now += 200 * kMs);
    CHECK_EQ(t.selected(), std::string("6"));
    t.type(SDLK_P, "p", SDL_KMOD_NONE, now += 200 * kMs);
    CHECK_EQ(t.selected(), std::string("6"));
    t.type(SDLK_MINUS, "_", SDL_KMOD_LSHIFT, now += 5000 * kMs); // Again from the row after
    CHECK_EQ(t.selected(), std::string("1"));
}

TEST_CASE(list_view_type_ahead_takes_the_keypads_digits_with_num_lock_on) {
    ListFixture t(4);
    const std::vector<std::string> names = {"2023 report", "2024 plan", "2024 report", "notes"};
    t.name = [&](size_t row) { return names[row]; };
    const SDL_Keymod num = SDL_KMOD_NUM;

    Uint64 now = 100000 * kMs;
    CHECK(t.type(SDLK_KP_2, "2", num, now));
    CHECK_EQ(t.selected(), std::string("0"));
    CHECK(t.type(SDLK_KP_0, "0", num, now += 100 * kMs));
    CHECK(t.type(SDLK_KP_2, "2", num, now += 100 * kMs));
    CHECK(t.type(SDLK_KP_4, "4", num, now += 100 * kMs));
    CHECK_EQ(t.selected(), std::string("1")); // "2024"

    // With Num Lock off the keypad's digits move about in Windows and type
    // nothing; text that came all the same wouldn't be typed either
    CHECK(!t.key(SDLK_KP_2, SDL_KMOD_NONE, now += 5000 * kMs));
    CHECK(!t.list.handleTextInput("2"));
    CHECK_EQ(t.selected(), std::string("1"));
    // Its operators type either way
    CHECK(t.key(SDLK_KP_MINUS));
}

TEST_CASE(list_view_type_ahead_steps_by_character_not_by_byte) {
    ListFixture t(5);
    Searches s;
    s.names = {"apple", std::string(kO) + "l", std::string(kBigO) + "rn", std::string(kO) + "ver", "ost"};
    s.attach(t);

    CHECK(t.type(kOKey, kO));
    CHECK_EQ(t.selected(), std::string("1")); // Öl
    t.type(kOKey, kO); // Long after: from the row after
    CHECK_EQ(t.selected(), std::string("3")); // Över: Örn's Ö is another character to the app

    // Typed again at once: there is no "öö", so the next row starting with ö
    Uint64 now = 100000 * kMs;
    t.type(kOKey, kO, SDL_KMOD_NONE, now);
    CHECK_EQ(t.selected(), std::string("1"));
    t.type(kOKey, kO, SDL_KMOD_NONE, now += 200 * kMs);
    CHECK_EQ(t.selected(), std::string("3"));
    t.type(kOKey, kO, SDL_KMOD_NONE, now += 200 * kMs);
    CHECK_EQ(t.selected(), std::string("1"));
    s.asked.clear();

    // Not when a character only shares its first byte: ö then Ö is "öÖ", no
    // row, and nothing moves
    t.type(kOKey, kO, SDL_KMOD_NONE, now += 5000 * kMs);
    CHECK_EQ(t.selected(), std::string("3"));
    t.type(kOKey, kBigO, SDL_KMOD_LSHIFT, now += 200 * kMs);
    CHECK_EQ(t.selected(), std::string("3"));
    CHECK_EQ(s.all(), std::string("\xC3\xB6@2; \xC3\xB6\xC3\x96@3"));
}

TEST_CASE(list_view_type_ahead_gives_the_app_lowercase_ascii_and_the_rest_as_typed) {
    ListFixture t(10);
    std::vector<std::string> searches;
    t.list.onFindPrefix = [&](std::string_view text, size_t start) -> std::optional<size_t> {
        searches.push_back(std::string(text) + "@" + std::to_string(start));
        return 3;
    };
    Uint64 now = 100000 * kMs;
    t.type(SDLK_R, "R", SDL_KMOD_LSHIFT, now);
    t.type(kOKey, kBigO, SDL_KMOD_LSHIFT, now += 100 * kMs);
    t.type(SDLK_MINUS, "_", SDL_KMOD_LSHIFT, now += 100 * kMs);
    CHECK(t.key(0xB4, SDL_KMOD_NONE, now += 100 * kMs)); // A dead key: ´, nothing typed yet
    t.type(SDLK_E, "\xC3\xA9", SDL_KMOD_NONE, now += 100 * kMs); // Then e: é
    t.type(SDLK_E, "E", SDL_KMOD_LSHIFT, now += 100 * kMs);
    CHECK_EQ(searches.size(), size_t{5});
    if (searches.size() == 5) {
        CHECK_EQ(searches[0], std::string("r@0"));
        CHECK_EQ(searches[1], std::string("r\xC3\x96@3"));
        CHECK_EQ(searches[2], std::string("r\xC3\x96_@3"));
        CHECK_EQ(searches[3], std::string("r\xC3\x96_\xC3\xA9@3"));
        CHECK_EQ(searches[4], std::string("r\xC3\x96_\xC3\xA9" "e@3"));
    }

    // No control characters
    searches.clear();
    t.type(SDLK_T, "\t", SDL_KMOD_NONE, now += 5000 * kMs);
    CHECK(searches.empty());
}

TEST_CASE(list_view_type_ahead_adds_text_of_several_characters_whole) {
    ListFixture t(4);
    Searches s;
    // notes.txt, 日本語.txt, 日記.txt, 日記 2.txt
    s.names = {"notes.txt", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E.txt", "\xE6\x97\xA5\xE8\xA8\x98.txt",
               "\xE6\x97\xA5\xE8\xA8\x98 2.txt"};
    s.attach(t);

    // An input method's committed text, which comes with no key press of its own
    CHECK(t.list.handleTextInput("\xE6\x97\xA5\xE8\xA8\x98")); // 日記
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK_EQ(s.all(), std::string("\xE6\x97\xA5\xE8\xA8\x98@0")); // One search for both
    CHECK(t.list.handleTextInput(" 2")); // At once: it adds up
    CHECK_EQ(t.selected(), std::string("3"));
    CHECK_EQ(s.all(), std::string("\xE6\x97\xA5\xE8\xA8\x98 2@2"));

    // Several of the same character in one text step on as typing it again does
    t.list.selectRow(1);
    t.type(SDLK_N, "nn", SDL_KMOD_NONE, 1000000000 * kMs); // Long after the clock's time above
    CHECK_EQ(t.selected(), std::string("0"));
}

TEST_CASE(list_view_space_types_while_typing_and_selects_otherwise) {
    ListFixture t(4);
    Searches s;
    s.names = {"bob", "bobby", "bob x", "carol"};
    s.attach(t);
    t.key(SDLK_HOME);
    CHECK_EQ(t.selected(), std::string("0"));

    Uint64 now = 100000 * kMs;
    t.type(SDLK_B, "b", SDL_KMOD_NONE, now);
    t.type(SDLK_O, "o", SDL_KMOD_NONE, now += 100 * kMs);
    t.type(SDLK_B, "b", SDL_KMOD_NONE, now += 100 * kMs);
    CHECK_EQ(t.selected(), std::string("1")); // From the row after the focused one
    t.key(SDLK_DOWN, SDL_KMOD_LCTRL, now += 100 * kMs); // The focus to "bob x", not selected
    CHECK_EQ(t.selected(), std::string("1"));
    t.selections = 0;
    s.asked.clear();

    // Space within a second: its key selects nothing...
    CHECK(t.key(SDLK_SPACE, SDL_KMOD_NONE, now += 100 * kMs));
    CHECK_EQ(t.selected(), std::string("1"));
    CHECK_EQ(t.selections, 0);
    // ...its text is part of the name
    CHECK(t.list.handleTextInput(" "));
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK_EQ(s.all(), std::string("bob @2"));

    // After a pause it selects the focused row, and its text starts no search
    t.key(SDLK_DOWN, SDL_KMOD_LCTRL, now += 100 * kMs);
    CHECK(t.type(SDLK_SPACE, " ", SDL_KMOD_NONE, now += 5000 * kMs));
    CHECK_EQ(t.selected(), std::string("3"));
    CHECK_EQ(s.all(), std::string("(none)"));
    // Nor does what is typed next go on from a space
    t.type(SDLK_B, "b", SDL_KMOD_NONE, now += 100 * kMs);
    CHECK_EQ(s.all(), std::string("b@0"));
    CHECK_EQ(t.selected(), std::string("0"));

    // Ctrl+Space toggles the focused row, also while typing, and types nothing
    CHECK(t.type(SDLK_SPACE, " ", SDL_KMOD_LCTRL, now += 100 * kMs));
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(s.all(), std::string("(none)"));
}

TEST_CASE(list_view_type_ahead_leaves_ctrl_alt_and_windows_keys_but_takes_altgr) {
    ListFixture t(4);
    Searches s;
    s.names = {"apple", "bravo", "@home", "\xE2\x82\xAC" "uro"}; // €uro
    s.attach(t);

    // Ctrl+B is a shortcut, Alt+B a menu's access key; nor the Windows key
    CHECK(!t.type(SDLK_B, "b", SDL_KMOD_LCTRL));
    CHECK(!t.type(SDLK_B, "b", static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT)));
    CHECK(!t.type(SDLK_B, "b", SDL_KMOD_LALT));
    CHECK(!t.type(SDLK_B, "b", SDL_KMOD_RALT));
    CHECK(!t.type(SDLK_B, "b", SDL_KMOD_LGUI));
    CHECK_EQ(s.all(), std::string("(none)"));
    CHECK_EQ(t.selected(), std::string("(none)"));

    // AltGr, which Windows reports as Ctrl+Alt, types: @ and € on a German
    // keyboard. The key goes on to the window, as Ctrl+Alt may be a shortcut.
    CHECK(!t.key(SDLK_Q, kAltGr));
    CHECK(t.list.handleTextInput("@"));
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK(t.type(SDLK_E, "\xE2\x82\xAC", kAltGr));
    CHECK_EQ(t.selected(), std::string("3"));

    // An Alt code: Alt held while the keypad's digits are typed, Num Lock on
    const SDL_Keymod altNum = static_cast<SDL_Keymod>(SDL_KMOD_LALT | SDL_KMOD_NUM);
    t.key(SDLK_KP_0, altNum);
    t.key(SDLK_KP_9, altNum);
    CHECK(t.type(SDLK_KP_8, "b", altNum)); // 098
    CHECK_EQ(t.selected(), std::string("1"));
}

TEST_CASE(list_view_text_input_area_is_the_focused_row) {
    ListFixture t(100);
    const SDL_Rect view = t.list.viewport();
    SDL_Rect area       = t.list.textInputArea();
    CHECK_EQ(area.x, view.x); // No focused row: the top left
    CHECK_EQ(area.y, view.y);
    t.list.selectRow(3);
    area                = t.list.textInputArea();
    const SDL_Rect row  = t.list.rowRect(3);
    CHECK_EQ(area.x, row.x);
    CHECK_EQ(area.y, row.y);
    CHECK_EQ(area.h, row.h);
    t.list.scrollToRow(80); // Out of view
    area = t.list.textInputArea();
    CHECK_EQ(area.x, view.x);
    CHECK_EQ(area.y, view.y);
}

// --- Scrolling ---

TEST_CASE(list_view_scrolls_itself) {
    ListFixture t;
    t.wheel(-1.0f); // A notch: 48 px
    CHECK_EQ(t.list.offset().y, velo::ScrollViewer::kDefaultStep);
    CHECK_EQ(t.visible(), std::string("1-11")); // Rows 1 and 11 in part
    CHECK_EQ(t.list.headerRect(0).y, 100);      // The header stays
    CHECK_EQ(t.list.rowRect(2).y, 100 + kHeader + 2 * kRow - 48);
    CHECK(t.list.rowAt(50, 100 + kHeader + 1) == std::optional<size_t>(1));
    t.list.setScrollStep(kRow);
    t.wheel(-2.0f);
    CHECK_EQ(t.list.offset().y, 48 + 2 * kRow);
    t.wheel(100.0f);
    CHECK_EQ(t.list.offset().y, 0);

    // scrollToRow() moves as little as it takes
    t.list.scrollToRow(5);
    CHECK_EQ(t.list.offset().y, 0);
    t.list.scrollToRow(10);
    CHECK_EQ(t.list.offset().y, kRow);
    t.list.scrollToRow(99);
    CHECK_EQ(t.visible(), std::string("90-99"));
    t.list.scrollToRow(50);
    CHECK_EQ(t.visible(), std::string("50-59"));
    t.list.scrollToRow(1000); // No such row
    CHECK_EQ(t.visible(), std::string("50-59"));

    // The hovered row follows the content under a pointer that stays put
    t.list.scrollTo(0, 0);
    t.move(50, 100 + kHeader + kRow / 2);
    CHECK(!t.move(51, 100 + kHeader + kRow / 2)); // The same row: nothing to repaint
    CHECK(t.move(51, 100 + kHeader + kRow + 1));

    // Left and Right scroll sideways when the columns don't fit
    CHECK(!t.key(SDLK_RIGHT));
    t.list.column(0)->setWidth(600);
    CHECK(t.key(SDLK_RIGHT));
    CHECK_EQ(t.list.offset().x, t.list.scrollStep());
    CHECK(t.key(SDLK_LEFT));
    CHECK_EQ(t.list.offset().x, 0);
}

TEST_CASE(list_view_scrolls_to_a_row_asked_for_before_its_layout) {
    ListView list;
    list.addColumn("Name");
    list.setItemCount(1000);
    list.scrollToRow(500);
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kCharWidth, 16}; };
    list.measure(ctx);
    list.arrange({0, 0, 300, kHeader + 10 * kRow});
    CHECK(list.visibleRows() && list.visibleRows()->last == 500);
}

TEST_CASE(list_view_holds_millions_of_rows_at_300_percent) {
    ListFixture t(5000000, 3.0f);
    const int row = 3 * kRow;
    CHECK_EQ(t.list.rowRect(0).h, row);
    CHECK_EQ(t.list.extent().y, 480000000); // 5,000,000 rows of 96 px
    t.list.scrollToRow(4999999);
    CHECK_EQ(t.list.offset().y, 480000000 - 10 * row);
    CHECK_EQ(t.visible(), std::string("4999990-4999999"));
    const SDL_Rect last = t.list.rowRect(4999999);
    CHECK_EQ(last.y + last.h, t.list.viewport().y + t.list.viewport().h);
    t.click(4999995);
    CHECK_EQ(t.selected(), std::string("4999995"));
    t.key(SDLK_HOME, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.list.selectedCount(), size_t{4999996});
    CHECK_EQ(t.visible(), std::string("0-9"));
    t.list.scrollToRow(2500000);
    CHECK_EQ(t.visible(), std::string("2499991-2500000"));
    t.wheel(-1.0f); // 48 logical pixels: a row and a half
    CHECK_EQ(t.visible(), std::string("2499992-2500002"));
    CHECK(t.list.rowAt(50, t.list.viewport().y + 1) == std::optional<size_t>(2499992));

    // The most it takes still fits 32-bit pixels at this scale
    t.list.setItemCount(ListView::kMaxItemCount + 5);
    CHECK_EQ(t.list.itemCount(), ListView::kMaxItemCount);
    CHECK_EQ(t.list.extent().y, 960000000);
    t.list.scrollTo(0, INT_MAX);
    CHECK(t.list.visibleRows() && t.list.visibleRows()->last == ListView::kMaxItemCount - 1);
    CHECK(t.list.rowAt(50, t.list.viewport().y + t.list.viewport().h - 1) ==
          std::optional<size_t>(ListView::kMaxItemCount - 1));
}

// --- In a window: what is asked for, drawing, context menus and tooltips ---

namespace {

constexpr const char* kWindow = R"(
    <Window title="Files" width="500" height="400">
        <ListView id="list">
            <ListViewColumn header="Name" width="120" />
            <ListViewColumn header="Size" width="90" align="right" />
            <ListViewColumn header="Type" width="140" />
            <ContextMenu id="menu">
                <MenuItem id="open" header="_Open" shortcut="F7" />
            </ContextMenu>
        </ListView>
    </Window>)";

struct WindowFixture {
    AppFixture f;
    Window& window;
    ListView& list;
    std::string text;
    std::vector<size_t> asked;      // Rows asked for their texts
    std::vector<size_t> askedIcons; // And for their icons and styles
    std::vector<size_t> askedStyles;
    std::vector<int> iconPixels;    // The sizes asked for

    explicit WindowFixture(size_t count) : window(create(f)), list(*window.getById<ListView>("list")) {
        list.cellText = [this](size_t row, int column) -> std::string_view {
            asked.push_back(row);
            text = column == 0 ? "A file with quite a long name " + std::to_string(row) : column == 1 ? "1 KB" : "File";
            return text;
        };
        list.rowIcon = [this](size_t row, int pixels) -> std::shared_ptr<const velo::Image> {
            askedIcons.push_back(row);
            iconPixels.push_back(pixels);
            return nullptr;
        };
        list.rowStyle = [this](size_t row) {
            askedStyles.push_back(row);
            ListView::RowStyle style;
            style.dimmed = row % 2 == 1;
            return style;
        };
        list.setItemCount(count);
        run();
    }

    static Window& create(AppFixture& f) {
        f.app.setToolTipTimes({0, 0, 0}); // Tooltips show at once
        return f.app.createWindow(kWindow);
    }

    void run() { f.app.processEvents(); }
    SDL_Point at(size_t row, int column = 0) const {
        const SDL_Rect cell = list.cellRect(row, column);
        return {cell.x + cell.w / 2, cell.y + cell.h / 2};
    }
    // True if every row in rows is in view, and all rows in view were asked for
    bool onlyInView(const std::vector<size_t>& rows) const {
        const auto visible = list.visibleRows();
        if (!visible) return rows.empty();
        const std::set<size_t> distinct(rows.begin(), rows.end());
        return !distinct.empty() && *distinct.begin() >= visible->first && *distinct.rbegin() <= visible->last &&
               distinct.size() == visible->count();
    }
};

} // namespace

TEST_CASE(list_view_asks_only_for_the_rows_in_view) {
    WindowFixture t(1000000);
    CHECK(t.list.visibleRows().has_value());
    const size_t inView = t.list.visibleRows()->count();
    CHECK(inView >= 8 && inView <= 16);
    CHECK(t.onlyInView(t.asked));
    CHECK(t.onlyInView(t.askedIcons));
    CHECK(t.onlyInView(t.askedStyles));
    CHECK_EQ(t.asked.size(), inView * 3); // Once per cell
    CHECK_EQ(t.askedIcons.size(), inView);

    // A repaint with nothing changed asks for nothing
    t.asked.clear();
    t.askedIcons.clear();
    t.askedStyles.clear();
    t.window.markDirty();
    t.run();
    t.list.selectAll();
    t.run();
    CHECK(t.asked.empty() && t.askedIcons.empty() && t.askedStyles.empty());

    // Far away: only the rows there
    t.list.scrollToRow(600000);
    t.run();
    CHECK(t.onlyInView(t.asked));
    CHECK_EQ(t.asked.size(), t.list.visibleRows()->count() * 3);

    // A row down: only the row that came into view
    t.asked.clear();
    t.list.scrollBy(0, ListView::kRegular.rowHeight);
    t.run();
    CHECK_EQ(t.asked.size(), size_t{3});
    CHECK(!t.asked.empty() && t.asked.front() == t.list.visibleRows()->last);

    // Changed rows: those in view are asked for again, the others never
    t.asked.clear();
    t.list.refreshRows(0, 500000);
    t.list.refreshRows(700000, 999999);
    t.run();
    CHECK(t.asked.empty());
    const size_t first = t.list.visibleRows()->first;
    t.list.refreshRows(first + 1, first + 2);
    t.run();
    CHECK_EQ(t.asked.size(), size_t{6});
    CHECK(std::all_of(t.asked.begin(), t.asked.end(), [&](size_t row) { return row == first + 1 || row == first + 2; }));

    // Everything changed, or another count: what is in view, once
    t.asked.clear();
    t.list.refresh();
    t.run();
    CHECK(t.onlyInView(t.asked));
    CHECK_EQ(t.asked.size(), t.list.visibleRows()->count() * 3);
    t.asked.clear();
    t.list.setItemCount(2000000);
    t.run();
    CHECK(t.onlyInView(t.asked));
    CHECK_EQ(t.asked.size(), t.list.visibleRows()->count() * 3);

    // A narrower column asks for its own cells again, to cut them short
    t.asked.clear();
    t.list.column(2)->setWidth(60);
    t.run();
    CHECK_EQ(t.asked.size(), t.list.visibleRows()->count());
}

TEST_CASE(list_view_scrolls_smoothly_millions_of_pixels_down) {
    AppFixture f;
    f.app.setAnimations(true);
    Window& window = f.app.createWindow(kWindow);
    auto& list     = *window.getById<ListView>("list");
    list.setItemCount(5000000);
    f.app.processEvents();
    list.setSmoothScrolling(true);
    list.scrollTo(0, 150000000);
    const int from = list.offset().y;

    // A glide of one notch passes through pixels a float couldn't tell apart there
    SDL_Event notch{};
    notch.type           = SDL_EVENT_MOUSE_WHEEL;
    notch.wheel.windowID = idOf(window);
    notch.wheel.y        = -1.0f;
    notch.wheel.mouse_x  = static_cast<float>(list.viewport().x + 50);
    notch.wheel.mouse_y  = static_cast<float>(list.viewport().y + 50);
    push(notch);
    f.app.processEvents();
    std::set<int> seen = {list.offset().y};
    for (int frames = 0; list.nextTick() && frames < 100; ++frames) {
        list.tick(list.nextTick());
        seen.insert(list.offset().y);
    }
    CHECK_EQ(list.offset().y, from + 48);
    CHECK(seen.size() >= 6);
    CHECK(std::any_of(seen.begin(), seen.end(), [&](int y) { return (y - from) % 8 != 0; }));
}

TEST_CASE(list_view_clicks_and_keys_in_a_window) {
    WindowFixture t(100);
    int selections            = 0;
    t.list.onSelectionChanged = [&] { ++selections; };
    SDL_Point p               = t.at(2);
    click(t.window, p.x, p.y);
    t.run();
    CHECK(t.window.focusedWidget() == &t.list);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("2"));
    tap(t.window, SDLK_DOWN);
    tap(t.window, SDLK_DOWN, SDL_KMOD_LSHIFT);
    t.run();
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("3-4"));
    CHECK_EQ(selections, 3);
    CHECK(t.window.focusVisible() == false); // A click focused it

    // The wheel scrolls it; a disabled list view takes no input
    SDL_Event e{};
    e.type            = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.windowID  = idOf(t.window);
    e.wheel.y         = -1.0f;
    e.wheel.mouse_x   = static_cast<float>(p.x);
    e.wheel.mouse_y   = static_cast<float>(p.y);
    push(e);
    t.run();
    CHECK_EQ(t.list.offset().y, 48);
    t.list.setEnabled(false);
    click(t.window, p.x, p.y);
    t.run();
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("3-4"));
}

TEST_CASE(list_view_context_menu_knows_its_row) {
    WindowFixture t(5);
    auto* menu = t.window.getById<velo::ContextMenu>("menu");
    std::vector<std::string> opened;
    menu->onOpening = [&](velo::Widget& target) {
        CHECK(&target == &t.list);
        opened.push_back(t.list.contextRow() ? std::to_string(*t.list.contextRow()) : "none");
    };
    int commands = 0;
    t.window.getById<velo::MenuItem>("open")->onClick = [&] { ++commands; };

    SDL_Point p = t.at(3);
    rightClick(t.window, p.x, p.y);
    t.run();
    CHECK(menu->isOpen());
    CHECK(t.window.focusedWidget() == &t.list);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("3"));
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK(!menu->isOpen());

    // Below the rows: the same menu, for no row
    const SDL_Rect view = t.list.viewport();
    rightClick(t.window, view.x + 40, view.y + view.h - 10);
    t.run();
    CHECK(menu->isOpen());
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("(none)"));
    tap(t.window, SDLK_ESCAPE);
    t.run();

    // The Menu key: for the focused row, below it
    t.list.selectRow(1);
    tap(t.window, SDLK_APPLICATION);
    t.run();
    CHECK(menu->isOpen());
    if (const SDL_Rect* rect = menu->openRect()) CHECK_EQ(rect->y, t.list.rowRect(1).y + t.list.rowRect(1).h);
    tap(t.window, SDLK_ESCAPE);
    t.run();

    // A shortcut of the menu: for the focused row too
    rightClick(t.window, p.x, p.y);
    t.run();
    tap(t.window, SDLK_ESCAPE);
    t.run();
    t.list.setFocusedRow(4);
    tap(t.window, SDLK_F7);
    t.run();
    CHECK_EQ(commands, 1);
    CHECK_EQ(opened.size(), size_t{5});
    if (opened.size() == 5) {
        CHECK_EQ(opened[0], std::string("3"));
        CHECK_EQ(opened[1], std::string("none"));
        CHECK_EQ(opened[2], std::string("1"));
        CHECK_EQ(opened[4], std::string("4"));
    }
}

TEST_CASE(list_view_cut_cells_show_their_text_as_a_tooltip) {
    WindowFixture t(20);
    // The names don't fit their column; "File" fits its own
    SDL_Point p = t.at(2, 0);
    Uint64 part = 0, other = 0;
    CHECK_EQ(t.list.toolTipAt(p.x, p.y, part), std::string("A file with quite a long name 2"));
    CHECK(part != 0);
    CHECK_EQ(t.list.toolTipAt(p.x + 3, p.y + 3, other), std::string("A file with quite a long name 2"));
    CHECK_EQ(other, part); // The same cell
    SDL_Point fits = t.at(2, 2);
    CHECK(t.list.toolTipAt(fits.x, fits.y, other).empty());
    CHECK_EQ(other, Uint64{0});

    mouseMove(t.window, p.x, p.y);
    t.run();
    CHECK(t.window.toolTipWidget() == &t.list);
    const SDL_Rect shown = t.window.toolTipRect() ? *t.window.toolTipRect() : SDL_Rect{0, 0, 0, 0};

    // On to the next row's name: another tooltip, at the pointer's new place
    SDL_Point next = t.at(3, 0);
    mouseMove(t.window, next.x, next.y);
    t.run();
    CHECK(t.window.toolTipWidget() == &t.list);
    CHECK(t.window.toolTipRect() && t.window.toolTipRect()->y == shown.y + ListView::kRegular.rowHeight);
    CHECK_EQ(t.list.toolTipAt(next.x, next.y, other), std::string("A file with quite a long name 3"));
    CHECK(other != part && other != 0);

    // A cell that fits has none
    mouseMove(t.window, fits.x, fits.y);
    t.run();
    CHECK(t.window.toolTipWidget() == nullptr);

    // A row's own tooltip, over any of its cells; rows without one go on as before
    t.list.rowToolTip = [](size_t row) -> std::string_view { return row == 2 ? "Second row" : ""; };
    t.list.refresh();
    t.run();
    CHECK_EQ(t.list.toolTipAt(fits.x, fits.y, part), std::string("Second row"));
    CHECK_EQ(t.list.toolTipAt(p.x, p.y, other), std::string("Second row"));
    CHECK_EQ(other, part);
    CHECK_EQ(t.list.toolTipAt(next.x, next.y, other), std::string("A file with quite a long name 3"));
    mouseMove(t.window, fits.x, fits.y + 1);
    t.run();
    CHECK(t.window.toolTipWidget() == &t.list);

    // A cell's own goes before the row's, which the other cells keep, from either side
    t.list.cellToolTip = [](size_t row, int column) -> std::string_view { return row == 2 && column == 0 ? "A cell" : ""; };
    t.list.refresh();
    t.run();
    const SDL_Point first = t.at(2, 0), second = t.at(2, 1);
    Uint64 cellPart = 0, rowPart = 0;
    CHECK_EQ(t.list.toolTipAt(second.x, second.y, rowPart), std::string("Second row"));
    CHECK_EQ(t.list.toolTipAt(first.x, first.y, cellPart), std::string("A cell"));
    CHECK(cellPart != rowPart && cellPart != 0);
    CHECK_EQ(t.list.toolTipAt(second.x, second.y, other), std::string("Second row"));
    CHECK_EQ(other, rowPart);
    CHECK_EQ(t.list.toolTipAt(next.x, next.y, other), std::string("A file with quite a long name 3"));
    t.list.cellToolTip = nullptr;

    // Wide enough for the names: no tooltips left, but the list view's own
    t.list.rowToolTip = nullptr;
    t.list.column(0)->setWidth(400);
    t.run();
    next = t.at(3, 0);
    CHECK(t.list.toolTipAt(next.x, next.y, other).empty());
    t.list.setToolTip("Files");
    CHECK_EQ(t.list.toolTipAt(next.x, next.y, other), std::string("Files"));
    CHECK_EQ(other, Uint64{0});
}

// --- Editing a cell in place ---

namespace {

constexpr const char* kEditWindow = R"(
    <Window title="Files" width="500" height="400">
        <StackPanel>
            <Button id="other" text="Other" />
            <ListView id="list" height="300">
                <ListViewColumn header="Name" width="120" />
                <ListViewColumn header="Size" width="90" align="right" />
                <ListViewColumn header="Type" width="140" />
                <ContextMenu id="menu">
                    <MenuItem id="open" header="_Open" shortcut="F7" />
                </ContextMenu>
            </ListView>
        </StackPanel>
    </Window>)";

// A list of files "report <row>.txt" under a button, with what the edit
// callbacks were told
struct EditFixture {
    AppFixture f;
    Window& window;
    ListView& list;
    velo::Button& other;
    velo::TextBox& box;
    std::string text;
    std::vector<std::string> committed; // "row/column=text"
    std::vector<std::string> cancelled; // "row/column"

    explicit EditFixture(size_t count = 100)
        : window(f.app.createWindow(kEditWindow)), list(*window.getById<ListView>("list")),
          other(*window.getById<velo::Button>("other")), box(list.editBox()) {
        list.cellText = [this](size_t row, int column) -> std::string_view {
            text = column == 0 ? "report " + std::to_string(row) + ".txt" : column == 1 ? "1 KB" : "File";
            return text;
        };
        list.onEditCommitted = [this](size_t row, int column, std::string_view newText) {
            committed.push_back(std::to_string(row) + "/" + std::to_string(column) + "=" + std::string(newText));
        };
        list.onEditCancelled = [this](size_t row, int column) {
            cancelled.push_back(std::to_string(row) + "/" + std::to_string(column));
        };
        list.setItemCount(count);
        run();
    }

    void run() { f.app.processEvents(); }
    void type(const char* utf8) {
        typeText(window, utf8);
        run();
    }
    void hit(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        tap(window, code, mod);
        run();
    }
    void clickAt(int x, int y) {
        click(window, x, y);
        run();
    }
    SDL_Point at(size_t row, int column = 0) const {
        const SDL_Rect cell = list.cellRect(row, column);
        return {cell.x + cell.w / 2, cell.y + cell.h / 2};
    }
    std::string commits() {
        std::string out;
        for (const auto& entry : committed) out += (out.empty() ? "" : "; ") + entry;
        committed.clear();
        return out.empty() ? "(none)" : out;
    }
    std::string cancels() {
        std::string out;
        for (const auto& entry : cancelled) out += (out.empty() ? "" : "; ") + entry;
        cancelled.clear();
        return out.empty() ? "(none)" : out;
    }
};

} // namespace

TEST_CASE(list_view_edits_a_cell_and_enter_commits) {
    EditFixture t;
    int invoked          = 0;
    t.list.onItemInvoked = [&](size_t) { ++invoked; };
    CHECK(!t.list.isEditing());
    CHECK(!t.list.editingRow().has_value());
    CHECK_EQ(t.list.editingColumn(), -1);

    CHECK(t.list.beginEdit(2));
    t.run();
    CHECK(t.list.isEditing());
    CHECK(t.list.editingRow() == std::optional<size_t>(2));
    CHECK_EQ(t.list.editingColumn(), 0); // The first shown column
    CHECK(t.window.focusedWidget() == &t.list); // It took the focus
    CHECK(t.box.isFocused());
    CHECK_EQ(t.box.getText(), std::string("report 2.txt"));
    CHECK_EQ(t.box.selectionStart(), size_t{0}); // All of it: typing replaces it
    CHECK_EQ(t.box.selectionEnd(), t.box.getText().size());
    CHECK(SDL_TextInputActive(t.window.sdlWindow()));
    CHECK(t.list.nextTick() != 0); // Its caret blinks

    t.type("notes.txt");
    CHECK_EQ(t.box.getText(), std::string("notes.txt"));
    CHECK_EQ(t.commits(), std::string("(none)")); // Not yet

    t.hit(SDLK_RETURN);
    CHECK(!t.list.isEditing());
    CHECK(!t.box.isFocused());
    CHECK_EQ(t.commits(), std::string("2/0=notes.txt"));
    CHECK_EQ(t.cancels(), std::string("(none)"));
    CHECK(t.window.focusedWidget() == &t.list);
    CHECK(SDL_TextInputActive(t.window.sdlWindow())); // Still: the list view's own, for type-ahead
    CHECK_EQ(invoked, 0); // Enter was the box's
    CHECK_EQ(t.box.bounds.w > 0, true); // Where it last was; it isn't drawn

    // The keypad's Enter too, in another column
    CHECK(t.list.beginEdit(4, 2));
    t.type("Folder");
    t.hit(SDLK_KP_ENTER);
    CHECK_EQ(t.commits(), std::string("4/2=Folder"));
}

TEST_CASE(list_view_escape_cancels_an_edit) {
    EditFixture t;
    CHECK(t.list.beginEdit(3, 0));
    t.type("other");
    t.hit(SDLK_ESCAPE);
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("(none)"));
    CHECK_EQ(t.cancels(), std::string("3/0"));
    CHECK(t.window.focusedWidget() == &t.list);

    // From code: as Esc, and as Enter
    CHECK(t.list.beginEdit(3));
    t.type("other");
    t.list.cancelEdit();
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.cancels(), std::string("3/0"));
    CHECK(t.list.beginEdit(3));
    t.type("other");
    t.list.commitEdit();
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("3/0=other")); // Before it returned
    t.list.commitEdit(); // Nothing to end
    t.list.cancelEdit();
    CHECK_EQ(t.commits(), std::string("(none)"));
    CHECK_EQ(t.cancels(), std::string("(none)"));
}

TEST_CASE(list_view_unchanged_text_commits_nothing_and_an_empty_one_does) {
    EditFixture t;
    CHECK(t.list.beginEdit(1));
    t.hit(SDLK_RETURN);
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("(none)"));
    CHECK_EQ(t.cancels(), std::string("(none)"));

    // Typed, and back to what it was
    CHECK(t.list.beginEdit(1));
    t.type("x");
    t.hit(SDLK_Z, SDL_KMOD_LCTRL); // Undo
    CHECK_EQ(t.box.getText(), std::string("report 1.txt"));
    t.hit(SDLK_RETURN);
    CHECK_EQ(t.commits(), std::string("(none)"));

    // An empty text is the app's to judge
    CHECK(t.list.beginEdit(1));
    t.hit(SDLK_DELETE); // The selection: all of it
    CHECK_EQ(t.box.getText(), std::string(""));
    t.hit(SDLK_RETURN);
    CHECK_EQ(t.commits(), std::string("1/0="));
}

TEST_CASE(list_view_edit_starts_with_the_text_and_selection_asked_for) {
    EditFixture t;
    ListView::EditOptions edit;
    edit.selection = {0, 8}; // "report 5" of "report 5.txt"
    CHECK(t.list.beginEdit(5, 0, edit));
    t.run();
    CHECK_EQ(t.box.getText(), std::string("report 5.txt"));
    CHECK_EQ(t.box.selectionStart(), size_t{0});
    CHECK_EQ(t.box.selectionEnd(), size_t{8});
    CHECK_EQ(t.box.caret(), size_t{8});
    t.type("notes");
    CHECK_EQ(t.box.getText(), std::string("notes.txt"));
    t.hit(SDLK_RETURN);
    CHECK_EQ(t.commits(), std::string("5/0=notes.txt"));

    // Another text than the cell shows; a selection past its end is clamped,
    // and one inside a character moves back to its start
    edit.text      = "caf\xC3\xA9";
    edit.selection = {4, 100};
    CHECK(t.list.beginEdit(5, 0, edit));
    CHECK_EQ(t.box.getText(), std::string("caf\xC3\xA9"));
    CHECK_EQ(t.box.selectionStart(), size_t{3});
    CHECK_EQ(t.box.selectionEnd(), size_t{5});
    t.hit(SDLK_RETURN); // Unchanged from what it started with, though not what the cell shows
    CHECK_EQ(t.commits(), std::string("(none)"));

    // Only a caret
    edit.selection = {3, 3};
    CHECK(t.list.beginEdit(5, 0, edit));
    CHECK(!t.box.hasSelection());
    CHECK_EQ(t.box.caret(), size_t{3});
    t.type("!");
    t.hit(SDLK_RETURN);
    CHECK_EQ(t.commits(), std::string("5/0=caf!\xC3\xA9"));

    // An empty text to start with
    edit           = {};
    edit.text      = "";
    CHECK(t.list.beginEdit(5, 0, edit));
    CHECK_EQ(t.box.getText(), std::string(""));
    t.type("new");
    t.hit(SDLK_RETURN);
    CHECK_EQ(t.commits(), std::string("5/0=new"));
}

TEST_CASE(list_view_begin_edit_needs_a_cell_and_the_focus) {
    EditFixture t(10);
    CHECK(!t.list.beginEdit(10));    // No such row
    CHECK(!t.list.beginEdit(0, 3));  // No such column
    CHECK(!t.list.beginEdit(0, -2));
    t.list.column(1)->setVisible(false);
    CHECK(!t.list.beginEdit(0, 1));  // Hidden: no cell to put the box over
    CHECK(!t.list.isEditing());
    CHECK(t.window.focusedWidget() != &t.list); // Nor did it take the focus

    // The first shown column, when that isn't column 0
    t.list.column(0)->setVisible(false);
    CHECK(t.list.beginEdit(0));
    CHECK_EQ(t.list.editingColumn(), 2);
    CHECK_EQ(t.box.getText(), std::string("File"));
    t.list.cancelEdit();
    t.list.column(0)->setVisible(true);
    t.list.column(1)->setVisible(true);
    t.cancels();

    // A disabled list view can't take the focus; one outside a window neither
    t.list.setEnabled(false);
    CHECK(!t.list.beginEdit(0));
    t.list.setEnabled(true);
    ListView loose;
    loose.addColumn("Name");
    loose.setItemCount(3);
    CHECK(!loose.beginEdit(0));

    // The focus comes from another widget
    t.window.setFocus(&t.other);
    CHECK(t.list.beginEdit(0));
    CHECK(t.window.focusedWidget() == &t.list);
    CHECK(t.box.isFocused());

    // The same cell again: the edit stays as it is
    t.type("typed");
    CHECK(t.list.beginEdit(0, 0));
    CHECK_EQ(t.box.getText(), std::string("typed"));
    CHECK_EQ(t.commits(), std::string("(none)"));

    // Another cell: the first edit is committed
    CHECK(t.list.beginEdit(1, 0));
    CHECK(t.list.editingRow() == std::optional<size_t>(1));
    CHECK_EQ(t.box.getText(), std::string("report 1.txt"));
    CHECK_EQ(t.commits(), std::string("0/0=typed"));
    CHECK_EQ(t.cancels(), std::string("(none)"));
}

TEST_CASE(list_view_focus_leaving_commits_an_edit) {
    EditFixture t;
    // The focus moved from code: the app hears once the window is done with it
    CHECK(t.list.beginEdit(2));
    t.type("moved");
    t.window.setFocus(&t.other);
    CHECK(!t.list.isEditing());
    t.run();
    CHECK_EQ(t.commits(), std::string("2/0=moved"));
    CHECK(t.window.focusedWidget() == &t.other);

    // A click on another widget
    CHECK(t.list.beginEdit(2));
    t.type("clicked");
    clickCenter(t.window, "other");
    t.run();
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("2/0=clicked"));
    CHECK(t.window.focusedWidget() == &t.other);

    // Tab
    CHECK(t.list.beginEdit(2));
    t.type("tabbed");
    t.hit(SDLK_TAB);
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("2/0=tabbed"));
    CHECK(t.window.focusedWidget() == &t.other);

    // The window is deactivated
    CHECK(t.list.beginEdit(2));
    t.type("away");
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("2/0=away"));
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.run();

    // Unchanged: nothing to tell
    CHECK(t.list.beginEdit(2));
    t.window.setFocus(&t.other);
    t.run();
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("(none)"));
    CHECK_EQ(t.cancels(), std::string("(none)"));

    // The rows changed before the app could hear of it: the text is nobody's
    CHECK(t.list.beginEdit(2));
    t.type("late");
    t.window.setFocus(&t.other);
    t.list.refresh();
    t.run();
    CHECK_EQ(t.commits(), std::string("(none)"));
    CHECK_EQ(t.cancels(), std::string("2/0"));
}

TEST_CASE(list_view_press_outside_the_edit_box_commits_and_goes_on) {
    EditFixture t;
    int selections            = 0;
    t.list.onSelectionChanged = [&] { ++selections; };
    t.list.selectRow(2);
    CHECK(t.list.beginEdit(2));
    t.type("renamed");

    // In the box: the caret goes there, the edit goes on
    const SDL_Rect box = t.box.bounds;
    t.clickAt(box.x + box.w - 3, box.y + box.h / 2);
    CHECK(t.list.isEditing());
    CHECK_EQ(t.box.caret(), t.box.getText().size());
    CHECK(!t.box.hasSelection());
    t.clickAt(box.x + 1, box.y + box.h / 2);
    CHECK_EQ(t.box.caret(), size_t{0});
    CHECK_EQ(selections, 0);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("2"));

    // Dragging in it selects text
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, box.x + 1, box.y + box.h / 2);
    mouseMove(t.window, box.x + box.w + 200, box.y + box.h + 60); // Past the box: still its drag
    t.run();
    CHECK_EQ(t.box.selectionStart(), size_t{0});
    CHECK_EQ(t.box.selectionEnd(), t.box.getText().size());
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, box.x + box.w + 200, box.y + box.h + 60);
    t.run();
    CHECK(t.list.isEditing());
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("2"));

    // The wheel and the scroll bar scroll, the box with its row
    SDL_Event notch{};
    notch.type           = SDL_EVENT_MOUSE_WHEEL;
    notch.wheel.windowID = idOf(t.window);
    notch.wheel.y        = -1.0f;
    notch.wheel.mouse_x  = static_cast<float>(box.x + 5); // Over the box
    notch.wheel.mouse_y  = static_cast<float>(box.y + 5);
    push(notch);
    t.run();
    CHECK(t.list.isEditing());
    CHECK_EQ(t.list.offset().y, 48);
    CHECK_EQ(t.box.bounds.y, box.y - 48);
    const SDL_Rect view = t.list.viewport();
    t.clickAt(view.x + view.w + 4, view.y + view.h - 10); // The bar's track: a page down
    CHECK(t.list.isEditing());
    CHECK(t.list.offset().y > 48);
    CHECK_EQ(t.box.bounds.w, 0); // Out of view
    CHECK_EQ(t.commits(), std::string("(none)"));
    t.list.scrollTo(0, 0);
    t.run();
    CHECK_EQ(t.box.bounds.y, box.y);

    // Another row: commits, and selects that row as the press does anyway
    const SDL_Point p = t.at(5);
    t.clickAt(p.x, p.y);
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("2/0=renamed"));
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("5"));
    CHECK_EQ(selections, 1);
    CHECK(t.window.focusedWidget() == &t.list);

    // A header: commits, and the header is clicked
    std::string clicked;
    t.list.onHeaderClicked = [&](int column) { clicked += std::to_string(column); };
    CHECK(t.list.beginEdit(5));
    t.type("again");
    const SDL_Rect header = t.list.headerRect(2);
    t.clickAt(header.x + header.w / 2, header.y + header.h / 2);
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("5/0=again"));
    CHECK_EQ(clicked, std::string("2"));

    // Below the rows of a short list
    t.list.setItemCount(3);
    CHECK(t.list.beginEdit(1));
    t.type("short");
    t.clickAt(view.x + 40, view.y + view.h - 10);
    CHECK_EQ(t.commits(), std::string("1/0=short"));
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("(none)"));
}

TEST_CASE(list_view_keys_are_the_edit_boxes_while_editing) {
    EditFixture t;
    int selections = 0, invoked = 0, commands = 0;
    t.list.onSelectionChanged = [&] { ++selections; };
    t.list.onItemInvoked      = [&](size_t) { ++invoked; };
    t.window.getById<velo::MenuItem>("open")->onClick = [&] { ++commands; };
    std::vector<SDL_Keycode> unused;
    t.window.onKeyDown = [&](const SDL_KeyboardEvent& key) {
        unused.push_back(key.key);
        return false;
    };
    t.list.selectRow(2);
    ListView::EditOptions edit;
    edit.selection = {6, 6};
    CHECK(t.list.beginEdit(2, 0, edit));
    t.run();

    // The keys that move the focused row do nothing, and scroll nothing
    for (SDL_Keycode key : {SDLK_DOWN, SDLK_UP, SDLK_PAGEDOWN, SDLK_PAGEUP}) {
        t.hit(key);
        t.hit(key, SDL_KMOD_LSHIFT);
        t.hit(key, SDL_KMOD_LCTRL);
    }
    CHECK(t.list.focusedRow() == std::optional<size_t>(2));
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("2"));
    CHECK_EQ(t.list.offset().y, 0);
    CHECK_EQ(t.box.caret(), size_t{6});
    CHECK(unused.empty());

    // Home and End move the caret, with Shift they select text
    t.hit(SDLK_END);
    CHECK_EQ(t.box.caret(), t.box.getText().size());
    t.hit(SDLK_HOME, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.box.selectedText(), std::string("report 2.txt"));
    CHECK(t.list.focusedRow() == std::optional<size_t>(2));
    t.hit(SDLK_LEFT);
    CHECK(!t.box.hasSelection());

    // Ctrl+A selects the text, not the rows
    t.hit(SDLK_A, SDL_KMOD_LCTRL);
    CHECK_EQ(t.box.selectedText(), std::string("report 2.txt"));
    CHECK_EQ(t.list.selectedCount(), size_t{1});

    // Letters and Space type: no type-ahead, no selecting
    t.list.setFocusedRow(7);
    t.hit(SDLK_R);
    t.hit(SDLK_SPACE);
    CHECK(unused.empty());
    t.hit(SDLK_SPACE, SDL_KMOD_LCTRL); // Not the box's, and not the list view's now: left for the app
    CHECK_EQ(unused.size(), size_t{1});
    unused.clear();
    CHECK(t.list.focusedRow() == std::optional<size_t>(7));
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("2"));
    t.type("r ");
    CHECK_EQ(t.box.getText(), std::string("r "));

    // Del is the box's, and so is a key that types, whatever the menus say
    t.hit(SDLK_HOME);
    t.hit(SDLK_DELETE);
    CHECK_EQ(t.box.getText(), std::string(" "));
    CHECK_EQ(selections, 0);
    CHECK(unused.empty());
    CHECK(t.list.isEditing());

    // Keys the box doesn't use work as usual, and the edit goes on: a
    // shortcut of the list view's menu, a key for the app
    t.hit(SDLK_F7);
    CHECK_EQ(commands, 1);
    t.hit(SDLK_F5);
    CHECK_EQ(unused.size(), size_t{1});
    CHECK(t.list.isEditing());

    t.hit(SDLK_RETURN);
    CHECK_EQ(invoked, 0);
    CHECK_EQ(t.commits(), std::string("2/0= "));

    // Afterwards they are the list view's again
    t.hit(SDLK_DOWN);
    CHECK(t.list.focusedRow() == std::optional<size_t>(8));
    t.hit(SDLK_RETURN);
    CHECK_EQ(invoked, 1);
}

TEST_CASE(list_view_changed_data_cancels_an_edit) {
    EditFixture t;
    CHECK(t.list.beginEdit(2));
    t.type("typed");

    // These rows show something else: the edit stays, its own row included
    t.list.refreshRows(0, 50);
    t.list.refreshRow(2);
    t.run();
    CHECK(t.list.isEditing());
    CHECK_EQ(t.box.getText(), std::string("typed"));
    CHECK(t.box.isFocused());

    // Everything changed: row 2 may be another file
    t.list.refresh();
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.cancels(), std::string("2/0"));
    CHECK_EQ(t.commits(), std::string("(none)"));
    t.run();
    CHECK_EQ(t.commits(), std::string("(none)"));

    CHECK(t.list.beginEdit(2));
    t.type("typed");
    t.list.setItemCount(100);
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.cancels(), std::string("2/0"));
    t.list.setItemCount(50); // Not editing: nothing to cancel
    t.list.refresh();
    CHECK_EQ(t.cancels(), std::string("(none)"));

    // The callback may start another edit: the list view is as it will be
    t.list.onEditCancelled = [&](size_t row, int column) {
        t.cancelled.push_back(std::to_string(row) + "/" + std::to_string(column));
        CHECK_EQ(t.list.itemCount(), size_t{20});
        if (t.cancelled.size() == 1) CHECK(t.list.beginEdit(0));
    };
    CHECK(t.list.beginEdit(2));
    t.list.setItemCount(20);
    CHECK(t.list.editingRow() == std::optional<size_t>(0));
    t.list.cancelEdit();
    CHECK_EQ(t.cancels(), std::string("2/0; 0/0"));
}

TEST_CASE(list_view_column_changes_follow_or_cancel_an_edit) {
    EditFixture t;
    CHECK(t.list.beginEdit(1, 1));
    t.type("2 KB");
    const SDL_Rect before = t.box.bounds;

    // Resizing a column before it moves the box
    t.list.column(0)->setWidth(160);
    t.run();
    CHECK(t.list.isEditing());
    CHECK_EQ(t.box.bounds.x, before.x + 40);

    // Columns added and removed before it: its index moves, the edit stays
    t.list.insertColumn(0, "New", 50);
    CHECK_EQ(t.list.editingColumn(), 2);
    t.run();
    CHECK_EQ(t.box.bounds.x, before.x + 90);
    t.list.removeColumn(0);
    CHECK_EQ(t.list.editingColumn(), 1);
    t.list.removeColumn(2); // After it
    t.list.column(0)->setVisible(false);
    CHECK(t.list.isEditing());
    CHECK_EQ(t.list.editingColumn(), 1);
    CHECK_EQ(t.cancels(), std::string("(none)"));

    // Hiding its own column cancels
    t.list.column(1)->setVisible(false);
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.cancels(), std::string("1/1"));
    t.list.column(1)->setVisible(true);

    // And so does removing it, or all of them
    CHECK(t.list.beginEdit(1, 1));
    t.list.removeColumn(1);
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.cancels(), std::string("1/1"));
    t.list.column(0)->setVisible(true);
    CHECK(t.list.beginEdit(1, 0));
    t.list.clearColumns();
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.cancels(), std::string("1/0"));
    CHECK_EQ(t.commits(), std::string("(none)"));
}

TEST_CASE(list_view_edit_can_begin_again_from_its_commit) {
    EditFixture t;
    // The app refuses "bad" and lets the user fix it
    t.list.onEditCommitted = [&](size_t row, int column, std::string_view text) {
        t.committed.push_back(std::to_string(row) + "/" + std::to_string(column) + "=" + std::string(text));
        CHECK(t.list.editingRow() != std::optional<size_t>(row)); // That edit is over
        if (text == "bad") {
            ListView::EditOptions again;
            again.text = std::string(text);
            CHECK(t.list.beginEdit(row, column, again));
        }
    };
    CHECK(t.list.beginEdit(4));
    t.type("bad");
    t.hit(SDLK_RETURN);
    CHECK_EQ(t.commits(), std::string("4/0=bad"));
    CHECK(t.list.isEditing());
    CHECK(t.list.editingRow() == std::optional<size_t>(4));
    CHECK_EQ(t.box.getText(), std::string("bad"));
    CHECK_EQ(t.box.selectedText(), std::string("bad"));
    CHECK(t.box.isFocused());
    CHECK(SDL_TextInputActive(t.window.sdlWindow()));

    // Enter on the refused text, unchanged, gives up: nothing to tell
    t.hit(SDLK_RETURN);
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("(none)"));

    // After the focus left: the callback takes it back
    CHECK(t.list.beginEdit(4));
    t.type("bad");
    clickCenter(t.window, "other");
    t.run();
    CHECK_EQ(t.commits(), std::string("4/0=bad"));
    CHECK(t.list.isEditing());
    CHECK(t.window.focusedWidget() == &t.list);
    CHECK(t.box.isFocused());
    t.type("good");
    t.hit(SDLK_RETURN);
    CHECK_EQ(t.commits(), std::string("4/0=good"));
    CHECK(!t.list.isEditing());

    // From beginEdit() for another cell, whose edit gives way to the refused one
    CHECK(t.list.beginEdit(4));
    t.type("bad");
    CHECK(t.list.beginEdit(6));
    CHECK_EQ(t.commits(), std::string("4/0=bad"));
    CHECK(t.list.editingRow() == std::optional<size_t>(4));
    CHECK_EQ(t.box.getText(), std::string("bad"));
    t.list.cancelEdit();

    // The callback may change the rows
    t.list.onEditCommitted = [&](size_t, int, std::string_view) { t.list.setItemCount(7); };
    CHECK(t.list.beginEdit(4));
    t.type("x");
    t.hit(SDLK_RETURN);
    CHECK_EQ(t.list.itemCount(), size_t{7});
    CHECK(!t.list.isEditing());
}

TEST_CASE(list_view_edit_box_covers_the_cells_text) {
    EditFixture t;
    // With and without icons, regular and compact, at two scales: the box's
    // text starts where the cell's does, and the box stays in its row
    t.list.column(0)->setWidth(200); // Room for the name
    for (const float scale : {1.0f, 1.5f}) {
        t.f.app.setScaleFactor(scale);
        t.run();
        auto px = [scale](int logical) { return velo::scaled(logical, scale); };
        for (const bool compact : {false, true}) {
            for (const bool icons : {false, true}) {
                t.list.setCompact(compact);
                t.list.rowIcon = icons ? decltype(t.list.rowIcon)([](size_t, int) { return nullptr; }) : nullptr;
                t.list.refresh();
                CHECK(t.list.beginEdit(3));
                t.run();
                const ListView::Sizes& size = t.list.sizes();
                const SDL_Rect cell = t.list.cellRect(3, 0), box = t.box.bounds;
                const int before    = icons ? px(ListView::kIconSize) + px(size.iconGap) : 0;
                CHECK_EQ(t.box.paddingX(), size.editPadding);
                CHECK_EQ(box.x + px(size.editPadding), cell.x + px(size.cellPadding) + before);
                CHECK(box.x >= cell.x + (icons ? px(size.cellPadding) + px(ListView::kIconSize) : 0)); // Not over the icon
                CHECK_EQ(box.x + box.w, cell.x + cell.w - px(size.shadeInsetX)); // As wide as the cell's text may be
                CHECK(box.y >= cell.y && box.y + box.h <= cell.y + cell.h);
                // Its line of text is where the cell's is
                const int line = t.box.lineHeight();
                CHECK(line > 0);
                CHECK_EQ(box.y + (box.h - line) / 2, cell.y + cell.h / 2 - line / 2);
                CHECK(box.h >= line + 2); // And inside its border
                // The cell's font
                CHECK(t.box.usesTextStyle());
                CHECK(t.box.textStyle() == (compact ? velo::TextStyle::Caption : velo::TextStyle::Body));
                t.list.cancelEdit();
            }
        }
    }
    t.f.app.setScaleFactor(1.0f);
    t.run();

    // Changing the row size while editing moves the box along
    t.list.setCompact(false);
    CHECK(t.list.beginEdit(3));
    t.run();
    t.list.setCompact(true);
    t.run();
    CHECK(t.list.isEditing());
    const SDL_Rect cell = t.list.cellRect(3, 0);
    CHECK(t.box.bounds.y >= cell.y && t.box.bounds.y + t.box.bounds.h <= cell.y + cell.h);
    CHECK_EQ(t.box.paddingX(), ListView::kCompact.editPadding);
}

TEST_CASE(list_view_edit_box_grows_with_its_text_inside_the_viewport) {
    EditFixture t;
    CHECK(t.list.beginEdit(3));
    t.run();
    const SDL_Rect cell = t.list.cellRect(3, 0), view = t.list.viewport();
    const int inset     = ListView::kRegular.shadeInsetX;
    const SDL_Rect box  = t.box.bounds;
    CHECK_EQ(box.x + box.w, cell.x + cell.w - inset);

    // Past the column's right edge, over the next cells
    t.type("a name that is longer than its column");
    const SDL_Rect grown = t.box.bounds;
    CHECK_EQ(grown.x, box.x);
    CHECK(grown.x + grown.w > cell.x + cell.w);
    CHECK(grown.x + grown.w < view.x + view.w - inset);
    CHECK_EQ(t.box.scrollOffset(), 0); // All of it shows

    // But not past the viewport: the text scrolls inside the box instead
    t.type(", and then goes on and on until it is longer than the whole list view is wide");
    CHECK_EQ(t.box.bounds.x + t.box.bounds.w, view.x + view.w - inset);
    CHECK(t.box.scrollOffset() > 0);

    // And it shrinks again, down to its cell
    t.hit(SDLK_A, SDL_KMOD_LCTRL);
    t.type("b");
    CHECK_EQ(t.box.bounds.w, box.w);
    CHECK_EQ(t.box.scrollOffset(), 0);
    t.list.cancelEdit();

    // The same from the text it starts with
    ListView::EditOptions edit;
    edit.text = "a name that is longer than its column";
    CHECK(t.list.beginEdit(3, 0, edit));
    CHECK_EQ(t.box.bounds.w, grown.w);
}

TEST_CASE(list_view_edit_box_scrolls_and_clips_with_its_row) {
    EditFixture t;
    t.list.column(0)->setWidth(700); // Wider than the view: a horizontal bar
    t.run();
    CHECK(t.list.beginEdit(3));
    t.run();
    const SDL_Rect view = t.list.viewport();
    const SDL_Rect box  = t.box.bounds;
    CHECK_EQ(box.x + box.w, view.x + view.w - ListView::kRegular.shadeInsetX); // Its cell reaches past the view

    // Sideways: it moves with the row, and its part in view takes the mouse
    t.list.scrollTo(100, 0);
    t.run();
    CHECK_EQ(t.box.bounds.x, box.x - 100);
    CHECK(t.box.bounds.x < view.x); // Cut off at the viewport's left
    CHECK(t.list.contextTargetAt(view.x + 2, box.y + box.h / 2) == &t.box);
    CHECK(t.list.contextTargetAt(view.x - 2, box.y + box.h / 2) == &t.list);

    // Typing brings its cell back
    t.type("x");
    CHECK_EQ(t.list.offset().x, 0);
    CHECK_EQ(t.box.bounds.x, box.x);

    // Out of view downwards: it has no place, and a key brings the row back
    t.list.scrollTo(0, 2000);
    t.run();
    CHECK(t.list.isEditing());
    CHECK_EQ(t.box.bounds.w, 0);
    CHECK(t.list.contextTargetAt(box.x + 5, box.y + 5) == &t.list);
    t.hit(SDLK_LEFT);
    CHECK(t.list.isEditing());
    CHECK(t.list.visibleRows() && t.list.visibleRows()->first <= 3);
    CHECK(t.box.bounds.w > 0);
    const SDL_Rect cell = t.list.cellRect(3, 0);
    CHECK(t.box.bounds.y >= cell.y && t.box.bounds.y + t.box.bounds.h <= cell.y + cell.h);

    // Under the header it takes no mouse: the header does
    t.list.scrollTo(0, 3 * kRow + kRow / 2); // Half of row 3 is under the header
    t.run();
    CHECK(t.box.bounds.w > 0);
    CHECK(t.box.bounds.y < view.y);
    CHECK(t.list.contextTargetAt(box.x + 5, view.y - 2) == &t.list);
    CHECK(t.list.contextTargetAt(box.x + 5, view.y + 2) == &t.box);

    // The window resized: still over its cell
    t.list.scrollTo(0, 0);
    SDL_SetWindowSize(t.window.sdlWindow(), 300, 400);
    windowEvent(t.window, SDL_EVENT_WINDOW_RESIZED);
    t.run();
    CHECK(t.list.isEditing());
    const SDL_Rect narrow = t.list.viewport();
    CHECK(narrow.w < view.w);
    CHECK_EQ(t.box.bounds.x + t.box.bounds.w, narrow.x + narrow.w - ListView::kRegular.shadeInsetX);
    CHECK_EQ(t.commits(), std::string("(none)"));
}

TEST_CASE(list_view_edit_box_has_the_text_boxes_menu) {
    EditFixture t;
    auto* menu = t.window.getById<velo::ContextMenu>("menu");
    CHECK(t.list.beginEdit(2));
    t.type("typed");
    const SDL_Rect box = t.box.bounds;

    // A right-click in the box: Cut, Copy and Paste, not the list view's menu
    rightClick(t.window, box.x + box.w / 2, box.y + box.h / 2);
    t.run();
    CHECK(t.box.isMenuOpen());
    CHECK(!menu->isOpen());
    CHECK(t.list.isEditing()); // Its own menu doesn't end the edit
    CHECK_EQ(t.commits(), std::string("(none)"));
    t.hit(SDLK_ESCAPE); // Closes the menu, not the edit
    CHECK(!t.box.isMenuOpen());
    CHECK(t.list.isEditing());
    CHECK_EQ(t.box.getText(), std::string("typed"));

    // Select All from it
    rightClick(t.window, box.x + box.w / 2, box.y + box.h / 2);
    t.run();
    t.hit(SDLK_A);
    t.run();
    CHECK(!t.box.isMenuOpen());
    CHECK_EQ(t.box.selectedText(), std::string("typed"));
    CHECK(t.list.isEditing());

    // The Menu key opens it too, at the box
    t.hit(SDLK_APPLICATION);
    CHECK(t.box.isMenuOpen());
    CHECK(!menu->isOpen());

    // The edit ending under it closes it
    t.list.refresh();
    CHECK(!t.box.isMenuOpen());
    CHECK_EQ(t.cancels(), std::string("2/0"));
    t.run();

    // A right-click elsewhere in the list commits and opens the list view's menu
    CHECK(t.list.beginEdit(2));
    t.type("typed");
    const SDL_Point p = t.at(5);
    rightClick(t.window, p.x, p.y);
    t.run();
    CHECK(!t.list.isEditing());
    CHECK(menu->isOpen());
    CHECK_EQ(t.commits(), std::string("2/0=typed"));
    CHECK(t.list.contextRow() == std::optional<size_t>(5));
    t.hit(SDLK_ESCAPE);

    // Another menu opening commits: the list view's own, opened from code
    CHECK(t.list.beginEdit(2));
    t.hit(SDLK_END); // The text of a key that went to a menu isn't typed: Esc was the last
    t.type("menu");
    CHECK(t.window.showContextMenu(t.list));
    t.run();
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("2/0=report 2.txtmenu"));
    t.hit(SDLK_ESCAPE);

    // No tooltip of the cell under the box
    CHECK(t.list.beginEdit(2));
    t.run();
    Uint64 part = 7;
    CHECK(t.list.toolTipAt(box.x + 5, box.y + 5, part).empty());
    CHECK_EQ(part, Uint64{0});
}

// --- Type-ahead in a window ---

namespace {

constexpr const char* kTypeWindow = R"(
    <Window title="Files" width="500" height="400">
        <StackPanel>
            <TextBox id="search" />
            <Button id="other" text="Other" />
            <ListView id="list" height="300">
                <ListViewColumn header="Name" width="200" />
            </ListView>
        </StackPanel>
    </Window>)";

// A key press at a time in milliseconds, the text it types and its release,
// as SDL sends them
void typeAt(Window& window, Uint64 ms, SDL_Keycode code, const char* utf8, SDL_Keymod mod = SDL_KMOD_NONE) {
    SDL_Event e{};
    e.type          = SDL_EVENT_KEY_DOWN;
    e.key.timestamp = ms * kMs;
    e.key.windowID  = idOf(window);
    e.key.key       = code;
    e.key.mod       = mod;
    e.key.down      = true;
    push(e);
    if (utf8) typeText(window, utf8);
    e.type     = SDL_EVENT_KEY_UP;
    e.key.down = false;
    push(e);
}

} // namespace

TEST_CASE(list_view_types_ahead_from_text_input_in_a_window) {
    AppFixture f;
    Window& window = f.app.createWindow(kTypeWindow);
    auto& list     = *window.getById<ListView>("list");
    const std::vector<std::string> names = {"-minus", "_build", "\xC3\xB6l", "2024", "@home", "\xC3\xB6ver"};
    std::string text;
    list.cellText = [&](size_t row, int) -> std::string_view { return text = names[row]; };
    list.setItemCount(names.size());
    std::vector<SDL_Keycode> keys; // What reached onKeyDown
    bool takeKeys    = false;
    window.onKeyDown = [&](const SDL_KeyboardEvent& key) {
        keys.push_back(key.key);
        return takeKeys;
    };
    f.app.processEvents();
    CHECK(!SDL_TextInputActive(window.sdlWindow()));

    // Focusing the list view turns text input on, as for a text box, but
    // without an on-screen keyboard: the hint is set only while it starts
    window.setFocus(&list);
    CHECK(SDL_TextInputActive(window.sdlWindow()));
    CHECK(SDL_GetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD) == nullptr);

    auto focused = [&] { return list.focusedRow() ? std::to_string(*list.focusedRow()) : std::string("(none)"); };
    Uint64 ms = 100000;
    typeAt(window, ms, SDLK_MINUS, "_", SDL_KMOD_LSHIFT);
    f.app.processEvents();
    CHECK_EQ(focused(), std::string("1"));
    typeAt(window, ms += 5000, kOKey, kO);
    f.app.processEvents();
    CHECK_EQ(focused(), std::string("2"));
    typeAt(window, ms += 5000, kOKey, kO); // Again, later: the next row starting with ö
    f.app.processEvents();
    CHECK_EQ(focused(), std::string("5"));
    typeAt(window, ms += 5000, SDLK_KP_2, "2", SDL_KMOD_NUM);
    typeAt(window, ms += 100, SDLK_KP_0, "0", SDL_KMOD_NUM);
    f.app.processEvents();
    CHECK_EQ(focused(), std::string("3"));
    CHECK(keys.empty()); // The keys that typed were the list view's

    // AltGr's keys go on to onKeyDown: one it takes types nothing, as one a
    // menu takes, and the others type
    takeKeys = true;
    typeAt(window, ms += 5000, SDLK_Q, "@", kAltGr);
    f.app.processEvents();
    CHECK_EQ(focused(), std::string("3"));
    takeKeys = false;
    typeAt(window, ms += 5000, SDLK_2, "@", kAltGr);
    f.app.processEvents();
    CHECK_EQ(focused(), std::string("4"));
    CHECK_EQ(keys.size(), size_t{2});

    // Space selects, or adds to the name while typing
    typeAt(window, ms += 5000, SDLK_SPACE, " ");
    f.app.processEvents();
    CHECK(list.isSelected(4));
    CHECK_EQ(list.selectedCount(), size_t{1});

    // Focused elsewhere, text input stops, and starts again for a text box
    // with its keyboard, and again for the list view without one
    window.setFocus(window.getById<velo::Widget>("other"));
    CHECK(!SDL_TextInputActive(window.sdlWindow()));
    window.setFocus(window.getById<velo::Widget>("search"));
    CHECK(SDL_TextInputActive(window.sdlWindow()));
    window.setFocus(&list);
    CHECK(SDL_TextInputActive(window.sdlWindow()));
    CHECK(SDL_GetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD) == nullptr);

    // An app's own hint is its own
    window.setFocus(window.getById<velo::Widget>("other"));
    SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "1");
    window.setFocus(&list);
    CHECK(SDL_TextInputActive(window.sdlWindow()));
    CHECK_EQ(std::string(SDL_GetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD)), std::string("1"));
    SDL_ResetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD);

    // As for a text box, it follows the window's activation
    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_LOST);
    f.app.processEvents();
    CHECK(!SDL_TextInputActive(window.sdlWindow()));
    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    f.app.processEvents();
    CHECK(SDL_TextInputActive(window.sdlWindow()));
}

TEST_CASE(list_view_text_goes_to_the_edit_while_editing) {
    EditFixture t;
    t.list.selectRow(2);
    CHECK(t.list.beginEdit(2));
    t.run();
    CHECK(SDL_TextInputActive(t.window.sdlWindow()));
    typeAt(t.window, 100000, SDLK_MINUS, "_", SDL_KMOD_LSHIFT);
    typeAt(t.window, 100100, SDLK_R, "r");
    t.run();
    CHECK_EQ(t.box.getText(), std::string("_r"));
    CHECK(t.list.focusedRow() == std::optional<size_t>(2)); // No row found
    t.hit(SDLK_ESCAPE);
    CHECK(!t.list.isEditing());
    CHECK(SDL_TextInputActive(t.window.sdlWindow()));

    // Then typing finds rows again
    typeAt(t.window, 200000, SDLK_R, "r");
    t.run();
    CHECK(t.list.focusedRow() == std::optional<size_t>(3));
}

// --- Rows end with their last column; selecting by dragging a rectangle ---

namespace {

constexpr SDL_Keymod kCtrlShift = static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT);

// The list fixture 500 wide: the columns end at x 390, with background right
// of them, and what the rectangle's callback was told
struct RectFixture : ListFixture {
    static constexpr int kBeside = 450; // Right of the last column, at 100%
    int ended = 0;

    explicit RectFixture(size_t count = 20, float atScale = 1.0f) : ListFixture(count, atScale) {
        layOut(500);
        list.onSelectionRectEnded = [this] { ++ended; };
    }

    // A press on the background beside a row in view, with the keys held at the press only
    void pressBeside(size_t row, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_SetModState(mod);
        press(kBeside, at(row).y);
        SDL_SetModState(SDL_KMOD_NONE);
    }
    void moveTo(size_t row, int x = 300) { move(x, at(row).y); } // A row in view
    void releaseAt(size_t row) { release(300, at(row).y); }
    std::string rect() const {
        const std::optional<SDL_Rect> r = list.selectionRect();
        if (!r) return "(none)";
        return std::to_string(r->x) + "," + std::to_string(r->y) + "," + std::to_string(r->w) + "," + std::to_string(r->h);
    }
    // Runs the ticks that are due, up to count of them, as the window would
    void ticks(int count) {
        for (int i = 0; i < count; ++i) {
            const Uint64 due = list.nextTick();
            if (!due) return;
            list.tick(due);
        }
    }
};

} // namespace

TEST_CASE(list_view_rows_end_with_their_last_column) {
    RectFixture t(20);
    CHECK_EQ(t.list.rowRect(2).x, 10);
    CHECK_EQ(t.list.rowRect(2).w, 380); // The columns', not the viewport's 488
    const int y = t.at(2).y;
    CHECK(t.list.rowAt(389, y) == std::optional<size_t>(2));
    CHECK(!t.list.rowAt(390, y));

    // A press there is a press on the background, as below the last row
    t.click(1);
    t.click(3, SDL_KMOD_LCTRL);
    SDL_SetModState(SDL_KMOD_LCTRL);
    t.press(450, y);
    t.release(450, y);
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK_EQ(t.selected(), std::string("1,3"));
    t.selections = 0;
    t.press(450, y);
    t.release(450, y);
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.focused(), std::string("3"));
    CHECK_EQ(t.selections, 1);
    t.press(450, y, 2); // A double-click does nothing
    t.release(450, y);
    CHECK(t.log.empty());
    CHECK(!t.list.isSelectingRect());

    // A right press is for the background's menu
    t.click(1);
    t.rightPress(450, y);
    CHECK(!t.list.contextRow());
    CHECK_EQ(t.selected(), std::string("(none)"));

    // No row's tooltip
    Uint64 part = 7;
    t.list.rowToolTip = [](size_t) -> std::string_view { return "A row"; };
    t.list.setToolTip("Files");
    CHECK_EQ(t.list.toolTipAt(389, y, part), std::string("A row"));
    CHECK_EQ(t.list.toolTipAt(390, y, part), std::string("Files"));
    CHECK_EQ(part, Uint64{0});

    // The edge scrolls with the columns: wider than the view, the rows fill it
    t.layOut(300);
    CHECK_EQ(t.list.viewport().w, 288);
    CHECK(t.list.rowAt(297, y) == std::optional<size_t>(2));
    t.list.scrollTo(92, 0);
    CHECK_EQ(t.list.rowRect(2).x, 10 - 92);
    CHECK(t.list.rowAt(297, y) == std::optional<size_t>(2));

    // Without a column there is no row to press
    t.list.clearColumns();
    CHECK(!t.list.rowAt(50, y));
    CHECK_EQ(t.list.rowRect(2).w, 0);
}

TEST_CASE(list_view_rectangle_selects_the_rows_it_touches) {
    RectFixture t(20);
    t.click(7);
    t.selections = 0;
    const int y2 = t.at(2).y; // 212
    t.pressBeside(2);
    CHECK_EQ(t.selected(), std::string("(none)")); // The press, as ever
    CHECK_EQ(t.selections, 1);
    CHECK_EQ(t.focused(), std::string("7"));
    CHECK(!t.list.isSelectingRect());
    CHECK(!t.list.selectionRect());
    t.move(448, y2 + 2); // Not past the drag distance
    CHECK(!t.list.isSelectingRect());

    t.move(430, y2);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.rect(), std::string("430,212,21,1"));
    CHECK_EQ(t.selected(), std::string("(none)")); // Only right of the last column
    CHECK_EQ(t.selections, 1);
    CHECK_EQ(t.focused(), std::string("7"));

    t.moveTo(2);
    CHECK_EQ(t.rect(), std::string("300,212,151,1"));
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK_EQ(t.focused(), std::string("2"));
    CHECK_EQ(t.selections, 2);
    t.moveTo(5);
    CHECK_EQ(t.selected(), std::string("2-5"));
    CHECK_EQ(t.focused(), std::string("5")); // The row under the pointer
    CHECK_EQ(t.selections, 3);
    t.move(200, t.at(5).y + 3); // The same rows: nobody is told
    CHECK_EQ(t.selections, 3);

    t.moveTo(3); // Shrinking gives rows back
    CHECK_EQ(t.selected(), std::string("2-3"));
    CHECK_EQ(t.selections, 4);
    t.moveTo(0); // Above the press
    CHECK_EQ(t.selected(), std::string("0-2"));
    CHECK_EQ(t.focused(), std::string("0"));
    CHECK_EQ(t.rect(), std::string("300,148,151,65"));
    t.move(389, t.at(0).y); // The last pixel of the last column
    CHECK_EQ(t.selected(), std::string("0-2"));
    t.move(390, t.at(0).y); // Past it: no row is touched
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.focused(), std::string("7")); // Where it was
    CHECK_EQ(t.selections, 6);

    t.moveTo(4);
    CHECK_EQ(t.ended, 0);
    t.releaseAt(4);
    CHECK(!t.list.isSelectingRect());
    CHECK(!t.list.selectionRect());
    CHECK_EQ(t.ended, 1);
    CHECK_EQ(t.selected(), std::string("2-4"));
    CHECK_EQ(t.focused(), std::string("4"));
    CHECK_EQ(t.selections, 7);

    // The button is free again
    t.moveTo(8);
    CHECK_EQ(t.selected(), std::string("2-4"));
    CHECK_EQ(t.ended, 1);

    // Shift goes on from the row the rectangle left focused
    t.click(9, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("4-9"));
}

TEST_CASE(list_view_rectangle_from_below_the_last_row) {
    RectFixture t(4); // The rows end at y 260
    t.press(50, 300);
    t.move(50, 280);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.move(60, 250);
    CHECK_EQ(t.selected(), std::string("3"));
    CHECK_EQ(t.focused(), std::string("3"));
    t.move(60, 140);
    CHECK_EQ(t.selected(), std::string("0-3"));
    CHECK_EQ(t.focused(), std::string("0"));
    t.move(60, 200);
    CHECK_EQ(t.selected(), std::string("2-3"));
    t.move(60, 270);
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.focused(), std::string("(none)"));
    t.move(60, 200);

    // Released far outside: it ends all the same, and the selection stays
    t.release(-2000, 5000);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.ended, 1);
    CHECK_EQ(t.selected(), std::string("2-3"));
    CHECK_EQ(t.focused(), std::string("2"));
}

TEST_CASE(list_view_rectangle_toggles_with_ctrl_and_adds_with_shift) {
    RectFixture t(20);
    const auto select = [&] { t.list.setSelection({{1, 3}, {6, 6}}); };

    // Ctrl: its rows are toggled against the selection before it
    select();
    t.selections = 0;
    t.pressBeside(2, SDL_KMOD_LCTRL); // The keys count as they are at the press
    CHECK_EQ(t.selected(), std::string("1-3,6"));
    t.moveTo(7);
    CHECK_EQ(t.selected(), std::string("1,4-5,7"));
    t.moveTo(4);
    CHECK_EQ(t.selected(), std::string("1,4,6")); // Rows 5 to 7 are back as they were
    t.move(RectFixture::kBeside, t.at(4).y);
    CHECK_EQ(t.selected(), std::string("1-3,6"));
    t.moveTo(6);
    CHECK_EQ(t.selected(), std::string("1,4-5"));
    t.releaseAt(6);
    CHECK_EQ(t.selected(), std::string("1,4-5"));
    CHECK_EQ(t.selections, 4);

    // Shift: added to it
    select();
    t.pressBeside(2, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("1-3,6"));
    t.moveTo(7);
    CHECK_EQ(t.selected(), std::string("1-7"));
    t.moveTo(4);
    CHECK_EQ(t.selected(), std::string("1-4,6"));
    t.releaseAt(4);

    // Ctrl+Shift too
    select();
    t.selections = 0;
    t.pressBeside(8, kCtrlShift);
    t.moveTo(5);
    CHECK_EQ(t.selected(), std::string("1-3,5-8"));
    t.moveTo(6); // Row 5 leaves, 6 was selected anyway
    CHECK_EQ(t.selected(), std::string("1-3,6-8"));
    t.releaseAt(6);
    CHECK_EQ(t.selections, 2);
    CHECK_EQ(t.ended, 3);
}

TEST_CASE(list_view_rectangle_starts_only_from_the_background) {
    RectFixture t(20);

    // Not from a row
    const SDL_Point p = t.at(2);
    t.press(p.x, p.y);
    t.move(p.x + 40, p.y + 100);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("2"));
    t.release(p.x + 40, p.y + 100);

    // A press and a release without much of a move is a press
    t.selections = 0;
    t.pressBeside(3);
    t.move(RectFixture::kBeside + 2, t.at(3).y + 1);
    t.release(RectFixture::kBeside + 2, t.at(3).y + 1);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.selections, 1);
    t.moveTo(6); // The press is over
    CHECK(!t.list.isSelectingRect());

    // Not with the right button, nor from the header
    t.rightPress(RectFixture::kBeside, t.at(3).y);
    t.moveTo(6);
    CHECK(!t.list.isSelectingRect());
    t.press(RectFixture::kBeside, 110);
    t.moveTo(6);
    CHECK(!t.list.isSelectingRect());
    t.release(300, t.at(6).y);

    // Not in a single-select list view
    t.list.setSingleSelect(true);
    t.click(1);
    t.pressBeside(3);
    t.moveTo(6);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.releaseAt(6);
    CHECK_EQ(t.ended, 0);

    // Turning that on ends one
    t.list.setSingleSelect(false);
    t.pressBeside(3);
    t.moveTo(6);
    CHECK_EQ(t.selected(), std::string("3-6"));
    t.list.setSingleSelect(true);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("3"));
    CHECK_EQ(t.ended, 1);
}

TEST_CASE(list_view_rectangle_scrolls_past_the_top_and_bottom) {
    RectFixture t(100);
    const SDL_Rect view = t.list.viewport(); // 10,132 488x320
    t.pressBeside(2);
    t.move(300, view.y + 100);
    CHECK_EQ(t.list.nextTick(), Uint64{0}); // Nothing to scroll for inside
    t.move(300, view.y + view.h + 200); // Far below: the rows in view for now
    CHECK_EQ(t.selected(), std::string("2-9"));
    CHECK(t.list.nextTick() != 0);
    t.selections = 0;

    // The pointer stays still, the rows scroll in and are taken
    t.ticks(1);
    CHECK_EQ(t.list.offset().y, 28); // 1800 px a second, 16 ms
    t.ticks(9);
    const int down = t.list.offset().y;
    CHECK(down >= 250 && down <= 300);
    CHECK_EQ(t.selected(), "2-" + std::to_string((down + view.h - 1) / kRow));
    CHECK_EQ(t.focused(), std::to_string((down + view.h - 1) / kRow));
    CHECK(t.selections >= 5);
    // The corner at the press went out of view with its row
    CHECK_EQ(t.rect(), std::string("300,132,151,320"));

    // Just past the edge it is slow
    t.move(300, view.y + view.h);
    t.ticks(10);
    const int slow = t.list.offset().y - down;
    CHECK(slow > 0 && slow < 60);

    // Up, over the header, until the top
    t.move(300, view.y - 80);
    t.ticks(1000);
    CHECK_EQ(t.list.offset().y, 0);
    CHECK_EQ(t.list.nextTick(), Uint64{0});
    CHECK_EQ(t.selected(), std::string("0-2"));
    CHECK_EQ(t.focused(), std::string("0"));
    CHECK_EQ(t.rect(), std::string("300,132,151,81"));

    // It stops with the rectangle
    t.move(300, view.y + view.h + 200);
    CHECK(t.list.nextTick() != 0);
    t.release(300, view.y + view.h + 200);
    CHECK_EQ(t.list.nextTick(), Uint64{0});
    const int stopped = t.list.offset().y;
    t.list.tick(SDL_GetTicks() + 1000);
    CHECK_EQ(t.list.offset().y, stopped);
}

TEST_CASE(list_view_rectangle_scrolls_past_the_sides) {
    RectFixture t(4);
    t.layOut(300); // Narrower than the columns: 80 px to scroll
    const SDL_Rect view = t.list.viewport();
    CHECK_EQ(t.list.maxOffset().x, 80);
    t.press(50, 300); // Below the rows
    t.move(view.x + view.w + 100, 200);
    CHECK_EQ(t.selected(), std::string("2-3"));
    t.ticks(100);
    CHECK_EQ(t.list.offset().x, 80);
    CHECK_EQ(t.list.nextTick(), Uint64{0}); // As far as it goes
    CHECK_EQ(t.selected(), std::string("2-3"));
    // The corner at the press scrolled out to the left, with its column
    CHECK_EQ(t.rect(), std::string("10,200,300,101"));

    t.move(view.x - 30, 200);
    t.ticks(100);
    CHECK_EQ(t.list.offset().x, 0);
    CHECK_EQ(t.rect(), std::string("10,200,41,101"));
    t.release(view.x - 30, 200);

    // Where the columns fit, nothing scrolls sideways
    t.layOut(500);
    t.press(50, 300);
    t.move(900, 200);
    CHECK_EQ(t.list.nextTick(), Uint64{0});
    CHECK_EQ(t.selected(), std::string("2-3"));
    t.move(900, 140); // A rectangle wider than the columns takes their rows
    CHECK_EQ(t.selected(), std::string("0-3"));
}

TEST_CASE(list_view_rectangle_grows_with_the_wheel) {
    RectFixture t(100);
    t.pressBeside(1);
    t.moveTo(8);
    CHECK_EQ(t.selected(), std::string("1-8"));
    t.selections = 0;
    t.wheel(-2.0f); // 96 px down
    CHECK_EQ(t.list.offset().y, 96);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("1-11")); // The press stays with row 1
    CHECK_EQ(t.focused(), std::string("11"));
    CHECK_EQ(t.selections, 1);
    CHECK_EQ(t.rect(), std::string("300,132,151,273"));
    t.wheel(2.0f);
    CHECK_EQ(t.selected(), std::string("1-8"));
    t.list.scrollTo(0, 64); // From code as well
    CHECK_EQ(t.selected(), std::string("1-10"));
    t.release(300, 404);
    CHECK_EQ(t.selected(), std::string("1-10"));
}

TEST_CASE(list_view_escape_takes_back_what_the_rectangle_selected) {
    RectFixture t(20);
    t.list.setSelection({{1, 3}});
    t.list.setFocusedRow(3);
    t.selections = 0;
    t.pressBeside(5, SDL_KMOD_LCTRL);
    t.moveTo(2);
    CHECK_EQ(t.selected(), std::string("1,4-5"));
    CHECK_EQ(t.focused(), std::string("2"));
    CHECK_EQ(t.selections, 1);

    // The list view's own keys wait until it is done, and so does type-ahead
    CHECK(!t.key(SDLK_DOWN));
    CHECK(!t.key(SDLK_A, SDL_KMOD_LCTRL));
    CHECK(!t.type(SDLK_I, "i"));
    CHECK_EQ(t.selected(), std::string("1,4-5"));
    CHECK_EQ(t.focused(), std::string("2"));

    CHECK(t.key(SDLK_ESCAPE));
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.ended, 1);
    CHECK_EQ(t.selected(), std::string("1-3"));
    CHECK_EQ(t.focused(), std::string("3"));
    CHECK_EQ(t.selections, 2);

    // The moves until the release do nothing, nor does the release
    t.moveTo(7);
    t.releaseAt(7);
    CHECK_EQ(t.selected(), std::string("1-3"));
    CHECK_EQ(t.selections, 2);
    CHECK_EQ(t.ended, 1);
    CHECK(!t.key(SDLK_ESCAPE)); // With none drawn, Esc isn't the list view's

    // Without Ctrl, the press itself cleared the selection: that is what comes back
    t.pressBeside(5);
    t.moveTo(2);
    CHECK_EQ(t.selected(), std::string("2-5"));
    CHECK(t.key(SDLK_ESCAPE));
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.focused(), std::string("3"));
    t.releaseAt(2);
}

TEST_CASE(list_view_changed_data_ends_a_rectangle) {
    RectFixture t(20);
    t.pressBeside(2);
    t.moveTo(5);
    t.list.refreshRows(0, 19); // The rows show something else: it goes on
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("2-5"));

    // A selection set from code stays until the rectangle next moves
    t.list.setSelection({{9, 9}});
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("9"));
    t.selections = 0;
    t.moveTo(4);
    CHECK_EQ(t.selected(), std::string("2-4"));
    CHECK_EQ(t.selections, 1);

    t.list.refresh();
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.ended, 1);
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.moveTo(6);
    t.releaseAt(6);
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.ended, 1);

    // With Ctrl, the rectangle's rows are applied to what the app set
    t.pressBeside(2, SDL_KMOD_LCTRL);
    t.moveTo(4);
    CHECK_EQ(t.selected(), std::string("2-4"));
    t.list.selectRange(3, 8);
    CHECK_EQ(t.selected(), std::string("3-8"));
    t.moveTo(4);
    CHECK_EQ(t.selected(), std::string("2,5-8"));
    t.list.clearSelection();
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.moveTo(5);
    CHECK_EQ(t.selected(), std::string("2-5"));
    t.list.selectRow(12); // Also the focused row, for when it touches no row
    t.move(RectFixture::kBeside, t.at(5).y);
    CHECK_EQ(t.selected(), std::string("12"));
    CHECK_EQ(t.focused(), std::string("12"));
    t.moveTo(5);
    CHECK_EQ(t.selected(), std::string("2-5,12"));

    // The app may change the rows from the callback that says it has gone
    t.list.onSelectionRectEnded = [&] {
        ++t.ended;
        CHECK(!t.list.isSelectingRect());
        t.list.setItemCount(7);
        t.list.setSelection({{1, 2}});
    };
    t.releaseAt(5);
    CHECK_EQ(t.ended, 2);
    CHECK_EQ(t.list.itemCount(), size_t{7});
    CHECK_EQ(t.selected(), std::string("1-2"));

    // setItemCount() ends one, and the callback runs once the count is set
    size_t countThen             = 0;
    t.list.onSelectionRectEnded = [&] {
        ++t.ended;
        countThen = t.list.itemCount();
    };
    t.pressBeside(2);
    t.moveTo(4);
    CHECK(t.list.isSelectingRect());
    t.list.setItemCount(30);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.ended, 3);
    CHECK_EQ(countThen, size_t{30});
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.release(300, 200);

    // A press that didn't move yet is forgotten too
    t.pressBeside(2);
    t.list.refresh();
    t.moveTo(4);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.ended, 3);
}

TEST_CASE(list_view_rectangle_over_a_million_rows) {
    RectFixture t(1000000);
    std::vector<RowRange> even;
    even.reserve(500000);
    for (size_t row = 0; row < 1000000; row += 2) even.push_back({row, row});
    t.list.setSelection(even);

    // Ctrl: every row the rectangle scrolls over is toggled
    t.pressBeside(0, SDL_KMOD_LCTRL);
    t.moveTo(9);
    CHECK_EQ(t.list.selectedCount(), size_t{500000});
    CHECK(!t.list.isSelected(0) && t.list.isSelected(1) && t.list.isSelected(9) && t.list.isSelected(10) &&
          !t.list.isSelected(11));
    t.list.scrollTo(0, INT_MAX);
    CHECK_EQ(t.list.selectedCount(), size_t{500000});
    CHECK(t.list.isSelected(999999) && !t.list.isSelected(999998) && t.list.isSelected(1) && !t.list.isSelected(0));
    CHECK_EQ(t.list.selectedRanges().size(), size_t{500000});
    t.list.scrollTo(0, 0); // And given back
    CHECK(t.list.isSelected(999998) && !t.list.isSelected(999999) && t.list.isSelected(9) && t.list.isSelected(10));
    CHECK_EQ(t.list.selectedCount(), size_t{500000});
    t.releaseAt(9);

    // Shift: all of them are one range
    t.pressBeside(0, SDL_KMOD_LSHIFT);
    t.moveTo(9);
    t.list.scrollTo(0, INT_MAX);
    CHECK_EQ(t.selected(), std::string("0-999999"));
    t.list.scrollTo(0, 0);
    CHECK_EQ(t.list.selectedCount(), size_t{500005}); // Rows 0 to 9, and the even rows after them
    CHECK(t.list.isSelected(8) && t.list.isSelected(9) && t.list.isSelected(10) && !t.list.isSelected(11));
    CHECK(t.key(SDLK_ESCAPE));
    CHECK_EQ(t.list.selectedCount(), size_t{500000});
    CHECK(!t.list.isSelected(0) && t.list.isSelected(1) && t.list.isSelected(10));
}

TEST_CASE(list_view_rectangle_at_150_percent) {
    RectFixture t(40, 1.5f); // 750 px wide: 48 px rows, the columns 570 px
    const SDL_Rect view = t.list.viewport();
    CHECK_EQ(t.list.rowRect(2).w, 570);
    const int beside = view.x + 650, y2 = t.list.rowRect(2).y + 10;
    CHECK(!t.list.rowAt(beside, y2));
    t.press(beside, y2);
    t.move(view.x + 100, t.list.rowRect(4).y + 10);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("2-4"));
    CHECK_EQ(t.rect(), std::to_string(view.x + 100) + "," + std::to_string(y2) + ",551,97");

    // Past the edge it scrolls as fast for the eye: 1800 logical pixels a second
    t.move(view.x + 100, view.y + view.h + 500);
    t.ticks(1);
    CHECK_EQ(t.list.offset().y, 43);
    t.release(view.x + 100, view.y + view.h + 500);
    CHECK_EQ(t.ended, 1);
}

// --- Rectangles in a window ---

TEST_CASE(list_view_rectangle_in_a_window) {
    WindowFixture t(100);
    int selections = 0, ended = 0, drags = 0;
    t.list.onSelectionChanged   = [&] { ++selections; };
    t.list.onSelectionRectEnded = [&] { ++ended; };
    t.list.onDragStarting       = [&](bool) -> std::optional<velo::DragData> {
        ++drags;
        return std::nullopt;
    };
    const SDL_Rect view = t.list.viewport();
    const int beside    = view.x + 420; // The columns are 350 wide
    const auto draw     = [&](size_t from, size_t to) {
        mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, beside, t.at(from).y);
        mouseMove(t.window, beside - 20, t.at(from).y);
        mouseMove(t.window, t.at(to).x, t.at(to).y);
        t.run();
    };
    const auto letGo = [&] {
        mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, beside, view.y + 10);
        t.run();
    };

    draw(2, 5);
    CHECK(t.list.isSelectingRect());
    CHECK(t.window.focusedWidget() == &t.list);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("2-5"));
    CHECK_EQ(selections, 1);
    CHECK_EQ(drags, 0); // No drag of rows from the background
    CHECK(!t.f.app.isDragging());

    // No tooltip while it is drawn
    Uint64 part = 0;
    CHECK(t.list.toolTipAt(t.at(3).x, t.at(3).y, part).empty());
    CHECK(!t.window.toolTipWidget());

    // It is drawn over the rows: outlined in the accent color
    {
        const SDL_Rect rect = *t.list.selectionRect();
        CHECK_EQ(rect.x, t.at(5).x);
        CHECK_EQ(rect.w, beside - t.at(5).x + 1);
        SDL_Surface* frame = SDL_RenderReadPixels(SDL_GetRenderer(t.window.sdlWindow()), nullptr);
        CHECK(frame != nullptr);
        if (frame) {
            const SDL_Color accent = t.window.theme().accentNormal;
            Uint8 r = 0, g = 0, b = 0, a = 0;
            SDL_ReadSurfacePixel(frame, rect.x, rect.y + rect.h / 2, &r, &g, &b, &a); // Its left edge
            CHECK(r == accent.r && g == accent.g && b == accent.b);
            SDL_ReadSurfacePixel(frame, rect.x + rect.w - 1, rect.y + rect.h - 1, &r, &g, &b, &a); // A corner
            CHECK(r == accent.r && g == accent.g && b == accent.b);
            Uint8 r2 = 0, g2 = 0, b2 = 0;
            SDL_ReadSurfacePixel(frame, beside - 10, rect.y + 5, &r, &g, &b, &a);  // Inside, on the background
            SDL_ReadSurfacePixel(frame, beside + 10, rect.y + 5, &r2, &g2, &b2, &a); // Outside
            CHECK(r != r2 || g != g2 || b != b2);
            CHECK(!(r == accent.r && g == accent.g && b == accent.b)); // Translucent
            SDL_DestroySurface(frame);
        }
    }

    // The scroll keys scroll, as the wheel does, and the rectangle grows; the list view's own keys wait
    const int pointerY = t.at(5).y; // Where draw() left the pointer
    tap(t.window, SDLK_PAGEDOWN);
    t.run();
    CHECK(t.list.offset().y > 0);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(ranges(t.list.selectedRanges()),
             "2-" + std::to_string((pointerY - view.y + t.list.offset().y) / kRow));
    tap(t.window, SDLK_A, SDL_KMOD_LCTRL);
    t.run();
    CHECK(t.list.selectedCount() < 100);
    t.list.scrollTo(0, 0);
    t.run();
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("2-5"));
    selections = 1;

    // Esc, through the window: the selection is back, and the button free
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("(none)"));
    CHECK_EQ(ended, 1);
    mouseMove(t.window, t.at(7).x, t.at(7).y);
    letGo();
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("(none)"));
    CHECK_EQ(ended, 1);

    // Held past the bottom edge, it scrolls by the clock
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, beside, t.at(2).y);
    mouseMove(t.window, t.at(2).x, view.y + view.h + 60);
    t.run();
    CHECK(t.list.isSelectingRect());
    const Uint64 until = SDL_GetTicks() + 3000;
    while (t.list.offset().y < 100 && SDL_GetTicks() < until) {
        SDL_Delay(5);
        t.run();
    }
    CHECK(t.list.offset().y >= 100);
    CHECK_EQ(ranges(t.list.selectedRanges()), "2-" + std::to_string((t.list.offset().y + view.h - 1) / kRow));

    // Released outside the window: it ends, and stays as drawn
    const std::string drawn = ranges(t.list.selectedRanges());
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, -300, 2000);
    t.run();
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ended, 2);
    const int stopped = t.list.offset().y;
    SDL_Delay(40);
    t.run();
    CHECK_EQ(t.list.offset().y, stopped);
    CHECK_EQ(ranges(t.list.selectedRanges()), drawn);
    t.list.scrollTo(0, 0);
    t.run();

    // The window is deactivated
    draw(1, 3);
    CHECK(t.list.isSelectingRect());
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ended, 3);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("1-3"));
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    letGo();

    // A menu opens
    draw(4, 6);
    CHECK(t.list.isSelectingRect());
    CHECK(t.window.showContextMenu(t.list));
    t.run();
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ended, 4);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("4-6"));
    tap(t.window, SDLK_ESCAPE);
    letGo();
    CHECK(!t.window.openContextMenu());

    // The right button pressed meanwhile ends it, and is a right press: on a row it took in
    draw(4, 6);
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, t.at(5).x, t.at(5).y, SDL_BUTTON_RIGHT);
    t.run();
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ended, 5);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("4-6"));
    CHECK(t.list.contextRow() == std::optional<size_t>(5));
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, t.at(5).x, t.at(5).y, SDL_BUTTON_RIGHT);
    t.run();
    tap(t.window, SDLK_ESCAPE); // Its menu
    letGo();

    // The list view is disabled, or hidden
    draw(1, 2);
    t.list.setEnabled(false);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ended, 6);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("1-2"));
    t.list.setEnabled(true);
    letGo();
    draw(3, 4);
    t.list.setVisible(false);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ended, 7);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("3-4"));
    t.list.setVisible(true);
    letGo();

    // A dialog opens
    draw(1, 2);
    Window& dialog = t.window.openDialog(R"(<Window title="Dialog" width="200" height="100"><Label text="Hello" /></Window>)");
    t.run();
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ended, 8);
    dialog.close();
    t.run();
}

TEST_CASE(list_view_press_after_an_edit_commits_it_and_draws_a_rectangle) {
    EditFixture t;
    int ended                   = 0;
    t.list.onSelectionRectEnded = [&] { ++ended; };
    CHECK(t.list.beginEdit(2));
    t.type("renamed");
    const SDL_Rect view = t.list.viewport();
    const int beside    = view.x + 420; // Right of the columns

    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, beside, t.at(1).y);
    t.run();
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.commits(), std::string("2/0=renamed"));
    CHECK(!t.list.isSelectingRect());
    mouseMove(t.window, beside - 30, t.at(1).y);
    mouseMove(t.window, t.at(4).x, t.at(4).y);
    t.run();
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("1-4"));

    // An edit begun meanwhile takes the mouse: the rectangle goes
    CHECK(t.list.beginEdit(3));
    CHECK(t.list.isEditing());
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ended, 1);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("1-4"));
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, t.at(4).x, t.at(4).y);
    t.run();
    t.list.cancelEdit();

    // The focus moved elsewhere from code ends one too
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, beside, t.at(1).y);
    mouseMove(t.window, t.at(3).x, t.at(3).y);
    t.run();
    CHECK(t.list.isSelectingRect());
    CHECK(t.window.setFocus(&t.other));
    t.run();
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(ended, 2);
    CHECK_EQ(ranges(t.list.selectedRanges()), std::string("1-3"));
}

// --- Rectangles from a row that isn't selected (setRectFromUnselected()) ---

TEST_CASE(list_view_rect_from_unselected_is_off_by_default_and_set_in_markup) {
    ListView plain;
    CHECK(!plain.rectFromUnselected());
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window title="T">
            <StackPanel>
                <ListView id="on" rectfromunselected="true" />
                <ListView id="off" />
            </StackPanel>
        </Window>)");
    CHECK(doc.getById<ListView>("on")->rectFromUnselected());
    CHECK(!doc.getById<ListView>("off")->rectFromUnselected());

    // Off, a press on a row never starts one, as ever
    RectFixture t(20);
    t.list.setRectFromUnselected(true);
    t.list.setRectFromUnselected(false);
    t.press(t.at(2).x, t.at(2).y);
    t.moveTo(5);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("2"));
    t.releaseAt(5);
    CHECK_EQ(t.ended, 0);
}

TEST_CASE(list_view_rectangle_from_an_unselected_row) {
    RectFixture t(20);
    t.list.setRectFromUnselected(true);
    CHECK(t.list.rectFromUnselected());
    t.click(7);
    t.selections = 0;

    // The press selects the row as ever
    const SDL_Point p = t.at(2);
    t.press(p.x, p.y);
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK_EQ(t.focused(), std::string("2"));
    CHECK_EQ(t.selections, 1);
    CHECK(!t.list.isSelectingRect());
    t.move(p.x + 2, p.y + 1); // Not past the drag distance
    CHECK(!t.list.isSelectingRect());

    // Moved, it draws a rectangle that has the row in it: nothing changed yet
    t.move(p.x + 40, p.y);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.rect(), std::to_string(p.x) + "," + std::to_string(p.y) + ",41,1");
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK_EQ(t.focused(), std::string("2"));
    CHECK_EQ(t.selections, 1);

    t.moveTo(5);
    CHECK_EQ(t.selected(), std::string("2-5"));
    CHECK_EQ(t.focused(), std::string("5"));
    CHECK_EQ(t.selections, 2);
    t.moveTo(0); // Above the press
    CHECK_EQ(t.selected(), std::string("0-2"));
    t.moveTo(4);
    CHECK_EQ(t.selected(), std::string("2-4"));
    t.releaseAt(4);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.ended, 1);
    CHECK_EQ(t.selected(), std::string("2-4"));
    CHECK_EQ(t.focused(), std::string("4"));

    // Esc goes back to what a press on the background would have left
    t.click(7);
    t.press(p.x, p.y);
    t.moveTo(4);
    CHECK_EQ(t.selected(), std::string("2-4"));
    t.selections = 0;
    CHECK(t.key(SDLK_ESCAPE));
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.focused(), std::string("7"));
    CHECK_EQ(t.selections, 1);
    CHECK_EQ(t.ended, 2);
    t.releaseAt(4);
    CHECK_EQ(t.selected(), std::string("(none)"));

    // A press and a release without much of a move selects as ever
    t.click(7);
    t.selections = 0;
    t.press(p.x, p.y);
    t.move(p.x + 2, p.y + 1);
    t.release(p.x + 2, p.y + 1);
    CHECK_EQ(t.selected(), std::string("2"));
    CHECK_EQ(t.selections, 1);
    CHECK_EQ(t.ended, 2);
    t.moveTo(6); // The press is over
    CHECK(!t.list.isSelectingRect());

    // A double-click invokes, and its second press starts nothing
    t.click(9);
    t.click(9, SDL_KMOD_NONE, 2);
    CHECK_EQ(t.logged(), std::string("!9"));

    // Compact rows too
    t.list.setCompact(true);
    t.layOut(500);
    t.press(t.at(3).x, t.at(3).y);
    t.moveTo(6);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("3-6"));
    t.releaseAt(6);
}

TEST_CASE(list_view_press_on_a_selected_row_starts_no_rectangle) {
    RectFixture t(20);
    t.list.setRectFromUnselected(true);
    t.list.setSelection({{2, 4}});
    t.selections = 0;
    const SDL_Point p = t.at(3);
    t.press(p.x, p.y);
    t.moveTo(8);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("2-4"));
    t.release(p.x, p.y); // Back on the row: only it, as ever
    CHECK_EQ(t.selected(), std::string("3"));
    CHECK_EQ(t.ended, 0);

    // With Ctrl, the selected row is unselected as ever
    t.list.setSelection({{2, 4}});
    SDL_SetModState(SDL_KMOD_LCTRL);
    t.press(p.x, p.y);
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK_EQ(t.selected(), std::string("2,4"));
    t.moveTo(8);
    CHECK(!t.list.isSelectingRect());
    t.releaseAt(8);
    CHECK_EQ(t.selected(), std::string("2,4"));

    // The right button selects an unselected row, and draws nothing
    t.rightPress(p.x, t.at(6).y);
    CHECK_EQ(t.selected(), std::string("6"));
    t.moveTo(9);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("6"));
    t.button(SDL_EVENT_MOUSE_BUTTON_UP, 300, t.at(9).y, SDL_BUTTON_RIGHT);
}

TEST_CASE(list_view_rectangle_from_an_unselected_row_with_ctrl_and_shift) {
    RectFixture t(20);
    t.list.setRectFromUnselected(true);
    const auto pressRow = [&](size_t row, SDL_Keymod mod) {
        SDL_SetModState(mod);
        t.press(t.at(row).x, t.at(row).y);
        SDL_SetModState(SDL_KMOD_NONE);
    };

    // Ctrl: the press selects the row, and the rectangle keeps it selected:
    // its rows are toggled against the selection before the press
    t.list.setSelection({{1, 3}, {6, 6}});
    t.list.setFocusedRow(3);
    t.selections = 0;
    pressRow(8, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("1-3,6,8"));
    CHECK_EQ(t.selections, 1);
    t.move(t.at(8).x + 40, t.at(8).y);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("1-3,6,8")); // Not toggled back off
    CHECK_EQ(t.selections, 1);
    t.moveTo(9);
    CHECK_EQ(t.selected(), std::string("1-3,6,8-9"));
    t.moveTo(5);
    CHECK_EQ(t.selected(), std::string("1-3,5,7-8")); // Row 6 was selected: toggled off
    CHECK(t.key(SDLK_ESCAPE));
    CHECK_EQ(t.selected(), std::string("1-3,6"));
    CHECK_EQ(t.focused(), std::string("3"));
    t.releaseAt(5);

    // Released without moving, Ctrl toggled it on
    pressRow(8, SDL_KMOD_LCTRL);
    t.releaseAt(8);
    CHECK_EQ(t.selected(), std::string("1-3,6,8"));

    // Shift: the press selects from the anchor to the row, as ever
    t.click(1);
    t.click(3, SDL_KMOD_LCTRL);
    pressRow(6, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("3-6"));
    t.release(t.at(6).x, t.at(6).y);
    CHECK_EQ(t.selected(), std::string("3-6"));

    // Moved, the rectangle's rows are added to the selection before the press
    t.click(1);
    t.click(3, SDL_KMOD_LCTRL);
    t.selections = 0;
    pressRow(6, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("3-6"));
    t.moveTo(8);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("1,3,6-8"));
    CHECK_EQ(t.selections, 2);
    t.moveTo(7);
    CHECK_EQ(t.selected(), std::string("1,3,6-7"));
    t.releaseAt(7);

    // Ctrl+Shift adds too
    t.click(1);
    t.click(3, SDL_KMOD_LCTRL);
    pressRow(6, kCtrlShift);
    CHECK_EQ(t.selected(), std::string("1,3-6"));
    t.moveTo(7);
    CHECK_EQ(t.selected(), std::string("1,3,6-7"));
    t.releaseAt(7);
}

TEST_CASE(list_view_rect_from_unselected_counts_from_the_next_press) {
    RectFixture t(20);

    // Not in a single-select list view
    t.list.setRectFromUnselected(true);
    t.list.setSingleSelect(true);
    t.press(t.at(2).x, t.at(2).y);
    t.moveTo(5);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("2"));
    t.releaseAt(5);
    t.list.setSingleSelect(false);

    // Turned off after the press: this one still draws
    t.press(t.at(4).x, t.at(4).y);
    t.list.setRectFromUnselected(false);
    t.moveTo(6);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("4-6"));
    t.releaseAt(6);

    // Turned on after the press: this one doesn't
    t.press(t.at(9).x, t.at(9).y);
    t.list.setRectFromUnselected(true);
    t.moveTo(7);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("9"));
    t.releaseAt(7);

    // The selection set from code between the press and the move is what it starts from
    SDL_SetModState(SDL_KMOD_LCTRL);
    t.press(t.at(2).x, t.at(2).y);
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK_EQ(t.selected(), std::string("2,9"));
    t.list.setSelection({{12, 12}});
    t.moveTo(3);
    CHECK_EQ(t.selected(), std::string("2-3,12"));
    t.releaseAt(3);

    // New rows between the press and the move: no rectangle
    t.press(t.at(5).x, t.at(5).y);
    t.list.setItemCount(20);
    t.moveTo(7);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.releaseAt(7);
}

TEST_CASE(list_view_secondary_columns_are_fainter) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="S" width="600" height="300">
            <ListView id="list">
                <ListViewColumn header="A" width="150" />
                <ListViewColumn header="B" width="150" secondary="true" />
            </ListView>
        </Window>)");
    auto& list = *window.getById<ListView>("list");
    CHECK(!list.column(0)->isSecondary() && list.column(1)->isSecondary());
    // Blocks, whose insides are the text's color alone
    list.cellText = [](size_t, int) { return std::string_view("\u2588\u2588\u2588\u2588"); };
    const SDL_Color own = {200, 30, 30, 255};
    list.rowStyle       = [&](size_t row) {
        ListView::RowStyle style;
        style.dimmed = row == 1;
        if (row == 2) style.color = own;
        return style;
    };
    list.setItemCount(3);
    // Whether some pixel of the cell is of that color
    const auto has = [&](size_t row, int column, SDL_Color color) {
        const SDL_Rect cell = list.cellRect(row, column);
        SDL_Surface* frame  = SDL_RenderReadPixels(SDL_GetRenderer(window.sdlWindow()), &cell);
        bool found          = false;
        for (int y = 0; frame && y < frame->h; ++y) {
            for (int x = 0; x < frame->w; ++x) {
                SDL_Color c{};
                SDL_ReadSurfacePixel(frame, x, y, &c.r, &c.g, &c.b, &c.a);
                found |= std::abs(c.r - color.r) + std::abs(c.g - color.g) + std::abs(c.b - color.b) <= 6;
            }
        }
        SDL_DestroySurface(frame);
        return found;
    };
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::nord()}) {
        f.app.setTheme(theme);
        f.app.processEvents();
        CHECK(has(0, 0, theme.textPrimary) && !has(0, 1, theme.textPrimary) && has(0, 1, theme.textSecondary));
        CHECK(has(1, 0, theme.textDisabled) && has(1, 1, theme.textDisabled)); // Dimmed alike
        CHECK(has(2, 0, own) && has(2, 1, own));
    }
    list.column(1)->setSecondary(false); // Shows at once
    f.app.processEvents();
    CHECK(has(0, 1, f.app.theme().textPrimary));
}
