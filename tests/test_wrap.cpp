// Word wrapping: WrappedText's line breaking, labels that wrap to the width
// their parent gives them (StackPanel, Grid, ScrollViewer, TabControl), and
// CachedText drawing the lines. Text is measured with a fake font (8 px per
// byte, 20 px tall) unless a test needs real fonts.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Grid.h>
#include <velo/ScrollViewer.h>
#include <velo/TabControl.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <initializer_list>
#include <memory>
#include <string>

using velo::Grid;
using velo::kUnbounded;
using velo::Label;
using velo::UIDocument;
using velo::WrappedText;
using namespace sdltest;

namespace {

velo::LayoutContext fakeText() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    return ctx;
}

UIDocument load(const char* markup) { return velo::UIFactory::loadFromMarkup(markup); }

void layout(UIDocument& doc, int w, int h) { velo::layoutTree(*doc.root, {0, 0, w, h}, fakeText()); }

std::string str(SDL_Point p) { return std::to_string(p.x) + "x" + std::to_string(p.y); }

std::string str(const SDL_Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

std::string rectOf(const UIDocument& doc, const std::string& id) {
    auto* widget = doc.getById<velo::Widget>(id);
    return widget ? str(widget->bounds) : "missing";
}

// The lines text breaks into at maxWidth, with the fake font
std::string wrap(const std::string& text, int maxWidth) {
    WrappedText wrapped;
    wrapped.measure(fakeText(), text, maxWidth);
    return wrapped.lines();
}

bool installed(const char* path) { return SDL_GetPathInfo(path, nullptr); }

// 25 characters: "the quick" and "brown fox" are 72 px, "jumps" 40 px
constexpr const char* kText = "the quick brown fox jumps";

} // namespace

// --- Breaking lines ---

TEST_CASE(wrap_breaks_between_words) {
    WrappedText wrapped;
    const SDL_Point size = wrapped.measure(fakeText(), kText, 80); // 10 characters
    CHECK_EQ(wrapped.lines(), std::string("the quick\nbrown fox\njumps"));
    CHECK_EQ(str(size), std::string("72x60")); // The longest line, three lines of 20 px
}

TEST_CASE(wrap_keeps_text_that_fits_on_one_line) {
    CHECK_EQ(wrap(kText, kUnbounded), std::string(kText));
    CHECK_EQ(wrap("abcd efgh", 72), std::string("abcd efgh")); // Exactly as wide
    CHECK_EQ(wrap("abcd efgh", 71), std::string("abcd\nefgh"));

    WrappedText wrapped;
    CHECK_EQ(str(wrapped.measure(fakeText(), kText, kUnbounded)), std::string("200x20"));
}

TEST_CASE(wrap_drops_the_spaces_at_a_break) {
    CHECK_EQ(wrap("one   two", 40), std::string("one\ntwo"));
    CHECK_EQ(wrap("  one two", 48), std::string("  one\ntwo")); // Leading spaces stay
}

TEST_CASE(wrap_breaks_a_word_too_long_for_a_line) {
    CHECK_EQ(wrap("abcdefghijkl", 40), std::string("abcde\nfghij\nkl"));
    CHECK_EQ(wrap("ab abcdefghij cd", 40), std::string("ab\nabcde\nfghij\ncd"));
    CHECK_EQ(wrap("abc", 0), std::string("a\nb\nc")); // At least one character a line
}

TEST_CASE(wrap_never_splits_a_utf8_character) {
    // "é" is two bytes, so 16 px with the fake font: one fits in 20 px, two don't
    CHECK_EQ(wrap("\xC3\xA9\xC3\xA9\xC3\xA9", 20), std::string("\xC3\xA9\n\xC3\xA9\n\xC3\xA9"));
}

TEST_CASE(wrap_starts_a_line_at_each_newline) {
    WrappedText wrapped;
    CHECK_EQ(str(wrapped.measure(fakeText(), "one\ntwo", kUnbounded)), std::string("24x40"));
    CHECK_EQ(wrapped.lines(), std::string("one\ntwo"));
    CHECK_EQ(wrap("one\r\ntwo", kUnbounded), std::string("one\ntwo"));
    CHECK_EQ(str(wrapped.measure(fakeText(), "a\n\nb", kUnbounded)), std::string("8x60")); // Empty lines count
    CHECK_EQ(str(wrapped.measure(fakeText(), "a\n", kUnbounded)), std::string("8x40"));

    // Each paragraph wraps on its own
    CHECK_EQ(wrap("aaa bbb\nccc", 32), std::string("aaa\nbbb\nccc"));
}

// --- Labels in panels ---

TEST_CASE(label_wraps_to_its_panels_width) {
    auto doc = load(R"(
        <Window><StackPanel padding="0" spacing="0">
            <Label id="stretched" wrap="true" text="the quick brown fox jumps" />
            <Label id="left" wrap="true" text="the quick brown fox jumps" halign="left" />
        </StackPanel></Window>)");
    layout(doc, 80, 300);
    CHECK_EQ(rectOf(doc, "stretched"), std::string("0,0 80x60"));
    CHECK_EQ(rectOf(doc, "left"), std::string("0,60 72x60")); // As wide as its longest line
    CHECK(doc.getById<Label>("left")->wraps());
}

