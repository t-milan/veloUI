// ListView: how the user asks to edit a cell, in windows. A slow second click
// on its text (onEditRequested): what counts as one, what calls it off, and
// where the text is in every view; and Tab in the edit box (onEditTabbed),
// and an edit that ends unchanged (onEditUnchanged).
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ListView.h>
#include <velo/TextBox.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <string>
#include <vector>

using velo::ListView;
using velo::ListViewMode;
using velo::Window;
using namespace sdltest;

namespace {

constexpr const char* kMarkup = R"(
    <Window title="Files" width="560" height="420">
        <Grid rows="*,auto">
            <ListView id="list">
                <ListViewColumn header="Name" width="200" />
                <ListViewColumn header="Size" width="120" align="right" />
                <ListViewColumn header="Type" width="100" align="center" />
            </ListView>
            <TextBox id="box" row="1" />
        </Grid>
    </Window>)";

constexpr Uint64 kSecond = 1000000000; // In nanoseconds

struct Files {
    AppFixture f;
    Window& window;
    ListView& list;
    velo::TextBox& box;
    std::vector<std::string> names;
    std::string text;
    std::vector<std::string> log; // What the callbacks were told

    explicit Files(size_t count = 40)
        : window(f.app.createWindow(kMarkup)), list(*window.getById<ListView>("list")),
          box(*window.getById<velo::TextBox>("box")) {
        for (size_t row = 0; row < count; ++row) names.push_back("File " + std::to_string(row));
        list.cellText = [this](size_t row, int column) -> std::string_view {
            text = column == 0 ? names[row] : column == 1 ? "1 KB" : "";
            return text;
        };
        list.onItemInvoked   = [this](size_t row) { log.push_back("invoked " + std::to_string(row)); };
        list.onEditRequested = [this](size_t row, int column) { log.push_back("edit " + cell(row, column)); };
        list.onEditCommitted = [this](size_t row, int column, std::string_view to) {
            log.push_back("committed " + cell(row, column) + "=" + std::string(to));
        };
        list.onEditCancelled = [this](size_t row, int column) { log.push_back("cancelled " + cell(row, column)); };
        list.onEditUnchanged = [this](size_t row, int column) { log.push_back("unchanged " + cell(row, column)); };
        list.setItemCount(count);
        window.setFocus(&list);
        run();
    }
    ~Files() { SDL_SetModState(SDL_KMOD_NONE); }

    static std::string cell(size_t row, int column) { return std::to_string(row) + "/" + std::to_string(column); }

    void run() { f.app.processEvents(); }

    // On the cell's text: at its left, or at its right in a right-aligned column
    SDL_Point on(size_t row, int column = 0) const {
        const SDL_Rect r = list.cellRect(row, column);
        return {column == 1 ? r.x + r.w - 20 : r.x + 20, r.y + r.h / 2};
    }

    // Long after the focus came, unless after says how long
    void button(Uint32 type, SDL_Point p, int clicks, Uint8 which, Uint64 after) {
        SDL_Event e{};
        e.type             = type;
        e.button.windowID  = idOf(window);
        e.button.button    = which;
        e.button.down      = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.clicks    = static_cast<Uint8>(clicks);
        e.button.x         = static_cast<float>(p.x);
        e.button.y         = static_cast<float>(p.y);
        e.button.timestamp = SDL_GetTicksNS() + after;
        push(e);
        run();
    }
    void down(SDL_Point p, int clicks = 1, Uint8 which = SDL_BUTTON_LEFT, Uint64 after = kSecond) {
        button(SDL_EVENT_MOUSE_BUTTON_DOWN, p, clicks, which, after);
    }
    void up(SDL_Point p, Uint8 which = SDL_BUTTON_LEFT) { button(SDL_EVENT_MOUSE_BUTTON_UP, p, 1, which, kSecond); }
    void clickAt(SDL_Point p, int clicks = 1) {
        down(p, clicks);
        up(p);
    }

    bool waits() const { return list.nextTick() != 0; } // Nothing else ticks here unless editing
    // The wait is over
    void later() {
        if (const Uint64 due = list.nextTick()) list.tick(due);
        run();
    }
    std::string told() {
        std::string out;
        for (const std::string& entry : log) out += (out.empty() ? "" : "; ") + entry;
        log.clear();
        return out.empty() ? "(none)" : out;
    }
};

} // namespace

