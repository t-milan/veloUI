// GridSplitter: markup and its errors, which track it resizes, dragging
// (limits, the star columns' room, Esc, scale), the arrow keys, rows, and
// hiding a pane with its splitter; then in a window, that a press focuses it
// and a drag resizes the pane.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Grid.h>
#include <velo/GridSplitter.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>
#include <vector>

using velo::Grid;
using velo::GridLength;
using velo::GridSplitter;
using velo::UIDocument;
using velo::Widget;
using namespace sdltest;

namespace {

velo::LayoutContext fakeText(float scale = 1.0f) {
    velo::LayoutContext ctx;
    ctx.scale       = scale;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    return ctx;
}

std::string sizes(const std::vector<int>& values) {
    std::string out;
    for (int v : values) out += (out.empty() ? "" : ",") + std::to_string(v);
    return out;
}

// A pane, the splitter and the pages, 800 x 400
struct SplitFixture {
    UIDocument doc;
    Grid* grid;
    GridSplitter* splitter;
    std::vector<int> resized;
    float scale;

    explicit SplitFixture(const char* columns = "200,auto,*", const char* extra = "", float scale = 1.0f)
        : doc(velo::UIFactory::loadFromMarkup(std::string(R"(
            <Window>
                <Grid id="grid" columns=")") + columns + R"(">
                    <Label id="pane" column="0" text="Pane" />
                    <GridSplitter id="split" column="1" )" + extra + R"( />
                    <Label id="pages" column="2" text="Pages" />
                </Grid>
            </Window>)")),
          scale(scale) {
        grid     = doc.getById<Grid>("grid");
        splitter = doc.getById<GridSplitter>("split");
        splitter->onResized = [this](int size) { resized.push_back(size); };
        layOut();
    }

    void layOut() { velo::layoutTree(*grid, {0, 0, static_cast<int>(800 * scale), static_cast<int>(400 * scale)}, fakeText(scale)); }

    SDL_Point center() const { return {splitter->bounds.x + splitter->bounds.w / 2, splitter->bounds.y + 50}; }

    bool mouse(Uint32 type, int x, int y) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) {
            e.motion.x = static_cast<float>(x);
            e.motion.y = static_cast<float>(y);
        } else {
            e.button.button = SDL_BUTTON_LEFT;
            e.button.down   = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.x      = static_cast<float>(x);
            e.button.y      = static_cast<float>(y);
        }
        return grid->handleEvent(e);
    }

    // Presses the splitter, moves the pointer by dx, dy and, with release, lets go
    void drag(int dx, int dy = 0, bool release = true) {
        const SDL_Point at = center();
        mouse(SDL_EVENT_MOUSE_MOTION, at.x, at.y);
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
        mouse(SDL_EVENT_MOUSE_MOTION, at.x + dx, at.y + dy);
        if (release) mouse(SDL_EVENT_MOUSE_BUTTON_UP, at.x + dx, at.y + dy);
    }

    bool key(SDL_Keycode code) {
        SDL_KeyboardEvent e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key  = code;
        e.down = true;
        return splitter->handleKey(e);
    }

    int first() const { return static_cast<int>(grid->columns()[0].value); }
};

} // namespace

// --- Markup ---

TEST_CASE(grid_splitter_is_built_from_markup) {
    SplitFixture t("200,auto,*", R"(minsize="120" maxsize="480")");
    CHECK(t.splitter->resizeDirection() == GridSplitter::ResizeDirection::Columns);
    CHECK_EQ(t.splitter->minSize(), 120);
    CHECK_EQ(t.splitter->maxSize(), 480);
    CHECK_EQ(t.splitter->bounds.x, 200);
    CHECK_EQ(t.splitter->bounds.w, GridSplitter::kThickness);
    CHECK_EQ(t.splitter->bounds.h, 400);
    CHECK_EQ(t.splitter->resizedTrack(), 0);
    CHECK(t.splitter->acceptsFocus());

    UIDocument rows = velo::UIFactory::loadFromMarkup(R"(
        <Window><Grid rows="*,auto,150"><GridSplitter id="s" row="1" resizedirection="Rows" /></Grid></Window>)");
    CHECK(rows.getById<GridSplitter>("s")->resizeDirection() == GridSplitter::ResizeDirection::Rows);
    CHECK_EQ(rows.getById<GridSplitter>("s")->resizedTrack(), 2);

    auto error = [](const char* attrs) {
        try {
            velo::UIFactory::loadFromMarkup(std::string("<Window><Grid><GridSplitter ") + attrs + " /></Grid></Window>");
        } catch (const velo::MarkupError& e) {
            return std::string(e.what());
        }
        return std::string("(no error)");
    };
    CHECK(error(R"(resizedirection="sideways")").find("expected 'columns' or 'rows'") != std::string::npos);
    CHECK(error(R"(minsize="200" maxsize="100")").find("invalid maxsize=\"100\"") != std::string::npos);
    CHECK(error(R"(minsize="-1")").find("invalid minsize") != std::string::npos);
}

