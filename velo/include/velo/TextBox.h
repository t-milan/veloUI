#pragma once

#include "velo/Widget.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace velo {

// ============================================================================
// TEXT BOX (Single-Line Text Entry)
// ============================================================================
// Behaves like a native edit box. While focused:
//  - Typing inserts at the caret, replacing the selection
//  - Left/Right and Home/End move the caret, Ctrl+Left/Right by words; with
//    Shift they extend the selection
//  - Backspace/Delete remove a character or the selection, with Ctrl a word
//  - Ctrl+A selects everything. Ctrl+C/X/V (or Ctrl+Ins, Shift+Del, Shift+Ins)
//    copy, cut and paste; pasting keeps only the first line. Ctrl+Z undoes,
//    Ctrl+Y or Ctrl+Shift+Z redoes.
//  - Enter, Esc, Tab, Up/Down and other Ctrl shortcuts are left to the window,
//    so default and cancel buttons, Tab and menu shortcuts keep working
// With the mouse, a click places the caret, Shift+click and dragging select,
// a double-click selects a word and a triple-click everything; clicking on
// goes round again from the caret.
//
// Its standard context menu has Undo, Cut, Copy, Paste, Delete and Select All,
// enabled when they can act. A right-click focuses the box first and, outside
// the selection, places the caret, so the commands act where it was clicked.
//
// Text wider than the box scrolls to keep the caret in view. The caret blinks
// for kBlinkTimeoutMs after the last input and then stays on, so an idle window
// still uses no CPU. Positions (caret, selection) are byte offsets into the
// UTF-8 text, always at code point boundaries.
class TextBox : public Widget {
public:
    static constexpr int kMinHeight         = 32;
    static constexpr int kDefaultWidth      = 160; // Content width without an explicit width
    static constexpr int kPaddingX          = 8;
    static constexpr Uint64 kBlinkMs        = 530;   // Windows' default caret blink time
    static constexpr Uint64 kBlinkTimeoutMs = 10000; // As GTK; then the caret stays on
    static constexpr size_t kUndoLimit      = 100;

    // Shown dimmed while the text is empty
    const std::string& placeholder() const { return placeholder_; }
    void setPlaceholder(const std::string& placeholder) { setField(placeholder_, placeholder, false); }

    // The smaller caption font (window chrome's) rather than the body font, as
    // in a compact tab control's rename box
    bool usesCaptionFont() const { return captionFont_; }
    void setCaptionFont(bool caption) { setField(captionFont_, caption); }

    // The font of a text style instead (see TextStyle), whatever
    // setCaptionFont() says: a list view's edit box uses its cells' font, so
    // the text stays where it was when the box appears
    bool usesTextStyle() const { return styled_; }
    TextStyle textStyle() const { return style_; }
    void setTextStyle(TextStyle style);

    // Between the box's sides and its text, in logical pixels (at least 1);
    // kPaddingX by default
    int paddingX() const { return paddingX_; }
    void setPaddingX(int padding) { setField(paddingX_, std::max(padding, 1), false); }

    // The height of a line of text in its font, in window pixels, from the
    // last measure: its text is drawn that tall, centered in the box
    int lineHeight() const { return lineHeight_; }

    // Wrapping, off by default: the text breaks into lines that fit the box,
    // before a word that doesn't fit and between the characters of a word too
    // wide for a line of its own, and each line is centered, as in the box
    // that renames an item under its icon in a list view. The text is still
    // one line of text (typing and pasting take no line breaks); the box
    // doesn't scroll sideways. Up and Down move the caret a line, keeping
    // where it is across, and Home and End go to the ends of its line (with
    // Ctrl, of the text); at the first and last lines Up and Down do
    // nothing, but the box takes them. Its height is its owner's to set:
    // heightFor() says how tall it must be for all its lines.
    bool isWrapping() const { return wrapping_; }
    void setWrapping(bool wrap);

    // With wrapping, the height in window pixels a box width window pixels
    // wide needs to show all its lines (in the last measure's font): its
    // border, a little padding and the lines a line skip apart
    int heightFor(int width) const;

    // The lines the text takes in the box as laid out: 1 without wrapping
    int lineCount() const { return wrapping_ ? static_cast<int>(lines_.size()) : 1; }

    // Whether its context menu is open: the standard one, or the one it was given
    bool isMenuOpen() const;
    void closeMenu();

    std::function<void()> onTextChanged; // After the user changed the text (not after setText)

    explicit TextBox(std::string txt = "");
    ~TextBox() override;

    // Replaces the text, puts the caret at its end and clears the undo history
    void setText(std::string_view newText);
    const std::string& getText() const { return text_; }

