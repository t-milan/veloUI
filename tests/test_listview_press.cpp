// ListView: a press on an item that the app takes (onItemPressed), and the
// outline round the text of a cell a press would be taken on (cellPressable),
// in windows: what the callbacks are told, what a taken press leaves alone,
// when the outline shows, moves and goes, and that it shows in every theme.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ListView.h>
#include <velo/TextBox.h>
#include <velo/Theme.h>

#include <check.h>
#include <sdl_events.h>

#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

using velo::ListView;
using velo::ListViewMode;
using velo::RowRange;
using velo::Window;
using namespace sdltest;

namespace {

// Name, a hidden column, Type and Size: the shown columns are 370 wide, with
// background right of them; a text box below to take the focus
constexpr const char* kMarkup = R"(
    <Window title="Files" width="560" height="420">
        <Grid rows="*,auto">
            <ListView id="list">
                <ListViewColumn header="Name" width="150" />
                <ListViewColumn header="Secret" width="80" visible="false" />
                <ListViewColumn header="Type" width="140" />
                <ListViewColumn header="Size" width="80" align="right" />
            </ListView>
            <TextBox id="box" row="1" />
        </Grid>
    </Window>)";

constexpr int kType = 2;
constexpr SDL_Keymod kCtrl = SDL_KMOD_LCTRL;

const char* typeOf(size_t row) { return row % 3 == 0 ? "JPEG Image" : row % 3 == 1 ? "Text Document" : "File folder"; }

std::string ranges(const ListView& list) {
    std::string out;
    for (const RowRange& r : list.selectedRanges()) {
        if (!out.empty()) out += ",";
        out += std::to_string(r.first);
        if (r.last != r.first) out += "-" + std::to_string(r.last);
    }
    return out.empty() ? "(none)" : out;
}

std::string focusedOf(const ListView& list) {
    return list.focusedRow() ? std::to_string(*list.focusedRow()) : "(none)";
}

// The outlined cell as "row,column", or "(none)"
std::string boxOf(const ListView& list) {
    const auto cell = list.pressableCell();
    return cell ? std::to_string(cell->first) + "," + std::to_string(cell->second) : "(none)";
}

bool ctrlOnly(SDL_Keymod mods) {
    return (mods & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI)) == SDL_KMOD_CTRL ||
           (mods & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI)) == SDL_KMOD_LCTRL ||
           (mods & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI)) == SDL_KMOD_RCTRL;
}

struct Files {
    AppFixture f;
    Window& window;
    ListView& list;
    velo::TextBox& box;
    std::string text;
    std::vector<ListView::ItemPress> presses; // What onItemPressed was told
    std::function<bool(const ListView::ItemPress&)> take; // Its answer; none: false
    std::vector<std::string> asked;           // What cellPressable was asked: "row,column" and "+ctrl"
    std::function<bool(const ListView::CellAt&)> pressable; // Its answer; none: Ctrl alone on a Type cell
    std::vector<std::string> log;             // Invoked rows, drags

    explicit Files(size_t count = 40) : window(f.app.createWindow(kMarkup)), list(*window.getById<ListView>("list")),
                                        box(*window.getById<velo::TextBox>("box")) {
        list.cellText = [this](size_t row, int column) -> std::string_view {
            switch (column) {
            case 0:  text = "File " + std::to_string(row); break;
            case 1:  text = "secret"; break;
            case 2:  text = typeOf(row); break;
            default: text = row % 3 == 2 ? "" : std::to_string(row) + " KB"; break; // Folders have no size
            }
            return text;
        };
        list.onItemInvoked = [this](size_t row) { log.push_back("invoked " + std::to_string(row)); };
        list.onItemPressed = [this](const ListView::ItemPress& press) {
            presses.push_back(press);
            return take ? take(press) : false;
        };
        list.cellPressable = [this](const ListView::CellAt& cell) {
            asked.push_back(std::to_string(cell.row) + "," + std::to_string(cell.column) + ((cell.mods & SDL_KMOD_CTRL) ? "+ctrl" : ""));
            return pressable ? pressable(cell) : ctrlOnly(cell.mods) && cell.column == kType;
        };
        list.setItemCount(count);
        run();
    }
    ~Files() { SDL_SetModState(SDL_KMOD_NONE); }

    void run() { f.app.processEvents(); }

    SDL_Point at(size_t row, int column = 0) const {
        const SDL_Rect cell = list.cellRect(row, column);
        return {cell.x + cell.w / 2, cell.y + cell.h / 2};
    }
    SDL_Point beside(size_t row) const { return {list.viewport().x + 420, at(row).y}; } // The background