TEST_CASE(grid_splitter_resizes_a_pixel_track_next_to_it) {
    // The one before it if that is fixed, otherwise the one after; none without either
    CHECK_EQ(SplitFixture("200,auto,150").splitter->resizedTrack(), 0);
    CHECK_EQ(SplitFixture("*,auto,150").splitter->resizedTrack(), 2);
    CHECK_EQ(SplitFixture("*,auto,auto").splitter->resizedTrack(), -1);

    SplitFixture none("*,auto,*");
    none.drag(50);
    CHECK(!none.splitter->isDragging());
    CHECK(none.resized.empty());

    // Outside a grid
    GridSplitter loose;
    CHECK_EQ(loose.resizedTrack(), -1);
}

// --- Dragging ---

TEST_CASE(dragging_a_grid_splitter_resizes_the_column) {
    SplitFixture t;
    t.drag(50, 0, false);
    CHECK(t.splitter->isDragging());
    CHECK_EQ(t.first(), 250);
    CHECK(t.grid->columns()[0].unit == GridLength::Unit::Pixel);
    t.layOut();
    CHECK_EQ(sizes(t.grid->columnSizes()), std::string("250,5,545"));

    // Moving further, and back past the start, until released
    const SDL_Point start = {200 + 2, 50};
    t.mouse(SDL_EVENT_MOUSE_MOTION, start.x - 30, 50);
    CHECK_EQ(t.first(), 170);
    t.mouse(SDL_EVENT_MOUSE_BUTTON_UP, start.x - 30, 50);
    CHECK(!t.splitter->isDragging());
    t.mouse(SDL_EVENT_MOUSE_MOTION, start.x + 100, 50);
    CHECK_EQ(t.first(), 170);
    CHECK_EQ(t.resized.size(), size_t{2});
    CHECK_EQ(t.resized.back(), 170);
}

TEST_CASE(a_grid_splitter_keeps_the_column_within_its_limits_and_the_grid) {
    SplitFixture limited("200,auto,*", R"(minsize="120" maxsize="480")");
    limited.drag(-150);
    CHECK_EQ(limited.first(), 120);
    limited.layOut();
    limited.drag(1000);
    CHECK_EQ(limited.first(), 480);

    // No more than the star column has: 200 + 595
    SplitFixture open;
    open.drag(1000);
    CHECK_EQ(open.first(), 795);
    open.drag(-2000);
    CHECK_EQ(open.first(), 0);
}

TEST_CASE(esc_puts_a_dragged_grid_splitter_back) {
    SplitFixture t;
    t.drag(60, 0, false);
    CHECK_EQ(t.first(), 260);
    CHECK(t.key(SDLK_ESCAPE));
    CHECK(!t.splitter->isDragging());
    CHECK_EQ(t.first(), 200);
    CHECK(!t.key(SDLK_ESCAPE)); // Left for the cancel button once it isn't dragging
}

TEST_CASE(a_grid_splitter_after_its_column_moves_the_other_way) {
    SplitFixture t("*,auto,200");
    t.drag(50);
    CHECK_EQ(static_cast<int>(t.grid->columns()[2].value), 150);
    CHECK(t.key(SDLK_LEFT)); // The splitter moves left: the column grows
    CHECK_EQ(static_cast<int>(t.grid->columns()[2].value), 160);
}

TEST_CASE(a_grid_splitter_drags_in_logical_pixels) {
    SplitFixture t("200,auto,*", "", 2.0f);
    CHECK_EQ(t.splitter->bounds.x, 400);
    CHECK_EQ(t.splitter->bounds.w, GridSplitter::kThickness * 2);
    t.drag(100);
    CHECK_EQ(t.first(), 250);
    CHECK_EQ(t.resized.back(), 250);
}

// --- Keys and rows ---

TEST_CASE(arrow_keys_move_a_focused_grid_splitter) {
    SplitFixture t("200,auto,*", R"(minsize="185")");
    CHECK(t.key(SDLK_RIGHT));
    CHECK_EQ(t.first(), 200 + GridSplitter::kKeyStep);
    CHECK(t.key(SDLK_LEFT));
    CHECK(t.key(SDLK_LEFT));
    CHECK_EQ(t.first(), 190);
    CHECK(t.key(SDLK_LEFT));
    CHECK_EQ(t.first(), 185); // Stops at the minimum
    CHECK(t.key(SDLK_LEFT));  // Still its key
    CHECK(!t.key(SDLK_UP));   // Up and Down are for rows
    CHECK_EQ(t.resized.size(), size_t{4});
}