// --- The slow second click ---

TEST_CASE(list_view_slow_second_click_on_a_name_requests_an_edit) {
    Files t;
    t.clickAt(t.on(3)); // Selects it: the first click
    CHECK(!t.waits());
    CHECK_EQ(t.told(), std::string("(none)"));

    t.down(t.on(3));
    CHECK(!t.waits()); // Not while the button is held
    t.up(t.on(3));
    CHECK(t.waits());
    const Uint64 due = t.list.nextTick();
    CHECK(due > SDL_GetTicks()); // A double-click may still come
    t.list.tick(due - 1);
    CHECK_EQ(t.told(), std::string("(none)"));
    t.later();
    CHECK_EQ(t.told(), std::string("edit 3/0"));
    CHECK(!t.list.isEditing()); // That is up to the app
    CHECK(!t.waits());          // Once
    CHECK(t.list.isSelected(3));

    // Again, and the app edits it
    t.list.onEditRequested = [&](size_t row, int column) { CHECK(t.list.beginEdit(row, column)); };
    t.clickAt(t.on(3));
    t.later();
    CHECK(t.list.isEditing());
    CHECK(t.list.editingRow() == std::optional<size_t>(3));
}

TEST_CASE(list_view_slow_click_waits_the_double_click_time) {
    Files t;
    SDL_SetHint(SDL_HINT_MOUSE_DOUBLE_CLICK_TIME, "2000");
    t.clickAt(t.on(0));
    const Uint64 before = SDL_GetTicks();
    t.clickAt(t.on(0));
    const Uint64 due = t.list.nextTick();
    SDL_ResetHint(SDL_HINT_MOUSE_DOUBLE_CLICK_TIME);
    CHECK(due >= before + 2000);
    CHECK(due <= SDL_GetTicks() + 2000);
}

TEST_CASE(list_view_double_click_requests_no_edit) {
    Files t;
    t.clickAt(t.on(3));
    t.clickAt(t.on(3));
    CHECK(t.waits());
    t.clickAt(t.on(3), 2); // The second of a double-click
    CHECK(!t.waits());
    CHECK_EQ(t.told(), std::string("invoked 3"));
    t.clickAt(t.on(3), 3); // A third in the same run is no slow one
    CHECK(!t.waits());
    CHECK_EQ(t.told(), std::string("(none)"));
}

TEST_CASE(list_view_slow_click_is_on_the_text_of_the_one_selected_item) {
    Files t;
    t.clickAt(t.on(3));

    // Beside the name, in its cell, and on an empty cell
    const SDL_Rect name = t.list.cellRect(3, 0);
    t.clickAt({name.x + name.w - 10, name.y + name.h / 2});
    CHECK(!t.waits());
    const SDL_Rect type = t.list.cellRect(3, 2);
    t.clickAt({type.x + type.w / 2, type.y + type.h / 2});
    CHECK(!t.waits());

    // Another column's text, at the right of its cell: told as that cell
    t.clickAt(t.on(3, 1));
    t.later();
    CHECK_EQ(t.told(), std::string("edit 3/1"));
    const SDL_Rect size = t.list.cellRect(3, 1);
    t.clickAt({size.x + 14, size.y + size.h / 2});
    CHECK(!t.waits());

    // Another item: that selects it
    t.clickAt(t.on(5));
    CHECK(!t.waits());

    // One of several: the click selects it alone, and the next one asks
    t.list.selectRange(4, 6);
    t.clickAt(t.on(5));
    CHECK(!t.waits());
    CHECK_EQ(t.list.selectedCount(), size_t{1});
    t.clickAt(t.on(5));
    CHECK(t.waits());

    // With a key held it selects
    for (const SDL_Keymod mod : {SDL_KMOD_LCTRL, SDL_KMOD_LSHIFT, SDL_KMOD_LALT}) {
        t.list.selectRow(5);
        SDL_SetModState(mod);
        t.clickAt(t.on(5));
        SDL_SetModState(SDL_KMOD_NONE);
        CHECK(!t.waits());
    }

    // Nobody to tell
    t.list.selectRow(5);
    t.list.onEditRequested = nullptr;
    t.clickAt(t.on(5));
    CHECK(!t.waits());
}