    void button(Uint32 type, SDL_Point p, Uint8 which = SDL_BUTTON_LEFT, int clicks = 1) {
        SDL_Event e{};
        e.type            = type;
        e.button.windowID = idOf(window);
        e.button.button   = which;
        e.button.down     = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks   = static_cast<Uint8>(clicks);
        e.button.x        = static_cast<float>(p.x);
        e.button.y        = static_cast<float>(p.y);
        push(e);
        run();
    }
    void down(SDL_Point p, int clicks = 1, Uint8 which = SDL_BUTTON_LEFT) { button(SDL_EVENT_MOUSE_BUTTON_DOWN, p, which, clicks); }
    void up(SDL_Point p, Uint8 which = SDL_BUTTON_LEFT) { button(SDL_EVENT_MOUSE_BUTTON_UP, p, which); }
    void moveTo(SDL_Point p) {
        mouseMove(window, p.x, p.y);
        run();
    }
    // A click with these keys held at the press
    void clickAt(SDL_Point p, SDL_Keymod mods = SDL_KMOD_NONE, int clicks = 1) {
        SDL_SetModState(mods);
        down(p, clicks);
        up(p);
        SDL_SetModState(SDL_KMOD_NONE);
    }
    // Ctrl going down or up, as SDL has it: the state, and the key's event
    void ctrl(bool held) {
        const SDL_Keymod mods = held ? kCtrl : SDL_KMOD_NONE;
        SDL_SetModState(mods);
        key(window, SDLK_LCTRL, held, mods);
        run();
    }
};

} // namespace

// --- Taking a press ---

TEST_CASE(list_view_item_press_tells_the_row_column_keys_and_clicks) {
    Files t;
    // Each shown column's cell, by its own index: the hidden one before Type takes no room
    for (const int column : {0, 2, 3}) {
        t.presses.clear();
        const SDL_Point p = t.at(3, column);
        t.clickAt(p);
        CHECK_EQ(t.presses.size(), size_t{1});
        if (t.presses.empty()) continue;
        const ListView::ItemPress press = t.presses.back();
        CHECK_EQ(press.row, size_t{3});
        CHECK_EQ(press.column, column);
        CHECK_EQ(press.clicks, 1);
        CHECK(press.at.x == p.x && press.at.y == p.y);
        CHECK_EQ(press.mods & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT), 0);
    }
    // The icon's room and the padding at the left of the first column are its own
    const SDL_Rect name = t.list.cellRect(5, 0);
    t.clickAt({name.x + 2, name.y + name.h / 2});
    CHECK(!t.presses.empty() && t.presses.back().row == 5 && t.presses.back().column == 0);
    // The last pixels of the Type column, and the first of Size
    const SDL_Rect type = t.list.cellRect(6, kType);
    t.clickAt({type.x + type.w - 1, type.y + 3});
    CHECK(!t.presses.empty() && t.presses.back().column == kType);
    t.clickAt({type.x + type.w, type.y + 3});
    CHECK(!t.presses.empty() && t.presses.back().column == 3);

    // The keys held
    t.clickAt(t.at(4, kType), kCtrl);
    CHECK(!t.presses.empty() && (t.presses.back().mods & SDL_KMOD_CTRL) && !(t.presses.back().mods & SDL_KMOD_SHIFT));
    t.clickAt(t.at(4, kType), static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT));
    CHECK(!t.presses.empty() && (t.presses.back().mods & SDL_KMOD_CTRL) && (t.presses.back().mods & SDL_KMOD_SHIFT));

    // A double-click: its second press is offered too, with 2 clicks; on another item it is a first press
    t.presses.clear();
    t.clickAt(t.at(7, 0));
    t.clickAt(t.at(7, 0), SDL_KMOD_NONE, 2);
    t.clickAt(t.at(8, 0), SDL_KMOD_NONE, 2);
    CHECK_EQ(t.presses.size(), size_t{3});
    if (t.presses.size() == 3) {
        CHECK_EQ(t.presses[0].clicks, 1);
        CHECK_EQ(t.presses[1].clicks, 2);
        CHECK_EQ(t.presses[2].clicks, 1);
    }
    CHECK_EQ(t.log.size(), size_t{1}); // Not taken: the double-click on row 7 invoked it
    CHECK(!t.log.empty() && t.log[0] == "invoked 7");
}

TEST_CASE(list_view_item_press_is_not_asked_off_the_items) {
    Files t(5);
    const SDL_Rect view = t.list.viewport();

    // The background, right of the last column and below the last row
    t.clickAt(t.beside(2));
    t.clickAt({view.x + 50, view.y + view.h - 10});
    // The header, and a column's border in it
    const SDL_Rect header = t.list.headerRect(kType);
    t.clickAt({header.x + header.w / 2, header.y + header.h / 2});
    t.clickAt({header.x + header.w - 1, header.y + header.h / 2});
    // The right button
    t.down(t.at(2, 0), 1, SDL_BUTTON_RIGHT);
    t.up(t.at(2, 0), SDL_BUTTON_RIGHT);
    tap(t.window, SDLK_ESCAPE); // Its menu, if any
    t.run();
    CHECK_EQ(t.presses.size(), size_t{0});

    // The box editing a cell; a press elsewhere commits it and is asked
    CHECK(t.list.beginEdit(1, 0));
    t.run();
    const SDL_Rect edit = t.list.editBox().bounds;
    t.clickAt({edit.x + edit.w / 2, edit.y + edit.h / 2});
    CHECK(t.list.isEditing());
    CHECK_EQ(t.presses.size(), size_t{0});
    t.clickAt(t.at(3, kType));
    CHECK(!t.list.isEditing());
    CHECK_EQ(t.presses.size(), size_t{1});

    // A scroll bar
    t.list.setItemCount(200);
    t.run();
    t.presses.clear();
    const SDL_Rect bounds = t.list.bounds;
    t.clickAt({bounds.x + bounds.w - 3, t.list.viewport().y + 40});
    CHECK_EQ(t.presses.size(), size_t{0});
}

