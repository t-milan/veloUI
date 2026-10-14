// Micro-benchmarks for VeloUI's hot paths. Each benchmark reports the median
// time per operation over several repetitions.
//
//   velo_bench [--startup] [font.ttf]
//
// --startup measures only the startup phases (run it once per SDL_RENDER_DRIVER
// value to compare cold renderer creation).
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Grid.h>
#include <velo/Icon.h>
#include <velo/Markup.h>
#include <velo/Widgets.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

volatile size_t g_sink = 0; // Keeps results observable so work isn't optimized away

// Runs fn `iterations` times per repetition and returns the median ns/op
double measureNs(int iterations, const std::function<void()>& fn, int repetitions = 7) {
    std::vector<double> samples;
    for (int r = 0; r < repetitions; ++r) {
        auto start = Clock::now();
        for (int i = 0; i < iterations; ++i) fn();
        auto ns = std::chrono::duration<double, std::nano>(Clock::now() - start).count();
        samples.push_back(ns / iterations);
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

void report(const char* name, double ns) {
    if (ns >= 1e6) {
        std::printf("  %-44s %10.2f ms\n", name, ns / 1e6);
    } else if (ns >= 1e3) {
        std::printf("  %-44s %10.2f us\n", name, ns / 1e3);
    } else {
        std::printf("  %-44s %10.0f ns\n", name, ns);
    }
}

double elapsedMs(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

const char* kDemoMarkup = R"xaml(
    <Window title="VeloUI - System Diagnostics" width="440" height="230" bg="#18181B">
        <StackPanel id="root" padding="28" spacing="16">
            <Label id="lblTitle" text="VeloUI Telemetry Engine" color="#F4F4F5" />
            <Label id="lblStatus" text="Status: Idle (0 cycles completed)" color="#A1A1AA" />
            <Button id="btnAction" text="Run Diagnostic" width="165" height="40" />
        </StackPanel>
    </Window>
)xaml";

// A grid of n rows: a caption label, a right-aligned value label and a button per row
std::string largeMarkup(int rows) {
    std::string m = R"(<Window title="Large" width="800" height="600"><Grid columns="auto,*,120" rows=")";
    for (int r = 0; r < rows; ++r) m += r ? ",auto" : "auto";
    m += R"(" spacing="4">)";
    for (int r = 0; r < rows; ++r) {
        std::string row = std::to_string(r);
        m += "<Label text=\"Item " + row + "\" row=\"" + row + "\" />";
        m += "<Label id=\"v" + row + "\" text=\"Value " + row + "\" row=\"" + row + "\" column=\"1\" halign=\"right\" />";
        m += "<Button id=\"b" + row + "\" text=\"Edit\" row=\"" + row + "\" column=\"2\" width=\"120\" height=\"24\" />";
    }
    m += "</Grid></Window>";
    return m;
}

velo::LayoutContext fakeText() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& text) { return SDL_Point{static_cast<int>(text.size()) * 8, 20}; };
    return ctx;
}

SDL_Event motionAt(int x, int y) {
    SDL_Event e{};
    e.type     = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = static_cast<float>(x);
    e.motion.y = static_cast<float>(y);
    return e;
}

void benchParsing() {
    std::printf("\nMarkup parsing and widget tree building\n");
    report("parse demo markup", measureNs(20000, [] { g_sink += velo::MarkupParser::parse(kDemoMarkup).children.size(); }));
    report("parse + build demo document", measureNs(20000, [] {
        g_sink += velo::UIFactory::loadFromMarkup(kDemoMarkup, velo::Theme{}).idRegistry.size();
    }));
    for (int rows : {100, 1000, 10000}) {
        std::string markup = largeMarkup(rows);
        int iterations     = std::max(2, 200000 / (rows * 3));
        double ns = measureNs(iterations, [&] { g_sink += velo::UIFactory::loadFromMarkup(markup, velo::Theme{}).idRegistry.size(); }, 5);
        char name[64];
        std::snprintf(name, sizeof(name), "parse + build %d widgets (%.0f ns/widget)", rows * 3, ns / (rows * 3));
        report(name, ns);
    }
}

