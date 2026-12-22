// Two time charts over one time axis: made-up temperatures and fan speeds,
// four a second. Move the pointer over either chart to mark the same moment in
// both, or Tab to one and use the arrow keys. The combo box picks how much time
// they show.
#include <velo/Application.h>
#include <velo/ComboBox.h>
#include <velo/TimeChart.h>
#include <velo/Widgets.h>

#include <SDL3/SDL_main.h> // Entry point: WinMain on Windows
#include <SDL3/SDL_messagebox.h>

#include <cmath>
#include <cstdio>
#include <exception>
#include <memory>

namespace {

constexpr const char* kMarkup = R"xaml(
<Window title="Time charts" width="560" height="380">
    <Grid rows="auto,auto,*,auto,*" padding="20" rowspacing="4">
        <ComboBox id="span" row="0" width="180" halign="right" selectedindex="0">
            <Item text="Last minute" />
            <Item text="Last 5 minutes" />
            <Item text="Everything" />
        </ComboBox>
        <Label row="1" text="Temperature (°C)" style="bodystrong" />
        <TimeChart id="temperature" row="2" axiswidth="44" timeaxis="false" color="#C42B1C" darkcolor="#FF7882" />
        <Label row="3" text="Fan (rpm)" style="bodystrong" />
        <TimeChart id="fan" row="4" axiswidth="44" />
    </Grid>
</Window>
)xaml";

// Ticks four times a second; takes no room
class Sensor : public velo::Widget {
public:
    std::function<void(double seconds)> onSample;

    void start() {
        next_ = SDL_GetTicks();
        startTicking();
    }
    Uint64 nextTick() const override { return next_; }
    bool tick(Uint64 now) override {
        next_ = now + 250;
        onSample(static_cast<double>(now) / 1000);
        return false; // The charts ask for a repaint themselves
    }

private:
    Uint64 next_ = 0;
};

} // namespace

int main(int, char**) try {
    velo::Application app;
    velo::Window& window = app.createWindow(kMarkup);
    auto* temperature    = window.getById<velo::TimeChart>("temperature");
    auto* fan            = window.getById<velo::TimeChart>("fan");
    auto* span           = window.getById<velo::ComboBox>("span");

    temperature->formatValue    = [](double v) {
        char text[32];
        std::snprintf(text, sizeof(text), "%.1f °C", v);
        return std::string(text);
    };
    fan->formatValue            = [](double v) { return std::to_string(std::lround(v)) + " rpm"; };
    temperature->onHoverChanged = [=] { fan->setHoverPosition(temperature->hoverPosition()); };
    fan->onHoverChanged         = [=] { temperature->setHoverPosition(fan->hoverPosition()); };
    span->onSelectionChanged    = [=] {
        const double seconds[] = {60, 300, 0};
        temperature->setTimeSpan(seconds[span->selectedIndex()]);
        fan->setTimeSpan(seconds[span->selectedIndex()]);
    };

    auto sensor      = std::make_unique<Sensor>();
    sensor->onSample = [=](double t) {
        const double heat = 55 + 14 * std::sin(t / 9) + 2 * std::sin(t * 2.3);
        temperature->addPoint(t, heat);
        fan->addPoint(t, heat < 50 ? 0 : (heat - 45) * 70);
    };
    Sensor* started = sensor.get();
    window.document().root->addChild(std::move(sensor));
    started->start();
    return app.run();
} catch (const std::exception& e) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Time charts", e.what(), nullptr);
    return 1;
}
