// Drag and drop: rows dragged out of a list view and items out of a tree
// view, drops on both, in one window and between two, and drags played in as
// if from another program. Windows run on SDL's offscreen "dummy" video
// driver, where VeloUI drives the drag itself from the queued events (see
// docs/testing.md).
#include <velo/Application.h>
#include <velo/ListView.h>
#include <velo/Menu.h>
#include <velo/ScrollViewer.h>
#include <velo/TreeView.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

using velo::DragData;
using velo::DragOver;
using velo::DropEffect;
using velo::DropResult;
using velo::ListView;
using velo::TreeView;
using velo::TreeViewItem;
using velo::Window;
using namespace sdltest;

namespace {

constexpr const char* kMarkup = R"(
    <Window title="Files" width="700" height="400">
        <Grid columns="220,*">
            <ScrollViewer id="scroll">
                <TreeView id="tree">
                    <TreeViewItem id="docs" text="Documents">
                        <TreeViewItem id="letters" text="Letters" />
                    </TreeViewItem>
                    <TreeViewItem id="music" text="Music" />
                    <TreeViewItem id="lazy" text="Lazy" />
                </TreeView>
            </ScrollViewer>
            <ListView id="list" column="1">
                <ListViewColumn header="Name" width="200" />
                <ListViewColumn header="Size" width="90" />
            </ListView>
        </Grid>
    </Window>)";

const char* name(DropEffect effect) {
    switch (effect) {
    case DropEffect::None: return "none";
    case DropEffect::Copy: return "copy";
    case DropEffect::Move: return "move";
    case DropEffect::Link: return "link";
    default:               return "several";
    }
}

std::string rangesOf(const ListView& list) {
    std::string out;
    for (const velo::RowRange& range : list.selectedRanges()) {
        out += (out.empty() ? "" : ",") + std::to_string(range.first);
        if (range.last != range.first) out += "-" + std::to_string(range.last);
    }
    return out;
}

// One window with a tree and a list of files, which answers drags the way a
// file manager would: rows whose number divides by 5 are folders
struct Files {
    Window& window;
    ListView& list;
    TreeView& tree;
    std::string text;
    std::vector<std::string> log; // What the callbacks were told

    bool refuse    = false; // onDragStarting gives nothing
    int starts     = 0;     // onDragStarting calls
    int overs      = 0;     // onDragOver calls, of the list and the tree
    int leaves     = 0;
    int clicks     = 0;     // TreeView::onItemClicked
    DropEffect allowed = DropEffect::Copy | DropEffect::Move | DropEffect::Link;
    DragOver last;          // The drag as last passed to a callback; what it holds is read in the callbacks
    bool hasFiles = false;  // Its hasFiles(), from onDragOver
    std::optional<std::string> rowsFormat, otherFormat, noFormat; // Its formats, from onDrop
    bool movedByTarget = false;
    bool menuOnDrop    = false;

    Files(velo::Application& app, int x = 100, int rows = 9) : window(create(app, x)), list(*window.getById<ListView>("list")),
                                                                tree(*window.getById<TreeView>("tree")) {
        list.cellText = [this](size_t row, int column) -> std::string_view {
            text = column == 0 ? "File " + std::to_string(row) : "1 KB";
            return text;
        };
        list.setItemCount(static_cast<size_t>(rows));
        list.onDragStarting = [this](bool right) -> std::optional<DragData> {
            ++starts;
            log.push_back(std::string("start ") + (right ? "right " : "") + rangesOf(list));
            if (refuse) return std::nullopt;
            DragData data;
            for (const velo::RowRange& range : list.selectedRanges()) {
                for (size_t row = range.first; row <= range.last; ++row) data.files.push_back("C:/files/" + std::to_string(row));
            }
            data.formats.emplace_back("test.rows", rangesOf(list));
            data.allowed = allowed;
            return data;
        };
        list.onDragFinished = [this](const DropResult& result) {
            log.push_back(std::string("finished ") + name(result.effect) + (result.movedByTarget ? " by target" : ""));
        };
        list.onDragOver = [this](const DragOver& drag) {
            ++overs;
            last     = drag;
            hasFiles = drag.hasFiles();
            ListView::DropFeedback feedback;
            const std::optional<size_t> row = list.rowAt(drag.at.x, drag.at.y);
            const bool folder               = row && *row % 5 == 0;
            if (row && !folder) return feedback; // On a file: refused
            // Explorer's rules: a move, a copy with Ctrl, a shortcut with Alt
            feedback.effect = (drag.mods & SDL_KMOD_ALT) ? DropEffect::Link : (drag.mods & SDL_KMOD_CTRL) ? DropEffect::Copy : DropEffect::Move;
            feedback.message = std::string(feedback.effect == DropEffect::Copy ? "Copy" : feedback.effect == DropEffect::Link ? "Link" : "Move") + " to %1";
            feedback.insert  = folder ? "Folder " + std::to_string(*row) : "Here";
            if (folder) feedback.row = row;
            return feedback;
        };
        list.onDragLeave = [this] {
            ++leaves;
            log.push_back("leave list");
        };
        list.onDrop = [this](const DragOver& drag, DropEffect effect) {
            last        = drag;
            rowsFormat  = drag.format("test.rows");
            otherFormat = drag.format("other.format");
            noFormat    = drag.format("nothing");
            std::string entry = std::string("drop ") + name(effect) + " on list:";
            for (const std::string& file : drag.files()) entry += " " + file.substr(file.rfind('/') + 1);
            if (drag.rightButton) entry += " (right)";
            log.push_back(entry);
            if (menuOnDrop) {
                window.showContextMenu(list, {drag.at.x, drag.at.y, 0, 0});
                return DropResult{};
            }
            return DropResult{effect, movedByTarget};
        };

        tree.onItemClicked  = [this](TreeViewItem&) { ++clicks; };
        tree.onDragStarting = [this](TreeViewItem& item, bool right) -> std::optional<DragData> {
            ++starts;
            log.push_back(std::string("start ") + (right ? "right " : "") + item.text());
            if (refuse) return std::nullopt;
            DragData data;
            data.files.push_back("C:/tree/" + item.text());
            data.allowed = allowed;
            return data;
        };
        tree.onDragFinished = [this](const DropResult& result) { log.push_back(std::string("finished ") + name(result.effect)); };
        tree.onDragOver     = [this](const DragOver& drag) {
            ++overs;
            last = drag;
            TreeView::DropFeedback feedback;
            feedback.item = tree.itemAt(drag.at.x, drag.at.y);
            if (!feedback.item) return feedback;
            feedback.effect  = (drag.mods & SDL_KMOD_CTRL) ? DropEffect::Copy : DropEffect::Move;
            feedback.message = "Move to %1";
            feedback.insert  = feedback.item->text();
            return feedback;
        };
        tree.onDragLeave = [this] {
            ++leaves;
            log.push_back("leave tree");
        };
        tree.onDrop = [this](const DragOver& drag, DropEffect effect) {
            TreeViewItem* item = tree.itemAt(drag.at.x, drag.at.y);
            log.push_back(std::string("drop ") + name(effect) + " on " + (item ? item->text() : "tree") + ":" +
                          (drag.files().empty() ? "" : " " + drag.files().front().substr(drag.files().front().rfind('/') + 1)));
            return DropResult{effect, false};
        };
        app.processEvents();
    }

    static Window& create(velo::Application& app, int x) {
        velo::WindowPlacement place;
        place.position = SDL_Point{x, 100};
        return app.createWindow(kMarkup, place);
    }

