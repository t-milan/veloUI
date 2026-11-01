// Hidden widgets (Widget::setVisible): the visible attribute and its
// inheritance, that hidden widgets take no space in stack panels and grids
// (collapsing grid tracks) and aren't drawn, then in windows (on SDL's
// offscreen video driver) that they take no clicks, focus or Tab, that the
// focus, a press and a context menu leave a widget when it is hidden, and that
// Enter skips a hidden default button.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Grid.h>
#include <velo/Menu.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>

using velo::Button;
using velo::Grid;
using velo::UIDocument;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

velo::LayoutContext fakeText() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    return ctx;
}

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

std::string sizes(const std::vector<int>& values) {
    std::string out;
    for (int v : values) out += (out.empty() ? "" : ",") + std::to_string(v);
    return out;
}

// Counts its render() calls
class Probe : public Widget {
public:
    int renders = 0;
    void render(velo::RenderContext& ctx) override {
        ++renders;
        Widget::render(ctx);
    }

protected:
    SDL_Point measureContent(const velo::LayoutContext&, SDL_Point) override { return {50, 20}; }
};

// a, then b and c in a panel, then d
constexpr const char* kForm = R"(
    <Window title="Form" width="400" height="300" chrome="system">
        <StackPanel padding="0" spacing="0">
            <Button id="a" text="A" />
            <StackPanel id="panel" orientation="horizontal" padding="0">
                <Button id="b" text="B" />
                <Button id="c" text="C" />
            </StackPanel>
            <Button id="d" text="D" />
        </StackPanel>
    </Window>)";

Widget* byId(Window& window, const char* id) { return window.getById<Widget>(id); }

void tapKey(AppFixture& f, Window& window, SDL_Keycode code) {
    tap(window, code);
    f.app.processEvents();
}

} // namespace

// --- Markup and inheritance ---

TEST_CASE(visible_is_parsed_and_inherited) {
    UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <StackPanel id="root">
                <StackPanel id="panel" visible="false"><Button id="inner" text="In" /></StackPanel>
                <Button id="shown" text="On" visible="true" />
            </StackPanel>
        </Window>)");
    auto* panel = doc.getById<Widget>("panel");
    auto* inner = doc.getById<Widget>("inner");
    CHECK(doc.getById<Widget>("root")->isVisible());
    CHECK(!panel->isVisible());
    CHECK(!inner->isVisible()); // Hidden with its panel
    CHECK(doc.getById<Widget>("shown")->isVisible());
    panel->setVisible(true);
    CHECK(inner->isVisible());

    // Tabs are removed rather than hidden
    bool failed = false;
    try {
        velo::UIFactory::loadFromMarkup(R"(
            <Window><TabControl><TabItem header="A" visible="false" /></TabControl></Window>)");
    } catch (const velo::MarkupError& e) {
        failed = std::string(e.what()).find("<TabItem> can't be hidden") != std::string::npos;
    }
    CHECK(failed);
}

// --- Layout and drawing ---

TEST_CASE(a_hidden_widget_takes_no_space_or_spacing_in_a_stack_panel) {
    UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <StackPanel padding="0" spacing="10">
                <Label id="one" text="One" height="20" />
                <StackPanel id="two" padding="0"><Label id="inner" text="Two" height="20" /></StackPanel>
                <Label id="three" text="Three" height="20" />
            </StackPanel>
        </Window>)");
    velo::layoutTree(*doc.root, {0, 0, 200, 300}, fakeText());
    CHECK_EQ(doc.root->desiredSize().y, 80);
    CHECK_EQ(doc.getById<Widget>("three")->bounds.y, 60);

    doc.getById<Widget>("two")->setVisible(false);
    velo::layoutTree(*doc.root, {0, 0, 200, 300}, fakeText());
    CHECK_EQ(doc.root->desiredSize().y, 50); // Two rows and one gap
    CHECK_EQ(doc.getById<Widget>("three")->bounds.y, 30);
    CHECK_EQ(str(doc.getById<Widget>("two")->bounds), std::string("0,0 0x0"));
    CHECK_EQ(str(doc.getById<Widget>("inner")->bounds), std::string("0,0 0x0")); // Nothing inside it takes clicks
    CHECK_EQ(doc.getById<Widget>("two")->desiredSize().x, 0);
}

TEST_CASE(a_grid_track_whose_widgets_are_all_hidden_collapses) {
    UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <Grid id="grid" columns="200,auto,*,100" rows="auto" columnspacing="10">
                <Label id="pane" column="0" text="Pane" />
                <Label id="bar" column="1" text="|" />
                <Label id="pages" column="2" text="Pages" />
            </Grid>
        </Window>)");
    auto* grid = doc.getById<Grid>("grid");
    velo::layoutTree(*doc.root, {0, 0, 800, 300}, fakeText());
    CHECK_EQ(sizes(grid->columnSizes()), std::string("200,8,462,100")); // 800 less three gaps
    CHECK_EQ(doc.getById<Widget>("pages")->bounds.x, 228);

    // The pane and its bar collapse, gaps and all; the empty fixed column keeps its size
    doc.getById<Widget>("pane")->setVisible(false);
    doc.getById<Widget>("bar")->setVisible(false);
    velo::layoutTree(*doc.root, {0, 0, 800, 300}, fakeText());
    CHECK_EQ(sizes(grid->columnSizes()), std::string("0,0,690,100"));
    CHECK_EQ(doc.getById<Widget>("pages")->bounds.x, 0);
    CHECK_EQ(doc.getById<Widget>("pages")->bounds.w, 690);
    CHECK_EQ(grid->desiredSize().x, 0 + 0 + 40 + 100 + 10); // "Pages" and the last column, one gap

    // A column with a shown widget in it doesn't collapse
    doc.getById<Widget>("bar")->setVisible(true);
    velo::layoutTree(*doc.root, {0, 0, 800, 300}, fakeText());
    CHECK_EQ(sizes(grid->columnSizes()), std::string("0,8,672,100"));
}

