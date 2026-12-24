#pragma once

#include "velo/Image.h"
#include "velo/Widget.h"

#include <functional>
#include <string>

namespace velo {

// --- StackPanel Widget (Vertical or Horizontal Auto-Layout) ---
// Children are placed one after another, each getting its desired size along
// the stacking direction and the panel's full content size across it.
class StackPanel : public Widget {
public:
    enum class Orientation { Vertical, Horizontal };

    Orientation orientation() const { return orientation_; }
    int padding() const { return padding_; } // Around the children, on every side
    int spacing() const { return spacing_; } // Between children

    void setOrientation(Orientation orientation) { setField(orientation_, orientation); }
    void setPadding(int padding) { setField(padding_, padding); }
    void setSpacing(int spacing) { setField(spacing_, spacing); }

    bool dragsWindowAt(int, int) const override { return true; }
    void layout(const SDL_Rect& rect) override;
    bool seeThrough() const override { return true; } // Draws nothing of its own

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    Orientation orientation_ = Orientation::Vertical;
    int padding_             = 20;
    int spacing_             = 12;
};

// --- Label Widget ---
// Sizes to its text (at least kMinHeight tall); the text is vertically centered.
// Its color is a theme color (the theme's textPrimary or textSecondary, so it
// follows theme changes) or a fixed one, and its text style sets the font
// size and weight (TextStyle::Body by default).
//
// Each '\n' in the text starts a new line. With setWrap(true), lines also
// wrap between words to fit the width the label's parent can give it (see
// WrappedText); the label is then as wide as its longest line.
//
// Text that doesn't fit is drawn past the label's edge unless it wraps or
// setTrim() cuts it short with an ellipsis: at the end, or in the middle for
// a path, whose file name then stays readable. For a single line of text.
class Label : public Widget {
public:
    static constexpr int kMinHeight = 26;

    enum class Tone { Primary, Secondary };

    explicit Label(std::string txt, Tone tone = Tone::Primary);
    Label(std::string txt, SDL_Color fixedColor);

    void setText(const std::string& newText);
    const std::string& getText() const { return text; }

    bool dragsWindowAt(int, int) const override { return true; }

    void setTone(Tone newTone);
    void setColor(SDL_Color newColor);
    SDL_Color colorIn(const Theme& theme) const; // The color it draws with

    void setTextStyle(TextStyle newStyle);
    TextStyle textStyle() const { return style; }

    void setWrap(bool wrap) { setField(wrap_, wrap); }
    bool wraps() const { return wrap_; }

    enum class Trim { None, End, Middle };
    void setTrim(Trim trim) { setField(trim_, trim); }
    Trim trim() const { return trim_; }
    const std::string& shownText() const { return shown_; } // As last drawn

    void render(RenderContext& ctx) override;

protected:
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    std::string text;
    Tone tone       = Tone::Primary;
    TextStyle style = TextStyle::Body;
    SDL_Color color = {0, 0, 0, 255}; // Only if fixed
    bool fixed      = false;
    bool wrap_      = false;
    Trim trim_      = Trim::None;
    std::string shown_;
    CachedText cache;
    WrappedText measured;
};

// --- ButtonBase: pressing and clicking, shared by buttons, check boxes and radio buttons ---
// A left-button press inside and release inside clicks. While focused, Space
// presses it and clicks on release; moving the focus away first cancels.
class ButtonBase : public Widget {
public:
    bool isHovered() const { return hovered; }
    bool isPressed() const { return pressed || spaceDown; }

    // What a click or key press does
    virtual void click() = 0;

    bool acceptsFocus() const override { return true; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;

protected:
    void focusChanged(bool focused) override;

    bool isPointInside(int x, int y) const;

private:
    bool hovered   = false;
    bool pressed   = false; // By the mouse
    bool spaceDown = false; // By the Space key, until it is released
};

// --- Button Widget ---
// Clicked with the mouse, or while focused like a native button: Space presses
// it and clicks on release, Enter clicks at once.
class Button : public ButtonBase {
public:
    std::function<void()> onClick;

    Button(std::string txt, int w, int h);

    void setText(const std::string& newText);
    const std::string& getText() const { return text; }

    // The default button: Enter clicks it unless the focused widget uses
    // Enter; drawn in the accent color with a stronger border
    bool isDefault() const { return default_; }
    void setDefault(bool isDefault) { setField(default_, isDefault, false); }

    // The cancel button: Esc clicks it unless something else uses Esc
    bool isCancel() const { return cancel_; }
    void setCancel(bool isCancel) { cancel_ = isCancel; }

    // Optional icon drawn left of the text (or centered alone when text is empty)
    const std::shared_ptr<const Image>& icon() const { return icon_; }
    void setIcon(std::shared_ptr<const Image> icon);
    int iconSize() const { return iconSize_; }
    void setIconSize(int size) { setField(iconSize_, std::max(size, 1)); }
    bool isMonochromeIcon() const { return monochromeIcon_; }
    void setMonochromeIcon(bool monochrome) { setField(monochromeIcon_, monochrome, false); }

    // Optional toggle state (e.g. toolbar filter buttons): clicking flips isChecked() before onClick runs
    bool isCheckable() const { return checkable_; }
    void setCheckable(bool checkable) { setField(checkable_, checkable, false); }
    bool isChecked() const { return checked_; }
    void setChecked(bool checked) { setField(checked_, checked, false); }

    // Calls onClick, as a click or key press does
    void click() override;

    bool handleKey(const SDL_KeyboardEvent& key) override;
    void render(RenderContext& ctx) override;

protected:
    // Used when width/height are 0: the text plus kPaddingX on each side
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;

private:
    static constexpr int kPaddingX        = 16;
    static constexpr int kMinHeight       = 38;
    static constexpr int kDefaultIconSize = 16;
    static constexpr int kIconGap         = 8;

    bool default_        = false;
    bool cancel_         = false;
    bool checkable_      = false;
    bool checked_        = false;
    bool monochromeIcon_ = false;
    int iconSize_        = kDefaultIconSize;
    std::shared_ptr<const Image> icon_;
    std::string text;
    CachedText cache;
    TextMeasureCache measured;
};

} // namespace velo
