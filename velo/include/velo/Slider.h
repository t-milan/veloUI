#pragma once

#include "velo/Widget.h"

#include <functional>
#include <vector>

namespace velo {

// ============================================================================
// SLIDER
// ============================================================================
// Picks a value in a range by dragging a thumb along a track, like Windows
// 11's slider. The track up to the thumb is drawn in the accent color. A
// horizontal slider has its minimum on the left, a vertical one at the bottom.
//  - Mouse: pressing the thumb drags it; pressing the track elsewhere moves
//    the thumb there at once and drags it from there. The drag goes on while
//    the button is held, even outside the slider.
//  - Keys while focused: Left/Down and Right/Up change the value by step
//    (by a hundredth of the range when step is 0), PgDn/PgUp by pageStep,
//    Home and End go to the minimum and the maximum.
//  - The wheel over it, focused or not, with setWheelStep(): up for more.
//  - Values the user picks are snapped to the nearest multiple of step from
//    the minimum (step 0: any value), and kept within the range.
//
// Ticks are short marks across the track: one every tickFrequency from the
// minimum, and one at each value of ticks, such as 100 on a zoom slider.
//
// It stretches along its parent by default; along its own axis it wants
// kDefaultLength, across it kThickness (enough for the thumb), so a smaller
// height, such as 24 on a toolbar, still fits it.
class Slider : public Widget {
public:
    enum class Orientation { Horizontal, Vertical };

    static constexpr int kDefaultLength = 120;
    static constexpr int kThickness     = 32;
    static constexpr int kThumbSize     = 20; // Outer disc
    static constexpr int kTrackWidth    = 4;
    static constexpr int kTickLength    = 12; // Across the track

    // After the user changed the value, as often as it changes while dragging
    // (not after setValue() or setRange())
    std::function<void()> onValueChanged;

    // After a drag of the thumb ended with the button's release, whether or
    // not it changed the value: for what is too slow to do at every step of
    // it, such as writing a file (isDragging() tells onValueChanged to leave it)
    std::function<void()> onDragEnded;

    Slider();

    double minimum() const { return minimum_; }
    double maximum() const { return maximum_; }
    double value() const { return value_; }
    double step() const { return step_; }
    double pageStep() const { return pageStep_; }
    Orientation orientation() const { return orientation_; }

    // A maximum below minimum is taken as minimum. The value moves into the new range.
    void setRange(double minimum, double maximum);
    void setValue(double value); // Kept within the range, not snapped to step
    void setStep(double step) { step_ = step > 0 ? step : 0; }
    void setPageStep(double pageStep) { pageStep_ = pageStep > 0 ? pageStep : 0; }
    // How much a notch of the wheel changes the value while the pointer is over
    // the slider. 0, the default: not at all, and the wheel scrolls what the
    // slider is in, which passes under the pointer as it scrolls. Otherwise the
    // slider keeps the wheel, also at the ends of its range.
    double wheelStep() const { return wheelStep_; }
    void setWheelStep(double wheelStep) { wheelStep_ = wheelStep > 0 ? wheelStep : 0; }
    void setOrientation(Orientation orientation) { setField(orientation_, orientation); }

    double tickFrequency() const { return tickFrequency_; }
    const std::vector<double>& ticks() const { return ticks_; }
    void setTickFrequency(double frequency); // 0: none
    void setTicks(std::vector<double> ticks);

    bool isDragging() const { return dragging_; }
    bool isThumbHovered() const { return hovered_; }

    // The thumb's outer disc, in window coordinates
    SDL_Rect thumbRect() const;

    // Where value would put the thumb's center along the track, in window
    // coordinates (x if horizontal, y if vertical), and the other way round
    int positionOf(double value) const;
    double valueAt(int position) const;

    bool acceptsFocus() const override { return true; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    bool vertical() const { return orientation_ == Orientation::Vertical; }

    // Where the thumb's center can go: its first and last positions along the track
    int trackStart() const;
    int trackEnd() const;

    double snapped(double value) const; // To step, within the range

    // Sets the value as the user picked it and reports a change
    bool userValue(double value);

    bool wheel(const SDL_MouseWheelEvent& e);

    // The thumb's center to position (along the track), keeping the press's offset from it
    bool dragTo(int x, int y);

    double minimum_       = 0;
    double maximum_       = 100;
    double value_         = 0;
    double step_          = 1;
    double pageStep_      = 10;
    double wheelStep_     = 0;
    double tickFrequency_ = 0;
    std::vector<double> ticks_;
    Orientation orientation_ = Orientation::Horizontal;

    bool hovered_   = false; // The pointer is over the thumb
    bool dragging_  = false;
    double wheelRest_ = 0; // Parts of a notch turned, from a touchpad or a fine wheel
    int dragOffset_ = 0; // From the thumb's center to where it was pressed, along the track
};

} // namespace velo
