#include <velo/Document.h>
#include <velo/Widgets.h>

#include <check.h>

#include <string>

using velo::Button;
using velo::Label;
using velo::StackPanel;
using velo::UIFactory;

namespace {

constexpr const char* kMarkup = R"xaml(
    <Window title="VeloUI - System Diagnostics" width="440" height="230" bg="#202122">
        <StackPanel id="root" padding="28" spacing="16">
            <Label id="lblTitle" text="VeloUI Telemetry Engine" color="#F4F4F5" />
            <Label id="lblStatus" text="Status: Idle" color="#A1A1AA" />
            <Button id="btnAction" text="Run Diagnostic" width="165" height="40" />
        </StackPanel>
    </Window>
)xaml";

bool sameRect(const SDL_Rect& r, int x, int y, int w, int h) {
    return r.x == x && r.y == y && r.w == w && r.h == h;
}

} // namespace

TEST_CASE(window_attributes_populate_document) {
    auto doc = UIFactory::loadFromMarkup(kMarkup);
    CHECK_EQ(doc.title, std::string("VeloUI - System Diagnostics"));
    CHECK_EQ(doc.width, 440);
    CHECK_EQ(doc.height, 230);
    CHECK(doc.bgColor.has_value());
    if (doc.bgColor) {
        CHECK_EQ(int(doc.bgColor->r), 0x20);
        CHECK_EQ(int(doc.bgColor->g), 0x21);
        CHECK_EQ(int(doc.bgColor->b), 0x22);
    }
    CHECK(doc.root != nullptr);
}

TEST_CASE(colors_left_out_of_markup_come_from_the_theme) {
    auto doc = UIFactory::loadFromMarkup(R"(
        <Window>
            <StackPanel>
                <Label id="primary" text="a" />
                <Label id="secondary" text="b" color="Secondary" />
                <Label id="fixed" text="c" color="#102030" />
                <Label id="invalid" text="d" color="#12" />
            </StackPanel>
        </Window>)");
    CHECK(!doc.bgColor.has_value());

    auto same = [](SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; };
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark()}) {
        CHECK(same(doc.getById<Label>("primary")->colorIn(theme), theme.textPrimary));
        CHECK(same(doc.getById<Label>("secondary")->colorIn(theme), theme.textSecondary));
        CHECK(same(doc.getById<Label>("fixed")->colorIn(theme), SDL_Color{0x10, 0x20, 0x30, 255}));
        CHECK(same(doc.getById<Label>("invalid")->colorIn(theme), theme.textPrimary));
    }
}

TEST_CASE(get_by_id_is_type_checked) {
    auto doc = UIFactory::loadFromMarkup(kMarkup);
    CHECK(doc.getById<StackPanel>("root") != nullptr);
    CHECK(doc.getById<Label>("lblStatus") != nullptr);
    CHECK(doc.getById<Button>("btnAction") != nullptr);
    CHECK(doc.getById<Button>("lblStatus") == nullptr); // wrong type
    CHECK(doc.getById<Label>("nope") == nullptr);       // unknown id

    auto* label = doc.getById<Label>("lblStatus");
    if (label) CHECK_EQ(label->getText(), std::string("Status: Idle"));
}

TEST_CASE(window_renderer_attribute) {
    using velo::RenderBackend;
    auto parse = [](const char* markup) { return UIFactory::loadFromMarkup(markup).renderer; };
    CHECK(parse(R"(<Window><StackPanel /></Window>)") == RenderBackend::Default);
    CHECK(parse(R"(<Window renderer="software"><StackPanel /></Window>)") == RenderBackend::Software);
    CHECK(parse(R"(<Window renderer="Software"><StackPanel /></Window>)") == RenderBackend::Software);
    CHECK(parse(R"(<Window renderer="hardware"><StackPanel /></Window>)") == RenderBackend::Hardware);
    CHECK(parse(R"(<Window renderer="bogus"><StackPanel /></Window>)") == RenderBackend::Default);
}

TEST_CASE(window_size_auto_and_resizable_attributes) {
    auto defaults = UIFactory::loadFromMarkup(R"(<Window><StackPanel /></Window>)");
    CHECK_EQ(defaults.width, 420);
    CHECK_EQ(defaults.height, 250);
    CHECK(defaults.resizable);

    auto fitted = UIFactory::loadFromMarkup(R"(<Window width="auto" height="Auto" resizable="false"><StackPanel /></Window>)");
    CHECK_EQ(fitted.width, 0); // Sized to the content when the window is created
    CHECK_EQ(fitted.height, 0);
    CHECK(!fitted.resizable);
}

TEST_CASE(non_window_root_yields_empty_document) {
    auto doc = UIFactory::loadFromMarkup(R"(<StackPanel><Label text="x" /></StackPanel>)");
    CHECK(doc.root == nullptr);
    CHECK(doc.idRegistry.empty());
}

TEST_CASE(button_defaults_when_size_omitted) {
    auto doc = UIFactory::loadFromMarkup(R"(<Window><StackPanel><Button id="b" /></StackPanel></Window>)");
    auto* button = doc.getById<Button>("b");
    CHECK(button != nullptr);
    if (button) {
        CHECK_EQ(button->width, 150);
        CHECK_EQ(button->height, 38);
    }
}

TEST_CASE(stack_panel_lays_out_children_vertically) {
    auto doc = UIFactory::loadFromMarkup(kMarkup);
    velo::layoutTree(*doc.root, {0, 0, 440, 230}, velo::LayoutContext{});

    // padding 28, spacing 16, label height 26, content width 440 - 2*28 = 384
    CHECK(sameRect(doc.getById<Label>("lblTitle")->bounds, 28, 28, 384, 26));
    CHECK(sameRect(doc.getById<Label>("lblStatus")->bounds, 28, 70, 384, 26));
    CHECK(sameRect(doc.getById<Button>("btnAction")->bounds, 28, 112, 165, 40));
}
