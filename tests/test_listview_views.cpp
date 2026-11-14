// ListView's Icons, List and Tiles views: markup, where the cells lie at a
// few widths and scales, the keys in two dimensions, the selection kept
// across views, the rectangle over cells, the List view's columns measured
// as they come into view; then in windows: icons asked for at the size drawn
// and again at a new size or scale, images let go of, renaming under an
// icon, drops on cells, the focused item's whole name, Ctrl+wheel and a
// million items.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Image.h>
#include <velo/ListView.h>
#include <velo/TextBox.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <climits>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using velo::ListView;
using velo::ListViewMode;
using velo::RowRange;
using velo::Window;
using namespace sdltest;

namespace {

constexpr int kCharWidth = 8; // Fake metrics: every byte is 8 px wide, 16 px tall (and a line skip)

std::string ranges(const std::vector<RowRange>& list) {
    std::string out;
    for (const RowRange& r : list) {
        if (!out.empty()) out += ",";
        out += std::to_string(r.first);
        if (r.last != r.first) out += "-" + std::to_string(r.last);
    }
    return out.empty() ? "(none)" : out;
}

// The first item in view, by value (CHECK_EQ binds a reference: not into a temporary)
size_t firstShown(const ListView& list) { return list.visibleRows() ? list.visibleRows()->first : static_cast<size_t>(-1); }

std::string rect(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

// Name (200), Size (80), Type (100), with `count` items named "Item <row>",
// in a view, laid out at (10, 100), 400 by 352 unless a test says otherwise
struct ViewFixture {
    ListView list;
    float scale = 1.0f;
    std::function<std::string(size_t)> name = [](size_t row) { return "Item " + std::to_string(row); };
    std::string text;
    std::vector<std::pair<size_t, int>> asked; // Rows and columns cellText was called for
    int scrolled = 0;

    explicit ViewFixture(ListViewMode mode, size_t count = 100, float atScale = 1.0f) : scale(atScale) {
        list.addColumn("Name", 200);
        list.addColumn("Size", 80);
        list.addColumn("Type", 100);
        list.cellText = [this](size_t row, int column) -> std::string_view {
            asked.emplace_back(row, column);
            text = column == 0 ? name(row) : column == 1 ? std::to_string(row) + " KB" : std::string("File");
            return text;
        };
        list.onScrolled = [this] { ++scrolled; };
        list.setViewMode(mode);
        list.setItemCount(count);
        layOut();
    }

    ~ViewFixture() { SDL_SetModState(SDL_KMOD_NONE); }

    void layOut(int width = 400, int height = 352) {
        velo::LayoutContext ctx;
        ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kCharWidth, 16}; };
        ctx.scale       = scale;
        list.measure(ctx);
        list.arrange({10, 100, static_cast<int>(width * scale), static_cast<int>(height * scale)});
    }

    bool key(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_KeyboardEvent e{};
        e.type      = SDL_EVENT_KEY_DOWN;
        e.timestamp = ++clock * 5000 * 1000000ull;
        e.key       = code;
        e.mod       = mod;
        e.down      = true;
        return list.handleKey(e);
    }
    Uint64 clock = 0;

    bool button(Uint32 type, int x, int y) {
        SDL_Event e{};
        e.type          = type;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down   = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks = 1;
        e.button.x      = static_cast<float>(x);
        e.button.y      = static_cast<float>(y);
        return list.handleEvent(e);
    }
    bool press(int x, int y) { return button(SDL_EVENT_MOUSE_BUTTON_DOWN, x, y); }
    bool release(int x, int y) { return button(SDL_EVENT_MOUSE_BUTTON_UP, x, y); }
    bool move(int x, int y) {
        SDL_Event e{};
        e.type     = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = static_cast<float>(x);
        e.motion.y = static_cast<float>(y);
        return list.handleEvent(e);
    }
    void wheel(float notches) {
        SDL_Event e{};
        e.type          = SDL_EVENT_MOUSE_WHEEL;
        e.wheel.y       = notches;
        e.wheel.mouse_x = 100.0f;
        e.wheel.mouse_y = 200.0f;
        list.handleEvent(e);
    }
    // A drag of the left button from one point to another, with keys held at the press
    void drag(SDL_Point from, SDL_Point to, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_SetModState(mod);
        press(from.x, from.y);
        SDL_SetModState(SDL_KMOD_NONE);
        move(to.x, to.y);
        release(to.x, to.y);
    }

    SDL_Point center(size_t row) const {
        const SDL_Rect r = list.rowRect(row);
        return {r.x + r.w / 2, r.y + r.h / 2};
    }
    void click(size_t row, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_SetModState(mod);
        const SDL_Point p = center(row);
        press(p.x, p.y);
        release(p.x, p.y);
        SDL_SetModState(SDL_KMOD_NONE);
    }

    std::string selected() const { return ranges(list.selectedRanges()); }
    std::string focused() const { return list.focusedRow() ? std::to_string(*list.focusedRow()) : "(none)"; }
    std::string visible() const { return list.visibleRows() ? ranges({*list.visibleRows()}) : "(none)"; }
    std::string cell(size_t row) const { return rect(list.rowRect(row)); }
};

} // namespace

// --- Markup ---

