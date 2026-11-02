// An app's own widgets as markup elements (UIFactory::registerElement()), and
// Widget::clearBounds() for containers that don't show every child.
#include <velo/Document.h>
#include <velo/Grid.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

using velo::ElementAttributes;
using velo::ElementContent;
using velo::UIFactory;
using velo::Widget;

namespace {

// Centers its children in a column at most maxWidth wide, like the panel an
// app might write for page content
class CenteredPanel : public Widget {
public:
    int maxWidth     = 0; // 0: no limit
    std::string mode = "none";

protected:
    void layout(const SDL_Rect& rect) override {
        bounds        = rect;
        const int w   = maxWidth > 0 ? std::min(rect.w, maxWidth) : rect.w;
        const SDL_Rect column = {rect.x + (rect.w - w) / 2, rect.y, w, rect.h};
        for (auto& child : children) child->arrange(column);
    }
};

// Shows one child at a time, all of it, like a tab control without tabs
class Pages : public Widget {
public:
    int shown() const { return shown_; }
    void setShown(int index) { setField(shown_, index); }

    bool showsChild(const Widget& child) const override {
        return shown_ >= 0 && shown_ < static_cast<int>(children.size()) && children[shown_].get() == &child;
    }

    void render(velo::RenderContext& ctx) override {
        for (auto& child : children) {
            if (showsChild(*child)) child->render(ctx);
        }
    }

protected:
    void layout(const SDL_Rect& rect) override {
        bounds = rect;
        for (auto& child : children) {
            if (showsChild(*child)) {
                child->arrange(rect);
            } else {
                clearBounds(*child);
            }
        }
    }

private:
    int shown_ = 0;
};

// Registers an element for one test, also if a check throws
struct Registered {
    std::string name;
    ~Registered() { UIFactory::unregisterElement(name); }
};

[[nodiscard]] Registered registerCenteredPanel(const std::string& name = "CenteredPanel") {
    UIFactory::registerElement(name, {"maxwidth", "mode"}, [](const ElementAttributes& attrs) {
        auto panel      = std::make_unique<CenteredPanel>();
        panel->maxWidth = attrs.number("maxwidth", 0, 0);
        panel->mode     = attrs.keyword("mode", "none", {"none", "fill", "fit"});
        return panel;
    });
    return {name};
}

// What loading markup throws, as "line L, column C: message"; "none" if it loads
std::string loadError(std::string_view markup) {
    try {
        UIFactory::loadFromMarkup(markup);
    } catch (const velo::MarkupError& error) {
        return error.what();
    }
    return "none";
}

// What registering name throws; "none" if it registers (and is unregistered again)
std::string registerError(const std::string& name) {
    try {
        UIFactory::registerElement(name, [] { return std::make_unique<Widget>(); });
    } catch (const std::invalid_argument& error) {
        return error.what();
    }
    UIFactory::unregisterElement(name);
    return "none";
}

velo::LayoutContext fakeText() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    return ctx;
}

bool empty(const SDL_Rect& r) { return r.x == 0 && r.y == 0 && r.w == 0 && r.h == 0; }

} // namespace

TEST_CASE(custom_elements_build_with_ids_order_and_common_attributes) {
    const Registered registered = registerCenteredPanel();
    auto doc = UIFactory::loadFromMarkup(R"(
        <Window>
            <Grid columns="100,*,100">
                <CenteredPanel id="center" column="1" margin="4" maxwidth="300" mode="Fill">
                    <StackPanel id="pageTools" />
                    <Label id="title" text="Page" />
                    <ContextMenu id="menu"><MenuItem header="Copy" /></ContextMenu>
                </CenteredPanel>
            </Grid>
        </Window>)");

    auto* panel = doc.getById<CenteredPanel>("center");
    CHECK(panel != nullptr);
    if (!panel) return;
    CHECK_EQ(panel->maxWidth, 300);
    CHECK_EQ(panel->mode, std::string("fill")); // As listed
    CHECK_EQ(panel->cell().column, 1);
    CHECK_EQ(panel->margin().left, 4);
    CHECK(panel->contextMenu() == doc.getById<velo::ContextMenu>("menu"));

    // Its content, in order, found by id
    const auto& children = panel->getChildren();
    CHECK_EQ(children.size(), size_t(2));
    if (children.size() == 2) {
        CHECK(children[0].get() == doc.getById<velo::StackPanel>("pageTools"));
        CHECK(children[1].get() == doc.getById<velo::Label>("title"));
        CHECK(children[0]->parent() == panel);
    }

    // Its own layout: the grid's middle column is 1000 - 200 = 800 wide,
    // less the margin; the children are centered at most 300 wide
    velo::layoutTree(*doc.root, {0, 0, 1000, 400}, fakeText());
    const SDL_Rect title = doc.getById<velo::Label>("title")->bounds;
    CHECK_EQ(title.w, 300);
    CHECK_EQ(title.x, 104 + (792 - 300) / 2);
}