    SDL_Point row(size_t index) const {
        const SDL_Rect r = list.rowRect(index);
        return {r.x + 40, r.y + r.h / 2};
    }
    SDL_Point belowRows() const {
        const SDL_Rect& view = list.viewport();
        return {view.x + 40, view.y + view.h - 10};
    }
    SDL_Point item(const char* id) const {
        const SDL_Rect r = tree.rowRect(*window.getById<TreeViewItem>(id));
        return {r.x + r.w - 20, r.y + r.h / 2};
    }
    std::string str() const {
        std::string out;
        for (const auto& entry : log) out += (out.empty() ? "" : " | ") + entry;
        return out;
    }
};

struct Fixture {
    AppFixture f;
    Files a;

    explicit Fixture(int rows = 9) : a(f.app, 100, rows) {
        // At once, unless a test asks for delays
        f.app.setDragTimes({0, 0});
    }
    ~Fixture() { SDL_SetModState(SDL_KMOD_NONE); }

    void run() { f.app.processEvents(); }
    void press(Window& window, SDL_Point at, Uint8 button = SDL_BUTTON_LEFT, SDL_Keymod mods = SDL_KMOD_NONE) {
        SDL_SetModState(mods); // The list view asks SDL for Ctrl and Shift
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y, button);
        run();
        SDL_SetModState(SDL_KMOD_NONE);
    }
    void move(Window& window, SDL_Point at) {
        mouseMove(window, at.x, at.y);
        run();
    }
    void release(Window& window, SDL_Point at, Uint8 button = SDL_BUTTON_LEFT) {
        mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y, button);
        run();
    }
    // A press on from, moved far enough to be a drag
    void dragFrom(SDL_Point from, Uint8 button = SDL_BUTTON_LEFT, SDL_Keymod mods = SDL_KMOD_NONE) {
        press(a.window, from, button, mods);
        move(a.window, {from.x + 12, from.y + 3});
    }
    void keyChange(SDL_Keycode code, bool down, SDL_Keymod mods) {
        key(a.window, code, down, mods);
        run();
    }
};

DragData someFiles() {
    DragData data;
    data.files   = {"C:/other/one.txt", "C:/other/two.txt"};
    data.allowed = DropEffect::Copy | DropEffect::Move | DropEffect::Link;
    data.formats.emplace_back("other.format", std::string("bytes\0here", 10));
    return data;
}

} // namespace

// --- Starting a drag from the list ---

TEST_CASE(drag_of_a_list_row_starts_past_the_drag_distance_with_that_row) {
    Fixture t;
    const SDL_Point from = t.a.row(3);
    t.press(t.a.window, from);
    CHECK_EQ(rangesOf(t.a.list), std::string("3")); // Selected by the press, as ever
    t.move(t.a.window, {from.x + 1, from.y + 1});   // Not far enough
    CHECK_EQ(t.a.starts, 0);
    CHECK(!t.f.app.isDragging());

    t.move(t.a.window, {from.x + 12, from.y});
    CHECK_EQ(t.a.starts, 1);
    CHECK(t.f.app.isDragging());
    CHECK_EQ(t.a.str(), std::string("start 3"));
    t.move(t.a.window, {from.x + 40, from.y}); // Asked once per drag
    CHECK_EQ(t.a.starts, 1);

    t.release(t.a.window, t.a.row(3)); // On a file: refused
    CHECK(!t.f.app.isDragging());
    CHECK_EQ(t.a.log.back(), std::string("finished none"));
    CHECK_EQ(rangesOf(t.a.list), std::string("3"));
}

TEST_CASE(drag_from_a_selected_row_takes_the_selection_and_the_release_keeps_it) {
    Fixture t;
    t.a.list.selectRange(2, 4);
    t.a.list.selectRange(7, 7, true);
    t.dragFrom(t.a.row(3));
    CHECK_EQ(t.a.log.front(), std::string("start 2-4,7"));
    t.move(t.a.window, t.a.row(5)); // A folder
    t.release(t.a.window, t.a.row(5));
    CHECK_EQ(t.a.log.back(), std::string("finished move"));
    CHECK_EQ(rangesOf(t.a.list), std::string("2-4,7")); // Not only row 3, as after a click

    // Without a drag, the release selects only the row
    t.press(t.a.window, t.a.row(3));
    t.release(t.a.window, t.a.row(3));
    CHECK_EQ(rangesOf(t.a.list), std::string("3"));
}

TEST_CASE(drag_with_ctrl_on_a_selected_row_keeps_it_selected) {
    Fixture t;
    t.a.list.selectRange(2, 4);
    t.dragFrom(t.a.row(3), SDL_BUTTON_LEFT, SDL_KMOD_LCTRL);
    CHECK_EQ(t.a.log.front(), std::string("start 2-4"));
    t.release(t.a.window, t.a.belowRows());
    CHECK_EQ(rangesOf(t.a.list), std::string("2-4"));

    // A Ctrl+click still unselects it, on the release
    t.press(t.a.window, t.a.row(3), SDL_BUTTON_LEFT, SDL_KMOD_LCTRL);
    CHECK_EQ(rangesOf(t.a.list), std::string("2-4"));
    t.release(t.a.window, t.a.row(3));
    CHECK_EQ(rangesOf(t.a.list), std::string("2,4"));
    // And selects an unselected row on the press
    t.press(t.a.window, t.a.row(8), SDL_BUTTON_LEFT, SDL_KMOD_LCTRL);
    CHECK_EQ(rangesOf(t.a.list), std::string("2,4,8"));
    t.release(t.a.window, t.a.row(8));
    CHECK_EQ(rangesOf(t.a.list), std::string("2,4,8"));
}

TEST_CASE(drag_does_not_start_below_the_last_row_nor_when_refused) {
    Fixture t;
    t.dragFrom(t.a.belowRows());
    CHECK_EQ(t.a.starts, 0);
    CHECK(!t.f.app.isDragging());
    t.release(t.a.window, t.a.belowRows());

    // Refused: asked once, and the press goes on as a press
    t.a.refuse = true;
    t.a.list.selectRange(2, 4);
    const SDL_Point from = t.a.row(3);
    t.dragFrom(from);
    CHECK_EQ(t.a.starts, 1);
    CHECK(!t.f.app.isDragging());
    t.move(t.a.window, {from.x + 30, from.y});
    CHECK_EQ(t.a.starts, 1);
    CHECK_EQ(t.a.overs, 0);
    t.release(t.a.window, {from.x + 30, from.y});
    CHECK_EQ(rangesOf(t.a.list), std::string("3")); // As after a click on a selected row
    CHECK_EQ(t.a.str(), std::string("start 2-4"));  // No onDragFinished

    // A list view that takes no drags is as it was: Ctrl+press unselects at once
    t.a.list.onDragStarting = nullptr;
    t.a.list.selectRange(2, 4);
    t.press(t.a.window, t.a.row(3), SDL_BUTTON_LEFT, SDL_KMOD_LCTRL);
    CHECK_EQ(rangesOf(t.a.list), std::string("2,4"));
    t.move(t.a.window, t.a.row(8));
    CHECK(!t.f.app.isDragging());
    t.release(t.a.window, t.a.row(8));
}

