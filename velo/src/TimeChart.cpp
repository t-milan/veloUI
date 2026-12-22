#include "velo/TimeChart.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace velo {

namespace {

constexpr int kDivisions  = 4; // Steps on the value axis
constexpr int kDotSize    = 8;
constexpr int kAxisGap    = 6; // Between the labels and the plot
constexpr int kPointWidth = 2; // Points closer than this are averaged
constexpr double kKeySteps = 60; // Presses of Left or Right from one end to the other

std::string number(double value, int decimals) {
    char text[64];
    std::snprintf(text, sizeof(text), "%.*f", decimals, value);
    std::string s = text;
    size_t end = s.find('.');
    if (end == std::string::npos) end = s.size();
    const size_t first = s[0] == '-' ? 1 : 0;
    for (size_t i = end; i > first + 3;) s.insert(i -= 3, ",");
    return s;
}

int decimalsFor(double step) {
    int decimals = 0;
    while (decimals < 6 && std::abs(step - std::round(step)) > 1e-6 * step) {
        step *= 10;
        ++decimals;
    }
    return decimals;
}

std::string defaultValue(double value) {
    const double size = std::abs(value);
    return number(value, size >= 100 || size == 0 ? 0 : size >= 10 ? 1 : 2);
}

std::string defaultAge(double seconds) {
    const long long s = std::llround(seconds);
    if (s <= 0) return "Now";
    char text[64];
    if (s <= 90) std::snprintf(text, sizeof(text), "%lld s ago", s);
    else if (s % 3600 == 0) std::snprintf(text, sizeof(text), "%lld h ago", s / 3600);
    else if (s >= 3600) std::snprintf(text, sizeof(text), "%lld:%02lld:%02lld ago", s / 3600, s / 60 % 60, s % 60);
    else if (s % 60 == 0) std::snprintf(text, sizeof(text), "%lld min ago", s / 60);
    else std::snprintf(text, sizeof(text), "%lld:%02lld ago", s / 60, s % 60);
    return text;
}

SDL_FColor toFloat(SDL_Color c, float alpha = 1.0f) {
    return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f * alpha};
}

void drawText(RenderContext& ctx, CachedText& cache, const std::string& text, SDL_Color color, TTF_Font* font, int x,
              int y) {
    cache.prepare(ctx, text, color, font);
    cache.draw(ctx, x, y);
}

} // namespace

void TimeChart::addPoint(double time, double value) {
    if (!std::isfinite(time) || (!points_.empty() && time < points_.back().time)) return;
    if (points_.size() >= kMaxPoints) {
        // Averages pairs in the older half; the recent half keeps its detail
        const size_t half = kMaxPoints / 4 * 2;
        for (size_t i = 0; i < half / 2; ++i) {
            const Point &a = points_[i * 2], &b = points_[i * 2 + 1];
            points_[i] = {(a.time + b.time) / 2, (a.value + b.value) / 2};
        }
        points_.erase(points_.begin() + static_cast<std::ptrdiff_t>(half / 2),
                      points_.begin() + static_cast<std::ptrdiff_t>(half));
    }
    points_.push_back({time, value});
    now_      = std::max(now_, time);
    prepared_ = false;
    invalidate(false);
}

void TimeChart::setPoints(std::vector<Point> points) {
    points_ = std::move(points);
    now_    = points_.empty() ? 0 : points_.back().time;
    prepared_ = false;
    invalidate(false);
}

void TimeChart::setNow(double time) {
    if (!points_.empty()) time = std::max(time, points_.back().time);
    if (time == now_) return;
    now_      = time;
    prepared_ = false;
    invalidate(false);
}

void TimeChart::setTimeSpan(double seconds) {
    seconds = std::max(seconds, 0.0);
    if (seconds == span_) return;
    span_     = seconds;
    prepared_ = false;
    invalidate(false);
}

double TimeChart::visibleSpan() const {
    if (span_ > 0) return span_;
    return points_.empty() ? 1 : std::max(now_ - points_.front().time, 1.0);
}

