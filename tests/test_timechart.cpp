// Time charts: markup and its errors, the time and value axes, averaging and
// thinning, gaps, the mark by pointer and keys, two charts linked, drawing in
// every theme. Also labels that trim their text.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/TimeChart.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <cmath>
#include <limits>
#include <string>

using velo::Label;
using velo::TimeChart;
using velo::Window;
using namespace sdltest;

namespace {

constexpr const char* kChart = R"(
    <Window width="400" height="300">
        <StackPanel padding="10">
            <TimeChart id="a" height="100" axiswidth="40" timeaxis="false" />
            <TimeChart id="b" height="100" axiswidth="40" timespan="60" color="#107C10" />
        </StackPanel>
    </Window>)";

struct Shown {
    AppFixture f;
    Window& window = f.app.createWindow(kChart);
    TimeChart* a   = window.getById<TimeChart>("a");
    TimeChart* b   = window.getById<TimeChart>("b");

    void hover(TimeChart* chart, double position) {
        const SDL_Rect plot = chart->plotArea();
        mouseMove(window, plot.x + static_cast<int>(std::lround(position * (plot.w - 1))), plot.y + plot.h / 2);
        f.app.processEvents();
    }
};

// By value: CHECK_EQ keeps references
double valueAt(const TimeChart* chart) { return chart->hoveredPoint().value_or(TimeChart::Point{-1, -1}).value; }
double timeAt(const TimeChart* chart) { return chart->hoveredPoint().value_or(TimeChart::Point{-1, -1}).time; }

} // namespace