TEST_CASE(drag_only_of_selected_rows_where_unselected_ones_draw_a_rectangle) {
    Fixture t;
    t.a.list.setRectFromUnselected(true);

    // An unselected row: no drag, and onDragStarting isn't asked
    t.dragFrom(t.a.row(6));
    CHECK_EQ(t.a.starts, 0);
    CHECK(!t.f.app.isDragging());
    CHECK(t.a.list.isSelectingRect());
    CHECK_EQ(rangesOf(t.a.list), std::string("6"));
    t.move(t.a.window, t.a.row(8));
    CHECK_EQ(rangesOf(t.a.list), std::string("6-8"));
    CHECK_EQ(t.a.overs, 0);
    t.release(t.a.window, t.a.row(8));
    CHECK(!t.a.list.isSelectingRect());
    CHECK_EQ(rangesOf(t.a.list), std::string("6-8"));
    CHECK(t.a.log.empty());

    // A selected one drags the selection, as ever
    t.dragFrom(t.a.row(7));
    CHECK_EQ(t.a.starts, 1);
    CHECK(t.f.app.isDragging());
    CHECK(!t.a.list.isSelectingRect());
    CHECK_EQ(t.a.str(), std::string("start 6-8"));
    t.move(t.a.window, t.a.row(5)); // A folder
    t.release(t.a.window, t.a.row(5));
    CHECK_EQ(t.a.log.back(), std::string("finished move"));
    CHECK_EQ(rangesOf(t.a.list), std::string("6-8"));

    // With Ctrl, the rectangle takes the pressed row in with the selection
    t.dragFrom(t.a.row(2), SDL_BUTTON_LEFT, SDL_KMOD_LCTRL);
    CHECK(t.a.list.isSelectingRect());
    CHECK_EQ(rangesOf(t.a.list), std::string("2,6-8"));
    t.move(t.a.window, t.a.row(3));
    CHECK_EQ(rangesOf(t.a.list), std::string("2-3,6-8"));
    t.release(t.a.window, t.a.row(3));
    CHECK_EQ(t.a.starts, 1);

    // The right button drags an unselected row, as ever
    t.a.log.clear();
    t.dragFrom(t.a.row(1), SDL_BUTTON_RIGHT);
    CHECK_EQ(t.a.str(), std::string("start right 1"));
    CHECK(t.f.app.isDragging());
    CHECK(!t.a.list.isSelectingRect());
    t.release(t.a.window, t.a.row(4), SDL_BUTTON_RIGHT); // On a file: refused
    CHECK(!t.f.app.isDragging());
    CHECK_EQ(rangesOf(t.a.list), std::string("1"));
}

// --- Feedback while dragging ---

TEST_CASE(drag_over_the_list_follows_the_answers_with_highlight_effect_and_label) {
    Fixture t;
    t.dragFrom(t.a.row(3));
    CHECK(t.f.app.dropTarget() == &t.a.list);
    CHECK(t.a.last.source == &t.a.list); // The app's own drag
    CHECK(!t.a.last.rightButton);
    CHECK(t.a.last.allowed == (DropEffect::Copy | DropEffect::Move | DropEffect::Link));
    CHECK(t.f.app.dropEffect() == DropEffect::None); // Still on row 3, a file
    CHECK(!t.a.list.dropRow());
    CHECK_EQ(t.f.app.dropLabel(), std::string());

    t.move(t.a.window, t.a.row(5)); // A folder
    CHECK(t.f.app.dropEffect() == DropEffect::Move);
    CHECK(t.a.list.dropRow() == std::optional<size_t>(5));
    CHECK_EQ(t.f.app.dropLabel(), std::string("Move to Folder 5"));
    CHECK(t.a.last.at.x == t.a.row(5).x && t.a.last.at.y == t.a.row(5).y);

    t.move(t.a.window, t.a.row(6)); // A file again
    CHECK(t.f.app.dropEffect() == DropEffect::None);
    CHECK(!t.a.list.dropRow());

    t.move(t.a.window, t.a.belowRows()); // The folder being shown: no row to highlight
    CHECK(t.f.app.dropEffect() == DropEffect::Move);
    CHECK(!t.a.list.dropRow());
    CHECK_EQ(t.f.app.dropLabel(), std::string("Move to Here"));
    CHECK_EQ(t.a.leaves, 0);
    t.release(t.a.window, t.a.belowRows());
    CHECK(t.f.app.dropTarget() == nullptr);
}

TEST_CASE(drag_passes_modifier_keys_on_as_they_change) {
    Fixture t;
    t.dragFrom(t.a.row(3));
    t.move(t.a.window, t.a.row(5));
    CHECK(t.f.app.dropEffect() == DropEffect::Move);
    const int before = t.a.overs;

    t.keyChange(SDLK_LCTRL, true, SDL_KMOD_LCTRL); // Without moving the pointer
    CHECK_EQ(t.a.overs, before + 1);
    CHECK((t.a.last.mods & SDL_KMOD_CTRL) != 0);
    CHECK(t.f.app.dropEffect() == DropEffect::Copy);
    CHECK_EQ(t.f.app.dropLabel(), std::string("Copy to Folder 5"));

    t.keyChange(SDLK_LCTRL, false, SDL_KMOD_NONE);
    CHECK(t.f.app.dropEffect() == DropEffect::Move);
    t.keyChange(SDLK_LALT, true, SDL_KMOD_LALT);
    CHECK(t.f.app.dropEffect() == DropEffect::Link);

    // The effect last answered is what is dropped
    t.release(t.a.window, t.a.row(5));
    CHECK_EQ(t.a.log[t.a.log.size() - 2], std::string("drop link on list: 3"));
    CHECK_EQ(t.a.log.back(), std::string("finished link"));
}

TEST_CASE(drag_answers_outside_what_the_source_allows_count_as_none) {
    Fixture t;
    t.a.allowed = DropEffect::Copy; // The target answers move
    t.dragFrom(t.a.row(3));
    t.move(t.a.window, t.a.row(5));
    CHECK(t.a.last.allowed == DropEffect::Copy);
    CHECK(t.f.app.dropEffect() == DropEffect::None);
    t.keyChange(SDLK_LCTRL, true, SDL_KMOD_LCTRL); // Now it answers copy
    CHECK(t.f.app.dropEffect() == DropEffect::Copy);
    t.release(t.a.window, t.a.row(5));
    CHECK_EQ(t.a.log.back(), std::string("finished copy"));
}

// --- Dropping and cancelling ---

TEST_CASE(drop_calls_back_once_with_the_effect_and_tells_the_source) {
    Fixture t;
    t.a.list.selectRange(1, 2);
    t.dragFrom(t.a.row(1));
    t.move(t.a.window, t.a.row(0));
    CHECK(t.a.list.dropRow() == std::optional<size_t>(0));
    t.a.movedByTarget = true;
    t.release(t.a.window, t.a.row(0));
    CHECK_EQ(t.a.str(), std::string("start 1-2 | drop move on list: 1 2 | finished move by target"));
    CHECK(!t.a.list.dropRow()); // The highlight goes with the drop
    CHECK_EQ(t.a.leaves, 0);    // A drop isn't a leave
    CHECK(!t.f.app.isDragging());
    CHECK(t.f.app.dropEffect() == DropEffect::None);
    CHECK(t.a.rowsFormat == std::optional<std::string>("1-2"));
    CHECK(!t.a.noFormat);

    // The pointer works as before
    t.press(t.a.window, t.a.row(7));
    t.release(t.a.window, t.a.row(7));
    CHECK_EQ(rangesOf(t.a.list), std::string("7"));
}

TEST_CASE(drop_where_the_answer_was_none_is_refused) {
    Fixture t;
    t.dragFrom(t.a.row(3));
    t.move(t.a.window, t.a.row(4)); // A file
    t.release(t.a.window, t.a.row(4));
    CHECK_EQ(t.a.str(), std::string("start 3 | leave list | finished none"));
}

