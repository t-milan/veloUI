// ListView: the blank strip left of the columns in the details view
// (setDetailsInset()): set in code and markup, where the rows, cells and
// headers start at a few scales, regular and compact; the strip as the
// background for presses, menus, tooltips and rectangles; the header above it;
// the scroll range; then in windows: the edit box on its cell and scrolled
// into view with the strip, a drop over the strip, the outline of a cell a
// press would be taken on; and the other views left as they are.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ListView.h>
#include <velo/TextBox.h>

#include <check.h>
#include <sdl_events.h>

#include <climits>
#include <optional>
#include <string>
#include <vector>

using velo::ListView;
using velo::ListViewColumn;
using velo::ListViewMode;
using velo::RowRange;
using velo::Window;
using namespace sdltest;

namespace {

constexpr int kCharWidth = 8; // Fake metrics: every byte is 8 px wide, 16 px tall
constexpr int kInset     = 14;

std::string ranges(const std::vector<RowRange>& list) {
    std::string out;
    for (const RowRange& r : list) {
        if (!out.empty()) out += ",";
        out += std::to_string(r.first);
        if (r.last != r.first) out += "-" + std::to_string(r.last);
    }
    return out.empty() ? "(none)" : out;
}

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

// Name (200), Size (80, right-aligned), Type (100), with `count` rows, the
// strip `inset` wide, laid out at (10, 100), `width` wide and 352 tall at
// 100%: at 500 wide the columns end at x 404, with background right of them
struct Strip {
    ListView list;
    float scale = 1.0f;
    std::string text;
    int selections = 0;
    std::vector<std::string> log; // Header clicks, resized columns, invoked rows, drags

    explicit Strip(size_t count = 20, float atScale = 1.0f, int inset = kInset, bool compact = false, int width = 500)
        : scale(atScale) {
        list.addColumn("Name", 200);
        list.addColumn("Size", 80).setAlignment(ListViewColumn::Alignment::Right);
        list.addColumn("Type", 100);
        list.setCompact(compact);
        list.setDetailsInset(inset);
        list.cellText = [this](size_t row, int column) -> std::string_view {
            text = column == 0 ? "Item " + std::to_string(row) : column == 1 ? std::to_string(row) + " KB" : std::string("File");
            return text;
        };
        list.onSelectionChanged = [this] { ++selections; };
        list.onItemInvoked      = [this](size_t row) { log.push_back("!" + std::to_string(row)); };
        list.onHeaderClicked    = [this](int column) { log.push_back("header " + std::to_string(column)); };
        list.onColumnResized    = [this](int column, int w) {
            log.push_back("resized " + std::to_string(column) + " to " + std::to_string(w));
        };
        list.setItemCount(count);
        layOut(width);
    }
    ~Strip() { SDL_SetModState(SDL_KMOD_NONE); }

    void layOut(int width = 500, int height = 352) {
        velo::LayoutContext ctx;
        ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kCharWidth, 16}; };
        ctx.scale       = scale;
        list.measure(ctx);
        list.arrange({10, 100, static_cast<int>(width * scale), static_cast<int>(height * scale)});
    }
    int px(int logical) const { return velo::scaled(logical, scale); }
    int stripX() const { return list.viewport().x - list.offset().x + px(kInset) / 2; } // The middle of the strip
    int rowY(size_t row) const {
        const SDL_Rect r = list.rowRect(row);
        return r.y + r.h / 2;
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
    // A click in the middle of a row's first cell, with these keys held
    void click(size_t row, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_SetModState(mod);
        const SDL_Rect cell = list.cellRect(row, 0);
        press(cell.x + cell.w / 2, rowY(row));
        release(cell.x + cell.w / 2, rowY(row));
        SDL_SetModState(SDL_KMOD_NONE);
    }
    // A press in the strip beside a row, with these keys held at the press only
    void pressStrip(size_t row, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_SetModState(mod);
        press(stripX(), rowY(row));
        SDL_SetModState(SDL_KMOD_NONE);
    }

    std::string selected() const { return ranges(list.selectedRanges()); }
    std::string focused() const { return list.focusedRow() ? std::to_string(*list.focusedRow()) : "(none)"; }
    std::string logged() {
        std::string out;
        for (const auto& entry : log) out += (out.empty() ? "" : "; ") + entry;
        log.clear();
        return out;
    }
};

} // namespace

// --- Setting it ---

