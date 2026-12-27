// What is selected in list and tree views is grey while the window isn't
// active, and in the accent and selection colors again once it is.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/ListView.h>
#include <velo/TreeView.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <cstdlib>
#include <string>

using velo::ListView;
using velo::ListViewMode;
using velo::Theme;
using velo::Window;
using namespace sdltest;

namespace {

constexpr const char* kMarkup = R"(
    <Window title="Files" width="600" height="400">
        <Grid columns="200,*">
            <TreeView id="tree" column="0">
                <TreeViewItem text="One" />
                <TreeViewItem text="Two" />
            </TreeView>
            <ListView id="list" column="1">
                <ListViewColumn header="Name" width="200" />
            </ListView>
        </Grid>
    </Window>)";

struct Panes {
    AppFixture f;
    Window& window;
    ListView& list;
    velo::TreeView& tree;

    Panes() : window(f.app.createWindow(kMarkup)), list(*window.getById<ListView>("list")),
              tree(*window.getById<velo::TreeView>("tree")) {
        list.cellText = [](size_t, int) -> std::string_view { return "File"; };
        list.setItemCount(5);
        list.selectRow(1);
        tree.setSelectedItem(tree.item(1));
        window.setFocus(&list);
        f.app.processEvents();
    }

    void activate(bool active) {
        windowEvent(window, active ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST);
        f.app.processEvents(); // Which draws it anew by itself
    }

    SDL_Color at(int x, int y) {
        SDL_Color color{};
        if (SDL_Surface* frame = SDL_RenderReadPixels(SDL_GetRenderer(window.sdlWindow()), nullptr)) {
            SDL_ReadSurfacePixel(frame, x, y, &color.r, &color.g, &color.b, &color.a);
            SDL_DestroySurface(frame);
        }
        return color;
    }
    // The middle of the accent bar of a row, which is 3 px wide inside its shading
    SDL_Color bar(const SDL_Rect& row, int inset) { return at(row.x + inset + 1, row.y + row.h / 2); }
    SDL_Color listBar() { return bar(list.rowRect(1), list.sizes().shadeInsetX); }
    SDL_Color treeBar() { return bar(tree.rowRect(*tree.item(1)), tree.sizes().shadeInsetX); }
};

bool same(SDL_Color a, SDL_Color b) {
    return std::abs(a.r - b.r) <= 2 && std::abs(a.g - b.g) <= 2 && std::abs(a.b - b.b) <= 2;
}

// fill over background, as it is blended
SDL_Color over(SDL_Color fill, SDL_Color background) {
    const auto mix = [&](Uint8 f, Uint8 b) { return static_cast<Uint8>((f * fill.a + b * (255 - fill.a)) / 255); };
    return {mix(fill.r, background.r), mix(fill.g, background.g), mix(fill.b, background.b), 255};
}

} // namespace

TEST_CASE(selection_accent_bars_go_grey_with_the_window) {
    Panes t;
    for (const Theme& theme : {Theme::light(), Theme::dark(), Theme::nord(), Theme::classic()}) {
        t.f.app.setTheme(theme);
        t.f.app.processEvents();
        CHECK(!same(theme.accentNormal, theme.accentInactive));
        CHECK(same(t.listBar(), theme.accentNormal));
        CHECK(same(t.treeBar(), theme.accentNormal)); // Also without the focus
        t.activate(false);
        CHECK(same(t.listBar(), theme.accentInactive));
        CHECK(same(t.treeBar(), theme.accentInactive));
        CHECK_EQ(t.list.selectedCount(), size_t{1}); // It only looks otherwise
        t.activate(true);
        CHECK(same(t.listBar(), theme.accentNormal));
        CHECK(same(t.treeBar(), theme.accentNormal));
    }
    // Disabled, they look as ever
    t.list.setEnabled(false);
    t.tree.setEnabled(false);
    t.activate(false);
    CHECK(same(t.listBar(), t.window.theme().accentDisabled));
    CHECK(same(t.treeBar(), t.window.theme().accentDisabled));
}

TEST_CASE(selected_rows_and_cells_go_grey_with_the_window) {
    Panes t;
    for (const ListViewMode mode : {ListViewMode::Details, ListViewMode::Icons, ListViewMode::List, ListViewMode::Tiles}) {
        t.list.setViewMode(mode);
        for (const Theme& theme : {Theme::light(), Theme::dark(), Theme::nord(), Theme::classic()}) {
            t.f.app.setTheme(theme);
            t.f.app.processEvents();
            const SDL_Rect cell = t.list.rowRect(1);
            const auto shade    = [&] { return t.at(cell.x + cell.w - 8, cell.y + cell.h / 2); }; // Beside the name
            const SDL_Color active = shade();
            SDL_Color accent       = theme.selectionBg;
            accent.a               = std::min<Uint8>(accent.a, 70); // So that the text stays readable
            CHECK(same(active, over(accent, theme.windowBg)));
            t.activate(false);
            CHECK(same(shade(), over(theme.selectionInactive, theme.windowBg)));
            CHECK(!same(shade(), theme.windowBg)); // Still to be seen
            CHECK(!same(shade(), active));
            t.activate(true);
            CHECK(same(shade(), active));
        }
    }
}