TEST_CASE(list_view_views_in_markup) {
    auto doc = velo::UIFactory::loadFromMarkup(R"(
        <Window title="T"><StackPanel>
            <ListView id="icons" view="icons" iconsize="96" tilecolumns="2, 1">
                <ListViewColumn header="Name" />
            </ListView>
            <ListView id="tiles" view="Tiles" />
            <ListView id="plain" />
        </StackPanel></Window>)");
    auto* icons = doc.getById<ListView>("icons");
    CHECK(icons->viewMode() == ListViewMode::Icons);
    CHECK_EQ(icons->iconSize(), 96);
    CHECK(icons->tileColumns() == std::vector<int>({2, 1}));
    CHECK(doc.getById<ListView>("tiles")->viewMode() == ListViewMode::Tiles);
    CHECK(doc.getById<ListView>("plain")->viewMode() == ListViewMode::Details);
    CHECK_EQ(doc.getById<ListView>("plain")->iconSize(), ListView::kDefaultIconSize);

    auto fails = [](const char* markup, const char* expected) {
        try {
            velo::UIFactory::loadFromMarkup(markup);
        } catch (const velo::MarkupError& e) {
            if (std::string(e.what()).find(expected) != std::string::npos) return true;
            std::cerr << "unexpected error: " << e.what() << "\n";
        }
        return false;
    };
    CHECK(fails(R"(<Window><ListView view="thumbnails" /></Window>)", "'details', 'icons', 'list' or 'tiles'"));
    CHECK(fails(R"(<Window><ListView iconsize="8" /></Window>)", "iconsize"));
    CHECK(fails(R"(<Window><ListView iconsize="300" /></Window>)", "iconsize"));
    CHECK(fails(R"(<Window><ListView tilecolumns="1,x" /></Window>)", "tilecolumns"));
    CHECK(fails(R"(<Window><ListView tilecolumns="1.5" /></Window>)", "column indexes"));

    // From code too: sizes are clamped
    ListView list;
    list.setIconSize(4);
    CHECK_EQ(list.iconSize(), ListView::kMinIconSize);
    list.setIconSize(1000);
    CHECK_EQ(list.iconSize(), ListView::kMaxIconSize);
}

// --- Where the cells lie ---

TEST_CASE(list_view_icons_flow_left_to_right_then_down) {
    // 48 px icons: cells 78 wide (icon + 30), 92 tall (4 + icon + 4 + two
    // 16 px lines + 4), 4 apart, 8 from the edges; a vertical bar (12)
    ViewFixture t(ListViewMode::Icons);
    CHECK_EQ(t.list.headerRect(0).w, 0);        // No header
    CHECK_EQ(t.list.viewport().y, 100);         // The cells start at the top
    CHECK_EQ(t.list.viewport().w, 388);         // Beside the bar: 4 cells a line
    CHECK_EQ(t.cell(0), std::string("18,108 78x92"));
    CHECK_EQ(t.cell(3), std::string("264,108 78x92"));
    CHECK_EQ(t.cell(4), std::string("18,204 78x92"));
    CHECK_EQ(t.cell(5), std::string("100,204 78x92"));
    CHECK(t.list.cellRect(5, 2).x == 100); // Any column's cell is the item's
    CHECK_EQ(t.visible(), std::string("0-15")); // Lines 0 to 3, the last partly
    CHECK_EQ(t.list.extent().y, 8 + 25 * 96 - 4 + 8);
    CHECK_EQ(t.cell(40), std::string("0,0 0x0")); // Out of view

    // rowAt() finds cells; between them and in the margins is the background
    CHECK(t.list.rowAt(100, 204) == std::optional<size_t>(5));
    CHECK(t.list.rowAt(177, 295) == std::optional<size_t>(5));
    CHECK(!t.list.rowAt(98, 250));  // Between 4 and 5
    CHECK(!t.list.rowAt(140, 202)); // Between 1 and 5
    CHECK(!t.list.rowAt(12, 104));  // The margin
    CHECK(!t.list.rowAt(360, 150)); // Right of the last cell of a line

    // Wider, narrower: as many to a line as fit
    t.layOut(600);
    CHECK_EQ(t.cell(7), std::string("18,204 78x92"));
    t.layOut(300);
    CHECK_EQ(t.cell(3), std::string("18,204 78x92"));

    // Larger and smaller icons: the cell follows the icon
    t.list.setIconSize(96);
    t.layOut(400);
    CHECK_EQ(t.cell(1), std::string("148,108 126x140")); // 96 + 30 wide; 4 + 96 + 4 + 32 + 4 tall
    t.list.setIconSize(32);
    t.layOut(400);
    CHECK_EQ(t.cell(1), std::string("98,108 76x76")); // At least 76 wide

    // Small icons: the name beside, in cells 200 wide and as tall as a row
    t.list.setIconSize(16);
    t.layOut(600);
    CHECK_EQ(t.cell(0), std::string("18,108 200x32"));
    CHECK_EQ(t.cell(1), std::string("226,108 200x32")); // 8 apart
    CHECK_EQ(t.cell(2), std::string("18,140 200x32")); // None apart up and down
    CHECK_EQ(t.list.iconPixels(), 16);

    // An empty list view has nothing in view, and no bar
    ViewFixture empty(ListViewMode::Icons, 0);
    CHECK_EQ(empty.visible(), std::string("(none)"));
    CHECK_EQ(empty.list.viewport().w, 400);
}