TEST_CASE(list_view_details_inset_is_set_in_code_and_markup) {
    ListView list;
    CHECK_EQ(list.detailsInset(), 0);
    list.setDetailsInset(14);
    CHECK_EQ(list.detailsInset(), 14);
    list.setDetailsInset(-5);
    CHECK_EQ(list.detailsInset(), 0);
    list.setDetailsInset(100000);
    CHECK_EQ(list.detailsInset(), ListView::kMaxDetailsInset);

    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window title="T">
            <StackPanel>
                <ListView id="files" compact="true" detailsinset="14" />
                <ListView id="plain" />
            </StackPanel>
        </Window>)");
    const auto* files = doc.getById<ListView>("files");
    const auto* plain = doc.getById<ListView>("plain");
    CHECK(files && plain);
    if (!files || !plain) return;
    CHECK(files->isCompact());
    CHECK_EQ(files->detailsInset(), 14);
    CHECK_EQ(plain->detailsInset(), 0);

    auto error = [](const char* markup) {
        try {
            velo::UIFactory::loadFromMarkup(markup);
        } catch (const velo::MarkupError& e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK(error(R"(<Window><ListView detailsinset="-1" /></Window>)").find("detailsinset") != std::string::npos);
    CHECK(error(R"(<Window><ListView detailsinset="wide" /></Window>)").find("detailsinset") != std::string::npos);
}

// --- Where the columns start ---

TEST_CASE(list_view_details_inset_moves_the_rows_cells_and_headers) {
    for (const float scale : {1.0f, 1.5f, 2.0f}) {
        for (const bool compact : {false, true}) {
            Strip t(20, scale, kInset, compact);
            const int view = t.list.viewport().x; // 10
            const int left = view + t.px(kInset);
            const int name = t.px(200), size = t.px(80), type = t.px(100);
            const int y    = t.rowY(2);
            CHECK_EQ(view, 10);
            CHECK_EQ(t.list.rowRect(2).x, left);
            CHECK_EQ(t.list.rowRect(2).w, name + size + type); // The strip is no row's
            CHECK_EQ(t.list.cellRect(2, 0).x, left);
            CHECK_EQ(t.list.cellRect(2, 0).w, name);
            CHECK_EQ(t.list.cellRect(2, 1).x, left + name);
            CHECK_EQ(t.list.cellRect(2, 2).x, left + name + size);
            CHECK_EQ(t.list.headerRect(0).x, left);
            CHECK_EQ(t.list.headerRect(0).w, name);
            CHECK_EQ(t.list.headerRect(2).x, left + name + size);
            CHECK_EQ(t.list.column(0)->width(), 200); // No column takes it in

            // The strip is no row's; the names start right after it
            CHECK(!t.list.rowAt(view, y));
            CHECK(!t.list.rowAt(left - 1, y));
            CHECK(t.list.rowAt(left, y) == std::optional<size_t>(2));
            CHECK(t.list.rowAt(left + name + size + type - 1, y) == std::optional<size_t>(2));
            CHECK(!t.list.rowAt(left + name + size + type, y));

            // It wants the strip's width too
            CHECK_EQ(t.list.desiredSize().x, t.px(kInset) + name + size + type);

            // 0 is the list view as it was
            t.list.setDetailsInset(0);
            t.layOut();
            CHECK_EQ(t.list.rowRect(2).x, view);
            CHECK_EQ(t.list.cellRect(2, 1).x, view + name);
            CHECK_EQ(t.list.headerRect(0).x, view);
            CHECK(t.list.rowAt(view, y) == std::optional<size_t>(2));
            CHECK_EQ(t.list.desiredSize().x, name + size + type);
        }
    }
}

TEST_CASE(list_view_details_inset_changed_after_layout_moves_the_rows_at_once) {
    Strip t(20, 1.0f, 0);
    CHECK_EQ(t.list.rowRect(2).x, 10);
    t.list.setDetailsInset(kInset); // No layout from outside
    CHECK_EQ(t.list.rowRect(2).x, 10 + kInset);
    CHECK_EQ(t.list.headerRect(1).x, 10 + kInset + 200);
}

// --- The strip is background ---

TEST_CASE(list_view_details_inset_is_background) {
    Strip t(20);
    const int y = t.rowY(2);

    // A press selects nothing, clearing the selection; with Ctrl it stays
    t.click(1);
    t.click(3, SDL_KMOD_LCTRL);
    t.pressStrip(2, SDL_KMOD_LCTRL);
    t.release(t.stripX(), y);
    CHECK_EQ(t.selected(), std::string("1,3"));
    t.selections = 0;
    t.pressStrip(2);
    t.release(t.stripX(), y);
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.focused(), std::string("3"));
    CHECK_EQ(t.selections, 1);
    CHECK(!t.list.isSelectingRect());
    t.press(t.stripX(), y, 2); // A double-click invokes nothing
    t.release(t.stripX(), y);
    CHECK_EQ(t.logged(), std::string());

    // It drags no rows, also with the rows selected
    int asked = 0;
    t.list.onDragStarting = [&](bool) -> std::optional<velo::DragData> {
        ++asked;
        return std::nullopt;
    };
    t.list.selectAll();
    t.pressStrip(2);
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.move(t.stripX() + 2, y + 40);
    t.release(t.stripX() + 2, y + 40);
    CHECK_EQ(asked, 0);
    t.list.onDragStarting = nullptr;

    // A right press is for the background's menu
    t.click(1);
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, t.stripX(), y, SDL_BUTTON_RIGHT);
    CHECK(!t.list.contextRow());
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.button(SDL_EVENT_MOUSE_BUTTON_DOWN, t.list.cellRect(2, 0).x, y, SDL_BUTTON_RIGHT); // The first pixel of the name
    CHECK(t.list.contextRow() == std::optional<size_t>(2));

    // The list view's own tooltip, not the row's
    Uint64 part = 7;
    t.list.rowToolTip = [](size_t) -> std::string_view { return "A row"; };
    t.list.setToolTip("Files");
    CHECK_EQ(t.list.toolTipAt(t.stripX(), y, part), std::string("Files"));
    CHECK_EQ(part, Uint64{0});
    CHECK_EQ(t.list.toolTipAt(t.list.cellRect(2, 0).x, y, part), std::string("A row"));
}

