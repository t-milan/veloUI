#pragma once

#include "velo/Widget.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace velo {

// ============================================================================
// TIME CHART (A Value Over Time, Drawn as a Filled Line)
// ============================================================================
// Plots one series against time, the newest point at the right, over a value
// axis that starts at zero and grows to a round number above the highest point
// in view. Made for values that arrive while the chart shows, such as a
// download's speed or a sensor: the app adds points, the chart scrolls.
//
//   chart->addPoint(seconds, value);  // seconds on any clock that doesn't go back
//   chart->setTimeSpan(60);           // The last minute; 0 shows everything
//
// Under the pointer it marks the nearest point and shows its value and age.
// While focused, Left, Right, Home and End move that mark and Esc removes it.
// Charts stacked over the same time axis can show their marks together, see
// onHoverChanged.
//
// More points than fit are averaged into equal steps of time, so the line
// stays steady as it scrolls. A NaN value leaves a gap. Beyond kMaxPoints the
// older half is thinned out by averaging neighbours.
class TimeChart : public Widget {
public:
    static constexpr int kDefaultWidth  = 240;
    static constexpr int kDefaultHeight = 96;
    static constexpr size_t kMaxPoints  = 40000;

    struct Point {
        double time;
        double value;
    };

    // The user moved the mark (not setHoverPosition()). To show it at the
    // same place in another chart:
    //   a->onHoverChanged = [=] { b->setHoverPosition(a->hoverPosition()); };
    std::function<void()> onHoverChanged;

    // The texts, each with a default: a value beside the axis, a value under
    // the mark (e.g. with its unit), and how long ago in seconds, "0" at the
    // right edge
    std::function<std::string(double value)> formatAxis;
    std::function<std::string(double value)> formatValue;
    std::function<std::string(double seconds)> formatAge;

    // A point before the last one is ignored. Moves now() on to time.
    void addPoint(double time, double value);
    void setPoints(std::vector<Point> points); // In order of time
    void clear() { setPoints({}); }
    const std::vector<Point>& points() const { return points_; }

    // The time at the right edge: that of the last point, or later, to let the
    // line move on while no points come
    double now() const { return now_; }
    void setNow(double time);

    // How much time the chart shows, in seconds; 0 for all of it
    double timeSpan() const { return span_; }
    void setTimeSpan(double seconds);
    double visibleSpan() const; // In seconds, also when timeSpan() is 0

    // The value axis reaches at least this far, so that noise around zero
    // doesn't fill the chart. 0 for no minimum.
    double minAxisMaximum() const { return minMaximum_; }
    void setMinAxisMaximum(double value);
    double axisMaximum() const; // The value at the top

    // Room for the value axis' labels, in logical pixels: 0 fits them. Give
    // charts under each other the same width to line up their time axes.
    int axisWidth() const { return axisWidth_; }
    void setAxisWidth(int width) { setField(axisWidth_, width, false); }

    // Ages under the chart: on by default. Stacked charts can share the last one's.
    bool showsTimeAxis() const { return timeAxis_; }
    void setShowsTimeAxis(bool shows) { setField(timeAxis_, shows); }

    // The theme's accent color unless set, for light and dark themes
    void setLineColors(SDL_Color light, SDL_Color dark);
    SDL_Color lineColorIn(const Theme& theme) const;

    // Where the mark is along the time axis, from 0 (left) to 1 (now); none
    // without one. The mark stays there as the line moves under it.
    std::optional<double> hoverPosition() const { return hover_; }
    void setHoverPosition(std::optional<double> position);
    std::optional<Point> hoveredPoint() const; // The point marked: averaged, as drawn

    const SDL_Rect& plotArea() const { return plot_; } // As last drawn, in window pixels

    bool acceptsFocus() const override { return true; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void offsetBounds(int dx, int dy) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    void focusLeft() override;

private:
    void userHover(std::optional<double> position, bool byKey);
    void prepare() const;  // Fills shown_ for the span and width
    double axisStep() const;
    CachedText& label(size_t index);
    void drawLine(RenderContext& ctx, SDL_Color color) const;

    std::vector<Point> points_;
    double now_        = 0;
    double span_       = 60;
    double minMaximum_ = 0;
    int axisWidth_     = 0;
    bool timeAxis_     = true;
    std::optional<SDL_Color> light_, dark_;

    std::optional<double> hover_;
    bool hoverByKey_ = false;
    bool mouseHover_ = false; // The pointer is over the chart

    SDL_Rect plot_ = {0, 0, 0, 0};
    mutable std::vector<Point> shown_; // The points as drawn, from the last one before the left edge
    mutable double peak_    = 0;
    mutable double step_    = 0; // Time between points drawn, if averaged
    mutable int preparedW_  = -1;
    mutable bool prepared_  = false;
    std::vector<std::unique_ptr<CachedText>> labels_;
    CachedText tipValue_, tipAge_;
};

} // namespace velo