TEST_CASE(drag_is_cancelled_by_esc_and_by_the_other_button) {
    Fixture t;
    t.dragFrom(t.a.row(3));
    t.move(t.a.window, t.a.row(5));
    CHECK(t.a.list.dropRow().has_value());
    tap(t.a.window, SDLK_ESCAPE);
    t.run();
    CHECK(!t.f.app.isDragging());
    CHECK(!t.a.list.dropRow());
    CHECK_EQ(t.a.str(), std::string("start 3 | leave list | finished none"));
    t.release(t.a.window, t.a.row(5)); // The release that follows drops nothing
    CHECK_EQ(t.a.log.size(), size_t(3));
    CHECK_EQ(rangesOf(t.a.list), std::string("3"));

    t.a.log.clear();
    t.dragFrom(t.a.row(3));
    t.move(t.a.window, t.a.row(5));
    t.press(t.a.window, t.a.row(5), SDL_BUTTON_RIGHT);
    CHECK(!t.f.app.isDragging());
    CHECK_EQ(t.a.str(), std::string("start 3 | leave list | finished none"));

    t.a.log.clear();
    t.dragFrom(t.a.row(3));
    t.f.app.cancelDrag();
    CHECK(!t.f.app.isDragging());
    CHECK_EQ(t.a.log.back(), std::string("finished none"));
}

TEST_CASE(drag_with_the_right_button_drops_on_its_release_without_the_context_menu) {
    Fixture t;
    t.a.list.setContextMenu(std::make_unique<velo::ContextMenu>());
    t.a.list.contextMenu()->addItem(std::make_unique<velo::MenuItem>("_Open"));

    t.a.list.selectRange(2, 4);
    t.dragFrom(t.a.row(3), SDL_BUTTON_RIGHT);
    CHECK_EQ(t.a.log.front(), std::string("start right 2-4"));
    t.move(t.a.window, t.a.row(5));
    CHECK(t.a.last.rightButton);
    t.release(t.a.window, t.a.row(5), SDL_BUTTON_RIGHT);
    CHECK_EQ(t.a.log[1], std::string("drop move on list: 2 3 4 (right)"));
    CHECK(t.a.window.openContextMenu() == nullptr); // The list view's own stays shut
    CHECK(!t.f.app.isDragging());

    // The left button cancels a right drag
    t.a.log.clear();
    t.dragFrom(t.a.row(3), SDL_BUTTON_RIGHT);
    t.press(t.a.window, t.a.row(5));
    CHECK_EQ(t.a.log.back(), std::string("finished none"));

    // A right click without a drag still opens the menu
    rightClick(t.a.window, t.a.row(3).x, t.a.row(3).y);
    t.run();
    CHECK(t.a.window.openContextMenu() != nullptr);
}

TEST_CASE(drop_of_a_right_drag_can_open_a_menu) {
    Fixture t;
    t.a.list.setContextMenu(std::make_unique<velo::ContextMenu>());
    t.a.list.contextMenu()->addItem(std::make_unique<velo::MenuItem>("_Copy here"));
    t.a.menuOnDrop = true;
    t.dragFrom(t.a.row(3), SDL_BUTTON_RIGHT);
    t.move(t.a.window, t.a.row(5));
    t.release(t.a.window, t.a.row(5), SDL_BUTTON_RIGHT);
    CHECK(t.a.window.openContextMenu() != nullptr);
    CHECK_EQ(t.a.log.back(), std::string("finished none")); // The app does what the menu says itself
}

// --- The tree ---

TEST_CASE(drag_of_a_tree_item_neither_selects_it_nor_clicks_it) {
    Fixture t;
    const SDL_Point from = t.a.item("music");
    t.press(t.a.window, from);
    CHECK(t.a.tree.selectedItem() == nullptr); // Not on the press, while the tree gives drags
    CHECK_EQ(t.a.clicks, 0);
    t.move(t.a.window, {from.x - 12, from.y});
    CHECK(t.f.app.isDragging());
    CHECK_EQ(t.a.str(), std::string("start Music"));

    t.move(t.a.window, t.a.item("docs"));
    CHECK(t.f.app.dropTarget() == &t.a.tree);
    CHECK(t.a.last.source == &t.a.tree);
    CHECK(t.a.tree.dropItem() == t.a.window.getById<TreeViewItem>("docs"));
    CHECK_EQ(t.f.app.dropLabel(), std::string("Move to Documents"));
    t.release(t.a.window, t.a.item("docs"));
    CHECK_EQ(t.a.str(), std::string("start Music | drop move on Documents: Music | finished move"));
    CHECK(t.a.tree.dropItem() == nullptr);
    CHECK(t.a.tree.selectedItem() == nullptr);
    CHECK_EQ(t.a.clicks, 0);
}

TEST_CASE(click_on_a_tree_item_still_selects_it_on_the_release) {
    Fixture t;
    int selections = 0;
    t.a.tree.onSelectionChanged = [&] { ++selections; };
    const SDL_Point at = t.a.item("music");
    t.press(t.a.window, at);
    CHECK_EQ(selections, 0);
    t.release(t.a.window, at);
    CHECK(t.a.tree.selectedItem() == t.a.window.getById<TreeViewItem>("music"));
    CHECK_EQ(selections, 1);
    CHECK_EQ(t.a.clicks, 1);
    CHECK_EQ(t.a.starts, 0);

    // Released on another row: nothing
    t.press(t.a.window, t.a.item("docs"));
    t.move(t.a.window, {t.a.item("docs").x + 2, t.a.item("docs").y});
    t.release(t.a.window, at);
    CHECK_EQ(t.a.clicks, 1);

    // A refused drag goes on as a press
    t.a.refuse = true;
    t.press(t.a.window, t.a.item("docs"));
    t.move(t.a.window, {t.a.item("docs").x - 12, t.a.item("docs").y});
    CHECK(!t.f.app.isDragging());
    t.release(t.a.window, {t.a.item("docs").x - 12, t.a.item("docs").y});
    CHECK(t.a.tree.selectedItem() == t.a.window.getById<TreeViewItem>("docs"));
    CHECK_EQ(t.a.clicks, 2);

    // The chevron acts on the press
    auto* docs = t.a.window.getById<TreeViewItem>("docs");
    const SDL_Rect chevron = t.a.tree.chevronRect(*docs);
    t.press(t.a.window, {chevron.x + chevron.w / 2, chevron.y + chevron.h / 2});
    CHECK(docs->isExpanded());
    t.release(t.a.window, {chevron.x + chevron.w / 2, chevron.y + chevron.h / 2});
    CHECK_EQ(t.a.clicks, 2);

    // Without onDragStarting, a press selects at once, as before
    t.a.tree.onDragStarting = nullptr;
    t.press(t.a.window, t.a.item("music"));
    CHECK(t.a.tree.selectedItem() == t.a.window.getById<TreeViewItem>("music"));
    CHECK_EQ(t.a.clicks, 3);
    t.release(t.a.window, t.a.item("music"));
    CHECK_EQ(t.a.clicks, 3);
}

TEST_CASE(drag_between_the_list_and_the_tree_leaves_one_for_the_other) {
    Fixture t;
    t.dragFrom(t.a.row(3));
    t.move(t.a.window, t.a.row(5));
    CHECK(t.a.list.dropRow().has_value());
    t.move(t.a.window, t.a.item("music"));
    CHECK(!t.a.list.dropRow()); // Left the list
    CHECK_EQ(t.a.log.back(), std::string("leave list"));
    CHECK(t.f.app.dropTarget() == &t.a.tree);
    CHECK(t.a.last.source == &t.a.list);
    CHECK(t.a.tree.dropItem() == t.a.window.getById<TreeViewItem>("music"));
    t.release(t.a.window, t.a.item("music"));
    CHECK_EQ(t.a.log[t.a.log.size() - 2], std::string("drop move on Music: 3"));
    CHECK_EQ(t.a.log.back(), std::string("finished move"));
}