TEST_CASE(list_view_taken_press_leaves_the_selection_to_the_app) {
    Files t;
    int selections            = 0;
    t.list.onSelectionChanged = [&] { ++selections; };
    t.clickAt(t.at(1, 0)); // Row 1: selected, focused and the anchor
    CHECK_EQ(ranges(t.list), std::string("1"));
    selections = 0;

    // Taken without doing anything: nothing changes, whatever the keys
    t.take = [](const ListView::ItemPress&) { return true; };
    t.clickAt(t.at(4, kType), kCtrl);
    t.clickAt(t.at(5, kType));
    t.clickAt(t.at(6, kType), SDL_KMOD_LSHIFT);
    CHECK_EQ(ranges(t.list), std::string("1"));
    CHECK_EQ(focusedOf(t.list), std::string("1"));
    CHECK_EQ(selections, 0);
    // The anchor too: Shift+press, left to the list view, selects from row 1
    t.take = nullptr;
    t.clickAt(t.at(3, 0), SDL_KMOD_LSHIFT);
    CHECK_EQ(ranges(t.list), std::string("1-3"));

    // As the callback set them, the anchor with the focused row
    t.take = [&t](const ListView::ItemPress& press) {
        if (!ctrlOnly(press.mods) || press.column != kType) return false;
        t.list.setSelection({{5, 7}});
        t.list.setFocusedRow(6);
        return true;
    };
    t.clickAt(t.at(9, kType), kCtrl);
    CHECK_EQ(ranges(t.list), std::string("5-7"));
    CHECK_EQ(focusedOf(t.list), std::string("6"));
    t.clickAt(t.at(8, 0), SDL_KMOD_LSHIFT); // Not taken: from the anchor
    CHECK_EQ(ranges(t.list), std::string("6-8"));

    // A taken press on a selected row: the release doesn't select only it
    t.list.setSelection({{5, 7}});
    t.take = [](const ListView::ItemPress&) { return true; };
    t.clickAt(t.at(6, 0));
    CHECK_EQ(ranges(t.list), std::string("5-7"));

    // The list view takes the focus all the same
    t.window.setFocus(&t.box);
    t.run();
    t.clickAt(t.at(2, kType), kCtrl);
    CHECK(t.window.focusedWidget() == &t.list);
    CHECK_EQ(ranges(t.list), std::string("5-7"));
}

TEST_CASE(list_view_taken_press_drags_draws_and_invokes_nothing) {
    Files t;
    int drags             = 0;
    t.list.onDragStarting = [&](bool) -> std::optional<velo::DragData> {
        ++drags;
        velo::DragData data;
        data.files.push_back("C:/files/x");
        return data;
    };
    t.take = [](const ListView::ItemPress& press) { return press.column == kType; };

    // On a selected row, moved past the drag distance: no drag
    t.list.setSelection({{3, 5}});
    t.down(t.at(4, kType));
    t.moveTo({t.at(4, kType).x + 30, t.at(4, kType).y + 40});
    CHECK_EQ(drags, 0);
    CHECK(!t.f.app.isDragging());
    t.up({t.at(4, kType).x + 30, t.at(4, kType).y + 40});
    CHECK_EQ(ranges(t.list), std::string("3-5"));

    // On a row that isn't, with rectangles from such rows on: no rectangle
    t.list.setRectFromUnselected(true);
    t.down(t.at(8, kType));
    t.moveTo(t.at(12, 0));
    CHECK(!t.list.isSelectingRect());
    CHECK(!t.f.app.isDragging());
    t.moveTo(t.at(14, 0));
    CHECK(!t.list.isSelectingRect());
    t.up(t.at(14, 0));
    CHECK_EQ(ranges(t.list), std::string("3-5"));
    CHECK_EQ(drags, 0);

    // A double-click invokes nothing
    t.clickAt(t.at(4, kType));
    t.clickAt(t.at(4, kType), SDL_KMOD_NONE, 2);
    CHECK(t.log.empty());
    CHECK(!t.presses.empty() && t.presses.back().clicks == 2);

    // Not taken, the same press drags and draws as ever
    t.down(t.at(4, 0));
    t.moveTo({t.at(4, 0).x + 30, t.at(4, 0).y + 40});
    CHECK_EQ(drags, 1);
    CHECK(t.f.app.isDragging());
    t.up({t.at(4, 0).x + 30, t.at(4, 0).y + 40});
    CHECK(!t.f.app.isDragging());
    t.down(t.at(9, 0));
    t.moveTo(t.at(12, 0));
    CHECK(t.list.isSelectingRect());
    t.up(t.at(12, 0));
}