TEST_CASE(list_view_icons_at_150_percent) {
    // Every size scales but the fake text: cells 117 by 6 + 72 + 6 + 32 + 6, 6 apart, 12 from the edges
    ViewFixture t(ListViewMode::Icons, 100, 1.5f);
    CHECK_EQ(t.cell(0), std::string("22,112 117x122"));
    CHECK_EQ(t.cell(5), std::string("145,240 117x122"));
    CHECK_EQ(t.list.iconPixels(), 72);
    CHECK(t.list.rowAt(145, 240) == std::optional<size_t>(5));
    CHECK(!t.list.rowAt(142, 240));
}

TEST_CASE(list_view_tiles_and_list_lie_out_too) {
    // Tiles: 256 wide, 3 lines of 16 + 8 above and below
    ViewFixture tiles(ListViewMode::Tiles);
    CHECK_EQ(tiles.cell(0), std::string("18,108 256x64"));
    CHECK_EQ(tiles.cell(1), std::string("18,176 256x64"));
    tiles.layOut(600);
    CHECK_EQ(tiles.cell(1), std::string("278,108 256x64"));
    CHECK_EQ(tiles.list.iconPixels(), 48);
    tiles.scale = 2.0f;
    tiles.layOut(600);
    CHECK_EQ(tiles.cell(1), std::string("546,116 512x128"));
    CHECK_EQ(tiles.list.iconPixels(), 96);

    // List: 10 cells of 32 down a column (two of the 352 are the margins'),
    // the columns as wide as their names: "Item 0" is 48 px, with 12 either
    // side and the 16 px icon and 8 after it, 96; "Item 10" 104
    ViewFixture list(ListViewMode::List);
    CHECK_EQ(list.cell(0), std::string("18,108 96x32"));
    CHECK_EQ(list.cell(9), std::string("18,396 96x32"));
    CHECK_EQ(list.cell(10), std::string("122,108 104x32"));
    CHECK_EQ(list.cell(21), std::string("234,140 104x32"));
    CHECK_EQ(list.visible(), std::string("0-39")); // Columns 0 to 3, the last partly
    CHECK(list.list.viewport().h == 340);          // A bar along the bottom: it scrolls sideways
    CHECK_EQ(list.list.maxOffset().y, 0);
    CHECK(!list.list.rowAt(116, 120)); // Between the columns
    CHECK(list.list.rowAt(122, 120) == std::optional<size_t>(10));

    // Taller: more to a column, 17 with the bar; "Item 16" makes the first wider
    list.layOut(400, 600);
    CHECK_EQ(list.cell(10), std::string("18,428 104x32"));
}

TEST_CASE(list_view_list_columns_fit_their_names_up_to_a_limit) {
    ViewFixture t(ListViewMode::List);
    t.name = [](size_t row) { return row == 13 ? std::string(60, 'x') : "Item " + std::to_string(row); };
    t.list.refresh();
    // 480 px of name: the column stops at 320, and the name is cut short
    CHECK_EQ(t.cell(13), std::string("122,204 320x32"));
    Uint64 part = 0;
    const SDL_Point p = t.center(13);
    CHECK_EQ(t.list.toolTipAt(p.x, p.y, part), std::string(60, 'x'));
    CHECK(part != 0);
    CHECK_EQ(t.list.toolTipAt(t.center(12).x, t.center(12).y, part), std::string()); // Not cut: none

    // A name that changes refits its column
    t.name = [](size_t row) { return "Item " + std::to_string(row); };
    t.list.refreshRow(13);
    CHECK_EQ(t.cell(13), std::string("122,204 104x32"));

    // The wheel scrolls sideways
    t.wheel(-1.0f);
    CHECK_EQ(t.list.offset().x, 48);
    CHECK_EQ(t.list.offset().y, 0);
}

TEST_CASE(list_view_list_columns_measured_out_of_order_keep_the_view_still) {
    ViewFixture t(ListViewMode::List, 1000);
    t.name = [](size_t row) { return "Item " + std::to_string(row) + std::string(row % 7, '.'); };
    t.list.refresh();
    t.asked.clear();
    // Far right at once: the columns there are measured, those before estimated
    t.list.scrollTo(INT_MAX, 0);
    CHECK(t.list.visibleRows() && t.list.visibleRows()->last == 999);
    for (const auto& [row, column] : t.asked) CHECK(row >= t.list.visibleRows()->first); // Only those in view
    const int before = t.list.rowRect(999).x;
    CHECK(before > 0);

    // Back to the left a little: the columns coming in are measured, and what
    // was in view stays where it was on screen, moved by the scroll only
    const size_t firstBefore = firstShown(t.list);
    t.list.scrollBy(-60, 0);
    CHECK_EQ(t.list.rowRect(999).x, before + 60);
    t.list.scrollBy(-60, 0);
    CHECK_EQ(t.list.rowRect(999).x, before + 120);
    CHECK(firstShown(t.list) < firstBefore); // Columns came in from the left

    // Going on to the start reaches the first item, in its place: the
    // first column as wide as "Item 6......"
    t.list.scrollTo(0, 0);
    CHECK_EQ(t.cell(0), std::string("18,108 144x32"));
}

// --- Keys, the selection, switching views ---