TEST_CASE(drag_held_over_a_collapsed_tree_item_expands_it) {
    Fixture t;
    t.f.app.setDragTimes({0, 60});
    auto* docs = t.a.window.getById<TreeViewItem>("docs");
    auto* lazy = t.a.window.getById<TreeViewItem>("lazy");
    lazy->setHasUnrealizedChildren(true);
    std::string expanded;
    t.a.tree.onExpanding       = [&](TreeViewItem& item) {
        if (&item == lazy) item.addItem("Loaded");
    };
    t.a.tree.onExpandedChanged = [&](TreeViewItem& item) { expanded += item.text() + ";"; };

    t.dragFrom(t.a.row(3));
    t.move(t.a.window, t.a.item("docs"));
    t.run();
    CHECK(!docs->isExpanded()); // Not yet
    SDL_Delay(30);
    t.move(t.a.window, {t.a.item("docs").x - 3, t.a.item("docs").y}); // Moving within the row doesn't start again
    SDL_Delay(50);
    t.run();
    CHECK(docs->isExpanded());
    CHECK_EQ(expanded, std::string("Documents;"));

    // Its items take drops once it is laid out, and an item loaded on expanding too
    const int before = t.a.overs;
    t.move(t.a.window, t.a.item("letters"));
    CHECK(t.a.overs > before);
    CHECK(t.a.tree.dropItem() == t.a.window.getById<TreeViewItem>("letters"));
    t.move(t.a.window, t.a.item("lazy"));
    SDL_Delay(80);
    t.run();
    CHECK(lazy->isExpanded());
    CHECK_EQ(expanded, std::string("Documents;Lazy;"));
    CHECK_EQ(lazy->itemCount(), 1);

    // Not an item the drag only passes over
    docs->setExpanded(false);
    t.run();
    t.move(t.a.window, t.a.item("docs"));
    t.move(t.a.window, t.a.item("music"));
    SDL_Delay(80);
    t.run();
    CHECK(!docs->isExpanded());
    t.release(t.a.window, t.a.item("music"));

    // Nor once the drag is over
    t.move(t.a.window, t.a.item("docs"));
    SDL_Delay(80);
    t.run();
    CHECK(!docs->isExpanded());
}

// --- Scrolling while dragging ---

TEST_CASE(drag_held_near_the_edge_of_a_list_scrolls_it) {
    Fixture t(200);
    t.f.app.setDragTimes({40, 1000});
    const SDL_Rect view = t.a.list.viewport();
    t.dragFrom(t.a.row(3));
    t.move(t.a.window, {view.x + 40, view.y + view.h / 2});
    SDL_Delay(60);
    t.run();
    CHECK_EQ(t.a.list.offset().y, 0); // Not in the middle

    t.move(t.a.window, {view.x + 40, view.y + view.h - 3});
    t.run();
    CHECK_EQ(t.a.list.offset().y, 0); // Not before the delay
    CHECK(t.f.app.dropEffect() == DropEffect::None || t.f.app.dropEffect() == DropEffect::Move);
    const int overs = t.a.overs;
    const Uint64 until = SDL_GetTicks() + 2000;
    while (t.a.list.offset().y < 40 && SDL_GetTicks() < until) {
        SDL_Delay(5);
        t.run();
    }
    const int down = t.a.list.offset().y;
    CHECK(down >= 40);
    CHECK(t.a.overs > overs); // Asked again for the rows now under the pointer

    // Closer to the edge is faster than further in
    const auto speedAt = [&](int fromBottom) {
        t.move(t.a.window, {view.x + 40, view.y + view.h / 2});
        t.move(t.a.window, {view.x + 40, view.y + view.h - fromBottom});
        SDL_Delay(50);
        t.run();
        const int start = t.a.list.offset().y;
        const Uint64 began = SDL_GetTicks();
        while (SDL_GetTicks() - began < 150) {
            SDL_Delay(5);
            t.run();
        }
        return t.a.list.offset().y - start;
    };
    const int slow = speedAt(22), fast = speedAt(2);
    CHECK(slow > 0);
    CHECK(fast > slow * 2);

    // Back up, near the top (the header counts as past the edge)
    const int from = t.a.list.offset().y;
    t.move(t.a.window, {view.x + 40, view.y - 5});
    const Uint64 limit = SDL_GetTicks() + 2000;
    while (t.a.list.offset().y > from - 40 && SDL_GetTicks() < limit) {
        SDL_Delay(5);
        t.run();
    }
    CHECK(t.a.list.offset().y <= from - 40);

    // It stops with the drag
    tap(t.a.window, SDLK_ESCAPE);
    t.run();
    const int stopped = t.a.list.offset().y;
    SDL_Delay(60);
    t.run();
    CHECK_EQ(t.a.list.offset().y, stopped);
}

TEST_CASE(drag_held_near_the_edge_scrolls_the_scroll_viewer_around_a_tree) {
    Fixture t;
    for (int i = 0; i < 40; ++i) t.a.tree.addItem("Folder " + std::to_string(i));
    t.run();
    auto& scroll = *t.a.window.getById<velo::ScrollViewer>("scroll");
    CHECK(scroll.maxOffset().y > 0);
    const SDL_Rect view = scroll.viewport();

    t.dragFrom(t.a.row(3));
    t.move(t.a.window, {view.x + 60, view.y + view.h - 4});
    const Uint64 until = SDL_GetTicks() + 2000;
    while (scroll.offset().y < 60 && SDL_GetTicks() < until) {
        SDL_Delay(5);
        t.run();
    }
    CHECK(scroll.offset().y >= 60);
    // The item under the pointer now is the target
    CHECK(t.a.tree.dropItem() == t.a.tree.itemAt(view.x + 60, view.y + view.h - 4));
    CHECK(t.a.tree.dropItem() != nullptr);
    t.release(t.a.window, {view.x + 60, view.y + view.h - 4});
}

// --- Insertion lines between tree items ---

namespace {

using Place = TreeView::DropPlace;

// Answers as a pinned-folders pane: before an item in the top quarter of its
// row, after it in the bottom quarter, on it in between; with halves, only
// before or after. An effect of none with refuse.
struct Gaps {
    bool halves = false;
    bool refuse = false;
};

void answerGaps(Files& a, Gaps& gaps) {
    a.tree.onDragOver = [&a, &gaps](const DragOver& drag) {
        ++a.overs;
        TreeView::DropFeedback feedback;
        feedback.item = a.tree.itemAt(drag.at.x, drag.at.y);
        if (!feedback.item) return feedback;
        const SDL_Rect row = a.tree.rowRect(*feedback.item);
        const int y = drag.at.y - row.y, cut = gaps.halves ? row.h / 2 : row.h / 4;
        feedback.place  = y < cut ? Place::Before : y >= row.h - cut ? Place::After : Place::On;
        if (gaps.halves && feedback.place == Place::On) feedback.place = y < row.h / 2 ? Place::Before : Place::After;
        feedback.effect = gaps.refuse ? DropEffect::None : DropEffect::Move;
        return feedback;
    };
}

// A point of an item's row, a fraction of the way down it
SDL_Point at(const Files& a, const char* id, float down) {
    const SDL_Rect r = a.tree.rowRect(*a.window.getById<TreeViewItem>(id));
    return {r.x + r.w - 20, r.y + static_cast<int>(static_cast<float>(r.h) * down)};
}

int lineMiddle(const TreeView& tree) {
    const SDL_Rect line = tree.dropLineRect();
    return line.y + line.h / 2;
}

} // namespace