TEST_CASE(label_without_wrap_stays_on_one_line) {
    auto doc = load(R"(
        <Window><StackPanel padding="0" spacing="0">
            <Label id="lbl" text="the quick brown fox jumps" halign="left" />
        </StackPanel></Window>)");
    layout(doc, 80, 300);
    CHECK_EQ(doc.getById<Label>("lbl")->desiredSize().x, 200); // Too wide for the panel...
    CHECK_EQ(rectOf(doc, "lbl"), std::string("0,0 80x26"));    // ...which cuts it off
    CHECK(!doc.getById<Label>("lbl")->wraps());
}

TEST_CASE(label_wraps_inside_padding_margin_and_its_own_width) {
    auto doc = load(R"(
        <Window><StackPanel padding="10" spacing="0">
            <Label id="margin" wrap="true" margin="5,0" text="the quick brown fox jumps" />
            <Label id="sized" wrap="true" width="80" text="the quick brown fox jumps" />
        </StackPanel></Window>)");
    layout(doc, 100, 300);
    // 100 less 2 * 10 padding and 2 * 5 margin leaves 70 px: "the", "quick"...
    CHECK_EQ(rectOf(doc, "margin"), std::string("15,10 70x100"));
    CHECK_EQ(rectOf(doc, "sized"), std::string("10,110 80x60"));
}

TEST_CASE(label_in_a_horizontal_panel_doesnt_wrap) {
    // Along a horizontal panel there is no limit to wrap to
    auto doc = load(R"(
        <Window><StackPanel orientation="horizontal" padding="0" spacing="0">
            <Label id="lbl" wrap="true" text="the quick brown fox jumps" />
        </StackPanel></Window>)");
    layout(doc, 80, 300);
    CHECK_EQ(doc.getById<Label>("lbl")->desiredSize().x, 200);
}

TEST_CASE(label_wraps_to_its_grid_columns) {
    auto doc = load(R"(
        <Window><Grid id="grid" columns="auto,*" rows="auto,*">
            <Label id="name" text="Name:" />
            <Label id="star" column="1" wrap="true" text="the quick brown fox jumps" />
        </Grid></Window>)");
    layout(doc, 120, 300);
    // The star column gets what the auto column (40 px) leaves
    CHECK_EQ(rectOf(doc, "star"), std::string("40,0 80x60"));
    CHECK_EQ(doc.getById<Grid>("grid")->rowSizes()[0], 60);

    // A fixed column limits its children even where the grid itself has no limit
    auto fixed = load(R"(
        <Window><StackPanel orientation="horizontal" padding="0">
            <Grid columns="80"><Label id="lbl" wrap="true" valign="top" text="the quick brown fox jumps" /></Grid>
        </StackPanel></Window>)");
    layout(fixed, 400, 300);
    CHECK_EQ(rectOf(fixed, "lbl"), std::string("0,0 80x60"));
}

TEST_CASE(label_wraps_beside_a_scroll_bar) {
    // At 100 px (12 characters) these are 3 lines, 60 px; at the 88 px beside
    // the vertical bar (11 characters), 6 lines
    auto doc = load(R"(
        <Window><ScrollViewer id="viewer">
            <Label id="lbl" wrap="true" text="aaaaa bbbbbb ccccc dddddd eeeee ffffff" />
        </ScrollViewer></Window>)");
    auto* viewer = doc.getById<velo::ScrollViewer>("viewer");
    auto* label  = doc.getById<Label>("lbl");
    layout(doc, 100, 50);
    CHECK_EQ(viewer->viewport().w, 100 - velo::ScrollViewer::kBarSize);
    CHECK_EQ(str(viewer->extent()), std::string("88x120"));
    CHECK_EQ(label->bounds.w, 88);

    // Tall enough for the text without the bar: back to the full width
    layout(doc, 100, 200);
    CHECK_EQ(viewer->viewport().w, 100);
    CHECK_EQ(label->desiredSize().y, 60);

    layout(doc, 100, 50);
    CHECK_EQ(str(viewer->extent()), std::string("88x120"));
}

TEST_CASE(scroll_viewer_measures_once_when_its_bars_stay) {
    // Content that fits needs no bar, though the hidden page it is on is laid
    // out with no size: each layout measures it once
    class Short : public velo::Widget {
    public:
        int measured = 0;

    protected:
        SDL_Point measureContent(const velo::LayoutContext&, SDL_Point) override {
            ++measured;
            return {10, 50};
        }
    };
    auto doc = load(R"(
        <Window><TabControl id="tabs">
            <TabItem header="One" />
            <TabItem header="Two"><ScrollViewer id="viewer" /></TabItem>
        </TabControl></Window>)");
    auto content  = std::make_unique<Short>();
    Short* inside = content.get();
    doc.getById<velo::ScrollViewer>("viewer")->addChild(std::move(content));

    layout(doc, 200, 200);
    inside->measured = 0;
    layout(doc, 200, 200);
    layout(doc, 200, 200);
    CHECK_EQ(inside->measured, 2);
}