TEST_CASE(list_view_icons_keys_move_in_two_dimensions) {
    ViewFixture t(ListViewMode::Icons, 98); // 4 to a line; the last line holds 96 and 97
    t.key(SDLK_RIGHT);                      // Nothing focused yet: the first item
    CHECK_EQ(t.focused(), std::string("0"));
    t.list.selectRow(5);
    t.key(SDLK_RIGHT);
    CHECK_EQ(t.focused(), std::string("6"));
    t.key(SDLK_LEFT);
    t.key(SDLK_LEFT);
    CHECK_EQ(t.focused(), std::string("4"));
    t.key(SDLK_LEFT); // To the end of the line before
    CHECK_EQ(t.focused(), std::string("3"));
    t.key(SDLK_DOWN);
    CHECK_EQ(t.focused(), std::string("7"));
    t.key(SDLK_UP);
    t.key(SDLK_UP); // The first line: nowhere to go
    CHECK_EQ(t.focused(), std::string("3"));
    CHECK_EQ(t.selected(), std::string("3"));

    // A page is the lines wholly in view: 3 of 96 in 352
    t.key(SDLK_PAGEDOWN);
    CHECK_EQ(t.focused(), std::string("15"));
    t.key(SDLK_PAGEUP);
    t.key(SDLK_PAGEUP);
    CHECK_EQ(t.focused(), std::string("3"));

    // At the end: down from a place the last line doesn't reach goes to the last item
    t.list.selectRow(94);
    t.key(SDLK_DOWN);
    CHECK_EQ(t.focused(), std::string("97"));
    t.list.selectRow(92);
    t.key(SDLK_DOWN);
    CHECK_EQ(t.focused(), std::string("96"));
    t.key(SDLK_DOWN);
    CHECK_EQ(t.focused(), std::string("96"));
    t.key(SDLK_HOME);
    CHECK_EQ(t.focused(), std::string("0"));
    CHECK_EQ(t.list.offset().y, 0);
    t.key(SDLK_END);
    CHECK_EQ(t.focused(), std::string("97"));
    CHECK(t.list.visibleRows()->last == 97); // Scrolled to it

    // Shift selects the items in between, by index; Ctrl moves the focus only
    t.list.selectRow(5);
    t.key(SDLK_DOWN, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("5-9"));
    t.key(SDLK_RIGHT, SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("5-9"));
    CHECK_EQ(t.focused(), std::string("10"));
}

TEST_CASE(list_view_list_and_tiles_keys_move_in_two_dimensions) {
    ViewFixture list(ListViewMode::List, 95); // 10 to a column; the last holds 90 to 94
    list.list.selectRow(3);
    list.key(SDLK_DOWN);
    CHECK_EQ(list.focused(), std::string("4"));
    list.key(SDLK_RIGHT); // The next column, the same place in it
    CHECK_EQ(list.focused(), std::string("14"));
    list.key(SDLK_LEFT);
    list.key(SDLK_UP);
    CHECK_EQ(list.focused(), std::string("3"));
    list.list.selectRow(9);
    list.key(SDLK_DOWN); // Down from the bottom of a column: the top of the next
    CHECK_EQ(list.focused(), std::string("10"));
    list.list.selectRow(85);
    list.key(SDLK_RIGHT); // The last column is shorter
    CHECK_EQ(list.focused(), std::string("94"));
    list.key(SDLK_RIGHT);
    CHECK_EQ(list.focused(), std::string("94"));
    list.key(SDLK_HOME);
    list.key(SDLK_PAGEDOWN); // The columns wholly in view: 3
    CHECK_EQ(list.focused(), std::string("30"));

    ViewFixture tiles(ListViewMode::Tiles, 10); // One to a line
    tiles.list.selectRow(3);
    tiles.key(SDLK_DOWN);
    CHECK_EQ(tiles.focused(), std::string("4"));
    tiles.key(SDLK_RIGHT);
    CHECK_EQ(tiles.focused(), std::string("5"));
}

TEST_CASE(list_view_switching_views_keeps_the_selection_focus_and_anchor) {
    ViewFixture t(ListViewMode::Details, 500);
    t.list.selectRange(3, 7);
    t.list.selectRange(20, 21, true);
    t.list.setFocusedRow(250); // Also the anchor
    t.list.scrollToRow(250);
    for (const ListViewMode mode : {ListViewMode::Icons, ListViewMode::List, ListViewMode::Tiles, ListViewMode::Details}) {
        t.list.setViewMode(mode);
        CHECK(t.list.viewMode() == mode);
        CHECK_EQ(t.list.itemCount(), size_t{500});
        CHECK_EQ(t.selected(), std::string("3-7,20-21"));
        CHECK_EQ(t.focused(), std::string("250"));
        // The focused item is in view
        CHECK(t.list.visibleRows() && t.list.visibleRows()->first <= 250 && t.list.visibleRows()->last >= 250);
        CHECK(t.list.rowRect(250).w > 0);
    }
    // Shift goes on from the anchor
    t.list.setViewMode(ListViewMode::Icons);
    t.key(SDLK_RIGHT, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("250-251"));
    // Back in details, the header is there again
    t.list.setViewMode(ListViewMode::Details);
    t.layOut();
    CHECK_EQ(t.list.viewport().y, 132);
    CHECK_EQ(t.list.headerRect(0).w, 200);
}