TEST_CASE(a_grid_splitter_resizes_rows) {
    UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <Grid id="grid" rows="*,auto,100">
                <Label row="0" text="Top" />
                <GridSplitter id="split" row="1" resizedirection="rows" />
                <Label row="2" text="Bottom" />
            </Grid>
        </Window>)");
    auto* grid     = doc.getById<Grid>("grid");
    auto* splitter = doc.getById<GridSplitter>("split");
    velo::layoutTree(*grid, {0, 0, 300, 400}, fakeText());
    CHECK_EQ(sizes(grid->rowSizes()), std::string("295,5,100"));
    CHECK_EQ(splitter->bounds.w, 300);

    SDL_Event e{};
    e.type          = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x      = 150;
    e.button.y      = 297;
    grid->handleEvent(e);
    e.type     = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = 150;
    e.motion.y = 257; // Up 40: the bottom row grows
    grid->handleEvent(e);
    CHECK_EQ(static_cast<int>(grid->rows()[2].value), 140);

    SDL_KeyboardEvent key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.down = true;
    key.key  = SDLK_DOWN;
    CHECK(splitter->handleKey(key)); // Its key, but ignored while dragging
    CHECK_EQ(static_cast<int>(grid->rows()[2].value), 140);

    e.type     = SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.x = 150;
    e.button.y = 257;
    grid->handleEvent(e);
    velo::layoutTree(*grid, {0, 0, 300, 400}, fakeText());
    CHECK(splitter->handleKey(key)); // Down: the splitter moves down, the bottom row shrinks
    CHECK_EQ(static_cast<int>(grid->rows()[2].value), 130);
}

TEST_CASE(hiding_a_pane_and_its_grid_splitter_collapses_their_columns) {
    SplitFixture t("200,auto,*");
    t.doc.getById<Widget>("pane")->setVisible(false);
    t.splitter->setVisible(false);
    t.layOut();
    CHECK_EQ(sizes(t.grid->columnSizes()), std::string("0,0,800"));
    t.doc.getById<Widget>("pane")->setVisible(true);
    t.splitter->setVisible(true);
    t.layOut();
    CHECK_EQ(sizes(t.grid->columnSizes()), std::string("200,5,595"));
}

TEST_CASE(hiding_a_grid_splitter_ends_its_drag) {
    SplitFixture t;
    t.drag(30, 0, false);
    CHECK(t.splitter->isDragging());
    t.splitter->setVisible(false);
    CHECK(!t.splitter->isDragging());
    CHECK(!t.splitter->isHovered());
}

// --- Folding the pane away ---

TEST_CASE(dragging_a_collapsible_grid_splitter_past_its_minimum_folds_the_pane) {
    SplitFixture t("200,auto,*", R"(minsize="120" collapsible="true")");
    CHECK(t.splitter->isCollapsible());
    Widget* pane = t.doc.getById<Widget>("pane");
    std::vector<bool> folds;
    t.splitter->onCollapsed = [&](bool collapsed) { folds.push_back(collapsed); };
    const SDL_Point at      = t.center();
    const auto moveBy       = [&](int dx) {
        t.mouse(SDL_EVENT_MOUSE_MOTION, at.x + dx, at.y);
        t.layOut();
    };

    // It sticks at the minimum until the pointer is past half of that
    t.drag(-80, 0, false);
    CHECK_EQ(t.first(), 120);
    moveBy(-140);
    CHECK_EQ(t.first(), 120);
    CHECK(pane->isVisible() && !t.splitter->isCollapsed() && folds.empty());
    moveBy(-141);
    CHECK(!pane->isVisible() && t.splitter->isCollapsed());
    CHECK(t.splitter->isVisible() && t.splitter->isDragging()); // Still held
    CHECK_EQ(sizes(t.grid->columnSizes()), std::string("0,5,795"));
    moveBy(-300); // Outside the window
    CHECK_EQ(folds.size(), size_t{1});

    // Back in the same drag, at the minimum and then wider
    moveBy(-130);
    CHECK(pane->isVisible() && !t.splitter->isCollapsed());
    CHECK_EQ(t.first(), 120);
    moveBy(30);
    CHECK_EQ(t.first(), 230);
    CHECK_EQ(folds.size(), size_t{2});

    // Released while folded: the splitter goes too, and the pane comes back as it was before the drag
    moveBy(-190);
    t.mouse(SDL_EVENT_MOUSE_BUTTON_UP, at.x - 190, at.y);
    t.layOut();
    CHECK(!t.splitter->isDragging() && !t.splitter->isVisible() && !t.splitter->isHovered());
    CHECK_EQ(sizes(t.grid->columnSizes()), std::string("0,0,800"));
    CHECK(folds == (std::vector<bool>{true, false, true}));
    t.splitter->setCollapsed(false);
    t.layOut();
    CHECK(pane->isVisible() && t.splitter->isVisible());
    CHECK_EQ(sizes(t.grid->columnSizes()), std::string("200,5,595"));
    CHECK_EQ(folds.size(), size_t{3}); // Not for changes from code
    t.drag(20);
    CHECK_EQ(t.first(), 220);
}