// The same input with a callback that takes nothing, and without one
TEST_CASE(list_view_press_not_taken_is_as_ever) {
    const auto script = [](Files& t) {
        std::vector<std::string> out;
        int drags             = 0;
        t.list.onDragStarting = [&drags](bool) -> std::optional<velo::DragData> {
            ++drags;
            return std::nullopt; // Refused: the press goes on as a press
        };
        const auto note = [&] { out.push_back(ranges(t.list) + " / " + focusedOf(t.list) + " / " + std::to_string(drags)); };
        t.clickAt(t.at(2, 0));
        note();
        t.clickAt(t.at(4, kType), kCtrl);
        note();
        t.clickAt(t.at(6, 3), SDL_KMOD_LSHIFT);
        note();
        t.clickAt(t.at(8, 0), static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT));
        note();
        t.clickAt(t.at(5, 0)); // Selected: the release selects only it
        note();
        t.clickAt(t.at(5, 0), SDL_KMOD_NONE, 2);
        note();
        t.down(t.at(5, 0)); // A drag asked for, and refused
        t.moveTo(t.at(9, 0));
        t.up(t.at(9, 0));
        note();
        t.clickAt(t.at(5, kType), kCtrl); // Ctrl+press on a selected row, while dragging is on
        note();
        t.list.onDragStarting = nullptr;
        for (const std::string& entry : t.log) out.push_back(entry);
        return out;
    };
    std::vector<std::string> with, without;
    {
        Files t;
        with = script(t);
        CHECK(!t.presses.empty());
    }
    {
        Files t;
        t.list.onItemPressed = nullptr;
        without = script(t);
    }
    CHECK_EQ(with.size(), without.size());
    for (size_t i = 0; i < with.size() && i < without.size(); ++i) CHECK_EQ(with[i], without[i]);
    CHECK(!with.empty() && with.back() == "invoked 5");
}

TEST_CASE(list_view_press_goes_on_after_the_callback_changed_the_rows) {
    Files t;
    // Fewer rows: the pressed one is gone, nothing is selected
    t.take = [&t](const ListView::ItemPress&) {
        t.list.setItemCount(3);
        return false;
    };
    t.clickAt(t.at(5, 0));
    CHECK_EQ(ranges(t.list), std::string("(none)"));
    t.list.setItemCount(40);
    t.run();

    // Sorted: the press goes on, on the row of that number, but draws no rectangle
    t.list.setRectFromUnselected(true);
    t.take = [&t](const ListView::ItemPress&) {
        t.list.refresh();
        return false;
    };
    t.down(t.at(5, 0));
    CHECK_EQ(ranges(t.list), std::string("5"));
    t.moveTo(t.at(9, 0));
    CHECK(!t.list.isSelectingRect());
    t.up(t.at(9, 0));
}

TEST_CASE(list_view_item_press_in_the_other_views_has_no_column) {
    Files t;
    t.take = [](const ListView::ItemPress& press) { return press.column == kType; }; // Never there
    for (const ListViewMode mode : {ListViewMode::Icons, ListViewMode::List, ListViewMode::Tiles}) {
        t.list.setViewMode(mode);
        t.list.clearSelection();
        t.run();
        t.presses.clear();
        const SDL_Rect cell = t.list.rowRect(4);
        CHECK(cell.w > 0);
        t.clickAt({cell.x + cell.w / 2, cell.y + cell.h / 2}, kCtrl);
        CHECK_EQ(t.presses.size(), size_t{1});
        CHECK(!t.presses.empty() && t.presses.back().row == 4 && t.presses.back().column == -1);
        CHECK_EQ(ranges(t.list), std::string("4")); // Not taken: Ctrl toggled it
        // Between cells, the background: not asked
        t.clickAt({t.list.viewport().x + 2, t.list.viewport().y + 2});
        CHECK_EQ(t.presses.size(), size_t{1});
    }
}

// --- Double-clicks ---

namespace {

// What onItemPressed was told of each press's clicks, as "1212"
std::string clicksOf(const std::vector<ListView::ItemPress>& presses) {
    std::string out;
    for (const ListView::ItemPress& press : presses) out += std::to_string(press.clicks);
    return out;
}

std::string joined(const std::vector<std::string>& parts) {
    std::string out;
    for (const std::string& part : parts) out += (out.empty() ? "" : "; ") + part;
    return out;
}

} // namespace