TEST_CASE(list_view_resizing_flows_the_items_anew) {
    ViewFixture t(ListViewMode::Icons, 1000);
    t.list.selectRow(402); // Line 100 of 4
    CHECK(t.list.rowRect(402).w > 0);
    const int scrolls = t.scrolled;
    // Narrower: 3 to a line, the focused item, in view before, stays in view
    t.layOut(300);
    CHECK(t.list.rowRect(402).w > 0);
    CHECK(t.scrolled > scrolls); // Other items in view: onScrolled
    t.layOut(600);
    CHECK(t.list.rowRect(402).w > 0);

    // Without a focused item in view, the first item in view stays at the top
    t.list.scrollToRow(0);
    t.list.scrollTo(0, 968); // Line 10 at the top, of 7 to a line
    CHECK_EQ(firstShown(t.list), size_t{70});
    t.layOut(400);
    CHECK_EQ(firstShown(t.list), size_t{68}); // Its line, of 4, at the top
    CHECK(t.list.rowRect(70).y >= t.list.viewport().y);

    // Taller: more lines in view, without scrolling: onScrolled too
    const int before = t.scrolled;
    t.layOut(400, 700);
    CHECK(t.scrolled > before);
}

// --- The rectangle ---

TEST_CASE(list_view_rectangle_selects_the_cells_it_touches) {
    ViewFixture t(ListViewMode::Icons); // 4 to a line
    // From the margin at the top left, to the middle of item 5: items 0, 1, 4 and 5
    t.drag({12, 104}, t.center(5));
    CHECK_EQ(t.selected(), std::string("0-1,4-5"));
    CHECK_EQ(t.focused(), std::string("5")); // The cell at the pointer's end
    CHECK(!t.list.isSelectingRect());

    // From between two cells, to past the last of a line; across whole lines, one range
    t.drag({98, 250}, {380, 380});
    CHECK_EQ(t.selected(), std::string("5-7,9-11"));
    t.drag({12, 104}, {380, 380});
    CHECK_EQ(t.selected(), std::string("0-11"));
    CHECK_EQ(t.list.selectedRanges().size(), size_t{1});

    // Ctrl toggles the cells it touches against the selection; Shift adds them
    t.list.selectRow(0);
    t.drag({12, 104}, t.center(5), SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("1,4-5"));
    t.drag({98, 250}, t.center(10), SDL_KMOD_LSHIFT);
    CHECK_EQ(t.selected(), std::string("1,4-6,9-10"));

    // As it moves, cells that leave it go back to what they were
    t.list.selectRow(0);
    SDL_SetModState(SDL_KMOD_LSHIFT);
    t.press(12, 104);
    SDL_SetModState(SDL_KMOD_NONE);
    t.move(t.center(5).x, t.center(5).y);
    CHECK_EQ(t.selected(), std::string("0-1,4-5"));
    t.move(t.center(2).x, t.center(2).y);
    CHECK_EQ(t.selected(), std::string("0-2"));
    t.move(t.center(4).x, t.center(4).y);
    CHECK_EQ(t.selected(), std::string("0,4"));
    t.release(t.center(4).x, t.center(4).y);

    // In a gap only, it touches nothing
    t.drag({98, 104}, {99, 400});
    CHECK_EQ(t.selected(), std::string("(none)"));

    // A press on a cell selects it, and starts no rectangle
    t.press(t.center(6).x, t.center(6).y);
    t.move(12, 104);
    CHECK(!t.list.isSelectingRect());
    t.release(12, 104);
}

TEST_CASE(list_view_rectangle_from_an_unselected_cell) {
    ViewFixture t(ListViewMode::Icons); // 4 to a line
    t.list.setRectFromUnselected(true);
    t.press(t.center(5).x, t.center(5).y);
    CHECK_EQ(t.selected(), std::string("5"));
    t.move(t.center(10).x, t.center(10).y);
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("5-6,9-10"));
    t.release(t.center(10).x, t.center(10).y);
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(t.selected(), std::string("5-6,9-10"));

    // Ctrl keeps the pressed cell selected, and the selection before it
    t.list.selectRow(0);
    t.drag(t.center(5), t.center(10), SDL_KMOD_LCTRL);
    CHECK_EQ(t.selected(), std::string("0,5-6,9-10"));

    // From a selected cell, none
    t.press(t.center(6).x, t.center(6).y);
    t.move(t.center(1).x, t.center(1).y);
    CHECK(!t.list.isSelectingRect());
    t.release(t.center(1).x, t.center(1).y);

    // In every view, regular and compact
    for (const bool compact : {false, true}) {
        for (const ListViewMode mode : {ListViewMode::Icons, ListViewMode::List, ListViewMode::Tiles}) {
            ViewFixture v(mode);
            v.list.setCompact(compact);
            v.layOut();
            v.list.setRectFromUnselected(true);
            v.list.setSelection({{40, 40}}); // Out of view
            v.press(v.center(0).x, v.center(0).y);
            v.move(v.center(1).x, v.center(1).y);
            CHECK(v.list.isSelectingRect());
            CHECK_EQ(v.selected(), std::string("0-1"));
            v.release(v.center(1).x, v.center(1).y);
        }
    }
}

TEST_CASE(list_view_rectangle_over_the_list_view_s_columns) {
    ViewFixture t(ListViewMode::List); // 10 to a column
    // From below the last item of the first column, up into the second: items 6 to 9 and 16 to 19
    t.drag({20, 435}, {130, 330});
    CHECK_EQ(t.selected(), std::string("6-9,16-19"));
    // Whole columns are one range
    t.drag({20, 435}, {130, 104});
    CHECK_EQ(t.selected(), std::string("0-19"));
}