TEST_CASE(tree_answer_before_or_after_an_item_shows_a_line_instead_of_the_highlight) {
    Fixture t;
    Gaps gaps;
    answerGaps(t.a, gaps);
    auto* docs  = t.a.window.getById<TreeViewItem>("docs");
    auto* music = t.a.window.getById<TreeViewItem>("music");
    auto* lazy  = t.a.window.getById<TreeViewItem>("lazy");
    const SDL_Rect musicRow = t.a.tree.rowRect(*music);

    // On: the highlight, as before
    CHECK(t.f.app.simulateDragEnter(t.a.window, someFiles(), at(t.a, "music", 0.5f)) == DropEffect::Move);
    CHECK(t.a.tree.dropItem() == music);
    CHECK(t.a.tree.dropPlace() == Place::On);
    CHECK_EQ(t.a.tree.dropLineRect().w, 0);

    // Before and after: the line, centred on the gap, from the item's icon to the row's shading's end
    const TreeView::Sizes& size = t.a.tree.sizes();
    t.f.app.simulateDragOver(t.a.window, at(t.a, "music", 0.1f));
    CHECK(t.a.tree.dropItem() == music);
    CHECK(t.a.tree.dropPlace() == Place::Before);
    const SDL_Rect before = t.a.tree.dropLineRect();
    CHECK_EQ(lineMiddle(t.a.tree), musicRow.y);
    CHECK_EQ(before.x, musicRow.x + size.paddingX + size.chevronWidth);
    CHECK_EQ(before.x + before.w, musicRow.x + musicRow.w - size.shadeInsetX);
    CHECK_EQ(before.h, TreeView::kDropLineThickness);
    t.f.app.simulateDragOver(t.a.window, at(t.a, "music", 0.9f));
    CHECK(t.a.tree.dropPlace() == Place::After);
    CHECK_EQ(lineMiddle(t.a.tree), musicRow.y + musicRow.h);

    // After the item above is the same gap, the same line
    t.f.app.simulateDragOver(t.a.window, at(t.a, "docs", 0.9f));
    CHECK(t.a.tree.dropItem() == docs);
    CHECK(t.a.tree.dropPlace() == Place::After);
    const SDL_Rect afterDocs = t.a.tree.dropLineRect();
    CHECK_EQ(afterDocs.x, before.x);
    CHECK_EQ(afterDocs.y, before.y);
    CHECK_EQ(afterDocs.w, before.w);
    CHECK_EQ(afterDocs.h, before.h);

    // Before the first row and after the last: inside the tree, with the ring at its start
    constexpr int mark = TreeView::kDropMarkSize;
    t.f.app.simulateDragOver(t.a.window, at(t.a, "docs", 0.05f));
    CHECK(t.a.tree.dropPlace() == Place::Before);
    CHECK_EQ(lineMiddle(t.a.tree), t.a.tree.bounds.y + mark / 2);
    t.f.app.simulateDragOver(t.a.window, at(t.a, "lazy", 0.95f));
    CHECK(t.a.tree.dropItem() == lazy);
    CHECK(t.a.tree.dropPlace() == Place::After);
    const SDL_Rect lazyRow = t.a.tree.rowRect(*lazy);
    const int treeBottom   = t.a.tree.bounds.y + t.a.tree.bounds.h;
    const int lastGap      = std::min(lazyRow.y + lazyRow.h, treeBottom - mark / 2); // Not a reference to temporaries in CHECK_EQ
    CHECK_EQ(lineMiddle(t.a.tree), lastGap);
    // A tree view just as tall as its rows
    t.a.tree.layout({t.a.tree.bounds.x, t.a.tree.bounds.y, t.a.tree.bounds.w, lazyRow.y + lazyRow.h - t.a.tree.bounds.y});
    CHECK_EQ(lineMiddle(t.a.tree), lazyRow.y + lazyRow.h - mark / 2);
    t.a.window.markDirty();
    t.run(); // Laid out again

    // At an item's level
    docs->setExpanded(true);
    t.run();
    t.f.app.simulateDragOver(t.a.window, at(t.a, "letters", 0.1f));
    CHECK(t.a.tree.dropItem() == t.a.window.getById<TreeViewItem>("letters"));
    CHECK_EQ(t.a.tree.dropLineRect().x, before.x + size.indent);

    // An effect of none shows neither line nor highlight
    gaps.refuse = true;
    CHECK(t.f.app.simulateDragOver(t.a.window, at(t.a, "music", 0.1f)) == DropEffect::None);
    CHECK(t.a.tree.dropItem() == nullptr);
    CHECK(t.a.tree.dropPlace() == Place::On);
    CHECK_EQ(t.a.tree.dropLineRect().w, 0);
    t.f.app.simulateDragOver(t.a.window, at(t.a, "music", 0.5f));
    CHECK(t.a.tree.dropItem() == nullptr);
    gaps.refuse = false;

    // Back on an item: the highlight again
    t.f.app.simulateDragOver(t.a.window, at(t.a, "music", 0.5f));
    CHECK(t.a.tree.dropItem() == music);
    CHECK(t.a.tree.dropPlace() == Place::On);
    t.f.app.simulateDragLeave();
}

TEST_CASE(tree_line_goes_with_leave_drop_and_esc) {
    Fixture t;
    Gaps gaps;
    gaps.halves = true;
    answerGaps(t.a, gaps);

    // Leave
    t.f.app.simulateDragEnter(t.a.window, someFiles(), at(t.a, "music", 0.25f));
    CHECK(t.a.tree.dropPlace() == Place::Before);
    CHECK(t.a.tree.dropLineRect().w > 0);
    t.f.app.simulateDragLeave();
    CHECK(t.a.tree.dropItem() == nullptr);
    CHECK(t.a.tree.dropPlace() == Place::On);
    CHECK_EQ(t.a.tree.dropLineRect().w, 0);

    // Drop: still there during onDrop, for the app to see where it goes
    TreeViewItem* droppedOn = nullptr;
    Place droppedAt         = Place::On;
    t.a.tree.onDrop = [&](const DragOver&, DropEffect effect) {
        droppedOn = t.a.tree.dropItem();
        droppedAt = t.a.tree.dropPlace();
        return DropResult{effect, false};
    };
    t.f.app.simulateDragEnter(t.a.window, someFiles(), at(t.a, "music", 0.75f));
    CHECK(t.a.tree.dropPlace() == Place::After);
    CHECK(t.f.app.simulateDrop().effect == DropEffect::Move);
    CHECK(droppedOn == t.a.window.getById<TreeViewItem>("music"));
    CHECK(droppedAt == Place::After);
    CHECK(t.a.tree.dropItem() == nullptr);
    CHECK_EQ(t.a.tree.dropLineRect().w, 0);

    // Esc, during the app's own drag
    t.dragFrom(t.a.item("lazy"));
    t.move(t.a.window, at(t.a, "music", 0.25f));
    CHECK(t.a.tree.dropPlace() == Place::Before);
    tap(t.a.window, SDLK_ESCAPE);
    t.run();
    CHECK(!t.f.app.isDragging());
    CHECK(t.a.tree.dropItem() == nullptr);
    CHECK_EQ(t.a.tree.dropLineRect().w, 0);

    // A refused drop
    t.dragFrom(t.a.item("lazy"));
    t.move(t.a.window, at(t.a, "music", 0.25f));
    CHECK(t.a.tree.dropLineRect().w > 0);
    gaps.refuse = true;
    t.move(t.a.window, at(t.a, "music", 0.2f));
    t.release(t.a.window, at(t.a, "music", 0.2f));
    CHECK_EQ(t.a.log.back(), std::string("finished none"));
    CHECK(t.a.tree.dropItem() == nullptr);
    CHECK_EQ(t.a.tree.dropLineRect().w, 0);
}