void benchLayout(TTF_Font* font) {
    std::printf("\nLayout (measure + arrange)\n");
    velo::LayoutContext ttf;
    ttf.font = font;

    auto demo = velo::UIFactory::loadFromMarkup(kDemoMarkup, velo::Theme{});
    report("demo layout, fake text metrics", measureNs(100000, [&] { velo::layoutTree(*demo.root, {0, 32, 440, 230}, fakeText()); }));
    report("demo layout, TTF text metrics", measureNs(20000, [&] { velo::layoutTree(*demo.root, {0, 32, 440, 230}, ttf); }));
    report("TTF_GetStringSize, 33-char string", measureNs(50000, [&] {
        int w, h;
        TTF_GetStringSize(font, "Status: Idle (0 cycles completed)", 0, &w, &h);
        g_sink += w;
    }));

    for (int rows : {100, 1000, 10000}) {
        auto doc       = velo::UIFactory::loadFromMarkup(largeMarkup(rows), velo::Theme{});
        int iterations = std::max(2, 100000 / (rows * 3));
        char name[64];
        double fake = measureNs(iterations, [&] { velo::layoutTree(*doc.root, {0, 0, 800, 600}, fakeText()); }, 5);
        std::snprintf(name, sizeof(name), "%d widgets, fake text (%.0f ns/widget)", rows * 3, fake / (rows * 3));
        report(name, fake);
        double real = measureNs(iterations, [&] { velo::layoutTree(*doc.root, {0, 0, 800, 600}, ttf); }, 5);
        std::snprintf(name, sizeof(name), "%d widgets, TTF text (%.0f ns/widget)", rows * 3, real / (rows * 3));
        report(name, real);
    }
}

void benchEvents() {
    std::printf("\nInput dispatch (mouse motion through the tree)\n");
    auto demo = velo::UIFactory::loadFromMarkup(kDemoMarkup, velo::Theme{});
    velo::layoutTree(*demo.root, {0, 32, 440, 230}, fakeText());
    SDL_Event still = motionAt(300, 60);
    report("demo, no hover change", measureNs(200000, [&] { g_sink += demo.root->handleEvent(still); }));
    bool inside = false;
    report("demo, hover toggles every event", measureNs(200000, [&] {
        inside = !inside;
        g_sink += demo.root->handleEvent(inside ? motionAt(100, 160) : motionAt(300, 60));
    }));

    auto doc = velo::UIFactory::loadFromMarkup(largeMarkup(1000), velo::Theme{});
    velo::layoutTree(*doc.root, {0, 0, 800, 600}, fakeText());
    report("3000 widgets, no hover change", measureNs(2000, [&] { g_sink += doc.root->handleEvent(still); }));
}

void benchRendering(SDL_Renderer* renderer, TTF_Font* font, TTF_Font* captionFont, bool vsync) {
    std::printf("\nRendering (%s renderer, hidden window%s)\n", SDL_GetRendererName(renderer), vsync ? ", vsync" : "");

    velo::RenderContext ctx;
    ctx.renderer    = renderer;
    ctx.font        = font;
    ctx.captionFont = captionFont;

    velo::LayoutContext ttf;
    ttf.font  = font;
    auto demo = velo::UIFactory::loadFromMarkup(kDemoMarkup, velo::Theme{});
    velo::layoutTree(*demo.root, {0, 32, 440, 230}, ttf);
    velo::TitleBar bar("VeloUI - System Diagnostics");
    bar.setIcon(velo::createDefaultIcon(32, ctx.theme.btnNormal));
    bar.layout({0, 0, 440, velo::TitleBar::kHeight});

    auto drawFrame = [&] {
        SDL_SetRenderDrawColor(renderer, 24, 24, 27, 255);
        SDL_RenderClear(renderer);
        demo.root->render(ctx);
        bar.render(ctx);
    };

    auto first = Clock::now();
    drawFrame(); // Fills the text caches
    report("first frame (text cache misses)", elapsedMs(first) * 1e6);
    report("frame, cached text, no present", measureNs(2000, drawFrame));
    if (!vsync) {
        report("frame + SDL_RenderPresent", measureNs(500, [&] { drawFrame(); SDL_RenderPresent(renderer); }));
    } else {
        report("frame + SDL_RenderPresent (vsync)", measureNs(60, [&] { drawFrame(); SDL_RenderPresent(renderer); }, 3));
    }

    auto* status = demo.getById<velo::Label>("lblStatus");
    int counter  = 0;
    report("frame after label text change", measureNs(500, [&] {
        status->setText("Status: Healthy (" + std::to_string(++counter) + " cycles completed)");
        drawFrame();
    }));

    auto doc = velo::UIFactory::loadFromMarkup(largeMarkup(100), velo::Theme{});
    velo::layoutTree(*doc.root, {0, 0, 800, 600}, ttf);
    doc.root->render(ctx); // Fill caches
    report("300 widgets, cached text, no present", measureNs(200, [&] {
        SDL_RenderClear(renderer);
        doc.root->render(ctx);
    }));
    SDL_RenderClear(renderer);
    SDL_RenderPresent(renderer);
}