// --- In windows ---

namespace {

constexpr const char* kWindow = R"(
    <Window title="Pictures" width="600" height="420">
        <ListView id="list" view="icons">
            <ListViewColumn header="Name" width="200" />
            <ListViewColumn header="Type" width="100" />
            <ListViewColumn header="Size" width="80" />
            <ContextMenu>
                <MenuItem header="_Open" />
            </ContextMenu>
        </ListView>
    </Window>)";

// A picture of w by h pixels
std::shared_ptr<const velo::Image> picture(int w, int h) {
    SDL_Surface* surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(surface, nullptr, SDL_MapSurfaceRGBA(surface, 200, 100, 50, 255));
    std::shared_ptr<const velo::Image> image = velo::Image::fromSurface(surface);
    SDL_DestroySurface(surface);
    return image;
}

struct WindowFixture {
    AppFixture f;
    Window& window;
    ListView& list;
    std::string text;
    std::function<std::string(size_t)> name = [](size_t row) { return "Picture " + std::to_string(row) + ".jpg"; };
    std::vector<std::pair<size_t, int>> asked; // Rows and columns of cellText
    std::vector<std::pair<size_t, int>> icons; // Rows and sizes of rowIcon
    std::map<size_t, std::weak_ptr<const velo::Image>> made; // The images given, for each row, while alive
    std::vector<int> sizeChanges;

    explicit WindowFixture(size_t count) : window(f.app.createWindow(kWindow)), list(*window.getById<ListView>("list")) {
        f.app.setToolTipTimes({0, 0, 0});
        list.cellText = [this](size_t row, int column) -> std::string_view {
            asked.emplace_back(row, column);
            text = column == 0 ? name(row) : column == 1 ? "JPEG image" : std::to_string(row) + " KB";
            return text;
        };
        list.rowIcon = [this](size_t row, int pixels) -> std::shared_ptr<const velo::Image> {
            icons.emplace_back(row, pixels);
            auto image = picture(pixels, pixels * 3 / 4); // A thumbnail of the size asked for
            made[row]  = image;
            return image; // Only the list view keeps it
        };
        list.rowStyle = [](size_t) {
            ListView::RowStyle style;
            style.thumbnail = true;
            return style;
        };
        list.onIconSizeChanged = [this](int pixels) { sizeChanges.push_back(pixels); };
        list.setItemCount(count);
        run();
    }

    void run() { f.app.processEvents(); }
    SDL_Point center(size_t row) const {
        const SDL_Rect r = list.rowRect(row);
        return {r.x + r.w / 2, r.y + r.h / 2};
    }
    bool alive(size_t row) const {
        const auto it = made.find(row);
        return it != made.end() && !it->second.expired();
    }
    std::set<int> sizesAsked() const {
        std::set<int> sizes;
        for (const auto& [row, pixels] : icons) sizes.insert(pixels);
        return sizes;
    }
};

} // namespace

TEST_CASE(list_view_asks_for_icons_at_the_size_drawn) {
    WindowFixture t(1000);
    // Medium icons: only the items in view, at 48 px
    const RowRange shown = *t.list.visibleRows();
    CHECK_EQ(t.icons.size(), shown.count());
    CHECK(t.sizesAsked() == std::set<int>({48}));
    CHECK(std::all_of(t.icons.begin(), t.icons.end(), [&](const auto& icon) { return icon.first >= shown.first && icon.first <= shown.last; }));
    CHECK(std::all_of(t.asked.begin(), t.asked.end(), [&](const auto& cell) { return cell.second == 0; })); // Names only
    CHECK(t.sizeChanges.empty()); // Not at first

    // Another size: let go of, asked again for the items in view, and told
    t.icons.clear();
    t.list.setIconSize(96);
    CHECK(t.sizeChanges == std::vector<int>({96}));
    t.run();
    CHECK(t.sizesAsked() == std::set<int>({96}));
    CHECK_EQ(t.icons.size(), t.list.visibleRows()->count());

    // Another view: Details and List are 16, Tiles 48
    t.icons.clear();
    t.list.setViewMode(ListViewMode::Details);
    t.run();
    CHECK(t.sizesAsked() == std::set<int>({16}));
    t.icons.clear();
    t.list.setViewMode(ListViewMode::List); // The same size: not asked again
    t.run();
    CHECK(t.sizeChanges == std::vector<int>({96, 16}));
    t.list.setViewMode(ListViewMode::Tiles);
    t.run();
    CHECK(t.sizeChanges == std::vector<int>({96, 16, 48}));
    t.list.setIconSize(256); // Not the Tiles view's size
    CHECK(t.sizeChanges == std::vector<int>({96, 16, 48}));
    CHECK_EQ(t.list.iconPixels(), 48);

    // Another scale: told after the layout for it, asked again at the window's pixels
    int scaleChanges = 0;
    float scaleSeen  = 0;
    t.window.onScaleChanged = [&] {
        ++scaleChanges;
        scaleSeen = t.window.scale();
    };
    t.list.setViewMode(ListViewMode::Details);
    t.run();
    t.icons.clear();
    t.f.app.setScaleFactor(1.5f);
    t.run();
    CHECK_EQ(scaleChanges, 1);
    CHECK(scaleSeen == 1.5f);
    CHECK(t.sizeChanges.back() == 24); // 16 px at 150%
    CHECK(t.sizesAsked() == std::set<int>({24}));
    CHECK_EQ(t.list.iconPixels(), 24);
    t.f.app.setScaleFactor(1.5f); // No change: no call
    t.run();
    CHECK_EQ(scaleChanges, 1);
}