TEST_CASE(list_view_click_that_brings_the_focus_requests_no_edit) {
    Files t;
    t.list.selectRow(3);
    t.window.setFocus(&t.box);
    t.run();
    t.down(t.on(3), 1, SDL_BUTTON_LEFT, 0); // Gives the list view the focus
    t.up(t.on(3));
    CHECK(t.window.focusedWidget() == &t.list);
    CHECK(!t.waits());
    t.clickAt(t.on(3));
    CHECK(t.waits());

    // The window activated by the click: the focus comes in an event before it
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK(!t.waits()); // Called off
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.down(t.on(3), 1, SDL_BUTTON_LEFT, 0);
    t.up(t.on(3));
    CHECK(!t.waits());
    t.clickAt(t.on(3));
    CHECK(t.waits());
}

TEST_CASE(list_view_slow_click_is_called_off) {
    Files t;
    const auto ask = [&] {
        t.list.selectRow(3);
        t.clickAt(t.on(3));
        CHECK(t.waits());
    };
    ask();
    tap(t.window, SDLK_LEFT);
    t.run();
    CHECK(!t.waits());
    ask();
    const SDL_Point at = t.on(3);
    wheelAt(t.window, -1, at.x, at.y);
    t.run();
    CHECK(!t.waits());
    t.list.scrollTo(0, 0);
    ask();
    t.clickAt(t.on(3), 1); // Another slow one: it waits anew
    CHECK(t.waits());
    t.down(t.on(4), 1, SDL_BUTTON_RIGHT);
    t.up(t.on(4), SDL_BUTTON_RIGHT);
    CHECK(!t.waits());
    ask();
    t.window.setFocus(&t.box);
    CHECK(!t.waits());
    t.window.setFocus(&t.list);
    ask();
    t.list.setItemCount(40);
    CHECK(!t.waits());
    ask();
    t.list.refresh();
    CHECK(!t.waits());
    ask();
    t.list.setViewMode(ListViewMode::List);
    CHECK(!t.waits());
    t.list.setViewMode(ListViewMode::Details);
    t.run();
    ask();
    t.list.removeColumn(2); // The columns' indexes may be others
    CHECK(!t.waits());
    ask();
    CHECK(t.list.beginEdit(7));
    t.list.cancelEdit();
    CHECK(!t.waits());
    CHECK_EQ(t.told(), std::string("cancelled 7/0"));

    // The app selected something else meanwhile
    ask();
    t.list.selectRow(8);
    t.later();
    ask();
    t.list.selectRange(3, 4);
    t.later();
    CHECK_EQ(t.told(), std::string("(none)"));

    // Released elsewhere, and moved a little
    t.list.selectRow(3);
    t.down(t.on(3));
    t.up(t.on(6));
    CHECK(!t.waits());
    t.list.selectRow(3);
    t.down(t.on(3));
    t.up({t.on(3).x + 1, t.on(3).y});
    CHECK(t.waits());
}

TEST_CASE(list_view_press_the_app_takes_requests_no_edit) {
    Files t;
    t.list.selectRow(3);
    t.list.onItemPressed = [](const ListView::ItemPress&) { return true; };
    t.clickAt(t.on(3));
    CHECK(!t.waits());
}