TEST_CASE(label_wraps_to_its_tab_page) {
    auto doc = load(R"(
        <Window><TabControl placement="left">
            <TabItem header="One"><Label id="lbl" wrap="true" valign="top" text="the quick brown fox jumps" /></TabItem>
        </TabControl></Window>)");
    layout(doc, 200, 300);
    auto* label = doc.getById<Label>("lbl");
    CHECK_EQ(label->bounds.x + label->bounds.w, 200 - 9); // The page beside the strip, inside the pane

    WrappedText wrapped;
    CHECK_EQ(label->bounds.h, wrapped.measure(fakeText(), label->getText(), label->bounds.w).y);
    CHECK(label->bounds.h > 20);
}

TEST_CASE(label_starts_a_line_at_a_line_break_in_markup) {
    auto doc = load("<Window><StackPanel padding=\"0\">"
                    "<Label id=\"lbl\" text=\"First\nSecond\" halign=\"left\" />"
                    "</StackPanel></Window>");
    layout(doc, 400, 300);
    CHECK_EQ(rectOf(doc, "lbl"), std::string("0,0 48x40"));
}

TEST_CASE(label_wrap_in_markup_must_be_a_flag) {
    bool threw = false;
    try {
        load(R"(<Window><Label wrap="yes" text="x" /></Window>)");
    } catch (const velo::MarkupError& error) {
        threw = std::string(error.what()).find("invalid wrap=\"yes\" on <Label>") != std::string::npos;
    }
    CHECK(threw);
}

// --- In windows, with real fonts ---

TEST_CASE(label_set_wrap_lays_out_again) {
    AppFixture f;
    velo::Window& window = f.app.createWindow(R"(
        <Window title="Wrap" chrome="system" width="120" height="300">
            <StackPanel padding="0" spacing="0">
                <Label id="lbl" text="A label with rather more text than fits on one line" halign="left" />
            </StackPanel>
        </Window>)");
    auto* label = window.getById<Label>("lbl");
    f.app.processEvents();
    const SDL_Rect before = label->bounds;
    CHECK(label->desiredSize().x > 120);

    label->setWrap(true);
    f.app.processEvents();
    CHECK(label->desiredSize().x <= 120);
    CHECK(label->bounds.h > before.h);
}

TEST_CASE(window_with_a_width_fits_its_height_to_wrapped_text) {
    AppFixture f;
    velo::Window& window = f.app.createWindow(R"(
        <Window title="Wrap" chrome="system" width="120" height="auto">
            <StackPanel padding="0" spacing="0">
                <Label id="lbl" wrap="true" text="A label with rather more text than fits on one line" />
            </StackPanel>
        </Window>)");
    f.app.processEvents();
    auto* label = window.getById<Label>("lbl");
    int w, h;
    SDL_GetWindowSize(window.sdlWindow(), &w, &h);
    CHECK_EQ(w, 120);
    CHECK_EQ(h, label->bounds.h);
    CHECK(label->bounds.h > Label::kMinHeight);
}

TEST_CASE(cached_text_draws_lines_a_line_skip_apart) {
    const char* path = installed("C:/Windows/Fonts/SegUIVar.ttf") ? "C:/Windows/Fonts/SegUIVar.ttf"
                                                                  : "C:/Windows/Fonts/segoeui.ttf";
    if (!installed(path)) return;
    AppFixture f; // Initializes SDL_ttf
    TTF_Font* font        = TTF_OpenFont(path, 16);
    SDL_Surface* target   = SDL_CreateSurface(200, 200, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* painter = SDL_CreateSoftwareRenderer(target);
    CHECK(font && painter);
    if (!font || !painter) return;

    // The texture is the size WrappedText measures, also with an empty last line
    velo::LayoutContext layoutCtx;
    layoutCtx.font = font;
    velo::RenderContext renderCtx;
    renderCtx.renderer = painter;
    renderCtx.font     = font;
    for (const char* text : {"One\nTwo lines", "One\n\nthree\n"}) {
        WrappedText wrapped;
        const SDL_Point size = wrapped.measure(layoutCtx, text, kUnbounded);
        velo::CachedText cache;
        cache.update(renderCtx, wrapped.lines(), {0, 0, 0, 255});
        CHECK(cache.texture != nullptr);
        CHECK_EQ(str(SDL_Point{cache.width, cache.height}), str(size));
    }
    WrappedText three;
    CHECK_EQ(three.measure(layoutCtx, "One\n\nthree\n", kUnbounded).y,
             TTF_GetFontHeight(font) + 3 * TTF_GetFontLineSkip(font));

    SDL_DestroyRenderer(painter);
    SDL_DestroySurface(target);
    TTF_CloseFont(font);
}