TEST_CASE(list_view_rectangle_from_the_details_inset_in_a_full_folder) {
    // The columns are wider than the view and the rows fill it: the strip
    // is the only background
    Strip t(100, 1.0f, kInset, false, 400);
    const SDL_Rect view = t.list.viewport();
    CHECK(t.list.rowAt(view.x + view.w - 1, t.rowY(2)) == std::optional<size_t>(2));
    CHECK(t.list.rowAt(view.x + 50, view.y + view.h - 1).has_value());
    const int names = t.list.cellRect(0, 0).x; // 24

    t.click(5);
    t.selections = 0;
    t.pressStrip(2);
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.selections, 1);
    CHECK(!t.list.isSelectingRect());

    // In the strip it touches no rows, as right of the last column
    t.move(names - 2, t.rowY(6));
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("(none)"));
    CHECK_EQ(t.selections, 1);
    CHECK_EQ(t.focused(), std::string("5"));
    const int fromStrip = t.list.selectionRect()->x; // By value: CHECK_EQ binds a reference
    CHECK_EQ(fromStrip, t.stripX()); // From the press, in the strip

    // Into the names, it takes the rows it overlaps
    t.move(names, t.rowY(6));
    CHECK_EQ(t.selected(), std::string("2-6"));
    CHECK_EQ(t.focused(), std::string("6"));
    CHECK_EQ(t.selections, 2);
    const int stillFrom = t.list.selectionRect()->x;
    CHECK_EQ(stillFrom, t.stripX());
    t.move(names - 1, t.rowY(6)); // Back in the strip: none again
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.move(200, t.rowY(4));
    CHECK_EQ(t.selected(), std::string("2-4"));
    t.release(200, t.rowY(4));
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("2-4"));

    // With the keys as ever: Shift adds, Ctrl toggles
    t.click(0);
    t.pressStrip(3, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("0"));
    t.move(100, t.rowY(4));
    CHECK_EQ(t.selected(), std::string("0,3-4"));
    t.release(100, t.rowY(4));
    t.pressStrip(4, SDL_KMOD_LCTRL);
    t.move(100, t.rowY(5));
    CHECK_EQ(t.selected(), std::string("0,3,5"));
    t.release(100, t.rowY(5));

    // A press on a name still selects that row, and draws none
    t.press(names + 5, t.rowY(8));
    t.move(names + 5, t.rowY(10));
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("8"));
    t.release(names + 5, t.rowY(10));
}

TEST_CASE(list_view_rectangle_from_the_details_inset_at_150_percent) {
    Strip t(20, 1.5f);
    const int names = t.list.cellRect(0, 0).x;
    CHECK_EQ(names, 10 + 21);
    t.pressStrip(1);
    t.move(names - 1, t.rowY(4));
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("(none)"));
    t.move(names, t.rowY(4));
    CHECK_EQ(t.selected(), std::string("1-4"));
    t.release(names, t.rowY(4));
    CHECK_EQ(t.selected(), std::string("1-4"));
}

// --- The header ---

