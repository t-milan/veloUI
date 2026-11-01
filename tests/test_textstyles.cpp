// Text styles: the fonts the Application opens for them (variable font
// variants, Segoe UI's semibold file, SDL_ttf's bold), per scale, and labels
// sized by them. Font-specific tests skip when the font isn't installed.
#include <velo/Application.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <memory>
#include <string>

using velo::TextStyle;
using velo::Window;
using namespace sdltest;

namespace {

constexpr TextStyle kStyles[] = {TextStyle::Body,     TextStyle::Caption, TextStyle::BodyStrong,
                                 TextStyle::Subtitle, TextStyle::Title,   TextStyle::CaptionStrong};
constexpr int kStyleCount     = 6; // TextStyle's values
static_assert(sizeof(kStyles) / sizeof(kStyles[0]) == kStyleCount, "Every TextStyle");

constexpr const char* kWindow = R"(
    <Window title="Styles" chrome="system" width="600" height="400">
        <StackPanel id="panel" padding="0" spacing="0">
            <Label id="body" text="Settings" halign="left" />
            <Label id="caption" text="Settings" style="caption" halign="left" />
            <Label id="captionstrong" text="Settings" style="captionstrong" halign="left" />
            <Label id="strong" text="Settings" style="bodystrong" halign="left" />
            <Label id="subtitle" text="Settings" style="subtitle" halign="left" />
            <Label id="title" text="Settings" style="title" halign="left" />
        </StackPanel>
    </Window>)";

// Keeps the fonts each pass hands it, by TextStyle
class FontProbe : public velo::Widget {
public:
    TTF_Font* body = nullptr;
    TTF_Font* measured[kStyleCount] = {};
    TTF_Font* rendered[kStyleCount] = {};

    void render(velo::RenderContext& ctx) override {
        for (TextStyle style : kStyles) rendered[static_cast<int>(style)] = ctx.fontFor(style);
    }

protected:
    SDL_Point measureContent(const velo::LayoutContext& ctx, SDL_Point) override {
        body = ctx.font;
        for (TextStyle style : kStyles) measured[static_cast<int>(style)] = ctx.fontFor(style);
        return {10, 10};
    }
};

struct FontFixture {
    explicit FontFixture(const char* fontPath) : app(fontPath) {}
    OffscreenVideo video; // Before the Application initializes SDL
    velo::Application app;
};

FontProbe* addProbe(Window& window) {
    auto probe    = std::make_unique<FontProbe>();
    auto* pointer = probe.get();
    window.getById<velo::StackPanel>("panel")->addChild(std::move(probe));
    return pointer;
}

TTF_Font* fontOf(const FontProbe& probe, TextStyle style) { return probe.measured[static_cast<int>(style)]; }

std::string styleName(TTF_Font* font) { return font ? TTF_GetFontStyleName(font) : "none"; }
std::string familyName(TTF_Font* font) { return font ? TTF_GetFontFamilyName(font) : "none"; }

bool installed(const char* path) { return SDL_GetPathInfo(path, nullptr); }

constexpr const char* kVariable = "C:/Windows/Fonts/SegUIVar.ttf";
constexpr const char* kSegoeUI  = "C:/Windows/Fonts/segoeui.ttf";
constexpr const char* kArial    = "C:/Windows/Fonts/arial.ttf";

} // namespace

TEST_CASE(text_styles_use_a_variable_fonts_variants) {
    if (!installed(kVariable)) return;
    FontFixture f(kVariable);
    Window& window = f.app.createWindow(kWindow);
    auto* probe    = addProbe(window);
    f.app.processEvents();

    CHECK(fontOf(*probe, TextStyle::Body) == probe->body);
    CHECK_EQ(styleName(fontOf(*probe, TextStyle::Caption)), std::string("Regular Small"));
    CHECK_EQ(styleName(fontOf(*probe, TextStyle::CaptionStrong)), std::string("Semibold Small"));
    CHECK_EQ(styleName(fontOf(*probe, TextStyle::BodyStrong)), std::string("Semibold Text"));
    CHECK_EQ(styleName(fontOf(*probe, TextStyle::Subtitle)), std::string("Semibold Text"));
    CHECK_EQ(styleName(fontOf(*probe, TextStyle::Title)), std::string("Semibold Display"));
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::Caption)), 13.0f);
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::CaptionStrong)), 13.0f);
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::BodyStrong)), 16.0f);
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::Subtitle)), 20.0f);
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::Title)), 28.0f);
    for (TextStyle style : kStyles) {
        CHECK_EQ(TTF_GetFontStyle(fontOf(*probe, style)), TTF_STYLE_NORMAL); // Real glyphs, not SDL_ttf's bold
    }
}