void TimeChart::setMinAxisMaximum(double value) { setField(minMaximum_, std::max(value, 0.0), false); }

void TimeChart::setLineColors(SDL_Color light, SDL_Color dark) {
    light_ = light;
    dark_  = dark;
    invalidate(false);
}

SDL_Color TimeChart::lineColorIn(const Theme& theme) const {
    if (!isEnabled()) return theme.accentDisabled;
    return (theme.isDark ? dark_ : light_).value_or(theme.accentNormal);
}

void TimeChart::prepare() const {
    if (prepared_ && preparedW_ == plot_.w) return;
    prepared_  = true;
    preparedW_ = plot_.w;
    shown_.clear();
    peak_ = 0;
    step_ = 0;
    const double start = now_ - visibleSpan();
    auto first = std::lower_bound(points_.begin(), points_.end(), start,
                                  [](const Point& p, double time) { return p.time < time; });
    const size_t room  = static_cast<size_t>(std::max(plot_.w / px(kPointWidth), 2));
    if (static_cast<size_t>(points_.end() - first) <= room) {
        if (first != points_.begin()) --first; // The line comes in from beyond the edge
        shown_.assign(first, points_.end());
    } else {
        // Steps are fixed in time and double as the span grows, so a point
        // stays in its step while the line scrolls
        step_ = std::exp2(std::ceil(std::log2(visibleSpan() / static_cast<double>(room))));
        while (first != points_.begin() && (first - 1)->time >= start - 2 * step_) --first;
        for (auto it = first; it != points_.end();) {
            const double slot = std::floor(it->time / step_);
            double sum = 0;
            int count  = 0;
            Point last = *it;
            for (; it != points_.end() && std::floor(it->time / step_) == slot; ++it) {
                last = *it;
                if (!std::isfinite(it->value)) continue;
                sum += it->value;
                ++count;
            }
            // The newest step isn't full yet: it ends at the newest point
            shown_.push_back({it == points_.end() ? last.time : (slot + 0.5) * step_,
                              count ? sum / count : std::numeric_limits<double>::quiet_NaN()});
        }
    }
    for (const Point& p : shown_) {
        if (std::isfinite(p.value)) peak_ = std::max(peak_, p.value);
    }
}

double TimeChart::axisStep() const {
    prepare();
    const double top = std::max(peak_, minMaximum_);
    if (top <= 0) return 1.0 / kDivisions;
    const double least = top / kDivisions;
    const double unit  = std::pow(10.0, std::floor(std::log10(least)));
    for (const double nice : {1.0, 2.0, 2.5, 5.0}) {
        if (nice * unit >= least * (1 - 1e-9)) return nice * unit;
    }
    return 10 * unit;
}

double TimeChart::axisMaximum() const { return axisStep() * kDivisions; }

void TimeChart::setHoverPosition(std::optional<double> position) {
    if (position) position = std::clamp(*position, 0.0, 1.0);
    hoverByKey_ = false;
    if (position == hover_) return;
    hover_ = position;
    invalidate(false);
}

void TimeChart::userHover(std::optional<double> position, bool byKey) {
    const auto before = hover_;
    setHoverPosition(position);
    hoverByKey_ = byKey && position;
    if (hover_ != before && onHoverChanged) onHoverChanged();
}

std::optional<TimeChart::Point> TimeChart::hoveredPoint() const {
    if (!hover_) return std::nullopt;
    prepare();
    const double span = visibleSpan(), start = now_ - span, at = start + *hover_ * span;
    const Point* nearest = nullptr;
    for (const Point& p : shown_) {
        if (p.time < start) continue;
        if (!nearest || std::abs(p.time - at) < std::abs(nearest->time - at)) nearest = &p;
    }
    // Not where there is no line: before the first point, or in a gap
    if (!nearest || !std::isfinite(nearest->value)) return std::nullopt;
    const double reach = std::max(step_, span / 50);
    if (at < shown_.front().time - reach || at > shown_.back().time + reach) return std::nullopt;
    return *nearest;
}