void benchStartup(const char* fontPath, bool startupOnly) {
    std::printf("\nStartup phases (same calls as Application and Window, hidden window)\n");
    SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "unaware"); // As Application
    auto t = Clock::now();
    SDL_Init(SDL_INIT_VIDEO);
    report("SDL_Init(VIDEO)", elapsedMs(t) * 1e6);

    t = Clock::now();
    TTF_Init();
    report("TTF_Init", elapsedMs(t) * 1e6);

    t                  = Clock::now();
    SDL_Window* window = SDL_CreateWindow("bench", 440, 262, SDL_WINDOW_HIDDEN);
    report("SDL_CreateWindow", elapsedMs(t) * 1e6);

    t = Clock::now();
    SDL_Renderer* vsyncRenderer = velo::Application::createGpuRenderer(window);
    SDL_SetRenderVSync(vsyncRenderer, 1);
    std::string label = std::string("SDL_CreateRenderer (") + SDL_GetRendererName(vsyncRenderer) + ", vsync)";
    report(label.c_str(), elapsedMs(t) * 1e6);

    t              = Clock::now();
    TTF_Font* font = TTF_OpenFont(fontPath, 16);
    report("TTF_OpenFont 16px", elapsedMs(t) * 1e6);
    t                     = Clock::now();
    TTF_Font* captionFont = TTF_OpenFont(fontPath, 13);
    report("TTF_OpenFont 13px (second open)", elapsedMs(t) * 1e6);

    t                 = Clock::now();
    SDL_Surface* icon = velo::createDefaultIcon(32, velo::Theme{}.btnNormal);
    report("createDefaultIcon(32)", elapsedMs(t) * 1e6);
    SDL_DestroySurface(icon);

    if (!font || startupOnly) {
        if (!font) std::printf("  Could not open font '%s'; skipping layout and rendering\n", fontPath);
        if (captionFont) TTF_CloseFont(captionFont);
        if (font) TTF_CloseFont(font);
        SDL_DestroyRenderer(vsyncRenderer);
        SDL_DestroyWindow(window);
        TTF_Quit();
        SDL_Quit();
        return;
    }

    benchLayout(font);
    benchRendering(vsyncRenderer, font, captionFont, true);
    SDL_DestroyRenderer(vsyncRenderer);

    SDL_Renderer* renderer = velo::Application::createGpuRenderer(window);
    benchRendering(renderer, font, captionFont, false);
    SDL_DestroyRenderer(renderer);

    SDL_Renderer* software = SDL_CreateRenderer(window, SDL_SOFTWARE_RENDERER);
    benchRendering(software, font, captionFont, false);
    SDL_DestroyRenderer(software);

    TTF_CloseFont(captionFont);
    TTF_CloseFont(font);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
}

} // namespace

int main(int argc, char* argv[]) {
    bool startupOnly     = false;
    const char* fontPath = velo::Application::defaultFontPath();
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--startup") {
            startupOnly = true;
        } else {
            fontPath = argv[i];
        }
    }

    std::printf("VeloUI benchmarks (median per operation)\n");
    if (!startupOnly) {
        benchParsing();
        benchEvents();
    }
    benchStartup(fontPath, startupOnly);
    return 0;
}