TEST_CASE(text_styles_use_segoe_ui_files_on_windows_10) {
    if (!installed(kSegoeUI) || !installed("C:/Windows/Fonts/seguisb.ttf")) return;
    FontFixture f(kSegoeUI);
    Window& window = f.app.createWindow(kWindow);
    auto* probe    = addProbe(window);
    f.app.processEvents();

    TTF_Font* strong = fontOf(*probe, TextStyle::BodyStrong);
    CHECK_EQ(familyName(strong), std::string("Segoe UI"));
    CHECK_EQ(styleName(strong), std::string("Semibold"));
    CHECK_EQ(TTF_GetFontStyle(strong), TTF_STYLE_NORMAL);
    CHECK_EQ(styleName(fontOf(*probe, TextStyle::Title)), std::string("Semibold"));
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::Title)), 28.0f);
    CHECK_EQ(styleName(fontOf(*probe, TextStyle::CaptionStrong)), std::string("Semibold"));
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::CaptionStrong)), 13.0f);

    TTF_Font* caption = fontOf(*probe, TextStyle::Caption); // No optical sizes: the font itself, smaller
    CHECK_EQ(styleName(caption), std::string("Regular"));
    CHECK_EQ(TTF_GetFontSize(caption), 13.0f);
}

TEST_CASE(text_styles_fall_back_to_sdl_ttf_bold) {
    if (!installed(kArial)) return;
    FontFixture f(kArial); // Neither variants nor family files that VeloUI knows
    Window& window = f.app.createWindow(kWindow);
    auto* probe    = addProbe(window);
    f.app.processEvents();

    for (TextStyle style : {TextStyle::BodyStrong, TextStyle::Subtitle, TextStyle::Title, TextStyle::CaptionStrong}) {
        CHECK_EQ(familyName(fontOf(*probe, style)), std::string("Arial"));
        CHECK_EQ(TTF_GetFontStyle(fontOf(*probe, style)), TTF_STYLE_BOLD);
    }
    CHECK_EQ(TTF_GetFontStyle(fontOf(*probe, TextStyle::Caption)), TTF_STYLE_NORMAL);
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::Caption)), 13.0f);
}

TEST_CASE(text_style_fonts_are_opened_once_per_scale) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    auto* probe    = addProbe(window);
    f.app.processEvents();
    TTF_Font* title = fontOf(*probe, TextStyle::Title);
    CHECK(title != nullptr);
    CHECK(title != probe->body);
    for (TextStyle style : kStyles) {
        CHECK(probe->rendered[static_cast<int>(style)] == fontOf(*probe, style)); // Drawn with what it measured
    }

    // A second window at the same scale shares them
    Window& other = f.app.createWindow(kWindow);
    auto* second  = addProbe(other);
    f.app.processEvents();
    for (TextStyle style : kStyles) CHECK(fontOf(*second, style) == fontOf(*probe, style));

    f.app.setScaleFactor(2.0f);
    f.app.processEvents();
    CHECK(fontOf(*probe, TextStyle::Title) != title);
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::Title)), 56.0f);
    CHECK_EQ(TTF_GetFontSize(fontOf(*probe, TextStyle::Caption)), 26.0f);

    f.app.setScaleFactor(1.0f); // Back to the fonts of scale 1
    f.app.processEvents();
    CHECK(fontOf(*probe, TextStyle::Title) == title);
}

TEST_CASE(labels_size_to_their_text_style) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    f.app.processEvents();
    auto bounds = [&](const char* id) { return window.getById<velo::Label>(id)->bounds; };

    CHECK(bounds("caption").w < bounds("body").w);
    CHECK(bounds("captionstrong").w > bounds("caption").w); // Semibold is wider
    CHECK(bounds("captionstrong").w < bounds("strong").w);
    CHECK(bounds("strong").w > bounds("body").w); // Semibold is wider
    CHECK_EQ(bounds("strong").h, bounds("body").h);
    CHECK(bounds("subtitle").w > bounds("strong").w);
    CHECK(bounds("title").w > bounds("subtitle").w);
    CHECK(bounds("title").h > bounds("subtitle").h);
    CHECK(bounds("subtitle").h >= bounds("body").h);

    auto* body       = window.getById<velo::Label>("body");
    const int height = body->bounds.h;
    body->setTextStyle(TextStyle::Title);
    f.app.processEvents();
    CHECK_EQ(body->bounds.w, bounds("title").w);
    CHECK(body->bounds.h > height);
}