TEST_CASE(list_view_header_starts_after_the_details_inset) {
    Strip t(20);
    const int y     = 100 + ListView::kRegular.headerHeight / 2;
    const int names = 10 + kInset;

    // Above the strip: blank header, clicking sorts nothing
    t.press(15, y);
    t.release(15, y);
    t.press(names - 1, y);
    t.move(names + 30, y); // Nor does it resize anything
    t.release(names + 30, y);
    CHECK_EQ(t.logged(), std::string());
    CHECK_EQ(t.list.column(0)->width(), 200);
    Uint64 part = 7;
    t.list.setToolTip("Files");
    t.list.column(0)->setHeader("A header far too long for its column, cut short with an ellipsis");
    CHECK_EQ(t.list.toolTipAt(15, y, part), std::string("Files"));
    t.list.column(0)->setHeader("Name");

    // Its first column starts after it
    t.press(names, y);
    t.release(names, y);
    CHECK_EQ(t.logged(), std::string("header 0"));

    // Resizing works as ever, from the border where it is now
    const int border = names + 200;
    t.press(border, y);
    t.move(border + 20, y);
    t.release(border + 20, y);
    CHECK_EQ(t.list.column(0)->width(), 220);
    CHECK_EQ(t.logged(), std::string("resized 0 to 220"));
    CHECK_EQ(t.list.rowRect(2).x, names);
    CHECK_EQ(t.list.rowRect(2).w, 400);
    CHECK_EQ(t.list.headerRect(1).x, names + 220);
}

// --- Scrolling ---

TEST_CASE(list_view_details_inset_scrolls_with_the_columns) {
    Strip t(20, 1.0f, kInset, false, 300);
    CHECK_EQ(t.list.viewport().w, 288);       // The vertical bar takes 12
    CHECK_EQ(t.list.extent().x, kInset + 380); // The content counts it
    CHECK_EQ(t.list.maxOffset().x, kInset + 380 - 288);
    t.list.scrollTo(INT_MAX, 0);
    CHECK_EQ(t.list.offset().x, kInset + 380 - 288);
    CHECK_EQ(t.list.rowRect(2).x, 10 + kInset - t.list.offset().x);
    CHECK_EQ(t.list.headerRect(0).x, 10 + kInset - t.list.offset().x);
    t.list.scrollTo(0, 0);
    CHECK_EQ(t.list.rowRect(2).x, 10 + kInset);

    // Without it, the range is the columns' alone
    t.list.setDetailsInset(0);
    t.layOut(300);
    CHECK_EQ(t.list.extent().x, 380);
    CHECK_EQ(t.list.maxOffset().x, 380 - 288);
}

// --- In windows ---

namespace {

constexpr const char* kWindow = R"(
    <Window title="Files" width="500" height="400">
        <ListView id="list" detailsinset="14">
            <ListViewColumn header="Name" width="160" />
            <ListViewColumn header="Size" width="90" align="right" />
            <ListViewColumn header="Type" width="140" />
        </ListView>
    </Window>)";

struct Files {
    AppFixture f;
    Window& window;
    ListView& list;
    std::string text;

    explicit Files(size_t count = 40) : window(f.app.createWindow(kWindow)), list(*window.getById<ListView>("list")) {
        list.cellText = [this](size_t row, int column) -> std::string_view {
            text = column == 0 ? "report " + std::to_string(row) + ".txt" : column == 1 ? "1 KB" : "File";
            return text;
        };
        list.setItemCount(count);
        run();
    }

    void run() { f.app.processEvents(); }
    SDL_Point at(size_t row, int column = 0) const {
        const SDL_Rect cell = list.cellRect(row, column);
        return {cell.x + cell.w / 2, cell.y + cell.h / 2};
    }
    SDL_Point strip(size_t row) const { return {list.viewport().x + kInset / 2, at(row).y}; }
};

} // namespace

