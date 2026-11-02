// Border: its markup attributes, the space its padding and border take, what
// it draws, and that it covers the widgets under it only with a background.
// Text is measured with a fake font (8 px per character, 20 px tall), so
// labels are 8*len wide and Label::kMinHeight (26) tall.
#include <velo/Border.h>
#include <velo/Document.h>
#include <velo/Grid.h>
#include <velo/Widgets.h>

#include <check.h>

#include <string>
#include <string_view>

using velo::Border;
using velo::UIDocument;
using velo::UIFactory;

namespace {

velo::LayoutContext fakeText(float scale = 1.0f) {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    ctx.scale       = scale;
    return ctx;
}

UIDocument load(std::string_view markup) { return UIFactory::loadFromMarkup(markup); }

void layout(UIDocument& doc, int w, int h, float scale = 1.0f) {
    velo::layoutTree(*doc.root, {0, 0, w, h}, fakeText(scale));
}

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

std::string rectOf(const UIDocument& doc, const std::string& id) {
    auto* widget = doc.getById<velo::Widget>(id);
    return widget ? str(widget->bounds) : "missing";
}

std::string loadError(std::string_view markup) {
    try {
        UIFactory::loadFromMarkup(markup);
    } catch (const velo::MarkupError& error) {
        return error.what();
    }
    return "none";
}

std::string window(const std::string& content) {
    return "<Window title=\"Border\" width=\"300\" height=\"200\">\n" + content + "\n</Window>";
}

std::string rgba(SDL_Color c) {
    return std::to_string(c.r) + "," + std::to_string(c.g) + "," + std::to_string(c.b) + "," + std::to_string(c.a);
}

} // namespace