TEST_CASE(time_chart_markup_and_errors) {
    auto doc = velo::UIFactory::loadFromMarkup(
        R"(<Window><TimeChart id="c" timespan="0" minaxismax="2.5" axiswidth="30" timeaxis="false" darkcolor="#6CCB5F" /></Window>)");
    auto* c = doc.getById<TimeChart>("c");
    CHECK_EQ(c->timeSpan(), 0.0);
    CHECK_EQ(c->minAxisMaximum(), 2.5);
    CHECK_EQ(c->axisWidth(), 30);
    CHECK(!c->showsTimeAxis());
    CHECK_EQ(static_cast<int>(c->lineColorIn(velo::Theme::light()).g), 0xCB); // One color serves both
    bool failed = false;
    try {
        velo::UIFactory::loadFromMarkup(R"(<Window><TimeChart timespan="-1" /></Window>)");
    } catch (const velo::MarkupError&) {
        failed = true;
    }
    CHECK(failed);
}

TEST_CASE(time_chart_value_axis_is_round_and_follows_what_is_in_view) {
    Shown s;
    CHECK_EQ(s.a->axisMaximum(), 1.0); // Nothing yet
    s.a->addPoint(0, 730);
    s.a->addPoint(1, 90);
    CHECK_EQ(s.a->axisMaximum(), 800.0);
    s.a->setMinAxisMaximum(1000);
    CHECK_EQ(s.a->axisMaximum(), 1000.0);
    s.a->setMinAxisMaximum(0);
    for (int t = 2; t <= 100; ++t) s.a->addPoint(t, 90);
    CHECK_EQ(s.a->axisMaximum(), 100.0); // The peak scrolled away
    s.a->setTimeSpan(0);
    CHECK_EQ(s.a->visibleSpan(), 100.0);
    CHECK_EQ(s.a->axisMaximum(), 800.0);
}

TEST_CASE(time_chart_time_only_moves_forward) {
    TimeChart c;
    c.addPoint(5, 1);
    c.addPoint(4, 9);
    CHECK_EQ(c.points().size(), size_t{1});
    c.setNow(3);
    CHECK_EQ(c.now(), 5.0);
    c.setNow(8);
    CHECK_EQ(c.now(), 8.0);
    c.clear();
    CHECK_EQ(c.now(), 0.0);
}

TEST_CASE(time_chart_averages_what_does_not_fit) {
    Shown s;
    for (int i = 0; i < 6000; ++i) s.a->addPoint(i * 0.01, i % 2 ? 0 : 100);
    s.f.app.processEvents();
    CHECK_EQ(s.a->axisMaximum(), 80.0); // Above 50 and a little: steps hold uneven numbers of points
    s.hover(s.a, 0.5);
    const auto point = s.a->hoveredPoint();
    CHECK(point.has_value());
    CHECK(std::abs(point->value - 50) < 5);
    CHECK(std::abs(point->time - 30) < 1);
}

TEST_CASE(time_chart_thins_out_old_points) {
    TimeChart c;
    const int count = static_cast<int>(TimeChart::kMaxPoints) * 2;
    for (int i = 0; i < count; ++i) c.addPoint(i, 7);
    CHECK(c.points().size() <= TimeChart::kMaxPoints);
    CHECK(c.points().front().time < 10);
    CHECK_EQ(c.points().back().time, count - 1.0);
    bool ordered = true, same = true;
    for (size_t i = 1; i < c.points().size(); ++i) {
        ordered = ordered && c.points()[i].time > c.points()[i - 1].time;
        same    = same && c.points()[i].value == 7;
    }
    CHECK(ordered);
    CHECK(same);
}

TEST_CASE(time_chart_mark_is_shared_between_linked_charts) {
    Shown s;
    s.a->onHoverChanged = [&] { s.b->setHoverPosition(s.a->hoverPosition()); };
    s.b->onHoverChanged = [&] { s.a->setHoverPosition(s.b->hoverPosition()); };
    for (int t = 0; t <= 60; ++t) {
        s.a->addPoint(t, t);
        s.b->addPoint(t, 60 - t);
    }
    s.f.app.processEvents();
    CHECK_EQ(s.a->plotArea().x, s.b->plotArea().x);
    CHECK_EQ(s.a->plotArea().w, s.b->plotArea().w);
    s.hover(s.a, 0.25);
    CHECK(s.a->hoveredPoint() && s.b->hoveredPoint());
    CHECK_EQ(valueAt(s.a), 15.0);
    CHECK_EQ(valueAt(s.b), 45.0);
    s.hover(s.b, 0.75);
    CHECK_EQ(valueAt(s.a), 45.0);
    CHECK_EQ(valueAt(s.b), 15.0);
    mouseMove(s.window, -100, -100);
    s.f.app.processEvents();
    CHECK(!s.a->hoverPosition() && !s.b->hoverPosition());
}

TEST_CASE(time_chart_marks_nothing_in_a_gap_or_before_the_first_point) {
    Shown s;
    s.a->addPoint(100, 5);
    s.a->addPoint(110, 5);
    for (int t = 111; t < 130; ++t) s.a->addPoint(t, std::numeric_limits<double>::quiet_NaN());
    s.a->addPoint(130, 5);
    s.f.app.processEvents(); // Shows 70 to 130
    s.hover(s.a, 0.1);
    CHECK(s.a->hoverPosition().has_value());
    CHECK(!s.a->hoveredPoint());
    s.hover(s.a, 50.0 / 60);
    CHECK(!s.a->hoveredPoint());
    s.hover(s.a, 1.0);
    CHECK_EQ(timeAt(s.a), 130.0);
}

TEST_CASE(time_chart_keys_move_the_mark) {
    Shown s;
    for (int t = 0; t <= 60; ++t) s.a->addPoint(t, t);
    s.f.app.processEvents();
    s.window.setFocus(s.a);
    tap(s.window, SDLK_LEFT); // Starts at now
    s.f.app.processEvents();
    CHECK_EQ(timeAt(s.a), 60.0);
    tap(s.window, SDLK_LEFT);
    tap(s.window, SDLK_LEFT);
    s.f.app.processEvents();
    CHECK_EQ(timeAt(s.a), 58.0);
    mouseMove(s.window, 1, 290); // The pointer elsewhere leaves it alone
    s.f.app.processEvents();
    CHECK(s.a->hoverPosition().has_value());
    tap(s.window, SDLK_HOME);
    s.f.app.processEvents();
    CHECK_EQ(timeAt(s.a), 0.0);
    s.window.setFocus(s.b);
    s.f.app.processEvents();
    CHECK(!s.a->hoverPosition());
    tap(s.window, SDLK_END);
    tap(s.window, SDLK_ESCAPE);
    s.f.app.processEvents();
    CHECK(!s.b->hoverPosition());
}

TEST_CASE(time_charts_render_in_every_theme) {
    Shown s;
    s.b->setTimeSpan(0);
    for (int t = 0; t < 400; ++t) {
        s.a->addPoint(t, t % 7 ? 3 + std::sin(t) : 400000);
        s.b->addPoint(t, 100);
    }
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        s.f.app.setTheme(theme);
        s.hover(s.a, 0.9);
    }
    // The constant line of b runs right along the top of its plot, in its color
    s.f.app.setTheme(velo::Theme::light());
    s.window.markDirty();
    s.f.app.processEvents();
    SDL_Renderer* renderer = SDL_GetRenderer(s.window.sdlWindow());
    const SDL_Rect plot    = s.b->plotArea();
    const SDL_Rect pixel   = {plot.x + plot.w / 2 + 7, plot.y, 1, 1};
    SDL_Surface* read      = SDL_RenderReadPixels(renderer, &pixel);
    CHECK(read != nullptr);
    Uint8 r = 0, g = 0, b = 0, a = 0;
    SDL_ReadSurfacePixel(read, 0, 0, &r, &g, &b, &a);
    SDL_DestroySurface(read);
    CHECK(g > r + 60 && g > b + 60);
}