// SDL counts on past 2 while the presses come fast: Windows pairs them, 1 and 2, 3 and 4...
TEST_CASE(list_view_double_clicks_pair_the_presses_of_a_run) {
    Files t;
    for (const ListViewMode mode : {ListViewMode::Details, ListViewMode::Icons, ListViewMode::List, ListViewMode::Tiles}) {
        t.list.setViewMode(mode);
        t.run();
        const SDL_Point p = t.at(3);
        // Presses 1 to 4: invoked after the second and the fourth
        t.presses.clear();
        t.log.clear();
        std::string invoked;
        for (int clicks = 1; clicks <= 4; ++clicks) {
            t.clickAt(p, SDL_KMOD_NONE, clicks);
            invoked += std::to_string(t.log.size());
        }
        CHECK_EQ(invoked, std::string("0112"));
        CHECK_EQ(clicksOf(t.presses), std::string("1212"));
        CHECK_EQ(joined(t.log), std::string("invoked 3; invoked 3"));

        // 1 to 6: three double-clicks
        t.presses.clear();
        t.log.clear();
        for (int clicks = 1; clicks <= 6; ++clicks) t.clickAt(p, SDL_KMOD_NONE, clicks);
        CHECK_EQ(t.log.size(), size_t{3});
        CHECK_EQ(clicksOf(t.presses), std::string("121212"));
    }
}

TEST_CASE(list_view_double_click_starts_again_on_another_row) {
    Files t;
    // 1 on row 5, then 2 and 3 on row 6: row 6 is invoked once, after the third
    t.clickAt(t.at(5), SDL_KMOD_NONE, 1);
    t.clickAt(t.at(6), SDL_KMOD_NONE, 2);
    CHECK(t.log.empty());
    t.clickAt(t.at(6), SDL_KMOD_NONE, 3);
    CHECK_EQ(joined(t.log), std::string("invoked 6"));
    CHECK_EQ(clicksOf(t.presses), std::string("112"));

    // A press elsewhere in the window between (on the text box) breaks the run:
    // SDL's count goes on past what the list view saw
    t.log.clear();
    const SDL_Rect box = t.box.bounds;
    t.clickAt(t.at(5), SDL_KMOD_NONE, 1);
    t.clickAt({box.x + 5, box.y + box.h / 2}, SDL_KMOD_NONE, 2);
    t.clickAt(t.at(5), SDL_KMOD_NONE, 3);
    CHECK(t.log.empty());
    t.clickAt(t.at(5), SDL_KMOD_NONE, 4);
    CHECK_EQ(joined(t.log), std::string("invoked 5"));

    // So does a press of another button, on the same row
    t.log.clear();
    t.clickAt(t.at(5), SDL_KMOD_NONE, 1);
    t.down(t.at(5), 1, SDL_BUTTON_RIGHT);
    t.up(t.at(5), SDL_BUTTON_RIGHT);
    t.clickAt(t.at(5), SDL_KMOD_NONE, 2);
    CHECK(t.log.empty());

    // And a press on the background
    t.clickAt(t.at(5), SDL_KMOD_NONE, 1);
    t.clickAt(t.beside(5), SDL_KMOD_NONE, 2);
    t.clickAt(t.at(5), SDL_KMOD_NONE, 3);
    CHECK(t.log.empty());
    t.clickAt(t.at(5), SDL_KMOD_NONE, 4);
    CHECK_EQ(joined(t.log), std::string("invoked 5"));
}

// Going down through folders by double-clicking one after another, however fast
TEST_CASE(list_view_double_clicks_one_after_another_while_the_rows_are_replaced) {
    Files t;
    t.list.onItemInvoked = [&](size_t row) {
        t.log.push_back("invoked " + std::to_string(row));
        t.list.setItemCount(20 + row); // The folder's contents
    };
    t.clickAt(t.at(2), SDL_KMOD_NONE, 1);
    t.clickAt(t.at(2), SDL_KMOD_NONE, 2);
    CHECK_EQ(t.list.itemCount(), size_t{22});
    // The first press of the next was the second of a double-click, on another row
    t.clickAt(t.at(3), SDL_KMOD_NONE, 3);
    t.clickAt(t.at(3), SDL_KMOD_NONE, 4);
    // And at the same place
    t.clickAt(t.at(3), SDL_KMOD_NONE, 5);
    t.clickAt(t.at(3), SDL_KMOD_NONE, 6);
    CHECK_EQ(joined(t.log), std::string("invoked 2; invoked 3; invoked 3"));
    CHECK_EQ(clicksOf(t.presses), std::string("121212"));
}

