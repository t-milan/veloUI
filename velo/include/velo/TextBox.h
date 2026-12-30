#pragma once

#include "velo/Image.h"
#include "velo/Widget.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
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
//
// Suggestions: the app can give the box rows to show in a list below it as
// the user types (setSuggestions()), as an address bar suggests paths. The
// focus stays in the box; Up/Down move a highlight through the rows and put
// its text in the box, Enter or a click chooses one, Esc closes the list.

// A row of a text box's suggestion list
struct Suggestion {
    std::string text;            // Shown, and put in the box when highlighted or chosen
    std::shared_ptr<Image> icon; // Drawn before the text, 16 logical pixels; null for none
};

class TextBox : public Widget {
public:
    static constexpr int kMinHeight         = 32;
    static constexpr int kDefaultWidth      = 160; // Content width without an explicit width
    static constexpr int kPaddingX          = 8;
    static constexpr int kClearButtonSize   = 20;  // Clear 'x' button width and height, square
    static constexpr int kClearGlyph        = 8;   // The cross on the clear button
    static constexpr Uint64 kBlinkMs        = 530;   // Windows' default caret blink time
    static constexpr Uint64 kBlinkTimeoutMs = 10000; // As GTK; then the caret stays on
    static constexpr size_t kUndoLimit      = 100;

    // Shown dimmed while the text is empty
    const std::string& placeholder() const { return placeholder_; }
    void setPlaceholder(const std::string& placeholder) { setField(placeholder_, placeholder, false); }

    // Shows a clear ('x') button at the right end of the box while it holds
    // text (and is enabled and single-line). Clicking it clears the text as a
    // user edit (running onTextChanged and pushing an undo step). Off by default.
    bool hasClearButton() const { return clearButton_; }
    void setClearButton(bool show);
    // In window coordinates; empty while the button isn't shown
    SDL_Rect clearButtonRect() const;

    // Masked, for a password: every character shows as a dot, and the text
    // can't be copied or cut. A double-click and the keys that go by words
    // take all of it, as where its words end isn't told either. getText() has
    // the text as typed. On one line only: it turns wrapping off. Off by default.
    bool isMasked() const { return masked_; }
    void setMasked(bool masked);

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
    bool isHovered() const { return hovered_; } // The pointer is over it, and an I-beam
    void closeMenu();

    std::function<void()> onTextChanged; // After the user changed the text (not after setText)

    // --- Suggestions ---
    // Rows the app suggests, shown in a list below the box (above it without
    // room below), at least as wide as the box, as a combo box's open list.
    // The box never makes rows up, filters or sorts them. A non-empty list
    // opens the list, or replaces the rows of the open one; an empty one
    // closes it. Ignored while the box doesn't have the focus. Replacing the
    // rows keeps the highlight on a row with the same text, else drops it,
    // leaving the text in the box as it is.
    //
    // While the list is open the focus stays in the box and editing works as
    // ever (running onTextChanged, the list staying open). Down/Up highlight
    // the next/previous row, round through none; PgDn/PgUp move a page,
    // stopping at the ends. A highlighted row's text goes into the box, and
    // with none the box goes back to what was typed; neither runs
    // onTextChanged. Any edit drops the highlight. Enter chooses the
    // highlighted row, or with none closes the list and goes on as ever. Esc
    // closes the list, putting back what was typed, and goes no further. Tab
    // closes it and goes on. A click on a row chooses it; a press outside the
    // list closes it and then does what it would have done anyway. The list
    // also closes when the box loses the focus, the window is deactivated, or
    // a menu or dialog opens. Closing keeps the rows.
    void setSuggestions(std::vector<Suggestion> rows);
    void closeSuggestions();
    bool areSuggestionsOpen() const;
    const std::vector<Suggestion>& suggestions() const;
    std::optional<size_t> highlightedSuggestion() const;

    // After the user chose a row (a click, or Enter on the highlight): its
    // text is in the box, the list is closed. onTextChanged doesn't run.
    std::function<void(size_t index)> onSuggestionChosen;

    // Where the list is, in window coordinates: the open list and one of its
    // rows; empty while closed or for a row scrolled out of view
    SDL_Rect suggestionListRect() const;
    SDL_Rect suggestionRect(size_t index) const;
    size_t firstVisibleSuggestion() const; // The open list's scroll position
    int visibleSuggestionCount() const;    // Rows the open list has room for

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