TEST_CASE(list_view_lets_go_of_images_it_no_longer_shows) {
    WindowFixture t(1000);
    // The list view holds the images of the items in view: the app keeps none
    const RowRange shown = *t.list.visibleRows();
    CHECK(t.alive(shown.first) && t.alive(shown.last));

    // Scrolled through hundreds of items: the slots hold others, the first
    // images are gone, and no more are alive than the list view keeps
    for (size_t row = 0; row <= 600; row += shown.count()) {
        t.list.scrollToRow(row);
        t.run();
    }
    t.list.scrollToRow(600);
    t.run();
    CHECK(!t.alive(shown.first));
    CHECK(t.alive(600));
    size_t alive = 0;
    for (const auto& image : t.made) alive += image.second.expired() ? 0 : 1;
    CHECK(alive >= t.list.visibleRows()->count() && alive < 4 * t.list.visibleRows()->count());

    // refresh() and refreshRows() let go at once; the repaint asks again
    t.list.refreshRow(600);
    CHECK(!t.alive(600));
    t.run();
    CHECK(t.alive(600));
    t.list.refresh();
    CHECK(!t.alive(600));
    t.run();
    CHECK(t.alive(600));

    // A new size lets go of everything; so does another count
    t.list.setIconSize(64);
    CHECK(!t.alive(600));
    t.run();
    t.list.setItemCount(10);
    CHECK(!t.alive(600));
}

TEST_CASE(list_view_tiles_ask_for_their_columns) {
    WindowFixture t(100);
    t.list.setTileColumns({1, 2});
    t.list.setViewMode(ListViewMode::Tiles);
    t.asked.clear();
    t.list.refresh();
    t.run();
    const RowRange shown = *t.list.visibleRows();
    std::set<int> columns;
    for (const auto& [row, column] : t.asked) {
        CHECK(row >= shown.first && row <= shown.last);
        columns.insert(column);
    }
    CHECK(columns == std::set<int>({0, 1, 2}));
    CHECK_EQ(t.asked.size(), shown.count() * 3);

    // Tile columns follow columns inserted and removed
    t.list.insertColumn(0, "Tag");
    CHECK(t.list.tileColumns() == std::vector<int>({2, 3}));
    t.list.removeColumn(2);
    CHECK(t.list.tileColumns() == std::vector<int>({2}));
}

TEST_CASE(list_view_renames_under_an_icon) {
    WindowFixture t(50);
    t.name = [](size_t row) { return row == 3 ? std::string("A holiday picture with a rather long name.jpg") : "Picture " + std::to_string(row) + ".jpg"; };
    t.list.refresh();
    t.run();
    std::vector<std::string> committed;
    t.list.onEditCommitted = [&](size_t row, int column, std::string_view text) {
        committed.push_back(std::to_string(row) + ":" + std::to_string(column) + ":" + std::string(text));
    };

    // Under the icon: a wrapping box as wide as the cell, over the name
    CHECK(t.list.beginEdit(3));
    t.run();
    const SDL_Rect cell = t.list.rowRect(3);
    const SDL_Rect box  = t.list.editBox().bounds;
    CHECK(t.list.editBox().isWrapping());
    CHECK(t.list.editBox().lineCount() > 2); // The whole name, on as many lines as it takes
    CHECK(box.x < cell.x && box.x + box.w > cell.x + cell.w && box.x - cell.x == cell.x + cell.w - (box.x + box.w)); // Centered on it
    CHECK(box.y > cell.y + 48);                       // Under the icon
    CHECK(box.y + box.h > cell.y + cell.h);           // Grown downwards past the cell, over the items below
    CHECK_EQ(box.h, t.list.editBox().heightFor(box.w));

    // It grows as the text wraps to more lines
    const int lines = t.list.editBox().lineCount();
    t.list.editBox().select(100, 100);
    for (int i = 0; i < 4; ++i) typeText(t.window, " and more");
    t.run();
    CHECK(t.list.editBox().lineCount() > lines);
    CHECK(t.list.editBox().bounds.h > box.h);
    tap(t.window, SDLK_RETURN);
    t.run();
    CHECK_EQ(committed.size(), size_t{1});
    CHECK(!committed.empty() && committed[0].rfind("3:0:A holiday picture", 0) == 0);

    // In the List view: on one line beside the icon, as in details
    t.list.setViewMode(ListViewMode::List);
    t.run();
    CHECK(t.list.beginEdit(4));
    t.run();
    CHECK(!t.list.editBox().isWrapping());
    const SDL_Rect row = t.list.rowRect(4), line = t.list.editBox().bounds;
    CHECK(line.x > row.x + 16);
    CHECK(line.y >= row.y && line.y + line.h <= row.y + row.h);

    // The edit goes on in another view: the box moves to the name
    t.list.setViewMode(ListViewMode::Icons);
    t.run();
    CHECK(t.list.isEditing());
    CHECK(t.list.editBox().isWrapping());
    CHECK(t.list.editBox().bounds.y > t.list.rowRect(4).y + 48);
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK(!t.list.isEditing());
}