bool TimeChart::handleEvent(const SDL_Event& e) {
    if (e.type != SDL_EVENT_MOUSE_MOTION || !plot_.w) return false;
    const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
    const auto before = hover_;
    const SDL_Rect reach = {plot_.x, bounds.y, bounds.x + bounds.w - plot_.x, bounds.h};
    if (contains(reach, x, y)) {
        userHover(static_cast<double>(x - plot_.x) / std::max(plot_.w - 1, 1), false);
    } else if (hover_ && !hoverByKey_ && mouseHover_) {
        userHover(std::nullopt, false);
    }
    mouseHover_ = contains(reach, x, y);
    return hover_ != before;
}

bool TimeChart::handleKey(const SDL_KeyboardEvent& key) {
    if (!key.down || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) return false;
    const double at = hover_.value_or(1.0);
    switch (key.key) {
    case SDLK_LEFT:  userHover(hover_ ? at - 1 / kKeySteps : at, true); return true;
    case SDLK_RIGHT: userHover(at + 1 / kKeySteps, true); return true;
    case SDLK_HOME:  userHover(0.0, true); return true;
    case SDLK_END:   userHover(1.0, true); return true;
    case SDLK_ESCAPE:
        if (!hover_) return false; // Left for the dialog's cancel button
        userHover(std::nullopt, true);
        return true;
    default: return false;
    }
}

void TimeChart::focusLeft() {
    if (!hoverByKey_) return;
    setHoverPosition(std::nullopt);
    notifyLater([this] { if (onHoverChanged) onHoverChanged(); });
}

void TimeChart::offsetBounds(int dx, int dy) {
    Widget::offsetBounds(dx, dy);
    plot_.x += dx;
    plot_.y += dy;
}

SDL_Point TimeChart::measureContent(const LayoutContext& ctx, SDL_Point) {
    const int line = ctx.textSize("0", ctx.fontFor(TextStyle::Caption)).y;
    return {px(kDefaultWidth), px(kDefaultHeight) + (timeAxis_ ? line : 0)};
}

CachedText& TimeChart::label(size_t index) {
    while (labels_.size() <= index) labels_.push_back(std::make_unique<CachedText>());
    return *labels_[index];
}