TEST_CASE(a_spanning_hidden_widget_collapses_only_tracks_it_has_to_itself) {
    UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window>
            <Grid id="grid" rows="50,50,*">
                <Label id="banner" row="0" rowspan="2" text="Banner" />
                <Label id="note" row="1" text="Note" />
                <Label row="2" text="Body" />
            </Grid>
        </Window>)");
    auto* grid = doc.getById<Grid>("grid");
    doc.getById<Widget>("banner")->setVisible(false);
    velo::layoutTree(*doc.root, {0, 0, 300, 300}, fakeText());
    CHECK_EQ(sizes(grid->rowSizes()), std::string("0,50,250"));
    doc.getById<Widget>("note")->setVisible(false);
    velo::layoutTree(*doc.root, {0, 0, 300, 300}, fakeText());
    CHECK_EQ(sizes(grid->rowSizes()), std::string("0,0,300"));
}

TEST_CASE(hidden_widgets_are_not_drawn) {
    Widget top;
    auto first  = std::make_unique<Probe>();
    auto second = std::make_unique<Probe>();
    Probe* a    = first.get();
    Probe* b    = second.get();
    top.addChild(std::move(first));
    top.addChild(std::move(second));
    b->setVisible(false);
    velo::layoutTree(top, {0, 0, 100, 100}, fakeText());
    velo::RenderContext ctx;
    top.render(ctx);
    CHECK_EQ(a->renders, 1);
    CHECK_EQ(b->renders, 0);
}

// --- Input and focus ---

TEST_CASE(hidden_widgets_take_no_clicks_focus_or_tab) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int clicks     = 0;
    window.getById<Button>("d")->onClick = [&] { ++clicks; };
    f.app.processEvents();
    const SDL_Rect where = byId(window, "d")->bounds; // Empty once d is hidden
    byId(window, "d")->setVisible(false);
    f.app.processEvents();

    click(window, where.x + where.w / 2, where.y + where.h / 2);
    f.app.processEvents();
    CHECK_EQ(clicks, 0);
    CHECK(window.focusedWidget() == nullptr);
    CHECK(!window.setFocus(byId(window, "d")));

    byId(window, "panel")->setVisible(false);
    f.app.processEvents();
    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == byId(window, "a")); // The only tab stop left
    tapKey(f, window, SDLK_TAB);
    CHECK(window.focusedWidget() == byId(window, "a"));

    byId(window, "d")->setVisible(true);
    f.app.processEvents();
    clickCenter(window, "d");
    f.app.processEvents();
    CHECK_EQ(clicks, 1);
}

TEST_CASE(hiding_the_focused_widget_moves_the_focus_on) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    CHECK(window.setFocus(byId(window, "b")));
    byId(window, "b")->setVisible(false);
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "c"));
    CHECK(!byId(window, "b")->isFocused());

    byId(window, "panel")->setVisible(false); // Around the focus
    f.app.processEvents();
    CHECK(window.focusedWidget() == byId(window, "d"));
}

TEST_CASE(hiding_lets_go_of_a_press) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    auto* a        = window.getById<Button>("a");
    int clicks     = 0;
    a->onClick     = [&] { ++clicks; };
    f.app.processEvents();
    const SDL_Point at = {a->bounds.x + a->bounds.w / 2, a->bounds.y + a->bounds.h / 2};
    mouseMove(window, at.x, at.y);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, at.x, at.y);
    f.app.processEvents();
    CHECK(a->isPressed());
    a->setVisible(false);
    CHECK(!a->isPressed());
    CHECK(!a->isHovered());
    a->setVisible(true);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, at.x, at.y);
    f.app.processEvents();
    CHECK_EQ(clicks, 0); // The press was let go of
}

TEST_CASE(enter_skips_a_hidden_default_button) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Form" width="400" height="300" chrome="system">
            <StackPanel>
                <Button id="ok" text="OK" default="true" />
                <Button id="other" text="Other" default="true" />
            </StackPanel>
        </Window>)");
    int ok = 0, other = 0;
    window.getById<Button>("ok")->onClick    = [&] { ++ok; };
    window.getById<Button>("other")->onClick = [&] { ++other; };
    byId(window, "ok")->setVisible(false);
    f.app.processEvents();
    tapKey(f, window, SDLK_RETURN);
    CHECK_EQ(ok, 0);
    CHECK_EQ(other, 1);
}

TEST_CASE(hiding_a_widget_closes_its_context_menu) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Form" width="400" height="300" chrome="system">
            <StackPanel>
                <Button id="btn" text="Button">
                    <ContextMenu><MenuItem header="Open" /></ContextMenu>
                </Button>
            </StackPanel>
        </Window>)");
    f.app.processEvents();
    const SDL_Rect b = byId(window, "btn")->bounds;
    rightClick(window, b.x + b.w / 2, b.y + b.h / 2);
    f.app.processEvents();
    CHECK(window.openContextMenu() != nullptr);
    byId(window, "btn")->setVisible(false);
    f.app.processEvents();
    CHECK(window.openContextMenu() == nullptr);
}
