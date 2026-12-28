#pragma once

#include "velo/Widgets.h"

#include <functional>
#include <string>
#include <vector>

namespace velo {

// ============================================================================
// CHECK BOXES & RADIO BUTTONS
// ============================================================================

// --- ToggleButton: a mark (box or circle) followed by its text ---
// Clicking it, or Space while it is focused, toggles or checks it; Enter is
// left to the window's default button. Left-aligned by default, so only the
// mark and its text take clicks (halign="stretch" makes the whole row count).
class ToggleButton : public ButtonBase {
public:
    static constexpr int kMarkSize  = 20;
    static constexpr int kTextGap   = 8; // Between the mark and the text
    static constexpr int kMinHeight = 32;

    void setText(const std::string& newText);
    const std::string& getText() const { return text; }

    bool isChecked() const { return checked; }

    void render(RenderContext& ctx) override;

protected:
    explicit ToggleButton(std::string txt);

    // The mark and its text, at least kMinHeight tall
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

    // The size of its mark, in logical pixels
    virtual SDL_Point markSize() const { return {kMarkSize, kMarkSize}; }

    // Draws the box or circle in rect, markSize() large (scaled)
    virtual void renderMark(RenderContext& ctx, const SDL_Rect& rect) = 0;

    // The mark's fill for the current state: the accent color while checked
    SDL_Color markFill(const Theme& theme) const;
    SDL_Color markBorder(const Theme& theme) const; // While unchecked
    SDL_Color markColor(const Theme& theme) const;  // The check mark or dot, while checked

    bool checked = false;

private:
    std::string text;
    CachedText cache;
    TextMeasureCache measured;
};

// --- CheckBox: turns an option on or off ---
// With setSwitch(true) it is drawn as a toggle switch, a knob in a rounded
// track, as Windows 11 has them for settings that apply at once. It works the
// same otherwise; the knob slides as the user toggles it, unless animations
// are off (Application::animations()).
class CheckBox : public ToggleButton {
public:
    std::function<void()> onChanged; // After the user checked or unchecked it (not after setChecked)

    explicit CheckBox(std::string txt = "");

    static constexpr int kSwitchWidth = 40; // Of a switch's track, kMarkSize tall

    void setChecked(bool value);

    bool isSwitch() const { return switch_; }
    void setSwitch(bool isSwitch) { setField(switch_, isSwitch); } // Its mark is wider

    // Toggles it and calls onChanged, as a click does
    void click() override;

    Uint64 nextTick() const override { return slideDue_; }
    bool tick(Uint64 now) override;

protected:
    SDL_Point markSize() const override { return {switch_ ? kSwitchWidth : kMarkSize, kMarkSize}; }
    void renderMark(RenderContext& ctx, const SDL_Rect& rect) override;

private:
    void renderSwitch(RenderContext& ctx, const SDL_Rect& rect);

    bool switch_      = false;
    float slide_      = 0.0f; // How far from its place the knob is drawn while it slides there
    Uint64 slideDue_  = 0;    // Its next frame; 0 while it is still
    Uint64 slideLast_ = 0;    // The last one
};

// --- RadioButton: one choice out of a group ---
// Checking a radio button unchecks the others in its group. Radio buttons with
// the same group name form a group wherever they are in the window; those
// without one form a group with the other unnamed radio buttons of their parent.
//
// A group is a single tab stop: Tab reaches its checked button, or its first
// while none is checked. The arrow keys then move to the previous (Up, Left)
// or next (Down, Right) button of the group, wrapping around, and check it.
class RadioButton : public ToggleButton {
public:
    std::string group;
    std::function<void()> onChecked; // After the user checked it (not after setChecked)

    explicit RadioButton(std::string txt = "", std::string groupName = "");

    // Checking it unchecks the others in its group
    void setChecked(bool value);

    // The radio buttons of its group in markup order, including this one
    std::vector<RadioButton*> groupMembers() const;

    // Checks it and calls onChecked, unless it is checked already
    void click() override;

    bool inTabOrder() const override;
    TabGroup tabGroup() const override;
    bool handleKey(const SDL_KeyboardEvent& key) override;

protected:
    void renderMark(RenderContext& ctx, const SDL_Rect& rect) override;
};

} // namespace velo