// The area and the line over it, with edges that fade over a pixel: SDL's
// geometry isn't antialiased by itself
void TimeChart::drawLine(RenderContext& ctx, SDL_Color color) const {
    const double span = visibleSpan(), start = now_ - span, top = axisMaximum();
    const float base = static_cast<float>(plot_.y + plot_.h);
    const auto place = [&](const Point& p) {
        return SDL_FPoint{static_cast<float>(plot_.x + (p.time - start) / span * (plot_.w - 1)),
                          static_cast<float>(base - std::max(p.value, 0.0) / top * plot_.h)};
    };
    const float half    = std::max(scale(), 1.0f); // Of a 2 px line
    const float inner   = half - 0.5f, outer = half + 0.5f;
    const SDL_FColor solid = toFloat(color), clear = toFloat(color, 0);
    const SDL_FColor area  = toFloat(color, ctx.theme.isDark ? 0.20f : 0.14f);

    std::vector<SDL_FPoint> run;
    std::vector<SDL_Vertex> fill, line;
    std::vector<int> fillIndex, lineIndex;
    const auto quad = [](std::vector<int>& index, int a, int b, int c, int d) {
        for (const int i : {a, b, c, b, d, c}) index.push_back(i);
    };
    const auto flush = [&] {
        for (size_t i = 0; run.size() > 1 && i < run.size(); ++i) {
            const auto normal = [&](size_t from) {
                const float dx = run[from + 1].x - run[from].x, dy = run[from + 1].y - run[from].y;
                const float length = std::max(std::sqrt(dx * dx + dy * dy), 1e-4f);
                return SDL_FPoint{-dy / length, dx / length};
            };
            const SDL_FPoint a = normal(i ? i - 1 : 0), b = normal(i + 1 < run.size() ? i : i - 1);
            SDL_FPoint n       = {a.x + b.x, a.y + b.y};
            const float length = std::max(std::sqrt(n.x * n.x + n.y * n.y), 1e-4f);
            n                  = {n.x / length, n.y / length};
            const float miter  = 1 / std::max(n.x * a.x + n.y * a.y, 0.5f); // Sharp peaks aren't drawn out
            const int l = static_cast<int>(line.size()), f = static_cast<int>(fill.size());
            for (const float side : {-outer, -inner, inner, outer}) {
                line.push_back({{run[i].x + n.x * side * miter, run[i].y + n.y * side * miter},
                                std::abs(side) == outer ? clear : solid, {0, 0}});
            }
            fill.push_back({run[i], area, {0, 0}});
            fill.push_back({{run[i].x, base}, area, {0, 0}});
            if (!i) continue;
            for (int k = 0; k < 3; ++k) quad(lineIndex, l - 4 + k, l + k, l - 3 + k, l + 1 + k);
            quad(fillIndex, f - 2, f, f - 1, f + 1);
        }
        run.clear();
    };
    for (const Point& p : shown_) {
        if (std::isfinite(p.value)) run.push_back(place(p));
        else flush();
    }
    flush();

    const int bleed = px(2);
    const ClipScope clip(ctx.renderer, {plot_.x, plot_.y - bleed, plot_.w + bleed, plot_.h + bleed + px(1)});
    if (clip.empty() || line.empty()) return;
    SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);
    // Every triangle gets vertices of its own: SDL's software renderer takes
    // some pairs that share an edge for a rectangle, and fills all of that
    const auto draw = [&](const std::vector<SDL_Vertex>& vertices, std::vector<int>& index) {
        std::vector<SDL_Vertex> own;
        own.reserve(index.size());
        for (int& i : index) {
            own.push_back(vertices[static_cast<size_t>(i)]);
            i = static_cast<int>(own.size()) - 1;
        }
        SDL_RenderGeometry(ctx.renderer, nullptr, own.data(), static_cast<int>(own.size()), index.data(),
                           static_cast<int>(index.size()));
    };
    draw(fill, fillIndex);
    draw(line, lineIndex);
}