TEST_CASE(time_chart_fills_only_below_a_line_that_falls_to_zero) {
    Shown s;
    s.f.app.setTheme(velo::Theme::light());
    for (const double t : {0.0, 20.0}) s.a->addPoint(t, 100);
    for (const double t : {40.0, 60.0}) s.a->addPoint(t, 0);
    s.window.markDirty();
    s.f.app.processEvents();
    SDL_Surface* read = SDL_RenderReadPixels(SDL_GetRenderer(s.window.sdlWindow()), nullptr);
    CHECK(read != nullptr);
    const SDL_Rect plot = s.a->plotArea();
    // How much bluer than red (the accent is blue), off the grid lines
    const auto tint = [&](double x, double y) {
        Uint8 r = 0, g = 0, b = 0, a = 0;
        SDL_ReadSurfacePixel(read, plot.x + static_cast<int>(x * plot.w), plot.y + static_cast<int>(y * plot.h), &r, &g,
                             &b, &a);
        return b - r;
    };
    CHECK(tint(0.45, 0.88) > 10);  // Under the slope
    CHECK(tint(0.35, 0.88) > 10);
    CHECK(tint(0.62, 0.62) < 10);  // Over it
    CHECK(tint(0.65, 0.88) < 10);
    CHECK(tint(0.85, 0.88) < 10);  // At zero there is no area
    SDL_DestroySurface(read);
}

TEST_CASE(label_trims_a_long_line) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window width="300" height="200">
            <Grid rows="auto,auto,auto,auto" padding="10">
                <Label id="end" row="0" trim="end" />
                <Label id="middle" row="1" trim="middle" />
                <Label id="fits" row="2" trim="middle" text="a/b.txt" />
                <Label id="plain" row="3" />
            </Grid>
        </Window>)");
    std::string path = "Photos";
    for (int i = 0; i < 20; ++i) path += "/\xC3\x9C" "ber";
    path += "/holiday.jpg";
    for (const char* id : {"end", "middle", "plain"}) window.getById<Label>(id)->setText(path);
    f.app.processEvents();
    const std::string end = window.getById<Label>("end")->shownText(), middle = window.getById<Label>("middle")->shownText();
    CHECK(end.size() < path.size() && end.rfind("Photos/", 0) == 0);
    CHECK(end.substr(end.size() - 3) == "\xE2\x80\xA6");
    CHECK(middle.rfind("Photos", 0) == 0 && middle.size() < path.size());
    CHECK(middle.size() > 12 && middle.substr(middle.size() - 12) == "/holiday.jpg");
    CHECK(middle.find("\xE2\x80\xA6") != std::string::npos);
    CHECK_EQ(window.getById<Label>("fits")->shownText(), std::string("a/b.txt"));
    CHECK_EQ(window.getById<Label>("plain")->shownText(), path);
    CHECK(window.getById<Label>("middle")->bounds.w <= 280);
}