TEST_CASE(esc_unfolds_the_pane_a_grid_splitter_is_folding) {
    SplitFixture t("200,auto,*", R"(minsize="120" collapsible="true")");
    std::vector<bool> folds;
    t.splitter->onCollapsed = [&](bool collapsed) { folds.push_back(collapsed); };
    t.drag(-190, 0, false);
    CHECK(t.splitter->isCollapsed());
    CHECK(t.key(SDLK_ESCAPE));
    CHECK(!t.splitter->isCollapsed() && !t.splitter->isDragging() && t.splitter->isVisible());
    CHECK(t.doc.getById<Widget>("pane")->isVisible());
    CHECK_EQ(t.first(), 200);
    CHECK(folds == (std::vector<bool>{true, false}));
}

TEST_CASE(a_grid_splitter_folds_a_pane_after_it_and_rows) {
    SplitFixture after("*,auto,200", R"(minsize="100" collapsible="true")");
    after.drag(140);
    CHECK_EQ(static_cast<int>(after.grid->columns()[2].value), 100);
    after.layOut();
    after.drag(60); // From 100 to 40
    CHECK(after.splitter->isCollapsed() && !after.doc.getById<Widget>("pages")->isVisible());
    CHECK(after.doc.getById<Widget>("pane")->isVisible());

    // Not without collapsible
    SplitFixture fixed("200,auto,*", R"(minsize="120")");
    fixed.drag(-195);
    CHECK(!fixed.splitter->isCollapsed() && fixed.doc.getById<Widget>("pane")->isVisible());
    CHECK_EQ(fixed.first(), 120);
}

TEST_CASE(collapsing_a_grid_splitter_from_code) {
    UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <Grid id="grid" rows="auto,*" columns="200,auto,*">
                <Label id="across" columnspan="3" text="Across" />
                <Label id="pane" row="1" column="0" text="Pane" />
                <Label id="off" row="1" column="0" text="Off" visible="false" />
                <GridSplitter id="split" row="1" column="1" />
                <Label id="pages" row="1" column="2" text="Pages" />
            </Grid>
        </Window>)");
    auto* splitter    = doc.getById<GridSplitter>("split");
    const auto shown  = [&](const char* id) { return doc.getById<Widget>(id)->isVisible(); };
    int raised        = 0;
    splitter->onCollapsed = [&](bool) { ++raised; };
    splitter->setCollapsed(true);
    splitter->setCollapsed(true);
    CHECK(splitter->isCollapsed() && !splitter->isVisible() && !shown("pane"));
    CHECK(shown("across") && shown("pages")); // One in other columns too, and one in another
    splitter->setCollapsed(false);
    CHECK(!splitter->isCollapsed() && splitter->isVisible() && shown("pane"));
    CHECK(!shown("off")); // Hidden before
    CHECK_EQ(raised, 0);
}

// --- In a window ---

TEST_CASE(dragging_a_grid_splitter_in_a_window) {
    AppFixture f;
    velo::Window& window = f.app.createWindow(R"(
        <Window title="Split" width="800" height="400" chrome="system">
            <Grid id="grid" columns="200,auto,*">
                <Button id="pane" column="0" text="Pane" />
                <GridSplitter id="split" column="1" />
                <Button id="pages" column="2" text="Pages" />
            </Grid>
        </Window>)");
    f.app.processEvents();
    auto* splitter = window.getById<GridSplitter>("split");
    auto* grid     = window.getById<Grid>("grid");
    int last       = 0;
    splitter->onResized = [&](int size) { last = size; };
    const SDL_Point at = {splitter->bounds.x + splitter->bounds.w / 2, splitter->bounds.y + 100};
    mouseMove(window, at.x, at.y);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
    mouseMove(window, at.x + 40, at.y);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x + 40, at.y);
    f.app.processEvents();
    CHECK(window.focusedWidget() == splitter);
    CHECK_EQ(last, 240);
    CHECK_EQ(grid->columnSizes()[0], 240);
    CHECK_EQ(window.getById<Widget>("pages")->bounds.x, 245);

    tap(window, SDLK_LEFT);
    f.app.processEvents();
    CHECK_EQ(grid->columnSizes()[0], 230);
}