TEST_CASE(text_styles_without_a_font_fall_back_to_none) {
    FontFixture f("missing-font.ttf"); // Reported on stderr; the UI runs without text
    Window& window = f.app.createWindow(kWindow);
    auto* probe    = addProbe(window);
    f.app.processEvents();
    for (TextStyle style : kStyles) CHECK(fontOf(*probe, style) == nullptr);
    CHECK_EQ(window.getById<velo::Label>("title")->bounds.h, velo::Label::kMinHeight);
}

// --- Italics ---

namespace {

// Keeps the italic fonts the measure pass hands it, by TextStyle
class ItalicProbe : public velo::Widget {
public:
    TTF_Font* italic[kStyleCount]  = {};
    TTF_Font* upright[kStyleCount] = {};

protected:
    SDL_Point measureContent(const velo::LayoutContext& ctx, SDL_Point) override {
        for (TextStyle style : kStyles) {
            italic[static_cast<int>(style)]  = ctx.fontFor(style, true);
            upright[static_cast<int>(style)] = ctx.fontFor(style, false);
        }
        return {10, 10};
    }
};

ItalicProbe* addItalicProbe(Window& window) {
    auto probe    = std::make_unique<ItalicProbe>();
    auto* pointer = probe.get();
    window.getById<velo::StackPanel>("panel")->addChild(std::move(probe));
    return pointer;
}

} // namespace

TEST_CASE(italic_styles_use_segoe_uis_italic_files) {
    // Segoe UI Variable has no italics: Segoe UI's go with it, as with Segoe UI itself
    for (const char* path : {kVariable, kSegoeUI}) {
        if (!installed(path) || !installed("C:/Windows/Fonts/segoeuii.ttf") || !installed("C:/Windows/Fonts/seguisbi.ttf")) {
            continue;
        }
        FontFixture f(path);
        Window& window = f.app.createWindow(kWindow);
        ItalicProbe* probe = addItalicProbe(window);
        f.app.processEvents();
        for (TextStyle style : kStyles) {
            TTF_Font* font = probe->italic[static_cast<int>(style)];
            CHECK(font != nullptr && font != probe->upright[static_cast<int>(style)]);
            CHECK_EQ(familyName(font), std::string("Segoe UI"));
            const std::string name = styleName(font);
            const bool semibold    = style != TextStyle::Body && style != TextStyle::Caption;
            CHECK_EQ(name, std::string(semibold ? "Semibold Italic" : "Italic"));
        }
    }
}

TEST_CASE(italic_styles_slant_other_fonts) {
    if (!installed(kArial)) return;
    FontFixture f(kArial);
    Window& window     = f.app.createWindow(kWindow);
    ItalicProbe* probe = addItalicProbe(window);
    f.app.processEvents();
    TTF_Font* body = probe->italic[static_cast<int>(TextStyle::Body)];
    CHECK(body != nullptr && body != probe->upright[static_cast<int>(TextStyle::Body)]);
    CHECK((TTF_GetFontStyle(body) & TTF_STYLE_ITALIC) != 0);
    TTF_Font* strong = probe->italic[static_cast<int>(TextStyle::BodyStrong)];
    CHECK((TTF_GetFontStyle(strong) & (TTF_STYLE_ITALIC | TTF_STYLE_BOLD)) == (TTF_STYLE_ITALIC | TTF_STYLE_BOLD));
}

TEST_CASE(italic_falls_back_to_the_upright_font) {
    velo::LayoutContext ctx;
    TTF_Font* const kBody = reinterpret_cast<TTF_Font*>(1); // Never dereferenced
    ctx.font              = kBody;
    CHECK(ctx.fontFor(TextStyle::Body, true) == kBody); // No italics at all
    ctx.italicFonts = [](TextStyle) { return static_cast<TTF_Font*>(nullptr); };
    CHECK(ctx.fontFor(TextStyle::Body, true) == kBody); // None for the style
}