TEST_CASE(list_view_focused_item_shows_its_whole_name) {
    WindowFixture t(50);
    t.name = [](size_t row) {
        return row == 1 ? std::string("A holiday picture with a long name that takes many lines.jpg")
                        : "Picture " + std::to_string(row) + ".jpg";
    };
    t.list.refresh();
    t.run();
    // Not focused: cut short, and the tooltip shows it whole
    const SDL_Rect cell = t.list.rowRect(1);
    const SDL_Point below = {cell.x + cell.w / 2, cell.y + cell.h + 20}; // Over the item under it
    CHECK(t.list.rowAt(below.x, below.y) != std::optional<size_t>(1));
    Uint64 part = 0;
    CHECK_EQ(t.list.toolTipAt(cell.x + 10, cell.y + cell.h - 10, part), t.name(1));

    // Focused, in a focused list view: whole, over the items below, which it covers for the mouse too
    click(t.window, cell.x + cell.w / 2, cell.y + 10);
    t.run();
    CHECK(t.list.focusedRow() == std::optional<size_t>(1));
    CHECK(t.list.rowAt(below.x, below.y) == std::optional<size_t>(1));
    CHECK_EQ(t.list.toolTipAt(cell.x + 10, cell.y + cell.h - 10, part), std::string()); // Shows whole: no tooltip
}

TEST_CASE(list_view_drops_on_cells) {
    WindowFixture t(40);
    t.list.onDragOver = [&](const velo::DragOver& drag) {
        ListView::DropFeedback feedback;
        feedback.effect = velo::DropEffect::Copy;
        feedback.row    = t.list.rowAt(drag.at.x, drag.at.y); // A folder's icon, or none: the folder shown
        return feedback;
    };
    t.list.onDrop = [](const velo::DragOver&, velo::DropEffect effect) {
        velo::DropResult result;
        result.effect = effect;
        return result;
    };
    velo::DragData data;
    data.files   = {"C:/one.txt"};
    data.allowed = velo::DropEffect::Copy;
    CHECK(t.f.app.simulateDragEnter(t.window, data, t.center(6)) == velo::DropEffect::Copy);
    CHECK(t.list.dropRow() == std::optional<size_t>(6));
    const SDL_Rect cell = t.list.rowRect(6);
    t.f.app.simulateDragOver(t.window, {cell.x - 2, cell.y + 10}); // Between two cells
    CHECK(!t.list.dropRow());
    t.f.app.simulateDragOver(t.window, t.center(7));
    CHECK(t.list.dropRow() == std::optional<size_t>(7));
    CHECK(t.f.app.simulateDrop().effect == velo::DropEffect::Copy);
    CHECK(!t.list.dropRow());
}

TEST_CASE(list_view_ctrl_wheel_zooms) {
    WindowFixture t(200);
    float zoomed = 0;
    t.list.onZoom = [&](float notches, SDL_Point) { zoomed += notches; };
    const SDL_Point p = t.center(1);
    SDL_SetModState(SDL_KMOD_LCTRL);
    wheelAt(t.window, 1, p.x, p.y);
    wheelAt(t.window, -2, p.x, p.y);
    t.run();
    SDL_SetModState(SDL_KMOD_NONE);
    CHECK(zoomed == -1.0f);
    CHECK_EQ(t.list.offset().y, 0); // And didn't scroll
    wheelAt(t.window, -1, p.x, p.y);
    t.run();
    CHECK(t.list.offset().y > 0);
}

TEST_CASE(list_view_a_million_items_in_icons_view) {
    WindowFixture t(1000000);
    // Only the items in view are asked for
    RowRange shown = *t.list.visibleRows();
    CHECK(shown.count() < 100);
    CHECK_EQ(t.icons.size(), shown.count());
    CHECK_EQ(t.asked.size(), shown.count());

    // The end: its line in view, asking for those
    t.icons.clear();
    t.asked.clear();
    t.list.scrollToRow(999999);
    t.run();
    shown = *t.list.visibleRows();
    CHECK_EQ(shown.last, size_t{999999});
    CHECK(std::all_of(t.icons.begin(), t.icons.end(), [&](const auto& icon) { return icon.first >= shown.first; }));
    const SDL_Point p = t.center(999999);
    CHECK(t.list.rowAt(p.x, p.y) == std::optional<size_t>(999999));

    // Selecting all of them is one range, and so is Shift+Home from the end
    t.list.selectAll();
    CHECK_EQ(t.list.selectedRanges().size(), size_t{1});
    t.window.setFocus(&t.list);
    tap(t.window, SDLK_END);
    tap(t.window, SDLK_HOME, SDL_KMOD_LSHIFT);
    t.run();
    CHECK_EQ(t.list.selectedCount(), size_t{1000000});
    CHECK_EQ(t.list.offset().y, 0);

    // Every view holds them, and asks only for what it shows
    for (const ListViewMode mode : {ListViewMode::List, ListViewMode::Tiles, ListViewMode::Icons}) {
        t.asked.clear();
        t.list.setViewMode(mode);
        t.list.setFocusedRow(500000);
        t.list.scrollToRow(500000);
        t.run();
        shown = *t.list.visibleRows();
        CHECK(shown.first <= 500000 && shown.last >= 500000);
        CHECK(std::all_of(t.asked.begin(), t.asked.end(), [&](const auto& cell) {
            return (cell.first >= shown.first && cell.first <= shown.last) || cell.first < 200; // The List view measures the start first
        }));
    }
}
