// Two-pass layout: alignment, horizontal StackPanel and Grid.
// Text is measured with a fake font (8 px per character, 20 px tall), so
// labels are 8*len wide and Label::kMinHeight (26) tall.
#include <velo/Document.h>
#include <velo/Grid.h>
#include <velo/Widgets.h>

#include <check.h>

#include <string>
#include <vector>

using velo::Align;
using velo::Grid;
using velo::GridLength;
using velo::Label;
using velo::UIDocument;

namespace {

velo::LayoutContext fakeText() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    return ctx;
}

UIDocument load(const char* markup) { return velo::UIFactory::loadFromMarkup(markup); }

void layout(UIDocument& doc, int w, int h) { velo::layoutTree(*doc.root, {0, 0, w, h}, fakeText()); }

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

std::string rectOf(const UIDocument& doc, const std::string& id) {
    auto* widget = doc.getById<velo::Widget>(id);
    return widget ? str(widget->bounds) : "missing";
}

std::string str(const std::vector<int>& v) {
    std::string s;
    for (int x : v) s += (s.empty() ? "" : ",") + std::to_string(x);
    return s;
}

} // namespace

// --- Alignment ---

TEST_CASE(min_size_raises_desired_size) {
    auto doc = load(R"(
        <Window><StackPanel padding="0" spacing="0">
            <Button id="small" text="OK" width="auto" height="auto" minwidth="88" halign="left" />
            <Button id="large" text="A much longer caption" width="auto" minwidth="88" halign="left" />
            <Label id="tall" text="Hi" minheight="40" halign="left" />
        </StackPanel></Window>)");
    layout(doc, 400, 300);
    CHECK_EQ(rectOf(doc, "small"), std::string("0,0 88x38"));   // Text + padding is only 48 wide
    CHECK_EQ(rectOf(doc, "large"), std::string("0,38 200x38")); // 21 chars * 8 + 32 > 88
    CHECK_EQ(rectOf(doc, "tall"), std::string("0,76 16x40"));
}

TEST_CASE(label_halign_center_left_right_and_stretch) {
    auto doc = load(R"(
        <Window><StackPanel padding="20" spacing="0">
            <Label id="c" text="Hello" halign="center" />
            <Label id="l" text="Hello" halign="left" />
            <Label id="r" text="Hello" halign="right" />
            <Label id="s" text="Hello" />
        </StackPanel></Window>)");
    layout(doc, 400, 300);

    // Content width 360, "Hello" is 40 px wide
    CHECK_EQ(rectOf(doc, "c"), std::string("180,20 40x26"));
    CHECK_EQ(rectOf(doc, "l"), std::string("20,46 40x26"));
    CHECK_EQ(rectOf(doc, "r"), std::string("340,72 40x26"));
    CHECK_EQ(rectOf(doc, "s"), std::string("20,98 360x26"));
}

TEST_CASE(british_spelling_and_case_are_accepted) {
    auto doc = load(R"(<Window><StackPanel><Label id="a" halign="Centre" valign="BOTTOM" /></StackPanel></Window>)");
    auto* label = doc.getById<Label>("a");
    CHECK(label->hAlign() == Align::Center);
    CHECK(label->vAlign() == Align::End);
}

TEST_CASE(button_with_explicit_width_centers_or_starts) {
    auto doc = load(R"(
        <Window><StackPanel padding="20" spacing="0">
            <Button id="c" text="Go" width="100" height="30" halign="center" />
            <Button id="d" text="Go" width="100" height="30" />
        </StackPanel></Window>)");
    layout(doc, 400, 300);

    CHECK_EQ(rectOf(doc, "c"), std::string("150,20 100x30"));
    CHECK_EQ(rectOf(doc, "d"), std::string("20,50 100x30")); // Stretch + explicit width = start
}