    size_t caret() const { return caret_; }
    size_t selectionStart() const { return std::min(caret_, anchor_); }
    size_t selectionEnd() const { return std::max(caret_, anchor_); }
    bool hasSelection() const { return caret_ != anchor_; }
    std::string selectedText() const;

    // Selects from anchor to caret (clamped, and moved back to code point
    // boundaries); select(n, n) just places the caret
    void select(size_t anchor, size_t caret);
    void selectAll() { select(0, text_.size()); }

    int scrollOffset() const { return scrollX_; } // Pixels of text scrolled out on the left
    bool caretVisible() const { return caretOn_; } // Blink phase; drawn only while focused

    bool acceptsFocus() const override { return true; }
    bool takesFocusOnRightClick() const override { return true; }
    bool wantsTextInput() const override { return true; }
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    bool handleTextInput(std::string_view input) override;
    Uint64 nextTick() const override;
    bool tick(Uint64 now) override;
    void layout(const SDL_Rect& rect) override;
    void render(RenderContext& ctx) override;

protected:
    // kDefaultWidth wide; tall enough for a line of text, at least kMinHeight
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    void focusChanged(bool focused) override;
    ContextMenu* standardContextMenu() override; // Made on first use

private:
    static constexpr int kPaddingY     = 6;
    static constexpr int kWrapPaddingY = 2; // Above and below the lines of a wrapping box

    // The bytes of the text on a line, with wrapping; the spaces where it
    // breaks are on neither line
    struct Line {
        size_t start = 0;
        size_t end   = 0;
    };

    enum class Edit { None, Typing, Deleting, Other }; // Consecutive typing or deleting undoes as one step

    struct Snapshot {
        std::string text;
        size_t caret  = 0;
        size_t anchor = 0;
    };

    void moveCaret(size_t to, bool extend);
    void replaceSelection(std::string_view replacement, Edit kind);
    void deleteBackward(bool word);
    void deleteForward(bool word);
    void copy() const;
    void cut();
    void paste();
    void undo();
    void redo();
    void restore(std::vector<Snapshot>& from, std::vector<Snapshot>& to);
    void textEdited(); // After any edit by the user: scroll, caret, onTextChanged

    size_t wordLeft(size_t from) const;  // Start of the word before from (Ctrl+Left)
    size_t wordRight(size_t from) const; // Start of the next word after from (Ctrl+Right)
    void selectWordAt(size_t index);

    int textWidth(size_t bytes) const; // Width of the first bytes of the text
    size_t indexAt(int x) const;       // The code point boundary nearest to window x
    size_t hitIndex(int x, int y) const; // Nearest to window x, y: indexAt(), or with wrapping on its line

    // Wrapping
    int spanWidth(size_t start, size_t end) const;            // Of bytes start up to end of the text
    void breakLines(int width, std::vector<Line>& out) const; // The lines at a text width
    void wrapLines();                                         // lines_ for the bounds, after a change
    size_t lineOf(size_t index) const;                        // The line index is on
    int lineLeft(size_t line) const;                          // Window x where its text starts: centered
    int linesTop() const;                                     // Window y of the first line
    int lineX(size_t index) const;                            // Window x of index on its line
    size_t indexOnLine(size_t line, int x) const;             // The boundary of that line nearest to window x
    int lineSkip() const { return lineSkip_ > 0 ? lineSkip_ : lineHeight_; }
    void renderWrapped(RenderContext& ctx, TTF_Font* font, const SDL_Rect& view);
    void scrollToCaret();
    void restartBlink();
    void updateCursor(); // I-beam while hovered

    std::string text_;
    size_t caret_  = 0;
    size_t anchor_ = 0; // Other end of the selection; equals caret_ without one
    int scrollX_   = 0;

    std::vector<Snapshot> undo_, redo_;
    Edit lastEdit_ = Edit::None;

    bool hovered_  = false;
    bool dragging_ = false;
    SDL_Cursor* ibeam_ = nullptr;

    bool caretOn_      = true;
    Uint64 blinkStart_ = 0;
    Uint64 nextBlink_  = 0; // 0: not blinking

    // From the last measure pass, for caret positions and hit testing
    TTF_Font* font_ = nullptr;
    std::function<SDL_Point(const std::string&)> measureText_;
    int lineHeight_ = 0;
    int lineSkip_   = 0;

    bool wrapping_ = false;
    std::vector<Line> lines_; // With wrapping, at the bounds' width; at least one
    std::vector<std::unique_ptr<CachedText>> lineTexts_; // A line each, as drawn

    std::string placeholder_;
    bool captionFont_ = false;
    bool styled_      = false; // style_ says which font, not captionFont_
    TextStyle style_  = TextStyle::Body;
    int paddingX_     = kPaddingX;
    std::unique_ptr<ContextMenu> standardMenu_;
    CachedText textCache_, placeholderCache_;
};

} // namespace velo