TEST_CASE(custom_elements_keep_a_cell_their_widget_comes_with) {
    UIFactory::registerElement("Corner", [] {
        auto widget = std::make_unique<Widget>();
        widget->setCell({1, 1, 1, 1});
        return widget;
    });
    const Registered registered{"Corner"};
    auto doc = UIFactory::loadFromMarkup(R"(<Window><Grid><Corner id="a" /><Corner id="b" row="0" /></Grid></Window>)");
    CHECK_EQ(doc.getById<Widget>("a")->cell().row, 1);
    CHECK_EQ(doc.getById<Widget>("a")->cell().column, 1);
    CHECK_EQ(doc.getById<Widget>("b")->cell().row, 0);
    CHECK_EQ(doc.getById<Widget>("b")->cell().column, 1);
}

TEST_CASE(custom_element_mistakes_are_errors) {
    const Registered registered = registerCenteredPanel();
    CHECK_EQ(loadError(R"(<Window><CenteredPanel maxWidth="3" /></Window>)"),
             std::string("line 1, column 9: unknown attribute 'maxWidth' on <CenteredPanel> (attribute names are lowercase: 'maxwidth')"));
    CHECK_EQ(loadError(R"(<Window><CenteredPanel maxwidth="-3" /></Window>)"),
             std::string("line 1, column 9: invalid maxwidth=\"-3\" on <CenteredPanel>: expected a whole number, 0 or more"));
    CHECK_EQ(loadError(R"(<Window><CenteredPanel mode="stretch" /></Window>)"),
             std::string("line 1, column 9: invalid mode=\"stretch\" on <CenteredPanel>: expected 'none', 'fill' or 'fit'"));
    CHECK_EQ(loadError(R"(<Window><CenteredPanel halign="middle" /></Window>)"),
             std::string("line 1, column 9: invalid halign=\"middle\" on <CenteredPanel>: expected 'left', 'center', 'right' or 'stretch'"));
    CHECK_EQ(loadError(R"(<Window><StackPanel><CenteredPanel id="a" /><Label id="a" /></StackPanel></Window>)"),
             std::string("line 1, column 45: id 'a' is used more than once"));

    // A leaf element takes only a context menu
    UIFactory::registerElement("Chart", [] { return std::make_unique<Widget>(); }, ElementContent::None);
    const Registered chart{"Chart"};
    CHECK_EQ(loadError(R"(<Window><Chart><ContextMenu><MenuItem header="Copy" /></ContextMenu></Chart></Window>)"),
             std::string("none"));
    CHECK_EQ(loadError(R"(<Window><Chart><Label /></Chart></Window>)"),
             std::string("line 1, column 16: <Chart> can't contain elements other than a <ContextMenu>, found <Label>"));

    // A check of its own
    UIFactory::registerElement("Gauge", {"value"}, [](const ElementAttributes& attrs) {
        if (attrs.has("value") && attrs.text("value") == "13") attrs.invalid("value", "a lucky number");
        return std::make_unique<Widget>();
    });
    const Registered gauge{"Gauge"};
    CHECK_EQ(loadError(R"(<Window><Gauge value="13" /></Window>)"),
             std::string("line 1, column 9: invalid value=\"13\" on <Gauge>: expected a lucky number"));

    // No widget
    UIFactory::registerElement("Nothing", []() -> std::unique_ptr<Widget> { return nullptr; });
    const Registered nothing{"Nothing"};
    CHECK_EQ(loadError(R"(<Window><Nothing /></Window>)"),
             std::string("line 1, column 9: the function registered for <Nothing> returned no widget"));
}