// A file appears in the folder between the two presses: the double-click is
// on the row that has that number now
TEST_CASE(list_view_double_click_across_a_change_of_the_rows) {
    Files t;
    t.clickAt(t.at(5), SDL_KMOD_NONE, 1);
    t.list.setItemCount(41);
    t.run();
    t.clickAt(t.at(5), SDL_KMOD_NONE, 2);
    CHECK_EQ(joined(t.log), std::string("invoked 5"));
    CHECK_EQ(clicksOf(t.presses), std::string("12"));

    t.log.clear();
    t.clickAt(t.at(5), SDL_KMOD_NONE, 1);
    t.list.refresh();
    t.clickAt(t.at(5), SDL_KMOD_NONE, 2);
    CHECK_EQ(joined(t.log), std::string("invoked 5"));

    // Unless the row went past the end meanwhile, even if it came back
    t.log.clear();
    t.clickAt(t.at(9), SDL_KMOD_NONE, 1);
    t.list.setItemCount(5);
    t.list.setItemCount(40);
    t.run();
    t.clickAt(t.at(9), SDL_KMOD_NONE, 2);
    CHECK(t.log.empty());
    t.clickAt(t.at(9), SDL_KMOD_NONE, 3);
    CHECK_EQ(joined(t.log), std::string("invoked 9"));
}

// --- The outline ---

TEST_CASE(list_view_outline_follows_the_pointer_and_ctrl) {
    Files t;
    // Over a Type cell without Ctrl: asked, nothing shows
    t.moveTo(t.at(3, kType));
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    CHECK(!t.asked.empty() && t.asked.back() == "3,2");

    // Ctrl goes down, the pointer still: it shows; and goes with Ctrl
    t.ctrl(true);
    CHECK_EQ(boxOf(t.list), std::string("3,2"));
    CHECK_EQ(t.asked.back(), std::string("3,2+ctrl"));
    t.ctrl(false);
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.ctrl(true);
    CHECK_EQ(boxOf(t.list), std::string("3,2"));

    // Moving within the cell asks nothing; to another cell, it moves or goes
    const size_t before = t.asked.size();
    t.moveTo({t.at(3, kType).x + 20, t.at(3, kType).y + 5});
    CHECK_EQ(t.asked.size(), before);
    t.moveTo(t.at(4, kType));
    CHECK_EQ(boxOf(t.list), std::string("4,2"));
    t.moveTo(t.at(4, 0));
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    CHECK_EQ(t.asked.back(), std::string("4,0+ctrl"));
    t.moveTo(t.at(5, 3));
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    CHECK_EQ(t.asked.back(), std::string("5,3+ctrl"));

    // Over the background, the header, a scroll bar and off the list view: not asked
    const size_t asked = t.asked.size();
    t.moveTo(t.beside(3));
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    const SDL_Rect header = t.list.headerRect(kType);
    t.moveTo({header.x + 10, header.y + 10});
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.moveTo({t.list.bounds.x + t.list.bounds.w - 3, t.at(3).y});
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.moveTo({t.box.bounds.x + 10, t.box.bounds.y + 5});
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.moveTo({-40, -40});
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    CHECK_EQ(t.asked.size(), asked);

    // Coming onto the list with Ctrl held, it shows at once
    t.moveTo(t.at(6, kType));
    CHECK_EQ(boxOf(t.list), std::string("6,2"));

    // Also while another widget has the focus
    t.window.setFocus(&t.box);
    t.run();
    CHECK_EQ(boxOf(t.list), std::string("6,2"));
    t.ctrl(false);
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.ctrl(true);
    CHECK_EQ(boxOf(t.list), std::string("6,2"));
    CHECK(t.window.focusedWidget() == &t.box);

    // A hint only: the selection is the same as before
    CHECK_EQ(ranges(t.list), std::string("(none)"));

    // Window deactivated, it goes
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.run();
    CHECK_EQ(boxOf(t.list), std::string("6,2"));

    // Without a callback, nothing
    t.list.cellPressable = nullptr;
    t.window.markDirty();
    t.run();
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
}

TEST_CASE(list_view_outline_is_asked_again_after_the_data_changed) {
    Files t;
    std::vector<bool> takes(40, true); // Whether a row's type is one the app would take
    t.pressable = [&](const ListView::CellAt& cell) { return ctrlOnly(cell.mods) && cell.column == kType && takes[cell.row]; };
    t.ctrl(true);
    t.moveTo(t.at(5, kType));
    CHECK_EQ(boxOf(t.list), std::string("5,2"));

    size_t asked = t.asked.size();
    t.window.markDirty();
    t.run();
    CHECK_EQ(t.asked.size(), asked); // A repaint asks nothing

    takes[5] = false;
    t.list.refreshRows(7, 9); // Other rows
    t.run();
    CHECK_EQ(t.asked.size(), asked);
    CHECK_EQ(boxOf(t.list), std::string("5,2"));
    t.list.refreshRow(5);
    t.run();
    CHECK_EQ(t.asked.size(), asked + 1);
    CHECK_EQ(boxOf(t.list), std::string("(none)"));

    takes[5] = true;
    t.list.refresh();
    t.run();
    CHECK_EQ(boxOf(t.list), std::string("5,2"));
    takes[5] = false;
    asked    = t.asked.size();
    t.list.setItemCount(40);
    t.run();
    CHECK_EQ(t.asked.size(), asked + 1);
    CHECK_EQ(boxOf(t.list), std::string("(none)"));

    // Fewer rows: none under the pointer, nothing asked
    takes[1] = true;
    t.list.setItemCount(2);
    t.run();
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    CHECK_EQ(t.asked.size(), asked + 1);
}