    // The font it is measured with changed its size, being the same font still
    // (TTF_SetFontSize()): what it keeps of its text drawn with it goes.
    // Measure it again after.
    void forgetTexts();
    bool handleEvent(const SDL_Event& e) override;
    bool handleKey(const SDL_KeyboardEvent& key) override;
    bool handleTextInput(std::string_view input) override;
    Uint64 nextTick() const override;
    bool tick(Uint64 now) override;
    void layout(const SDL_Rect& rect) override;
    void offsetBounds(int dx, int dy) override;
    void render(RenderContext& ctx) override;

    const SDL_Rect* popup() const override;
    void setPopupArea(const SDL_Rect& area) override;
    void renderPopup(RenderContext& ctx, SDL_Point origin) override;
    void closePopup() override { closeSuggestions(); }
    bool popupPassesPresses() const override { return true; }

protected:
    // kDefaultWidth wide; tall enough for a line of text, at least kMinHeight
    SDL_Point measureContent(const LayoutContext& ctx, SDL_Point available) override;
    void focusChanged(bool focused) override;
    ContextMenu* standardContextMenu() override; // Made on first use

    // Suggestions, for a widget built on a text box (a breadcrumb bar's):
    // the keys the open list takes (handleKey() asks it first), true if it
    // took key; where the list goes below, the bounds by default; and a row
    // being chosen, after onSuggestionChosen, with the row's text
    bool handleSuggestionKey(const SDL_KeyboardEvent& key);
    virtual SDL_Rect suggestionAnchor() const { return bounds; }
    virtual void suggestionChosen(size_t /*index*/, const std::string& /*text*/) {}

private:
    static constexpr int kPaddingY     = 6;
    static constexpr int kWrapPaddingY = 2; // Above and below the lines of a wrapping box

    // The bytes of the text on a line, with wrapping; the spaces where it
    // breaks are on neither line
    struct Line {
        size_t start = 0;
        size_t end   = 0;
    };

    // Consecutive typing or deleting undoes as one step, and so do moves through the suggestions
    enum class Edit { None, Typing, Deleting, Other, Suggesting };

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
    std::string dots(size_t bytes) const; // What a masked box shows for them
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
    int rightPadding() const; // Right inset of the text area: paddingX_, or past the clear button while shown
    void restartBlink();
    void updateCursor(); // I-beam while hovered (arrow over the clear button)

    // Suggestions
    struct SuggestionList;
    SuggestionList& ensureList();
    void placeSuggestions();                          // The list for the anchor and the popup area
    void highlightSuggestion(std::optional<size_t> row); // By the keys: the row's text, or the typed one, in the box
    void scrollSuggestionsTo(size_t top);             // Clamped
    void chooseSuggestion(size_t row);
    std::optional<size_t> suggestionAt(int x, int y) const;
    bool suggestionMouse(const SDL_Event& e, bool& dirty); // True if the open list took e
    void pushSuggestionUndo();                        // Before the first of the moves through the list
    bool handleBoxEvent(const SDL_Event& e);          // The mouse on the box itself

    std::string text_;
    size_t caret_  = 0;
    size_t anchor_ = 0; // Other end of the selection; equals caret_ without one
    int scrollX_   = 0;

    std::vector<Snapshot> undo_, redo_;
    Edit lastEdit_ = Edit::None;

    bool masked_       = false;
    bool hovered_      = false;
    bool dragging_     = false;
    bool clearButton_  = false;
    bool clearHot_     = false;
    bool clearPressed_ = false;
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
    mutable std::vector<Line> lines_; // With wrapping, at wrappedWidth_; at least one
    mutable int wrappedWidth_       = -1;
    mutable detail::FontKey wrappedFont_;
    mutable Uint64 wrappedVersion_  = 0;
    Uint64 textVersion_             = 1;
    std::vector<CachedText> lineTexts_; // A line each, as drawn (movable CachedText, contiguous storage)

    std::string placeholder_;
    bool captionFont_ = false;
    bool styled_      = false; // style_ says which font, not captionFont_
    TextStyle style_  = TextStyle::Body;
    int paddingX_     = kPaddingX;
    std::unique_ptr<ContextMenu> standardMenu_;
    CachedText textCache_, placeholderCache_;
    std::unique_ptr<SuggestionList> list_; // Made when the app first gives rows
};

} // namespace velo