TEST_CASE(list_view_edit_box_sits_on_its_cell_after_the_details_inset) {
    Files t;
    const int view = t.list.viewport().x;
    CHECK_EQ(t.list.cellRect(3, 0).x, view + kInset);

    // Where the cell's text starts: the cell's padding less the box's own
    const int shift = ListView::kRegular.cellPadding - ListView::kRegular.editPadding;
    CHECK(t.list.beginEdit(3, 0));
    t.run();
    CHECK_EQ(t.list.editBox().bounds.x, t.list.cellRect(3, 0).x + shift);
    CHECK(t.list.beginEdit(3, 1));
    t.run();
    CHECK_EQ(t.list.editBox().bounds.x, t.list.cellRect(3, 1).x + shift);
    t.list.cancelEdit();

    // An edit of the first column scrolls the strip into view with it; of
    // another, as little as it takes
    t.list.column(2)->setWidth(500);
    t.run();
    CHECK(t.list.maxOffset().x > 0);
    t.list.scrollTo(INT_MAX, 0);
    t.run();
    CHECK(t.list.beginEdit(4, 0));
    t.run();
    CHECK_EQ(t.list.offset().x, 0);
    CHECK_EQ(t.list.editBox().bounds.x, view + kInset + shift);
    CHECK(t.list.beginEdit(4, 2));
    t.run();
    const SDL_Rect type = t.list.cellRect(4, 2);
    CHECK(t.list.offset().x > 0);
    CHECK(type.x >= view);
    CHECK(type.x + type.w <= view + t.list.viewport().w || type.x == view);
    CHECK(t.list.beginEdit(4, 0));
    t.run();
    CHECK_EQ(t.list.offset().x, 0); // Not 14: the strip shows too
    t.list.cancelEdit();

    // Scrolling to a row leaves the columns where they are sideways
    t.list.scrollTo(30, 0);
    t.list.scrollToRow(39);
    t.run();
    CHECK_EQ(t.list.offset().x, 30);
}

TEST_CASE(list_view_drop_over_the_details_inset_is_on_the_background) {
    Files t;
    std::vector<std::string> drops; // The row each drop was over, as the app finds it
    t.list.onDragOver = [&](const velo::DragOver& drag) {
        ListView::DropFeedback feedback;
        feedback.effect = velo::DropEffect::Copy;
        feedback.row    = t.list.rowAt(drag.at.x, drag.at.y); // A folder, or none: the folder shown
        return feedback;
    };
    t.list.onDrop = [&](const velo::DragOver& drag, velo::DropEffect effect) {
        const auto row = t.list.rowAt(drag.at.x, drag.at.y);
        drops.push_back(row ? std::to_string(*row) : "background");
        velo::DropResult result;
        result.effect = effect;
        return result;
    };
    velo::DragData data;
    data.files   = {"C:/one.txt"};
    data.allowed = velo::DropEffect::Copy;
    CHECK(t.f.app.simulateDragEnter(t.window, data, t.at(6)) == velo::DropEffect::Copy);
    CHECK(t.list.dropRow() == std::optional<size_t>(6));
    t.f.app.simulateDragOver(t.window, t.strip(6));
    CHECK(!t.list.dropRow());
    CHECK(t.f.app.simulateDrop().effect == velo::DropEffect::Copy);
    CHECK_EQ(drops.size(), size_t{1});
    if (!drops.empty()) CHECK_EQ(drops[0], std::string("background"));
}

TEST_CASE(list_view_details_inset_outlines_no_cell) {
    Files t;
    t.list.cellPressable = [](const ListView::CellAt&) { return true; };
    t.list.refresh();
    mouseMove(t.window, t.at(3).x, t.at(3).y);
    t.run();
    const std::optional<std::pair<size_t, int>> third = std::make_pair(size_t{3}, 0);
    CHECK(t.list.pressableCell() == third);
    const SDL_Point strip = t.strip(3);
    mouseMove(t.window, strip.x, strip.y);
    t.run();
    CHECK(!t.list.pressableCell());
}

// --- The other views ---

TEST_CASE(list_view_details_inset_leaves_the_other_views_alone) {
    for (const ListViewMode mode : {ListViewMode::Icons, ListViewMode::List, ListViewMode::Tiles}) {
        Strip t(60, 1.0f, 0);
        t.list.setViewMode(mode);
        t.layOut();
        const std::string first = str(t.list.rowRect(0)), fifth = str(t.list.rowRect(5));
        const SDL_Point extent = t.list.extent(), desired = t.list.desiredSize();
        const SDL_Rect cell = t.list.rowRect(0);

        t.list.setDetailsInset(kInset);
        t.layOut();
        CHECK_EQ(str(t.list.rowRect(0)), first);
        CHECK_EQ(str(t.list.rowRect(5)), fifth);
        CHECK_EQ(t.list.extent().x, extent.x);
        CHECK_EQ(t.list.extent().y, extent.y);
        CHECK_EQ(t.list.desiredSize().x, desired.x);
        CHECK(t.list.rowAt(cell.x + 1, cell.y + cell.h / 2) == std::optional<size_t>(0));

        // Kept for the details view
        CHECK_EQ(t.list.detailsInset(), kInset);
        t.list.setViewMode(ListViewMode::Details);
        t.layOut();
        CHECK_EQ(t.list.rowRect(0).x, 10 + kInset);
        t.list.setViewMode(mode);
        t.layOut();
        CHECK_EQ(str(t.list.rowRect(0)), first);
    }
}