TEST_CASE(border_reads_its_attributes) {
    auto doc = load(window(R"(<Border id="card" background="card" borderbrush=" #20A0C0 " borderthickness="2"
                                      cornerradius="8" padding="12,6" />)"));
    auto* border = doc.getById<Border>("card");
    CHECK(border != nullptr);
    CHECK(border->background() == Border::Paint::card());
    CHECK(border->borderBrush() == Border::Paint::fixed({0x20, 0xA0, 0xC0, 255}));
    CHECK_EQ(border->borderThickness(), 2);
    CHECK_EQ(border->cornerRadius(), 8);
    CHECK(border->padding() == (velo::Thickness{12, 6, 12, 6}));
    CHECK(!border->seeThrough()); // It has a background
}

TEST_CASE(border_draws_nothing_by_default) {
    auto doc     = load(window(R"(<Border id="b" />)"));
    auto* border = doc.getById<Border>("b");
    CHECK(border->background() == Border::Paint::none());
    CHECK(border->borderBrush() == Border::Paint::none());
    CHECK_EQ(border->borderThickness(), 1);
    CHECK_EQ(border->cornerRadius(), 0);
    CHECK(border->padding() == velo::Thickness{});
    CHECK(border->seeThrough());

    // Keywords are case-insensitive
    auto upper = load(window(R"(<Border id="b" background="CARD" borderbrush="None" />)"));
    CHECK(upper.getById<Border>("b")->background() == Border::Paint::card());
    CHECK(upper.getById<Border>("b")->borderBrush() == Border::Paint::none());
}

TEST_CASE(border_sizes_to_content_plus_padding_and_border) {
    auto doc = load(window(R"(
        <Grid>
            <Border id="card" borderbrush="card" borderthickness="2" padding="8,4" halign="left" valign="top" margin="10">
                <Label id="text" text="Search" />
            </Border>
        </Grid>)"));
    layout(doc, 300, 200);
    // Label 48x26; 8 + 2 across on each side, 4 + 2 down
    CHECK_EQ(rectOf(doc, "card"), std::string("10,10 68x38"));
    CHECK_EQ(rectOf(doc, "text"), std::string("20,16 48x26"));
}

TEST_CASE(border_takes_no_space_without_a_color) {
    auto doc = load(window(R"(
        <Grid>
            <Border id="card" borderthickness="5" padding="3" halign="left" valign="top">
                <Label id="text" text="Hi" />
            </Border>
        </Grid>)"));
    layout(doc, 300, 200);
    CHECK_EQ(rectOf(doc, "card"), std::string("0,0 22x32"));
    CHECK_EQ(rectOf(doc, "text"), std::string("3,3 16x26"));

    // Giving it a color lays out again with the border's room
    auto* border = doc.getById<Border>("card");
    border->setBorderBrush(SDL_Color{0, 0, 0, 255});
    layout(doc, 300, 200);
    CHECK_EQ(rectOf(doc, "card"), std::string("0,0 32x42"));
    CHECK_EQ(rectOf(doc, "text"), std::string("8,8 16x26"));
}

TEST_CASE(border_stretches_its_content_over_the_inside) {
    auto doc = load(window(R"(
        <Border id="card" background="#FFFFFF" borderbrush="#000000" padding="10,4,6,2">
            <Label id="a" text="Find" />
            <Label id="b" text="X" halign="right" />
        </Border>)"));
    layout(doc, 300, 200);
    CHECK_EQ(rectOf(doc, "card"), std::string("0,0 300x200"));
    CHECK_EQ(rectOf(doc, "a"), std::string("11,5 282x192")); // Inside the 1 px border and the padding
    CHECK_EQ(rectOf(doc, "b"), std::string("285,5 8x192"));  // Several children lie on top of each other
}

TEST_CASE(border_scales_its_padding_and_border) {
    auto doc = load(window(R"(
        <Grid>
            <Border id="card" borderbrush="card" borderthickness="2" padding="4" halign="left" valign="top">
                <Label id="text" text="Hi" width="20" height="20" />
            </Border>
        </Grid>)"));
    layout(doc, 300, 200, 1.5f);
    // 20 -> 30; 4 -> 6 and 2 -> 3 on each side
    CHECK_EQ(rectOf(doc, "card"), std::string("0,0 48x48"));
    CHECK_EQ(rectOf(doc, "text"), std::string("9,9 30x30"));
}

TEST_CASE(border_markup_errors) {
    CHECK_EQ(loadError(window(R"(<Border background="white" />)")),
             std::string("line 2, column 1: invalid background=\"white\" on <Border>: expected 'none', 'card' or a "
                         "color as #RRGGBB"));
    CHECK_EQ(loadError(window(R"(<Border borderbrush="#12345" />)")),
             std::string("line 2, column 1: invalid borderbrush=\"#12345\" on <Border>: expected 'none', 'card' or "
                         "a color as #RRGGBB"));
    CHECK_EQ(loadError(window(R"(<Border padding="4,-2" />)")),
             std::string("line 2, column 1: invalid padding=\"4,-2\" on <Border>: expected whole numbers, 0 or more"));
    CHECK(loadError(window(R"(<Border borderthickness="-1" />)")).find("invalid borderthickness") != std::string::npos);
    CHECK(loadError(window(R"(<Border cornerradius="big" />)")).find("invalid cornerradius") != std::string::npos);
    CHECK(loadError(window(R"(<Border borderBrush="#000000" />)")).find("unknown attribute 'borderBrush'") !=
          std::string::npos);
}

TEST_CASE(border_covers_the_widgets_under_it_only_with_a_background) {
    auto doc = load(window(R"(
        <Grid id="cell">
            <Button id="under" text="Under" width="300" height="200" />
            <Border id="card" halign="left" valign="top" width="100" height="50" />
        </Grid>)"));
    layout(doc, 300, 200);
    auto* cell   = doc.getById<velo::Grid>("cell");
    auto* border = doc.getById<Border>("card");
    auto* under  = doc.getById<velo::Widget>("under");

    CHECK(cell->topChildAt(20, 20) == under); // No background: see-through
    border->setBorderBrush(Border::Paint::card());
    CHECK(cell->topChildAt(20, 20) == under);
    border->setBackground(Border::Paint::card());
    CHECK(cell->topChildAt(20, 20) == border);
    CHECK(cell->topChildAt(200, 100) == under); // Outside it
}

TEST_CASE(border_draws_its_background_and_border) {
    SDL_Surface* surface = SDL_CreateSurface(20, 12, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(surface);
    CHECK(renderer != nullptr);
    if (!renderer) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    velo::RenderContext ctx;
    ctx.renderer = renderer;
    const SDL_Color behind = {10, 20, 30, 255};
    auto pixel = [&](int x, int y) {
        SDL_Color c{};
        SDL_ReadSurfacePixel(surface, x, y, &c.r, &c.g, &c.b, &c.a);
        return c;
    };
    auto draw = [&](Border& border) {
        SDL_SetRenderDrawColor(renderer, behind.r, behind.g, behind.b, behind.a);
        SDL_RenderClear(renderer);
        velo::layoutTree(border, {0, 0, 20, 12}, fakeText());
        border.render(ctx);
        SDL_RenderPresent(renderer);
    };

    // Fixed colors: a 2 px border inside the bounds, over the background
    Border border;
    border.setBackground(SDL_Color{200, 0, 0, 255});
    border.setBorderBrush(SDL_Color{0, 0, 200, 255});
    border.setBorderThickness(2);
    draw(border);
    CHECK_EQ(rgba(pixel(0, 0)), rgba(SDL_Color{0, 0, 200, 255}));
    CHECK_EQ(rgba(pixel(1, 6)), rgba(SDL_Color{0, 0, 200, 255}));
    CHECK_EQ(rgba(pixel(2, 6)), rgba(SDL_Color{200, 0, 0, 255}));
    CHECK_EQ(rgba(pixel(10, 6)), rgba(SDL_Color{200, 0, 0, 255}));

    // The theme's card colors: the translucent border over the background
    const velo::Theme theme = velo::Theme::light();
    border.setBackground(Border::Paint::card());
    border.setBorderBrush(Border::Paint::card());
    border.setBorderThickness(1);
    draw(border);
    CHECK_EQ(rgba(pixel(10, 6)), rgba(theme.cardBg));
    const SDL_Color edge = pixel(10, 0);
    CHECK(edge.r < theme.cardBg.r && edge.r > 200); // Darker than the card, but faint

    // Rounded corners leave what is behind them
    border.setCornerRadius(5);
    draw(border);
    CHECK_EQ(rgba(pixel(0, 0)), rgba(behind));
    CHECK_EQ(rgba(pixel(10, 6)), rgba(theme.cardBg));

    // No background: only the border is drawn
    border.setBackground(Border::Paint::none());
    border.setBorderBrush(SDL_Color{0, 0, 200, 255});
    border.setCornerRadius(0);
    draw(border);
    CHECK_EQ(rgba(pixel(0, 6)), rgba(SDL_Color{0, 0, 200, 255}));
    CHECK_EQ(rgba(pixel(10, 6)), rgba(behind));

    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
}