TEST_CASE(list_view_outline_waits_for_presses_drags_rectangles_resizes_and_edits) {
    Files t;
    t.ctrl(true);
    t.moveTo(t.at(3, kType));
    CHECK_EQ(boxOf(t.list), std::string("3,2"));

    // A press, taken or not, until its release
    t.take = [](const ListView::ItemPress& press) { return ctrlOnly(press.mods) && press.column == kType; };
    t.down(t.at(3, kType));
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.moveTo(t.at(4, kType));
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.up(t.at(4, kType));
    CHECK_EQ(boxOf(t.list), std::string("4,2"));
    t.down(t.at(4, 0));
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.up(t.at(4, 0));
    t.moveTo(t.at(4, kType));
    CHECK_EQ(boxOf(t.list), std::string("4,2"));

    // A drag of rows
    t.list.onDragStarting = [](bool) -> std::optional<velo::DragData> {
        velo::DragData data;
        data.files.push_back("C:/files/x");
        return data;
    };
    t.list.setSelection({{6, 6}});
    t.ctrl(false);
    t.down(t.at(6, 0));
    t.moveTo(t.at(9, kType));
    CHECK(t.f.app.isDragging());
    t.ctrl(true);
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.up(t.at(9, kType));
    CHECK(!t.f.app.isDragging());
    t.moveTo(t.at(8, kType));
    CHECK_EQ(boxOf(t.list), std::string("8,2"));

    // A rectangle
    t.ctrl(false);
    t.down(t.beside(2));
    t.ctrl(true);
    t.moveTo(t.at(5, kType));
    CHECK(t.list.isSelectingRect());
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.up(t.at(5, kType));
    CHECK(!t.list.isSelectingRect());
    CHECK_EQ(boxOf(t.list), std::string("5,2"));

    // A column resized by its border
    const SDL_Rect header = t.list.headerRect(0);
    t.down({header.x + header.w - 1, header.y + header.h / 2});
    t.moveTo({header.x + header.w + 9, t.at(5, kType).y});
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.up({header.x + header.w + 9, t.at(5, kType).y});
    t.moveTo(t.at(5, kType));
    CHECK_EQ(boxOf(t.list), std::string("5,2"));

    // An edit
    CHECK(t.list.beginEdit(10, 0));
    t.run();
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.ctrl(false);
    t.ctrl(true);
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
    t.list.cancelEdit();
    t.run();
    CHECK_EQ(boxOf(t.list), std::string("5,2"));

    // Disabled
    t.list.setEnabled(false);
    t.run();
    CHECK_EQ(boxOf(t.list), std::string("(none)"));
}

TEST_CASE(list_view_outline_in_the_other_views) {
    Files t;
    t.ctrl(true);
    for (const ListViewMode mode : {ListViewMode::Icons, ListViewMode::List, ListViewMode::Tiles}) {
        t.list.setViewMode(mode);
        t.pressable = nullptr; // By column: never in these views
        t.list.refresh();      // The answers are others now
        t.run();
        const SDL_Rect cell = t.list.rowRect(4);
        t.moveTo({cell.x + cell.w / 2, cell.y + cell.h / 2});
        CHECK_EQ(boxOf(t.list), std::string("(none)"));
        CHECK(!t.asked.empty() && t.asked.back() == "4,-1+ctrl");
        t.pressable = [](const ListView::CellAt& cell) { return cell.column == -1; };
        t.list.refresh();
        t.run();
        CHECK_EQ(boxOf(t.list), std::string("4,-1"));
        t.moveTo({t.list.viewport().x + 2, t.list.viewport().y + 2}); // Between cells
        CHECK_EQ(boxOf(t.list), std::string("(none)"));
    }
}

namespace {

int distance(SDL_Color a, Uint8 r, Uint8 g, Uint8 b) { return std::abs(a.r - r) + std::abs(a.g - g) + std::abs(a.b - b); }

// The pixels of the window's last frame that the outline changed, within
// cell: how many there are, where they lie, and that the outline's color
// stands out against what was there without it
struct Outline {
    int changed = 0, accent = 0, left = 1 << 30, right = -1;
    int contrast = 0; // The least, from the accent to what it covers, over the pixels in its color
};

Outline outlineIn(SDL_Surface* with, SDL_Surface* without, const SDL_Rect& cell, SDL_Color accent) {
    Outline o;
    o.contrast = 1 << 30;
    for (int y = cell.y; y < cell.y + cell.h; ++y) {
        for (int x = cell.x; x < cell.x + cell.w; ++x) {
            Uint8 r = 0, g = 0, b = 0, a = 0, r0 = 0, g0 = 0, b0 = 0;
            SDL_ReadSurfacePixel(with, x, y, &r, &g, &b, &a);
            SDL_ReadSurfacePixel(without, x, y, &r0, &g0, &b0, &a);
            if (r == r0 && g == g0 && b == b0) continue;
            ++o.changed;
            o.left  = std::min(o.left, x);
            o.right = std::max(o.right, x);
            if (distance(accent, r, g, b) == 0) {
                ++o.accent;
                o.contrast = std::min(o.contrast, distance(accent, r0, g0, b0));
            }
        }
    }
    if (o.accent == 0) o.contrast = 0;
    return o;
}

} // namespace