TEST_CASE(tree_drag_held_before_or_after_a_collapsed_item_does_not_expand_it) {
    Fixture t;
    t.f.app.setDragTimes({0, 60});
    Gaps gaps;
    answerGaps(t.a, gaps);
    auto* docs = t.a.window.getById<TreeViewItem>("docs");
    auto* lazy = t.a.window.getById<TreeViewItem>("lazy");
    lazy->setHasUnrealizedChildren(true);
    t.a.tree.onExpanding = [&](TreeViewItem& item) {
        if (&item == lazy) item.addItem("Loaded");
    };

    t.dragFrom(t.a.row(3));
    for (const float down : {0.1f, 0.9f}) {
        t.move(t.a.window, at(t.a, "docs", down));
        CHECK(t.a.tree.dropPlace() != Place::On);
        SDL_Delay(80);
        t.run();
        CHECK(!docs->isExpanded());
        t.move(t.a.window, at(t.a, "lazy", down));
        SDL_Delay(80);
        t.run();
        CHECK(!lazy->isExpanded());
    }

    // Held on it, it does
    t.move(t.a.window, at(t.a, "lazy", 0.5f));
    CHECK(t.a.tree.dropPlace() == Place::On);
    SDL_Delay(80);
    t.run();
    CHECK(lazy->isExpanded());
    t.move(t.a.window, at(t.a, "docs", 0.5f));
    SDL_Delay(80);
    t.run();
    CHECK(docs->isExpanded());
    t.release(t.a.window, at(t.a, "music", 0.5f));
}

TEST_CASE(tree_line_follows_the_tree_scrolling_under_the_drag) {
    Fixture t;
    for (int i = 0; i < 40; ++i) t.a.tree.addItem("Folder " + std::to_string(i));
    t.run();
    Gaps gaps;
    gaps.halves = true;
    answerGaps(t.a, gaps);
    auto& scroll        = *t.a.window.getById<velo::ScrollViewer>("scroll");
    const SDL_Rect view = scroll.viewport();
    const SDL_Point near = {view.x + 60, view.y + view.h - 4};
    const int rowHeight  = t.a.tree.sizes().rowHeight;

    t.dragFrom(t.a.row(3));
    t.move(t.a.window, near);
    TreeViewItem* first = t.a.tree.dropItem();
    CHECK(first != nullptr);
    const Uint64 until = SDL_GetTicks() + 2000;
    while (scroll.offset().y < 60 && SDL_GetTicks() < until) {
        SDL_Delay(5);
        t.run();
    }
    CHECK(scroll.offset().y >= 60);

    // Another item under the pointer, and the line still at the pointer, at that item's gap
    TreeViewItem* item = t.a.tree.dropItem();
    CHECK(item != nullptr);
    CHECK(item != first);
    CHECK(item == t.a.tree.itemAt(near.x, near.y));
    const SDL_Rect row = t.a.tree.rowRect(*item);
    CHECK_EQ(lineMiddle(t.a.tree), t.a.tree.dropPlace() == Place::Before ? row.y : row.y + row.h);
    CHECK(std::abs(lineMiddle(t.a.tree) - near.y) <= rowHeight / 2);
    t.release(t.a.window, near);
    CHECK_EQ(t.a.tree.dropLineRect().w, 0);
}

// --- Drags from other programs ---

TEST_CASE(drag_from_another_program_enters_moves_and_drops) {
    Fixture t;
    CHECK(t.f.app.simulateDragEnter(t.a.window, someFiles(), t.a.row(5)) == DropEffect::Move);
    CHECK(!t.f.app.isDragging()); // Not one of the app's own
    CHECK(t.a.last.source == nullptr);
    CHECK(t.a.hasFiles);
    CHECK(t.a.list.dropRow() == std::optional<size_t>(5));
    CHECK_EQ(t.f.app.dropLabel(), std::string("Move to Folder 5"));

    CHECK(t.f.app.simulateDragOver(t.a.window, t.a.row(6)) == DropEffect::None);
    CHECK(!t.a.list.dropRow());
    CHECK(t.f.app.simulateDragOver(t.a.window, t.a.row(0), SDL_KMOD_LCTRL) == DropEffect::Copy);
    CHECK((t.a.last.mods & SDL_KMOD_CTRL) != 0);

    const DropResult result = t.f.app.simulateDrop();
    CHECK(result.effect == DropEffect::Copy);
    CHECK_EQ(t.a.str(), std::string("drop copy on list: one.txt two.txt"));
    CHECK(t.a.otherFormat == std::optional<std::string>(std::string("bytes\0here", 10)));
    CHECK(!t.a.list.dropRow());
    CHECK(t.f.app.dropTarget() == nullptr);
    CHECK(t.f.app.simulateDrop().effect == DropEffect::None); // Nothing left to drop
}

TEST_CASE(drag_from_another_program_leaving_clears_the_highlight) {
    Fixture t;
    t.f.app.simulateDragEnter(t.a.window, someFiles(), t.a.row(5), SDL_KMOD_NONE, true);
    CHECK(t.a.last.rightButton);
    CHECK(t.a.list.dropRow().has_value());
    t.f.app.simulateDragLeave();
    CHECK(!t.a.list.dropRow());
    CHECK_EQ(t.a.str(), std::string("leave list"));
    CHECK(t.f.app.dropTarget() == nullptr);
    CHECK(t.f.app.dropEffect() == DropEffect::None);
    CHECK(t.f.app.simulateDragOver(t.a.window, t.a.row(5)) == DropEffect::None); // It is gone
    CHECK_EQ(t.a.leaves, 1);

    // Over the tree, then over nothing that takes drops
    t.f.app.simulateDragEnter(t.a.window, someFiles(), t.a.item("music"));
    CHECK(t.a.tree.dropItem() != nullptr);
    CHECK(t.f.app.simulateDragOver(t.a.window, {5, 5}) == DropEffect::None); // The title bar
    CHECK(t.a.tree.dropItem() == nullptr);
    CHECK_EQ(t.a.log.back(), std::string("leave tree"));
    CHECK(t.f.app.simulateDrop().effect == DropEffect::None);
}

TEST_CASE(drop_of_an_optimized_move_is_reported_only_for_moves) {
    Fixture t;
    t.a.movedByTarget = true;
    t.f.app.simulateDragEnter(t.a.window, someFiles(), t.a.row(5));
    DropResult result = t.f.app.simulateDrop();
    CHECK(result.effect == DropEffect::Move);
    CHECK(result.movedByTarget);
    t.f.app.simulateDragEnter(t.a.window, someFiles(), t.a.row(5), SDL_KMOD_LCTRL);
    result = t.f.app.simulateDrop();
    CHECK(result.effect == DropEffect::Copy);
    CHECK(!result.movedByTarget);
}