void TimeChart::render(RenderContext& ctx) {
    if (bounds.w <= 0 || bounds.h <= 0) return;
    const Theme& theme  = ctx.theme;
    TTF_Font* font      = ctx.fontFor(TextStyle::Caption);
    const int lineH     = font ? TTF_GetFontHeight(font) : px(16);
    const SDL_Color ink = isEnabled() ? theme.textSecondary : theme.textDisabled;
    const auto width    = [&](const std::string& text) {
        int w = 0;
        if (font) TTF_GetStringSize(font, text.c_str(), text.size(), &w, nullptr);
        return w;
    };

    // The top and bottom labels are centered on their lines, the last dot on the right edge
    const int dot = px(kDotSize), below = timeAxis_ ? lineH + px(2) : lineH / 2;
    plot_.y = bounds.y + lineH / 2;
    plot_.h = std::max(bounds.h - lineH / 2 - below, 1);
    const int right = bounds.x + bounds.w - dot / 2;
    if (!plot_.w) plot_.w = bounds.w;

    const auto labelsFor = [&] {
        const double step = axisStep();
        std::vector<std::string> texts;
        for (int i = 0; i <= kDivisions; ++i) {
            texts.push_back(formatAxis ? formatAxis(step * i) : number(step * i, i ? decimalsFor(step) : 0));
        }
        return texts;
    };
    int gutter = px(axisWidth_);
    if (!axisWidth_) {
        for (const auto& text : labelsFor()) gutter = std::max(gutter, width(text) + px(kAxisGap));
    }
    plot_.x = bounds.x + gutter;
    plot_.w = std::max(right - plot_.x, 1);

    // Value axis: as many of the lines are labelled as have room
    const auto texts = labelsFor();
    int every        = 1;
    while (every < kDivisions && plot_.h * every / kDivisions < lineH) every *= 2;
    const int hair = std::max(px(1), 1);
    for (int i = 0; i <= kDivisions; ++i) {
        const int y = plot_.y + plot_.h - plot_.h * i / kDivisions;
        SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ctx.renderer, theme.divider.r, theme.divider.g, theme.divider.b, theme.divider.a);
        fillRect(ctx.renderer, {plot_.x, y, plot_.w, hair});
        if (i % every) continue;
        drawText(ctx, label(static_cast<size_t>(i)), texts[static_cast<size_t>(i)], ink, font,
                 plot_.x - px(kAxisGap) - width(texts[static_cast<size_t>(i)]), y - lineH / 2);
    }

    const double span = visibleSpan();
    const auto age    = [&](double seconds) { return formatAge ? formatAge(seconds) : defaultAge(seconds); };
    if (timeAxis_) {
        const int y = plot_.y + plot_.h + px(2);
        const std::string ends[] = {age(span), age(span / 2), age(0)};
        const int w[]            = {width(ends[0]), width(ends[1]), width(ends[2])};
        const int x[] = {plot_.x, plot_.x + (plot_.w - w[1]) / 2, bounds.x + bounds.w - w[2]};
        for (size_t i = 0; i < 3; ++i) {
            // The middle one only between the others
            if (i == 1 && (x[1] < x[0] + w[0] + px(8) || x[1] + w[1] + px(8) > x[2])) continue;
            drawText(ctx, label(kDivisions + 1 + i), ends[i], ink, font, x[i], y);
        }
    }

    const SDL_Color color = lineColorIn(theme);
    drawLine(ctx, color);
    const double top   = axisMaximum(), start = now_ - span;
    const auto drawDot = [&](const Point& p) {
        const int x = plot_.x + static_cast<int>(std::lround((p.time - start) / span * (plot_.w - 1)));
        const int y = plot_.y + plot_.h - static_cast<int>(std::lround(std::max(p.value, 0.0) / top * plot_.h));
        fillRoundedRect(ctx.renderer, {x - dot / 2, y - dot / 2, dot, dot}, dot / 2, color);
    };
    if (!shown_.empty() && shown_.back().time >= start && std::isfinite(shown_.back().value)) drawDot(shown_.back());

    if (hover_ && isEnabled()) {
        const int x = plot_.x + static_cast<int>(std::lround(*hover_ * (plot_.w - 1)));
        SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(ctx.renderer, ink.r, ink.g, ink.b, 150);
        fillRect(ctx.renderer, {x, plot_.y, hair, plot_.h});
        if (const auto point = hoveredPoint()) {
            drawDot(*point);
            TTF_Font* strong        = ctx.fontFor(TextStyle::CaptionStrong);
            const std::string value = formatValue ? formatValue(point->value) : defaultValue(point->value);
            tipValue_.prepare(ctx, value, theme.toolTipText, strong);
            tipAge_.prepare(ctx, age(now_ - point->time), theme.textSecondary, font);
            const int pad = px(6), gap = px(8);
            const int w = tipValue_.width + tipAge_.width + gap + 2 * pad, h = lineH + px(4);
            int left    = x + gap;
            if (left + w > bounds.x + bounds.w) left = std::max(x - gap - w, bounds.x);
            // Above or below the point, whichever leaves it in view
            const bool high = std::max(point->value, 0.0) / top > 0.5;
            const int y     = high ? plot_.y + plot_.h - h - px(2) : plot_.y + px(2);
            fillRoundedRectWithBorder(ctx.renderer, {left, y, w, h}, px(4), theme.toolTipBg, theme.toolTipBorder, hair);
            tipValue_.draw(ctx, left + pad, y + (h - tipValue_.height) / 2);
            tipAge_.draw(ctx, left + pad + tipValue_.width + gap, y + (h - tipAge_.height) / 2);
        }
    }
    if (isFocused() && ctx.focusVisible) {
        strokeRoundedRect(ctx.renderer, bounds, px(theme.cornerRadius), theme.focusRing, hair);
    }
}

} // namespace velo