TEST_CASE(auto_sized_button_fits_its_text) {
    auto doc = load(R"(<Window><StackPanel padding="0"><Button id="b" text="Go" width="auto" height="auto" halign="left" /></StackPanel></Window>)");
    layout(doc, 400, 300);
    CHECK_EQ(rectOf(doc, "b"), std::string("0,0 48x38")); // 16 px text + 2 * 16 padding, min height 38
}

TEST_CASE(root_panel_centers_in_window) {
    auto doc = load(R"(
        <Window><StackPanel id="p" padding="10" halign="center" valign="center">
            <Label id="a" text="Hi" />
        </StackPanel></Window>)");
    layout(doc, 200, 100);

    // Desired 16+20 x 26+20 = 36x46
    CHECK_EQ(rectOf(doc, "p"), std::string("82,27 36x46"));
    CHECK_EQ(rectOf(doc, "a"), std::string("92,37 16x26"));
}

TEST_CASE(stretched_label_tracks_window_width) {
    // Regression: layout used to treat the first computed width as the preferred size
    auto doc = load(R"(<Window><StackPanel padding="20"><Label id="a" text="x" /></StackPanel></Window>)");
    layout(doc, 400, 100);
    CHECK_EQ(rectOf(doc, "a"), std::string("20,20 360x26"));
    layout(doc, 200, 100);
    CHECK_EQ(rectOf(doc, "a"), std::string("20,20 160x26"));
}

TEST_CASE(centered_label_recenters_after_text_change) {
    auto doc = load(R"(<Window><StackPanel padding="0"><Label id="a" text="ab" halign="center" /></StackPanel></Window>)");
    layout(doc, 100, 100);
    CHECK_EQ(rectOf(doc, "a"), std::string("42,0 16x26"));

    doc.getById<Label>("a")->setText("abcdef");
    layout(doc, 100, 100);
    CHECK_EQ(rectOf(doc, "a"), std::string("26,0 48x26"));
}

// --- Horizontal StackPanel ---

TEST_CASE(horizontal_stack_places_children_left_to_right) {
    auto doc = load(R"(
        <Window><StackPanel orientation="horizontal" padding="10" spacing="5">
            <Label id="a" text="ab" />
            <Button id="b" width="60" height="30" />
            <Button id="c" width="60" height="30" valign="center" />
            <Label id="d" text="abcd" />
        </StackPanel></Window>)");
    layout(doc, 300, 100);

    // Content height 80: stretched labels fill it, the explicit-height button starts at the top
    CHECK_EQ(rectOf(doc, "a"), std::string("10,10 16x80"));
    CHECK_EQ(rectOf(doc, "b"), std::string("31,10 60x30"));
    CHECK_EQ(rectOf(doc, "c"), std::string("96,35 60x30"));
    CHECK_EQ(rectOf(doc, "d"), std::string("161,10 32x80"));
}

TEST_CASE(horizontal_stack_desired_size) {
    auto doc = load(R"(
        <Window><StackPanel orientation="Horizontal" padding="10" spacing="5">
            <Label text="ab" />
            <Button width="60" height="30" />
            <Label text="abcd" />
        </StackPanel></Window>)");
    SDL_Point size = doc.root->measure(fakeText());
    CHECK_EQ(size.x, 16 + 60 + 32 + 2 * 5 + 2 * 10);
    CHECK_EQ(size.y, 30 + 2 * 10);
}

TEST_CASE(centered_button_row_inside_vertical_stack) {
    auto doc = load(R"(
        <Window><StackPanel padding="0" spacing="0">
            <StackPanel id="row" orientation="horizontal" padding="0" spacing="10" halign="center">
                <Button id="ok" width="50" height="30" />
                <Button id="cancel" width="50" height="30" />
            </StackPanel>
        </StackPanel></Window>)");
    layout(doc, 300, 200);

    CHECK_EQ(rectOf(doc, "row"), std::string("95,0 110x30"));
    CHECK_EQ(rectOf(doc, "ok"), std::string("95,0 50x30"));
    CHECK_EQ(rectOf(doc, "cancel"), std::string("155,0 50x30"));
}