TEST_CASE(custom_elements_read_attributes_like_built_in_ones) {
    struct Read {
        bool flag;
        int size;
        double decimal;
        velo::Thickness thickness;
        std::optional<SDL_Color> color, missing;
        std::string text;
    } read{};
    UIFactory::registerElement("Probe", {"on", "length", "ratio", "inset", "tint", "label"},
                               [&](const ElementAttributes& attrs) {
                                   read = {attrs.flag("on", false),
                                           attrs.size("length", 7),
                                           attrs.decimal("ratio", 0, 0, 1),
                                           attrs.thickness("inset", {}),
                                           attrs.color("tint"),
                                           attrs.color("missing"),
                                           attrs.text("label", "default")};
                                   return std::make_unique<Widget>();
                               });
    const Registered registered{"Probe"};
    UIFactory::loadFromMarkup(
        R"(<Window><Probe on=" TRUE " length="auto" ratio="0.25" inset="1,2" tint="#102030" label=" x " /></Window>)");
    CHECK(read.flag);
    CHECK_EQ(read.size, 0);
    CHECK_EQ(read.decimal, 0.25);
    CHECK_EQ(read.thickness.left, 1);
    CHECK_EQ(read.thickness.top, 2);
    CHECK(read.color && read.color->r == 0x10 && read.color->b == 0x30);
    CHECK(!read.missing);
    CHECK_EQ(read.text, std::string(" x ")); // As written

    UIFactory::loadFromMarkup(R"(<Window><Probe /></Window>)");
    CHECK(!read.flag);
    CHECK_EQ(read.size, 7);
    CHECK_EQ(read.text, std::string("default"));
    CHECK_EQ(loadError(R"(<Window><Probe ratio="2" /></Window>)"),
             std::string("line 1, column 9: invalid ratio=\"2\" on <Probe>: expected a number, 0 or more, up to 1"));
}

TEST_CASE(registering_elements_checks_the_name) {
    CHECK_EQ(registerError("StackPanel"), std::string("registerElement: <StackPanel> is a built-in element"));
    CHECK_EQ(registerError("TabItem"), std::string("registerElement: <TabItem> is a built-in element"));
    CHECK_EQ(registerError("Window"), std::string("registerElement: <Window> is a built-in element"));
    CHECK_EQ(registerError(""), std::string("registerElement: '' isn't an element name: use letters, digits, '_' and '-'"));
    CHECK_EQ(registerError("My Panel"),
             std::string("registerElement: 'My Panel' isn't an element name: use letters, digits, '_' and '-'"));
    CHECK_EQ(registerError("my-panel_2"), std::string("none"));

    const Registered registered = registerCenteredPanel();
    CHECK_EQ(registerError("CenteredPanel"), std::string("registerElement: <CenteredPanel> is already registered"));

    bool threw = false;
    try {
        UIFactory::registerElement("Empty", std::function<std::unique_ptr<Widget>()>());
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
}

TEST_CASE(unregistered_elements_are_unknown_again) {
    const Registered registered = registerCenteredPanel("Temporary");
    CHECK_EQ(loadError(R"(<Window><Temporary /></Window>)"), std::string("none"));
    CHECK(UIFactory::unregisterElement("Temporary"));
    CHECK(!UIFactory::unregisterElement("Temporary"));
    CHECK_EQ(loadError(R"(<Window><Temporary /></Window>)"), std::string("line 1, column 9: unknown element <Temporary>"));
}

TEST_CASE(clear_bounds_empties_a_child_and_everything_inside_it) {
    UIFactory::registerElement("Pages", [] { return std::make_unique<Pages>(); });
    const Registered registered{"Pages"};
    auto doc = UIFactory::loadFromMarkup(R"(
        <Window>
            <Pages id="pages">
                <StackPanel id="one"><Button id="a" /></StackPanel>
                <StackPanel id="two"><StackPanel><Button id="b" /></StackPanel></StackPanel>
            </Pages>
        </Window>)");
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK(!empty(doc.getById<Widget>("a")->bounds));
    CHECK(empty(doc.getById<Widget>("two")->bounds));
    CHECK(empty(doc.getById<Widget>("b")->bounds));

    doc.getById<Pages>("pages")->setShown(1);
    velo::layoutTree(*doc.root, {0, 0, 400, 300}, fakeText());
    CHECK(empty(doc.getById<Widget>("one")->bounds));
    CHECK(empty(doc.getById<Widget>("a")->bounds));
    CHECK(!empty(doc.getById<Widget>("b")->bounds));
}

TEST_CASE(a_window_finds_and_clicks_widgets_in_custom_elements) {
    UIFactory::registerElement("Pages", [] { return std::make_unique<Pages>(); });
    const Registered registered{"Pages"};
    sdltest::AppFixture f;
    velo::Window& window = f.app.createWindow(R"(
        <Window width="300" height="200">
            <Pages id="pages">
                <Button id="a" text="A" halign="left" valign="top" />
                <Button id="b" text="B" halign="left" valign="top" />
            </Pages>
        </Window>)");
    int a = 0, b = 0;
    window.getById<velo::Button>("a")->onClick = [&] { ++a; };
    window.getById<velo::Button>("b")->onClick = [&] { ++b; };
    f.app.processEvents();

    const SDL_Rect where = window.getById<Widget>("a")->bounds; // Where b also goes
    sdltest::click(window, where.x + where.w / 2, where.y + where.h / 2);
    f.app.processEvents();
    CHECK_EQ(a, 1);
    CHECK_EQ(b, 0);

    window.getById<Pages>("pages")->setShown(1);
    f.app.processEvents();
    sdltest::click(window, where.x + where.w / 2, where.y + where.h / 2);
    f.app.processEvents();
    CHECK_EQ(a, 1);
    CHECK_EQ(b, 1);
}