TEST_CASE(list_view_slow_click_finds_the_name_in_every_view) {
    Files t;
    t.names[1] = "A name that goes on for long enough to need three lines or more";
    t.list.refresh();
    t.list.setTileColumns({1});
    struct View {
        ListViewMode mode;
        int icon;
    };
    for (const View view : {View{ListViewMode::Icons, 48}, View{ListViewMode::Icons, 16}, View{ListViewMode::List, 48},
                            View{ListViewMode::Tiles, 48}}) {
        t.list.setIconSize(view.icon);
        t.list.setViewMode(view.mode);
        t.run();
        for (const size_t row : {size_t{0}, size_t{1}}) {
            // The edit box goes over the name: its middle, at the left, is on the name
            CHECK(t.list.beginEdit(row));
            t.run();
            const SDL_Rect box = t.list.editBox().bounds;
            t.list.cancelEdit();
            t.list.selectRow(row);
            t.run();
            t.told();
            const bool under   = view.mode == ListViewMode::Icons && view.icon == 48;
            const SDL_Point at = {under ? box.x + box.w / 2 : box.x + 12, box.y + std::min(box.h / 2, 12)};
            t.clickAt(at);
            CHECK(t.waits());
            t.later();
            CHECK_EQ(t.told(), "edit " + Files::cell(row, 0));

            // The icon isn't
            const SDL_Rect cell = t.list.rowRect(row);
            t.clickAt(under ? SDL_Point{cell.x + cell.w / 2, cell.y + 12} : SDL_Point{box.x - 8, cell.y + cell.h / 2});
            CHECK(!t.waits());
        }
    }
    // A tile's other lines aren't its name
    const SDL_Rect cell = t.list.rowRect(0);
    t.list.selectRow(0);
    CHECK(t.list.beginEdit(0));
    t.run();
    const SDL_Rect box = t.list.editBox().bounds;
    t.list.cancelEdit();
    t.clickAt({box.x + 12, cell.y + cell.h / 2 + 12});
    CHECK(!t.waits());
}

// The box comes and goes under a pointer that stays where it is: the I-beam
// with it, without a move
TEST_CASE(list_view_edit_box_shows_the_i_beam_under_a_still_pointer) {
    Files t;
    // The offscreen driver has no cursors: the box shows the I-beam while hovered
    const auto shows   = [&] { return t.list.editBox().isHovered(); };
    const SDL_Point at = t.on(3);
    mouseMove(t.window, at.x, at.y);
    t.run();
    CHECK(!shows());
    t.list.onEditRequested = [&](size_t row, int column) { t.list.beginEdit(row, column); };
    t.clickAt(at);
    t.clickAt(at);
    CHECK(!shows());
    t.later();
    CHECK(t.list.isEditing());
    CHECK(shows());
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK(!shows());

    // Another row's box isn't under it, until the list scrolls it there
    CHECK(t.list.beginEdit(5));
    t.run();
    CHECK(!shows());
    t.list.scrollTo(0, 2 * t.list.rowRect(5).h);
    t.run();
    CHECK(shows());
    t.list.scrollTo(0, 0);
    t.run();
    CHECK(!shows());

    // On to the row under it, as Tab does
    CHECK(t.list.beginEdit(3));
    CHECK(shows());
    CHECK(t.list.beginEdit(4));
    CHECK(!shows());
}

// --- Tab ---

TEST_CASE(list_view_tab_in_the_edit_box_is_the_apps) {
    Files t;
    t.list.onEditTabbed = [&](size_t row, int column, int step) {
        t.log.push_back("tab " + Files::cell(row, column) + (step > 0 ? " on" : " back"));
        CHECK(t.list.isEditing()); // Still
    };
    CHECK(t.list.beginEdit(3));
    typeText(t.window, "x");
    tap(t.window, SDLK_TAB);
    t.run();
    CHECK_EQ(t.told(), std::string("tab 3/0 on"));
    CHECK(t.list.isEditing()); // The app did nothing: it goes on, with its text
    CHECK_EQ(t.list.editBox().getText(), std::string("x"));
    CHECK(t.window.focusedWidget() == &t.list);
    tap(t.window, SDLK_TAB, SDL_KMOD_LSHIFT);
    t.run();
    CHECK_EQ(t.told(), std::string("tab 3/0 back"));

    // Held down, it isn't told again and again
    SDL_Event held{};
    held.type         = SDL_EVENT_KEY_DOWN;
    held.key.windowID = idOf(t.window);
    held.key.key      = SDLK_TAB;
    held.key.down     = true;
    held.key.repeat   = true;
    push(held);
    t.run();
    CHECK_EQ(t.told(), std::string("(none)"));
    CHECK(t.window.focusedWidget() == &t.list);
    t.list.cancelEdit();
    t.told();

    // Not editing, Tab moves the focus as ever
    tap(t.window, SDLK_TAB);
    t.run();
    CHECK(t.window.focusedWidget() == &t.box);
    CHECK_EQ(t.told(), std::string("(none)"));
}