TEST_CASE(drops_are_refused_while_a_dialog_is_open) {
    Fixture t;
    int dropped = 0;
    t.a.window.onFileDropped = [&](const std::string&, SDL_Point) { ++dropped; };
    Window& dialog = t.a.window.openDialog(R"(<Window title="Sure?" width="200" height="100"><Button text="OK" /></Window>)");
    t.run();
    CHECK(t.f.app.simulateDragEnter(t.a.window, someFiles(), t.a.row(5)) == DropEffect::None);
    CHECK_EQ(t.a.overs, 0);
    CHECK(!t.a.list.dropRow());
    CHECK(t.f.app.simulateDrop().effect == DropEffect::None);
    CHECK_EQ(t.a.log.size(), size_t(0));
    CHECK_EQ(dropped, 0);

    // A dialog opening under a drag takes the target away
    dialog.close();
    t.run();
    t.f.app.simulateDragEnter(t.a.window, someFiles(), t.a.row(5));
    CHECK(t.a.list.dropRow().has_value());
    t.a.window.openDialog(R"(<Window title="Sure?" width="200" height="100"><Button text="OK" /></Window>)");
    CHECK(t.f.app.simulateDragOver(t.a.window, t.a.row(5)) == DropEffect::None);
    CHECK(!t.a.list.dropRow());
}

TEST_CASE(on_file_dropped_runs_only_where_no_widget_takes_the_drop) {
    Fixture t;
    std::vector<std::string> dropped;
    SDL_Point where = {0, 0};
    t.a.window.onFileDropped = [&](const std::string& path, SDL_Point at) {
        dropped.push_back(path);
        where = at;
    };
    // On the list: its onDrop, not onFileDropped
    t.f.app.simulateDragEnter(t.a.window, someFiles(), t.a.row(5));
    t.f.app.simulateDrop();
    CHECK_EQ(dropped.size(), size_t(0));
    CHECK_EQ(t.a.log.size(), size_t(1));

    // On the title bar: the window's, once per file, as a copy
    CHECK(t.f.app.simulateDragEnter(t.a.window, someFiles(), {30, 8}) == DropEffect::Copy);
    CHECK(t.f.app.dropTarget() == nullptr);
    const DropResult result = t.f.app.simulateDrop();
    CHECK(result.effect == DropEffect::Copy);
    CHECK_EQ(dropped.size(), size_t(2));
    CHECK_EQ(dropped.back(), std::string("C:/other/two.txt"));
    CHECK(where.x == 30 && where.y == 8);

    // A widget that stops taking drops leaves them to the window
    t.a.list.onDragOver = nullptr;
    CHECK(t.f.app.simulateDragEnter(t.a.window, someFiles(), t.a.row(5)) == DropEffect::Copy);
    t.f.app.simulateDrop();
    CHECK_EQ(dropped.size(), size_t(4));

    // SDL's own drop events still arrive where there is no system drop target
    SDL_Event e{};
    e.type          = SDL_EVENT_DROP_FILE;
    e.drop.windowID = idOf(t.a.window);
    e.drop.x        = 12.0f;
    e.drop.y        = 34.0f;
    e.drop.data     = "C:/sdl.txt";
    push(e);
    t.run();
    CHECK_EQ(dropped.back(), std::string("C:/sdl.txt"));
}

// --- Two windows ---

TEST_CASE(drag_between_two_windows_of_the_application) {
    Fixture t;
    Files b(t.f.app, 900);
    t.a.list.selectRange(1, 2);
    t.dragFrom(t.a.row(1));
    t.move(t.a.window, t.a.row(5));
    CHECK(t.f.app.dropTarget() == &t.a.list);

    // The window the drag began in keeps the mouse: the other window's point, from there
    const auto inA = [&](SDL_Point inB) { return SDL_Point{inB.x + 800, inB.y}; };
    t.move(t.a.window, inA(b.row(0)));
    CHECK(t.f.app.dropTarget() == &b.list);
    CHECK(!t.a.list.dropRow());
    CHECK_EQ(t.a.log.back(), std::string("leave list"));
    CHECK(b.list.dropRow() == std::optional<size_t>(0));
    CHECK(b.last.source == &t.a.list);
    CHECK(b.last.at.x == b.row(0).x && b.last.at.y == b.row(0).y); // In its own coordinates

    // Between the windows: over nothing
    t.move(t.a.window, {750, 200});
    CHECK(t.f.app.dropTarget() == nullptr);
    CHECK(t.f.app.dropEffect() == DropEffect::None);
    CHECK(!b.list.dropRow());
    CHECK_EQ(b.log.back(), std::string("leave list"));

    t.move(t.a.window, inA(b.item("music")));
    CHECK(t.f.app.dropTarget() == &b.tree);
    t.release(t.a.window, inA(b.item("music")));
    CHECK_EQ(b.log.back(), std::string("drop move on Music: 1"));
    CHECK_EQ(t.a.log.back(), std::string("finished move")); // The source's window hears of it
    CHECK_EQ(rangesOf(t.a.list), std::string("1-2"));
    CHECK_EQ(rangesOf(b.list), std::string());

    // Dropped between the windows: nothing
    t.a.log.clear();
    t.dragFrom(t.a.row(1));
    t.move(t.a.window, {750, 200});
    t.release(t.a.window, {750, 200});
    CHECK_EQ(t.a.log.back(), std::string("finished none"));
}

TEST_CASE(drag_ends_when_its_source_goes) {
    Fixture t;
    Files b(t.f.app, 900);
    t.dragFrom(t.a.row(3));
    t.move(t.a.window, SDL_Point{b.row(5).x + 800, b.row(5).y});
    CHECK(b.list.dropRow().has_value());
    t.a.window.close();
    t.run();
    CHECK(!t.f.app.isDragging());
    CHECK(!b.list.dropRow());
    CHECK(t.f.app.dropTarget() == nullptr);

    // And a target that goes is let go of
    t.f.app.simulateDragEnter(b.window, someFiles(), b.item("music"));
    CHECK(t.f.app.dropTarget() == &b.tree);
    auto& scroll = *b.window.getById<velo::ScrollViewer>("scroll");
    const std::unique_ptr<velo::Widget> removed = scroll.removeChild(b.tree);
    CHECK(t.f.app.dropTarget() == nullptr);
    CHECK(t.f.app.simulateDragOver(b.window, {60, 200}) == DropEffect::None);
}

TEST_CASE(external_drop_can_deliver_updated_files_on_drop) {
    Fixture t;
    std::vector<std::string> seenOver, seenDrop;
    t.a.list.onDragOver = [&](const velo::DragOver& drag) {
        seenOver = drag.files();
        return velo::ListView::DropFeedback{{DropEffect::Copy, "", ""}, 0};
    };
    t.a.list.onDrop = [&](const velo::DragOver& drag, DropEffect effect) {
        seenDrop = drag.files();
        return DropResult{effect, false};
    };

    DragData pre;
    pre.files   = {"C:/Temp/7zE1234.tmp"};
    pre.allowed = DropEffect::Copy | DropEffect::Move;
    CHECK(t.f.app.simulateDragEnter(t.a.window, pre, t.a.row(0)) == DropEffect::Copy);
    CHECK_EQ(seenOver.size(), size_t{1});
    if (!seenOver.empty()) CHECK_EQ(seenOver[0], std::string("C:/Temp/7zE1234.tmp"));

    DragData finalData;
    finalData.files   = {"C:/Temp/7zE1234.tmp/extracted.txt"};
    finalData.allowed = DropEffect::Copy | DropEffect::Move;
    const DropResult result = t.f.app.simulateDrop(finalData);
    CHECK(result.effect == DropEffect::Copy);
    CHECK_EQ(seenDrop.size(), size_t{1});
    if (!seenDrop.empty()) CHECK_EQ(seenDrop[0], std::string("C:/Temp/7zE1234.tmp/extracted.txt"));
}