// --- Grid ---

TEST_CASE(parse_grid_lengths) {
    auto parsed = velo::parseGridLengths(" auto, 120 ,*, 2*, 1.5* ");
    CHECK(parsed.has_value());
    if (!parsed) return;
    const auto& tracks = *parsed;
    CHECK_EQ(tracks.size(), size_t{5});
    if (tracks.size() != 5) return;
    CHECK(tracks[0].unit == GridLength::Unit::Auto);
    CHECK(tracks[1].unit == GridLength::Unit::Pixel);
    CHECK_EQ(tracks[1].value, 120.0f);
    CHECK(tracks[2].unit == GridLength::Unit::Star);
    CHECK_EQ(tracks[2].value, 1.0f);
    CHECK_EQ(tracks[3].value, 2.0f);
    CHECK_EQ(tracks[4].value, 1.5f);

    CHECK(velo::parseGridLengths("")->empty());
    CHECK(velo::parseGridLengths("AUTO")->at(0).unit == GridLength::Unit::Auto);

    // Any entry that doesn't parse, or is negative, fails the whole list
    for (const char* bad : {"auto, junk", "*,,*", "-10", "-2*", "2**", "12px", "nan", "inf*"}) {
        CHECK(!velo::parseGridLengths(bad).has_value());
    }
}

TEST_CASE(grid_resolves_fixed_auto_and_weighted_star_columns) {
    auto doc = load(R"(
        <Window><Grid id="g" columns="100,auto,*,2*" rows="auto">
            <Label text="abcd" column="1" />
        </Grid></Window>)");
    layout(doc, 500, 100);

    // 500 - 100 - 32 = 368 left: * gets 122, 2* gets 245 + 1 px rounding leftover
    CHECK_EQ(str(doc.getById<Grid>("g")->columnSizes()), std::string("100,32,122,246"));
    CHECK_EQ(str(doc.getById<Grid>("g")->rowSizes()), std::string("26"));
}

TEST_CASE(grid_places_children_with_padding_and_spacing) {
    auto doc = load(R"(
        <Window><Grid columns="*,*" rows="auto,auto" padding="10" spacing="5">
            <Label id="a" text="a" />
            <Label id="b" text="b" column="1" />
            <Label id="c" text="c" row="1" />
            <Label id="d" text="d" row="1" column="1" />
        </Grid></Window>)");
    layout(doc, 210, 200);

    // Content width 210 - 20 - 5 = 185 -> 92 + 93
    CHECK_EQ(rectOf(doc, "a"), std::string("10,10 92x26"));
    CHECK_EQ(rectOf(doc, "b"), std::string("107,10 93x26"));
    CHECK_EQ(rectOf(doc, "c"), std::string("10,41 92x26"));
    CHECK_EQ(rectOf(doc, "d"), std::string("107,41 93x26"));
}

TEST_CASE(grid_spans_cover_tracks_and_spacing) {
    auto doc = load(R"(
        <Window><Grid columns="*,*" rows="40,*" padding="10" spacing="5">
            <Label id="header" text="x" columnspan="2" />
            <Label id="side" text="y" row="1" rowspan="5" />
        </Grid></Window>)");
    layout(doc, 210, 200);

    CHECK_EQ(rectOf(doc, "header"), std::string("10,10 190x40"));
    // Row span clamped to the 2 rows: second row gets 200 - 20 - 5 - 40 = 135
    CHECK_EQ(rectOf(doc, "side"), std::string("10,55 92x135"));
}

TEST_CASE(grid_child_alignment_within_cell) {
    auto doc = load(R"(
        <Window><Grid columns="100" rows="100">
            <Button id="b" width="40" height="20" halign="center" valign="center" />
            <Label id="l" text="ab" halign="right" valign="bottom" />
        </Grid></Window>)");
    layout(doc, 100, 100);

    CHECK_EQ(rectOf(doc, "b"), std::string("30,40 40x20"));
    CHECK_EQ(rectOf(doc, "l"), std::string("84,74 16x26"));
}