TEST_CASE(list_view_tab_without_a_callback_leaves_and_commits) {
    Files t;
    CHECK(t.list.beginEdit(3));
    typeText(t.window, "x");
    tap(t.window, SDLK_TAB);
    t.run();
    CHECK(!t.list.isEditing());
    CHECK(t.window.focusedWidget() == &t.box);
    CHECK_EQ(t.told(), std::string("committed 3/0=x"));
}

// As docs/list-view.md has it: the rows sorted by the new name, and on to
// what came after it before that
TEST_CASE(list_view_tab_goes_on_through_rows_a_commit_sorts) {
    Files t(5);
    t.list.onEditCommitted = [&](size_t row, int, std::string_view to) {
        if (to == "bad") { // Refused: the user goes on from it
            t.list.beginEdit(row);
            return;
        }
        t.names[row] = std::string(to);
        std::sort(t.names.begin(), t.names.end());
        t.list.refresh();
    };
    t.list.onEditTabbed = [&](size_t row, int column, int step) {
        const bool any         = step > 0 ? row + 1 < t.names.size() : row > 0;
        const std::string next = any ? t.names[step > 0 ? row + 1 : row - 1] : "";
        t.list.commitEdit();
        if (t.list.isEditing() || !any) return;
        const size_t at = static_cast<size_t>(std::find(t.names.begin(), t.names.end(), next) - t.names.begin());
        t.list.selectRow(at);
        t.list.beginEdit(at, column);
    };
    const auto tab = [&](const char* utf8, SDL_Keymod mod = SDL_KMOD_NONE) {
        if (utf8) typeText(t.window, utf8);
        tap(t.window, SDLK_TAB, mod);
        t.run();
    };
    CHECK(t.list.beginEdit(1));
    tab("Zebra"); // Last now
    CHECK_EQ(t.names.back(), std::string("Zebra"));
    CHECK(t.list.isEditing());
    CHECK_EQ(t.list.editBox().getText(), std::string("File 2"));
    CHECK(t.list.editingRow() == std::optional<size_t>(1)); // Where it moved up to
    tab(nullptr); // Unchanged
    CHECK_EQ(t.list.editBox().getText(), std::string("File 3"));
    CHECK_EQ(t.told(), std::string("unchanged 1/0"));
    tab("bad");
    CHECK_EQ(t.list.editBox().getText(), std::string("File 3"));
    tab(nullptr, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.list.editBox().getText(), std::string("File 2"));
    tab(nullptr, SDL_KMOD_LSHIFT);
    CHECK_EQ(t.list.editBox().getText(), std::string("File 0"));
    tab(nullptr, SDL_KMOD_LSHIFT); // The first: it ends there
    CHECK(!t.list.isEditing());
    CHECK(t.window.focusedWidget() == &t.list);
}

// --- Ending unchanged ---

TEST_CASE(list_view_edit_that_changes_nothing_says_so) {
    Files t;
    CHECK(t.list.beginEdit(2));
    tap(t.window, SDLK_RETURN);
    t.run();
    CHECK_EQ(t.told(), std::string("unchanged 2/0"));

    // The focus leaving, once the window has moved it
    CHECK(t.list.beginEdit(2));
    t.list.onEditUnchanged = [&](size_t row, int column) {
        CHECK(t.window.focusedWidget() == &t.box);
        t.log.push_back("unchanged " + Files::cell(row, column));
    };
    t.window.setFocus(&t.box);
    t.run();
    CHECK_EQ(t.told(), std::string("unchanged 2/0"));

    // Another cell's edit begun
    CHECK(t.list.beginEdit(2));
    t.list.onEditUnchanged = [&](size_t row, int column) { t.log.push_back("unchanged " + Files::cell(row, column)); };
    CHECK(t.list.beginEdit(4));
    CHECK_EQ(t.told(), std::string("unchanged 2/0"));
    CHECK(t.list.editingRow() == std::optional<size_t>(4));

    // Not after Esc, nor with a new text
    tap(t.window, SDLK_ESCAPE);
    t.run();
    CHECK_EQ(t.told(), std::string("cancelled 4/0"));
    CHECK(t.list.beginEdit(4));
    typeText(t.window, "y");
    tap(t.window, SDLK_RETURN);
    t.run();
    CHECK_EQ(t.told(), std::string("committed 4/0=y"));
}