TEST_CASE(list_view_outline_shows_in_every_theme_selected_or_not) {
    Files t;
    t.list.setSelection({{4, 4}});
    t.ctrl(true);
    const auto frame = [&t] {
        t.window.markDirty();
        t.run();
        return SDL_RenderReadPixels(SDL_GetRenderer(t.window.sdlWindow()), nullptr);
    };
    for (const bool compact : {false, true}) {
        t.list.setCompact(compact);
        for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::nord(), velo::Theme::classic()}) {
            t.f.app.setTheme(theme);
            for (const size_t row : {size_t{3}, size_t{4}}) { // Not selected, and selected
                for (const int column : {kType, 3}) {          // Left-aligned, and right-aligned
                    t.pressable = [](const ListView::CellAt& cell) { return (cell.mods & SDL_KMOD_CTRL) != 0; };
                    t.moveTo(t.at(row, column));
                    CHECK_EQ(boxOf(t.list), std::to_string(row) + "," + std::to_string(column));
                    SDL_Surface* with = frame();
                    t.pressable       = [](const ListView::CellAt&) { return false; };
                    t.list.refreshRow(row);
                    SDL_Surface* without = frame();
                    CHECK(with && without);
                    if (!with || !without) {
                        SDL_DestroySurface(with);
                        SDL_DestroySurface(without);
                        continue;
                    }
                    const SDL_Rect cell = t.list.cellRect(row, column);
                    const Outline o     = outlineIn(with, without, cell, t.window.theme().accentNormal);
                    CHECK(o.accent >= 20);    // Its straight sides, in the accent color
                    CHECK(o.contrast >= 120); // Against the row, shaded as hot, selected or not                    // Round the text, inside the cell: not across it
                    CHECK(o.left > cell.x && o.right < cell.x + cell.w - 1);
                    CHECK(o.right - o.left < cell.w - 16);
                    if (column == 3) CHECK(o.left > cell.x + cell.w / 3); // Round right-aligned text, on the right
                    SDL_DestroySurface(with);
                    SDL_DestroySurface(without);
                }
            }
        }
    }
    // A cell without text: a small box where its text would be
    t.f.app.setTheme(velo::Theme::light());
    t.list.setCompact(false);
    t.pressable = [](const ListView::CellAt& cell) { return (cell.mods & SDL_KMOD_CTRL) != 0; };
    t.moveTo(t.at(5, 3)); // A folder: no size
    SDL_Surface* with = frame();
    t.pressable       = [](const ListView::CellAt&) { return false; };
    t.list.refreshRow(5);
    SDL_Surface* without = frame();
    if (with && without) {
        const SDL_Rect cell = t.list.cellRect(5, 3);
        const Outline o     = outlineIn(with, without, cell, t.window.theme().accentNormal);
        CHECK(o.accent > 0);
        CHECK(o.left > cell.x + cell.w / 2);
    }
    SDL_DestroySurface(with);
    SDL_DestroySurface(without);
}

TEST_CASE(list_view_outline_shows_in_the_other_views) {
    Files t;
    t.ctrl(true);
    const auto frame = [&t] {
        t.window.markDirty();
        t.run();
        return SDL_RenderReadPixels(SDL_GetRenderer(t.window.sdlWindow()), nullptr);
    };
    for (const ListViewMode mode : {ListViewMode::Icons, ListViewMode::List, ListViewMode::Tiles}) {
        t.list.setViewMode(mode);
        t.list.setSelection({{4, 4}});
        for (const size_t row : {size_t{3}, size_t{4}}) {
            t.pressable = [](const ListView::CellAt&) { return true; };
            t.run();
            const SDL_Rect cell = t.list.rowRect(row);
            t.moveTo({cell.x + cell.w / 2, cell.y + cell.h / 2});
            t.list.refreshRow(row);
            SDL_Surface* with = frame();
            CHECK_EQ(boxOf(t.list), std::to_string(row) + ",-1");
            t.pressable = [](const ListView::CellAt&) { return false; };
            t.list.refreshRow(row);
            SDL_Surface* without = frame();
            CHECK(with && without);
            if (with && without) {
                const Outline o = outlineIn(with, without, cell, t.window.theme().accentNormal);
                CHECK(o.accent >= 20);
                CHECK(o.left > cell.x && o.right < cell.x + cell.w - 1);
            }
            SDL_DestroySurface(with);
            SDL_DestroySurface(without);
        }
    }
}