TEST_CASE(grid_spanning_child_grows_last_auto_track) {
    auto doc = load(R"(
        <Window><Grid id="g" columns="auto,auto" rows="auto" spacing="4" halign="left">
            <Label text="ab" />
            <Label text="a" column="1" />
            <Label text="abcdefghij" columnspan="2" />
        </Grid></Window>)");
    layout(doc, 500, 100);

    // Span needs 80 but has 16 + 4 + 8 = 28: the last auto column grows by 52
    CHECK_EQ(str(doc.getById<Grid>("g")->columnSizes()), std::string("16,60"));
}

TEST_CASE(grid_star_rows_share_what_auto_rows_in_star_columns_leave) {
    // Records the space it was last measured in
    class Probe : public velo::Widget {
    public:
        SDL_Point space = {0, 0};

    protected:
        SDL_Point measureContent(const velo::LayoutContext&, SDL_Point available) override {
            space = available;
            return {10, 10};
        }
    };
    auto add = [](UIDocument& doc, int row, int column) {
        auto probe = std::make_unique<Probe>();
        Probe* p   = probe.get();
        p->setCell({row, column});
        doc.root->addChild(std::move(probe));
        return p;
    };

    // No columns: one star column, so the bottom bar is in a star track too
    auto page    = load(R"(<Window><Grid rows="*,auto"><Button row="1" height="40" /></Grid></Window>)");
    Probe* inner = add(page, 0, 0);
    layout(page, 300, 200);
    CHECK_EQ(inner->space.y, 160);
    CHECK_EQ(inner->space.x, 300);

    // An auto column's child in the star row is measured before the columns
    // are shared out, and again once the bar in the star column has sized
    // the auto row
    auto both     = load(R"(<Window><Grid columns="auto,*" rows="*,auto"><Button row="1" column="1" height="40" /></Grid></Window>)");
    Probe* side   = add(both, 0, 0);
    Probe* corner = add(both, 0, 1);
    layout(both, 300, 200);
    CHECK_EQ(side->space.y, 160);
    CHECK_EQ(corner->space.y, 160);
    CHECK_EQ(corner->space.x, 290);
}

TEST_CASE(grid_clamps_out_of_range_cells) {
    auto doc = load(R"(
        <Window><Grid columns="50,50" rows="50,50">
            <Label id="a" text="a" />
        </Grid></Window>)");
    doc.getById<Label>("a")->setCell({5, -1}); // Past the last row, and a column markup can't give
    layout(doc, 100, 100);
    CHECK_EQ(rectOf(doc, "a"), std::string("0,50 50x50"));
}

TEST_CASE(grid_desired_size_and_default_single_cell) {
    auto doc = load(R"(
        <Window><Grid columns="auto,50" rows="auto" padding="5" spacing="3">
            <Label text="abc" />
        </Grid></Window>)");
    SDL_Point size = doc.root->measure(fakeText());
    CHECK_EQ(size.x, 24 + 3 + 50 + 2 * 5);
    CHECK_EQ(size.y, 26 + 2 * 5);

    auto single = load(R"(<Window><Grid><Label id="a" text="abc" halign="center" valign="center" /></Grid></Window>)");
    layout(single, 100, 100);
    CHECK_EQ(rectOf(single, "a"), std::string("38,37 24x26"));
}

TEST_CASE(grid_markup_spacing_overrides) {
    auto doc   = load(R"(<Window><Grid id="g" spacing="4" rowspacing="9" padding="3" /></Window>)");
    auto* grid = doc.getById<Grid>("g");
    CHECK_EQ(grid->rowSpacing(), 9);
    CHECK_EQ(grid->columnSpacing(), 4);
    CHECK_EQ(grid->padding(), 3);
    CHECK(grid->rows().empty());
}
