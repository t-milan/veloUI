#include "velo/TextBox.h"

#include "velo/Application.h"
#include "velo/ComboBox.h"
#include "velo/Menu.h"

#include "TextWrap.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace velo {

namespace {

bool isContinuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

size_t nextBoundary(const std::string& s, size_t i) {
    if (i >= s.size()) return s.size();
    for (++i; i < s.size() && isContinuation(s[i]); ++i) {}
    return i;
}

size_t prevBoundary(const std::string& s, size_t i) {
    if (i == 0) return 0;
    for (--i; i > 0 && isContinuation(s[i]); --i) {}
    return i;
}

// Moves i back to the start of the code point it is in
size_t toBoundary(const std::string& s, size_t i) {
    i = std::min(i, s.size());
    while (i > 0 && i < s.size() && isContinuation(s[i])) --i;
    return i;
}

// Word movement treats runs of spaces, of word characters (letters, digits, '_'
// and anything non-ASCII) and of other characters (punctuation) as units
enum class CharClass { Space, Word, Other };

CharClass classOf(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (u == ' ' || u == '\t') return CharClass::Space;
    if (u >= 0x80 || (u >= '0' && u <= '9') || (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || u == '_') {
        return CharClass::Word;
    }
    return CharClass::Other;
}

// Typed or pasted text without line breaks and control characters; pasting
// keeps only the first line, like a native single-line edit box
std::string singleLine(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        if (c == '\r' || c == '\n') break;
        const unsigned char u = static_cast<unsigned char>(c);
        if (u >= 0x20 && u != 0x7F) out += c;
    }
    return out;
}

// The key as on an unshifted keyboard (Shift+Z arrives as 'Z'), so shortcuts
// follow the keyboard layout
SDL_Keycode unshiftedKey(const SDL_KeyboardEvent& e) {
    if (e.scancode == SDL_SCANCODE_UNKNOWN) {
        return e.key >= 'A' && e.key <= 'Z' ? e.key + ('a' - 'A') : e.key;
    }
    return SDL_GetKeyFromScancode(e.scancode, SDL_KMOD_NONE, true);
}

// Keys that type a character, which then arrives as SDL_EVENT_TEXT_INPUT.
// Keypad keys are left out: they type only with Num Lock on.
bool typesText(SDL_Keycode key) {
    if (key & (SDLK_SCANCODE_MASK | SDLK_EXTENDED_MASK)) return false;
    return key >= SDLK_SPACE && key != SDLK_DELETE;
}

void setDrawColor(SDL_Renderer* renderer, const SDL_Color& c) {
    SDL_SetRenderDrawColor(renderer, c.r, c.g, c.b, c.a);
}

constexpr int kSuggestionIconSize = 16; // As a crumb's icon
constexpr int kSuggestionIconGap  = 6;
constexpr int kSuggestionWheel    = 3;  // Rows scrolled per wheel notch, as in a combo box's list
constexpr int kScrollbarWidth     = 8;  // Right of the rows while the list scrolls

} // namespace

// The suggestion list's state, made when the box first needs it
struct TextBox::SuggestionList {
    struct Drawn {
        CachedText text;
        std::string shown; // The text, cut to fit
        int cutFor = -1;
        detail::FontKey font;
    };

    std::vector<Suggestion> rows;
    std::vector<std::unique_ptr<Drawn>> drawn; // A row each, made when first drawn
    bool open = false;
    std::optional<size_t> highlight; // The keyboard's: its text is in the box
    std::optional<size_t> hover;     // Under the pointer
    bool pressed  = false;           // The left button went down in the list
    size_t top    = 0;
    int visible   = 0;
    SDL_Rect rect = {0, 0, 0, 0}; // The open list, in window coordinates
    SDL_Rect area = {0, 0, 0, 0}; // Where it may go; unbounded until set
    bool hasArea  = false;
    Snapshot typed; // The box before the first move to a row
};

TextBox::TextBox(std::string txt) : text_(singleLine(txt)) {
    caret_ = anchor_ = text_.size();
}

TextBox::~TextBox() {
    if (ibeam_ && SDL_GetCursor() == ibeam_) SDL_SetCursor(SDL_GetDefaultCursor());
}

void TextBox::setText(std::string_view newText) {
    std::string text   = singleLine(newText);
    const bool changed = text != text_ || caret_ != text.size() || anchor_ != text.size();
    text_  = std::move(text);
    ++textVersion_;
    caret_ = anchor_ = text_.size();
    undo_.clear();
    redo_.clear();
    lastEdit_ = Edit::None;
    if (text_.empty()) {
        clearHot_ = clearPressed_ = false;
        updateCursor();
    }
    wrapLines();
    scrollToCaret();
    if (changed) invalidate(false); // The text doesn't size the box
}

void TextBox::setClearButton(bool show) {
    if (show == clearButton_) return;
    clearButton_ = show;
    if (!show) {
        clearHot_ = clearPressed_ = false;
        updateCursor();
    }
    scrollToCaret();
    invalidate(false);
}

SDL_Rect TextBox::clearButtonRect() const {
    if (!clearButton_ || wrapping_ || text_.empty() || !isEnabled()) return {0, 0, 0, 0};
    const int border = px(1);
    const int size   = std::min(px(kClearButtonSize), std::max(bounds.h - border * 2 - px(2), 0));
    const int inset  = px(4); // Between the button and the right border
    if (size <= 0 || bounds.w < px(paddingX_) + size + inset + px(4)) return {0, 0, 0, 0};
    return {bounds.x + bounds.w - border - inset - size, bounds.y + (bounds.h - size) / 2, size, size};
}

int TextBox::rightPadding() const {
    const SDL_Rect btn = clearButtonRect();
    return btn.w > 0 ? (bounds.x + bounds.w - btn.x) + px(4) : px(paddingX_);
}

void TextBox::setMasked(bool masked) {
    if (masked == masked_) return;
    if (masked) setWrapping(false);
    masked_ = masked;
    scrollToCaret();
    invalidate(false);
}

std::string TextBox::dots(size_t bytes) const {
    std::string shown;
    for (size_t i = 0; i < bytes; i = nextBoundary(text_, i)) shown += "\u2022";
    return shown;
}

void TextBox::setWrapping(bool wrap) {
    wrap = wrap && !masked_;
    if (wrap == wrapping_) return;
    wrapping_ = wrap;
    scrollX_  = 0;
    wrapLines();
    scrollToCaret();
    invalidate(false);
}

int TextBox::heightFor(int width) const {
    const int room = width - 2 * px(paddingX_);
    if (!measureText_ && wrappedVersion_ == textVersion_ && wrappedWidth_ == room && wrappedFont_ == font_ &&
        !lines_.empty()) {
        return 2 * px(1) + 2 * px(kWrapPaddingY) + lineHeight_ + lineSkip() * (static_cast<int>(lines_.size()) - 1);
    }
    if (wrapping_ && !measureText_) {
        breakLines(room, lines_);
        wrappedWidth_   = room;
        wrappedFont_    = font_;
        wrappedVersion_ = textVersion_;
        return 2 * px(1) + 2 * px(kWrapPaddingY) + lineHeight_ + lineSkip() * (static_cast<int>(lines_.size()) - 1);
    }
    std::vector<Line> lines;
    breakLines(room, lines);
    return 2 * px(1) + 2 * px(kWrapPaddingY) + lineHeight_ + lineSkip() * (static_cast<int>(lines.size()) - 1);
}

std::string TextBox::selectedText() const {
    return text_.substr(selectionStart(), selectionEnd() - selectionStart());
}

void TextBox::select(size_t anchor, size_t caret) {
    anchor_   = toBoundary(text_, anchor);
    caret_    = toBoundary(text_, caret);
    lastEdit_ = Edit::None;
    scrollToCaret();
    restartBlink();
    invalidate(false);
}

void TextBox::setTextStyle(TextStyle style) {
    if (styled_ && style == style_) return;
    styled_ = true;
    style_  = style;
    invalidate();
}

void TextBox::forgetTexts() {
    textCache_        = CachedText();
    placeholderCache_ = CachedText();
    lineTexts_.clear();
    wrappedFont_ = nullptr;
}

bool TextBox::isMenuOpen() const {
    return (standardMenu_ && standardMenu_->isOpen()) || (contextMenu() && contextMenu()->isOpen());
}

void TextBox::closeMenu() {
    if (standardMenu_ && standardMenu_->isOpen()) standardMenu_->close();
    if (contextMenu() && contextMenu()->isOpen()) contextMenu()->close();
}

// --- Measuring and layout ---
SDL_Point TextBox::measureContent(const LayoutContext& ctx, SDL_Point) {
    font_        = styled_ ? ctx.fontFor(style_) : captionFont_ ? ctx.chromeFont() : ctx.font;
    measureText_ = ctx.measureText;
    lineHeight_  = ctx.textSize("Ag", font_).y;
    lineSkip_    = ctx.lineSkip(font_);
    return {px(kDefaultWidth), std::max(lineHeight_ + px(kPaddingY) * 2, px(kMinHeight))};
}

void TextBox::layout(const SDL_Rect& rect) {
    bounds = rect;
    wrapLines();     // Its lines may break elsewhere
    scrollToCaret(); // The visible width may have changed
    if (list_ && list_->open) placeSuggestions();
}

void TextBox::offsetBounds(int dx, int dy) {
    if (bounds.w > 0 || bounds.h > 0) {
        bounds.x += dx;
        bounds.y += dy;
    }
    if (list_ && list_->open) placeSuggestions();
}

// --- Wrapping ---

int TextBox::spanWidth(size_t start, size_t end) const {
    if (end <= start) return 0;
    if (measureText_) return measureText_(text_.substr(start, end - start)).x;
    int w = 0, h = 0;
    if (font_) TTF_GetStringSize(font_, text_.c_str() + start, end - start, &w, &h);
    return w;
}

void TextBox::breakLines(int width, std::vector<Line>& out) const {
    out.clear();
    if (width <= 0 || text_.empty()) { // Not laid out yet: one line
        out.push_back({0, text_.size()});
        return;
    }
    std::vector<std::string_view> views;
    const std::string_view all(text_);
    detail::wrapParagraph(all, width, [&](std::string_view part) {
        const size_t start = static_cast<size_t>(part.data() - all.data());
        return spanWidth(start, start + part.size());
    }, views);
    for (const std::string_view line : views) {
        const size_t start = static_cast<size_t>(line.data() - all.data());
        out.push_back({start, start + line.size()});
    }
    if (out.empty()) out.push_back({0, text_.size()});
}

void TextBox::wrapLines() {
    if (!wrapping_) {
        lines_.clear();
        wrappedVersion_ = 0;
        return;
    }
    const int room = bounds.w - 2 * px(paddingX_);
    if (!measureText_ && wrappedVersion_ == textVersion_ && wrappedWidth_ == room && wrappedFont_ == font_ &&
        !lines_.empty()) {
        return;
    }
    breakLines(room, lines_);
    wrappedWidth_   = room;
    wrappedFont_    = font_;
    wrappedVersion_ = textVersion_;
}

size_t TextBox::lineOf(size_t index) const {
    // The last line starting at or before it: a caret where a word was broken
    // is at the start of the next line, one among the spaces of a break at
    // the end of the line before
    size_t line = 0;
    while (line + 1 < lines_.size() && lines_[line + 1].start <= index) ++line;
    return line;
}

int TextBox::lineLeft(size_t line) const {
    const int padding = px(paddingX_);
    const int room    = bounds.w - 2 * padding;
    return bounds.x + padding + (room - spanWidth(lines_[line].start, lines_[line].end)) / 2;
}

int TextBox::linesTop() const {
    const int height = lineHeight_ + lineSkip() * (static_cast<int>(lines_.size()) - 1);
    return bounds.y + (bounds.h - height) / 2;
}

int TextBox::lineX(size_t index) const {
    const size_t line = lineOf(index);
    return lineLeft(line) + spanWidth(lines_[line].start, std::min(index, lines_[line].end));
}

size_t TextBox::indexOnLine(size_t line, int x) const {
    const Line& on   = lines_[line];
    const int target = x - lineLeft(line);
    if (target <= 0 || on.end <= on.start) return on.start;
    // Fast single-pass hit-test with TTF_MeasureString (avoids O(L^2) shaping)
    if (!measureText_ && font_) {
        int before        = 0;
        size_t measured   = 0;
        const size_t span = on.end - on.start;
        TTF_MeasureString(font_, text_.c_str() + on.start, span, target, &before, &measured);
        size_t at = toBoundary(text_, on.start + measured);
        if (at < on.start) at = on.start;
        if (at >= on.end) return on.end;
        const size_t next = std::min(nextBoundary(text_, at), on.end);
        const int wBefore = at == on.start + measured ? before : spanWidth(on.start, at);
        const int wAfter  = spanWidth(on.start, next);
        return target - wBefore < wAfter - target ? at : next;
    }
    // The nearest boundary: widths only grow along the line
    size_t best = on.start;
    int bestDistance = target;
    for (size_t i = on.start; i < on.end;) {
        i                  = nextBoundary(text_, i);
        const int distance = std::abs(spanWidth(on.start, i) - target);
        if (distance >= bestDistance) break;
        best         = i;
        bestDistance = distance;
    }
    return best;
}

size_t TextBox::hitIndex(int x, int y) const {
    if (!wrapping_ || lines_.empty()) return indexAt(x);
    const int skip = std::max(lineSkip(), 1);
    const int line = std::clamp((y - linesTop()) / skip - (y < linesTop() ? 1 : 0), 0,
                                static_cast<int>(lines_.size()) - 1);
    return indexOnLine(static_cast<size_t>(line), x);
}

int TextBox::textWidth(size_t bytes) const {
    if (bytes == 0) return 0;
    if (masked_) {
        const std::string shown = dots(bytes);
        if (measureText_) return measureText_(shown).x;
        int w = 0, h = 0;
        if (font_) TTF_GetStringSize(font_, shown.c_str(), shown.size(), &w, &h);
        return w;
    }
    if (measureText_) return measureText_(text_.substr(0, bytes)).x;
    int w = 0, h = 0;
    if (font_) TTF_GetStringSize(font_, text_.c_str(), bytes, &w, &h);
    return w;
}

size_t TextBox::indexAt(int x) const {
    const int target = x - (bounds.x + px(paddingX_)) + scrollX_;
    if (target <= 0 || text_.empty()) return 0;

    // Fast single-pass hit-test with TTF_MeasureString (zero heap allocations)
    if (!measureText_ && font_ && !masked_) {
        int before      = 0;
        size_t measured = 0;
        TTF_MeasureString(font_, text_.c_str(), text_.size(), target, &before, &measured);
        const size_t at = toBoundary(text_, measured);
        if (at >= text_.size()) return text_.size();
        const size_t next = nextBoundary(text_, at);
        const int wBefore = at == measured ? before : textWidth(at);
        const int wAfter  = textWidth(next);
        return target - wBefore < wAfter - target ? at : next;
    }

    std::vector<size_t> stops = {0};
    for (size_t i = 0; i < text_.size();) {
        i = nextBoundary(text_, i);
        stops.push_back(i);
    }
    if (textWidth(stops.back()) <= target) return stops.back();

    // The first boundary at or past target (widths only grow), then the nearer of it and the one before
    size_t lo = 1, hi = stops.size() - 1;
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (textWidth(stops[mid]) < target) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    const int before = textWidth(stops[lo - 1]);
    const int after  = textWidth(stops[lo]);
    return target - before < after - target ? stops[lo - 1] : stops[lo];
}

void TextBox::scrollToCaret() {
    if (wrapping_) {
        scrollX_ = 0; // Every line fits across
        return;
    }
    const int view   = std::max(bounds.w - px(paddingX_) - rightPadding(), 1);
    const int caretW = px(1);
    const int caretX = textWidth(caret_);
    if (caretX < scrollX_) {
        scrollX_ = caretX;
    } else if (caretX > scrollX_ + view - caretW) {
        scrollX_ = caretX - view + caretW;
    }
    // No empty space after the end of the text while some is scrolled out
    scrollX_ = std::clamp(scrollX_, 0, std::max(textWidth(text_.size()) - view + caretW, 0));
}

// --- Caret blinking ---
void TextBox::restartBlink() {
    blinkStart_ = SDL_GetTicks();
    nextBlink_  = blinkStart_ + kBlinkMs;
    caretOn_    = true;
}

Uint64 TextBox::nextTick() const {
    return isFocused() ? nextBlink_ : 0;
}

bool TextBox::tick(Uint64 now) {
    if (!nextBlink_ || now < nextBlink_) return false;
    if (now - blinkStart_ >= kBlinkTimeoutMs) { // Idle: stop with the caret on
        const bool changed = !caretOn_;
        caretOn_   = true;
        nextBlink_ = 0;
        return changed;
    }
    caretOn_ = !caretOn_;
    nextBlink_ += kBlinkMs;
    if (nextBlink_ <= now) nextBlink_ = now + kBlinkMs; // After a stall, don't catch up
    return true;
}

void TextBox::focusChanged(bool focused) {
    dragging_     = false;
    clearPressed_ = false;
    lastEdit_     = Edit::None;
    if (focused) {
        restartBlink();
    } else {
        closeSuggestions(); // The focus moved on, or the window was deactivated
    }
}

// --- Editing ---
void TextBox::moveCaret(size_t to, bool extend) {
    caret_ = to;
    if (!extend) anchor_ = to;
    lastEdit_ = Edit::None;
    scrollToCaret();
    restartBlink();
}

void TextBox::replaceSelection(std::string_view replacement, Edit kind) {
    // Typing or deleting continues the previous undo step of its kind
    const bool merge = kind != Edit::Other && kind == lastEdit_;
    if (!merge) {
        undo_.push_back({text_, caret_, anchor_});
        if (undo_.size() > kUndoLimit) undo_.erase(undo_.begin());
    }
    redo_.clear();
    lastEdit_ = kind;

    const size_t start = selectionStart();
    text_.replace(start, selectionEnd() - start, replacement);
    ++textVersion_;
    caret_ = anchor_ = start + replacement.size();
}

void TextBox::textEdited() {
    if (text_.empty()) {
        clearHot_ = clearPressed_ = false;
        updateCursor();
    }
    wrapLines();
    scrollToCaret();
    restartBlink();
    // Editing a highlighted row's text makes it the typed text
    if (list_ && list_->highlight) list_->highlight.reset();
    if (onTextChanged) onTextChanged();
}

void TextBox::deleteBackward(bool word) {
    const Edit kind = hasSelection() ? Edit::Other : Edit::Deleting;
    if (kind == Edit::Deleting) {
        if (caret_ == 0) return;
        anchor_ = word ? wordLeft(caret_) : prevBoundary(text_, caret_);
    }
    replaceSelection({}, kind);
    textEdited();
}

void TextBox::deleteForward(bool word) {
    const Edit kind = hasSelection() ? Edit::Other : Edit::Deleting;
    if (kind == Edit::Deleting) {
        if (caret_ == text_.size()) return;
        anchor_ = word ? wordRight(caret_) : nextBoundary(text_, caret_);
    }
    replaceSelection({}, kind);
    textEdited();
}

void TextBox::copy() const {
    if (hasSelection() && !masked_) SDL_SetClipboardText(selectedText().c_str());
}

void TextBox::cut() {
    if (!hasSelection() || masked_) return;
    copy();
    replaceSelection({}, Edit::Other);
    textEdited();
}

void TextBox::paste() {
    char* clipboard = SDL_GetClipboardText();
    const std::string line = singleLine(clipboard ? clipboard : "");
    SDL_free(clipboard);
    if (line.empty()) return;
    replaceSelection(line, Edit::Other);
    textEdited();
}

ContextMenu* TextBox::standardContextMenu() {
    if (standardMenu_) return standardMenu_.get();
    standardMenu_ = std::make_unique<ContextMenu>();
    adopt(*standardMenu_);
    ContextMenu& menu = *standardMenu_;

    // Shortcuts as the keys of a focused box; each command repaints the box
    auto add = [&](const char* header, const char* shortcut, std::function<void()> command) {
        auto item = std::make_unique<MenuItem>(header);
        item->setShortcut(shortcut);
        item->onClick = [this, command = std::move(command)] {
            command();
            invalidate(false);
        };
        return menu.addItem(std::move(item));
    };
    MenuItem* undoItem = add("_Undo", "Ctrl+Z", [this] { undo(); });
    menu.addItem(MenuItem::separator());
    MenuItem* cutItem    = add("Cu_t", "Ctrl+X", [this] { cut(); });
    MenuItem* copyItem   = add("_Copy", "Ctrl+C", [this] { copy(); });
    MenuItem* pasteItem  = add("_Paste", "Ctrl+V", [this] { paste(); });
    MenuItem* deleteItem = add("_Delete", "Del", [this] {
        if (hasSelection()) deleteForward(false);
    });
    menu.addItem(MenuItem::separator());
    MenuItem* selectAllItem = add("Select _All", "Ctrl+A", [this] { selectAll(); });

    menu.onOpening = [=](Widget&) {
        undoItem->setEnabled(!undo_.empty());
        cutItem->setEnabled(hasSelection() && !masked_);
        copyItem->setEnabled(hasSelection() && !masked_);
        pasteItem->setEnabled(SDL_HasClipboardText());
        deleteItem->setEnabled(hasSelection());
        selectAllItem->setEnabled(selectionEnd() - selectionStart() < text_.size());
    };
    return standardMenu_.get();
}

void TextBox::restore(std::vector<Snapshot>& from, std::vector<Snapshot>& to) {
    if (from.empty()) return;
    to.push_back({text_, caret_, anchor_});
    Snapshot& state = from.back();
    text_   = std::move(state.text);
    ++textVersion_;
    caret_  = state.caret;
    anchor_ = state.anchor;
    from.pop_back();
    lastEdit_ = Edit::None;
    textEdited();
}

void TextBox::undo() { restore(undo_, redo_); }
void TextBox::redo() { restore(redo_, undo_); }

size_t TextBox::wordLeft(size_t from) const {
    if (masked_) return 0;
    size_t i = from;
    while (i > 0 && classOf(text_[i - 1]) == CharClass::Space) --i;
    if (i > 0) {
        const CharClass run = classOf(text_[i - 1]);
        while (i > 0 && classOf(text_[i - 1]) == run) --i;
    }
    return i;
}

size_t TextBox::wordRight(size_t from) const {
    if (masked_) return text_.size();
    size_t i = from;
    const size_t n = text_.size();
    if (i < n && classOf(text_[i]) != CharClass::Space) {
        const CharClass run = classOf(text_[i]);
        while (i < n && classOf(text_[i]) == run) ++i;
    }
    while (i < n && classOf(text_[i]) == CharClass::Space) ++i;
    return i;
}

void TextBox::selectWordAt(size_t index) {
    if (masked_) return selectAll();
    if (text_.empty()) return;
    // The character under the pointer; at the end, the last one
    const size_t at     = index < text_.size() ? index : prevBoundary(text_, index);
    const CharClass run = classOf(text_[at]);
    size_t start = at, end = at;
    while (start > 0 && classOf(text_[start - 1]) == run) --start;
    while (end < text_.size() && classOf(text_[end]) == run) ++end;
    select(start, end);
}

// --- Input ---
bool TextBox::handleKey(const SDL_KeyboardEvent& key) {
    if (!key.down) return false;
    if (handleSuggestionKey(key)) return true;
    // Left Alt belongs to menu access keys, GUI (Windows key) to the system.
    // Right Alt is AltGr on many layouts and types characters.
    if (key.mod & (SDL_KMOD_LALT | SDL_KMOD_GUI)) return false;
    const bool ctrl  = (key.mod & SDL_KMOD_CTRL) != 0;
    const bool shift = (key.mod & SDL_KMOD_SHIFT) != 0;

    switch (key.key) {
    case SDLK_LEFT:
    case SDLK_RIGHT: {
        const bool left = key.key == SDLK_LEFT;
        size_t to;
        if (hasSelection() && !shift && !ctrl) {
            to = left ? selectionStart() : selectionEnd(); // Collapses the selection
        } else if (ctrl) {
            to = left ? wordLeft(caret_) : wordRight(caret_);
        } else {
            to = left ? prevBoundary(text_, caret_) : nextBoundary(text_, caret_);
        }
        moveCaret(to, shift);
        return true;
    }
    case SDLK_HOME:
        moveCaret(wrapping_ && !ctrl ? lines_[lineOf(caret_)].start : 0, shift);
        return true;
    case SDLK_END:
        moveCaret(wrapping_ && !ctrl ? lines_[lineOf(caret_)].end : text_.size(), shift);
        return true;
    case SDLK_UP:
    case SDLK_DOWN: {
        if (!wrapping_ || ctrl) return false;
        const size_t line = lineOf(caret_);
        const bool up     = key.key == SDLK_UP;
        if (up ? line == 0 : line + 1 >= lines_.size()) return true; // At the first or last line
        moveCaret(indexOnLine(up ? line - 1 : line + 1, lineX(caret_)), shift);
        return true;
    }
    case SDLK_BACKSPACE:
        deleteBackward(ctrl);
        return true;
    case SDLK_DELETE:
        if (shift && !ctrl) {
            cut();
        } else {
            deleteForward(ctrl);
        }
        return true;
    case SDLK_INSERT:
        if (ctrl && !shift) {
            copy();
            return true;
        }
        if (shift && !ctrl) {
            paste();
            return true;
        }
        return false;
    default:
        break;
    }

    // With AltGr, Windows also reports Ctrl: those keys type characters
    if (ctrl && !(key.mod & SDL_KMOD_RALT)) {
        switch (unshiftedKey(key)) {
        case SDLK_A: selectAll(); return true;
        case SDLK_C: copy(); return true;
        case SDLK_X: cut(); return true;
        case SDLK_V: paste(); return true;
        case SDLK_Z: shift ? redo() : undo(); return true;
        case SDLK_Y: redo(); return true;
        default:     return false; // Other shortcuts belong to the window and its menu
        }
    }
    // A character key: its text arrives as text input. Taking the key keeps it
    // from menu shortcuts and onKeyDown while typing.
    return typesText(key.key);
}

bool TextBox::handleTextInput(std::string_view input) {
    const std::string typed = singleLine(input);
    if (typed.empty()) return false;
    replaceSelection(typed, hasSelection() ? Edit::Other : Edit::Typing);
    textEdited();
    return true;
}

bool TextBox::handleEvent(const SDL_Event& e) {
    bool listDirty = false;
    if (list_ && list_->open && suggestionMouse(e, listDirty)) return listDirty;
    return handleBoxEvent(e) || listDirty;
}

bool TextBox::handleBoxEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x             = toPixel(e.motion.x), y = toPixel(e.motion.y);
        const bool inside       = x >= bounds.x && x < bounds.x + bounds.w && y >= bounds.y && y < bounds.y + bounds.h;
        const SDL_Rect clearBtn = clearButtonRect();
        const bool overClear    = !dragging_ && clearBtn.w > 0 && contains(clearBtn, x, y);
        const bool clearChanged = overClear != clearHot_;
        if (clearChanged) clearHot_ = overClear;
        if (inside != hovered_ || clearChanged) {
            hovered_ = inside;
            updateCursor();
        }
        if (!dragging_) return clearChanged;
        const size_t to = hitIndex(x, y);
        if (to == caret_) return clearChanged;
        moveCaret(to, true);
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const int x = toPixel(e.button.x), y = toPixel(e.button.y);
        const bool inside = x >= bounds.x && x < bounds.x + bounds.w && y >= bounds.y && y < bounds.y + bounds.h;
        if (e.button.button == SDL_BUTTON_RIGHT && inside) {
            // For the context menu: outside the selection, the caret moves to the click
            const size_t at = hitIndex(x, y);
            if (at < selectionStart() || at > selectionEnd() || !hasSelection()) moveCaret(at, false);
            return true;
        }
        if (e.button.button != SDL_BUTTON_LEFT || !inside) return false;
        const SDL_Rect clearBtn = clearButtonRect();
        if (clearBtn.w > 0 && contains(clearBtn, x, y)) {
            clearPressed_ = true;
            clearHot_     = true;
            dragging_     = false;
            updateCursor();
            return true;
        }
        // Fast clicks cycle: caret, word, everything, then the caret again
        const int click = (e.button.clicks - 1) % 3 + 1;
        if (click == 3) {
            selectAll();
        } else if (click == 2) {
            selectWordAt(hitIndex(x, y));
        } else {
            moveCaret(hitIndex(x, y), (SDL_GetModState() & SDL_KMOD_SHIFT) != 0);
            dragging_ = true;
        }
        return true;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button == SDL_BUTTON_LEFT) {
            dragging_ = false;
            if (clearPressed_) {
                clearPressed_           = false;
                const int x             = toPixel(e.button.x), y = toPixel(e.button.y);
                const SDL_Rect clearBtn = clearButtonRect();
                if (clearBtn.w > 0 && contains(clearBtn, x, y)) {
                    anchor_ = 0;
                    caret_  = text_.size();
                    replaceSelection({}, Edit::Other);
                    clearHot_ = false;
                    updateCursor();
                    textEdited();
                } else {
                    clearHot_ = clearBtn.w > 0 && contains(clearBtn, x, y);
                    updateCursor();
                }
                return true;
            }
        }
        return false;
    default:
        return false;
    }
}

void TextBox::updateCursor() {
    if (hovered_ && !clearHot_) {
        if (!ibeam_) {
            if (Window* host = window()) ibeam_ = host->application().systemCursor(SDL_SYSTEM_CURSOR_TEXT);
        }
        if (ibeam_) SDL_SetCursor(ibeam_);
    } else if (ibeam_ && SDL_GetCursor() == ibeam_) { // Unless another widget set its own since
        SDL_SetCursor(SDL_GetDefaultCursor());
    }
}

// --- Rendering ---
void TextBox::render(RenderContext& ctx) {
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;
    const bool focused     = isFocused();
    const bool enabled     = isEnabled();
    // Null for the body font
    TTF_Font* font = styled_ ? ctx.fontFor(style_) : captionFont_ ? ctx.captionFont : nullptr;

    const int border = px(1), padding = px(paddingX_), rightPad = rightPadding();
    const SDL_Color& edge = focused ? theme.inputBorderFocus : (enabled ? theme.inputBorder : theme.borderDisabled);
    fillRoundedRectWithBorder(renderer, bounds, px(theme.cornerRadius), enabled ? theme.inputBg : theme.controlDisabled,
                              edge, border);

    const SDL_Rect view = {bounds.x + padding, bounds.y + border, std::max(bounds.w - padding - rightPad, 0),
                           std::max(bounds.h - border * 2, 0)};
    if (view.w > 0 && view.h > 0) {
        ClipScope scope(renderer, view);
        if (!scope.empty()) {
            if (wrapping_ && !lines_.empty()) {
                renderWrapped(ctx, font, view);
                return;
            }

            const int originX = view.x - scrollX_;
            const int lineH   = lineHeight_ > 0 ? lineHeight_ : view.h;
            const int lineY   = bounds.y + (bounds.h - lineH) / 2;

            // Like native edit boxes, the selection only shows while focused
            if (focused && hasSelection()) {
                const int from = textWidth(selectionStart());
                setDrawColor(renderer, theme.selectionBg);
                fillRect(renderer, {originX + from, lineY, textWidth(selectionEnd()) - from, lineH});
            }

            if (!text_.empty()) {
                textCache_.prepare(ctx, masked_ ? dots(text_.size()) : text_, enabled ? theme.textPrimary : theme.textDisabled, font);
                if (textCache_.ready()) {
                    textCache_.draw(ctx, originX, bounds.y + (bounds.h - textCache_.height) / 2);
                }
            } else if (!placeholder_.empty()) {
                placeholderCache_.prepare(ctx, placeholder_, enabled ? theme.inputPlaceholder : theme.textDisabled,
                                          font);
                if (placeholderCache_.ready()) {
                    placeholderCache_.draw(ctx, view.x, bounds.y + (bounds.h - placeholderCache_.height) / 2);
                }
            }

            if (focused && caretOn_) {
                setDrawColor(renderer, theme.caret);
                fillRect(renderer, {originX + textWidth(caret_), lineY, px(1), lineH});
            }
        }
    }

    const SDL_Rect clearBtn = clearButtonRect();
    if (clearBtn.w > 0) {
        const int radius = px(theme.cornerRadius);
        if (clearHot_) {
            fillRoundedRect(renderer, clearBtn, radius, theme.menuHighlight);
            if (clearPressed_) fillRoundedRect(renderer, clearBtn, radius, theme.menuHighlight);
        }
        const int glyph          = px(kClearGlyph);
        const SDL_Color crossInk = clearHot_ ? theme.textPrimary : theme.textSecondary;
        drawGlyph(renderer, Glyph::Cross,
                  {clearBtn.x + (clearBtn.w - glyph) / 2, clearBtn.y + (clearBtn.h - glyph) / 2, glyph, glyph},
                  crossInk);
    }
}

void TextBox::renderWrapped(RenderContext& ctx, TTF_Font* font, const SDL_Rect& view) {
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;
    const bool focused     = isFocused();
    const bool enabled     = isEnabled();
    const int top          = linesTop();
    const int skip         = lineSkip();
    const int lineH        = lineHeight_ > 0 ? lineHeight_ : skip;

    if (text_.empty()) {
        if (!placeholder_.empty()) {
            placeholderCache_.prepare(ctx, placeholder_, enabled ? theme.inputPlaceholder : theme.textDisabled, font);
            if (placeholderCache_.ready()) {
                placeholderCache_.draw(ctx, view.x + (view.w - placeholderCache_.width) / 2, top);
            }
        }
    }
    lineTexts_.resize(lines_.size());
    for (size_t i = 0; i < lines_.size(); ++i) {
        const Line& line = lines_[i];
        const int y      = top + static_cast<int>(i) * skip;
        const int left   = lineLeft(i);
        if (focused && hasSelection()) { // Only while focused, as on one line
            const size_t from = std::max(selectionStart(), line.start), to = std::min(selectionEnd(), line.end);
            if (from < to) {
                const int x = left + spanWidth(line.start, from);
                setDrawColor(renderer, theme.selectionBg);
                fillRect(renderer, {x, y, left + spanWidth(line.start, to) - x, lineH});
            }
        }
        if (line.end <= line.start) continue;
        CachedText& text = lineTexts_[i];
        text.prepare(ctx, std::string_view(text_.data() + line.start, line.end - line.start),
                     enabled ? theme.textPrimary : theme.textDisabled, font);
        if (text.ready()) text.draw(ctx, left, y + (lineH - text.height) / 2);
    }
    if (focused && caretOn_) {
        setDrawColor(renderer, theme.caret);
        fillRect(renderer, {lineX(caret_), top + static_cast<int>(lineOf(caret_)) * skip, px(1), lineH});
    }
}

} // namespace velo

// --- Suggestions ---
namespace velo {

TextBox::SuggestionList& TextBox::ensureList() {
    if (!list_) list_ = std::make_unique<SuggestionList>();
    return *list_;
}

const std::vector<Suggestion>& TextBox::suggestions() const {
    static const std::vector<Suggestion> none;
    return list_ ? list_->rows : none;
}

bool TextBox::areSuggestionsOpen() const { return list_ && list_->open; }

std::optional<size_t> TextBox::highlightedSuggestion() const {
    return list_ && list_->open ? list_->highlight : std::nullopt;
}

void TextBox::setSuggestions(std::vector<Suggestion> rows) {
    if (!isFocused()) return; // Only the focused box of an active window shows a list
    SuggestionList& list = ensureList();
    if (rows.empty()) {
        closeSuggestions();
        list.rows.clear();
        list.drawn.clear();
        return;
    }

    // The highlight stays on a row with the same text. Without one, the text
    // in the box is the user's, as if typed.
    std::optional<size_t> keep;
    if (list.open && list.highlight) {
        const std::string& was = list.rows[*list.highlight].text;
        for (size_t i = 0; i < rows.size() && !keep; ++i) {
            if (rows[i].text == was) keep = i;
        }
        if (!keep) list.typed = {text_, caret_, anchor_};
    }
    list.rows = std::move(rows);
    list.drawn.clear();
    list.drawn.resize(list.rows.size());
    list.hover.reset();
    list.highlight = keep;
    if (!list.open || !keep) list.top = 0;
    list.open = true;
    placeSuggestions();
    if (keep) { // In view
        const size_t visible = static_cast<size_t>(std::max(list.visible, 1));
        if (*keep < list.top) {
            list.top = *keep;
        } else if (*keep >= list.top + visible) {
            list.top = *keep + 1 - visible;
        }
    }
    invalidate(false);
}

void TextBox::closeSuggestions() {
    if (!list_ || !list_->open) return;
    list_->open    = false;
    list_->pressed = false;
    list_->highlight.reset();
    list_->hover.reset();
    invalidate(false);
}

const SDL_Rect* TextBox::popup() const { return list_ && list_->open ? &list_->rect : nullptr; }

void TextBox::setPopupArea(const SDL_Rect& area) {
    SuggestionList& list = ensureList();
    list.area            = area;
    list.hasArea         = area.w > 0 && area.h > 0;
    if (list.open) placeSuggestions();
}

void TextBox::placeSuggestions() {
    SuggestionList& list  = *list_;
    const SDL_Rect anchor = suggestionAnchor();
    const int count       = static_cast<int>(list.rows.size());
    const int chrome      = px(1) * 2 + px(ComboBox::kListPadding) * 2; // Border and padding
    const int rowH = px(ComboBox::kItemHeight), gap = px(ComboBox::kListGap);
    auto fit = [=](int space) { return std::max((space - chrome) / rowH, 0); };

    // As a combo box's list: below if all rows fit there, else above if they
    // fit there, else on the side with more room, scrolling
    int rows        = std::min(count, ComboBox::kMaxVisibleItems);
    bool below      = true;
    const int downY = anchor.y + anchor.h + gap;
    if (list.hasArea) {
        const int roomBelow = fit(list.area.y + list.area.h - downY);
        const int roomAbove = fit(anchor.y - gap - list.area.y);
        if (rows > roomBelow) {
            if (rows <= roomAbove) {
                below = false;
            } else {
                below = roomBelow >= roomAbove;
                rows  = std::max(below ? roomBelow : roomAbove, 1);
            }
        }
    }
    list.visible = rows;

    const int h = rows * rowH + chrome;
    int w       = anchor.w;
    int x       = anchor.x;
    if (list.hasArea) {
        w = std::min(w, list.area.w);
        x = std::max(list.area.x, std::min(x, list.area.x + list.area.w - w)); // Shifted left at the area's right edge
    }
    list.rect = {x, below ? downY : anchor.y - gap - h, w, h};
    scrollSuggestionsTo(list.top);
}

void TextBox::scrollSuggestionsTo(size_t top) {
    SuggestionList& list = *list_;
    const size_t visible = static_cast<size_t>(std::max(list.visible, 0));
    list.top             = std::min(top, list.rows.size() > visible ? list.rows.size() - visible : size_t{0});
}

SDL_Rect TextBox::suggestionListRect() const {
    return list_ && list_->open ? list_->rect : SDL_Rect{0, 0, 0, 0};
}

SDL_Rect TextBox::suggestionRect(size_t index) const {
    if (!list_ || !list_->open || index < list_->top || index >= list_->top + static_cast<size_t>(list_->visible) ||
        index >= list_->rows.size()) {
        return {0, 0, 0, 0};
    }
    const int border = px(1), rowH = px(ComboBox::kItemHeight);
    const SDL_Rect& r = list_->rect;
    return {r.x + border, r.y + border + px(ComboBox::kListPadding) + static_cast<int>(index - list_->top) * rowH,
            r.w - border * 2, rowH};
}

size_t TextBox::firstVisibleSuggestion() const { return list_ ? list_->top : 0; }

int TextBox::visibleSuggestionCount() const { return list_ && list_->open ? list_->visible : 0; }

std::optional<size_t> TextBox::suggestionAt(int x, int y) const {
    if (!list_ || !list_->open || !contains(list_->rect, x, y)) return std::nullopt;
    const int firstY = list_->rect.y + px(1) + px(ComboBox::kListPadding);
    if (y < firstY) return std::nullopt;
    const int row      = (y - firstY) / px(ComboBox::kItemHeight);
    const size_t index = list_->top + static_cast<size_t>(row);
    if (row >= list_->visible || index >= list_->rows.size()) return std::nullopt;
    return index;
}

void TextBox::pushSuggestionUndo() {
    // Moves through the list, and choosing a row, undo as one step: back to before them
    if (lastEdit_ == Edit::Suggesting) return;
    undo_.push_back({text_, caret_, anchor_});
    if (undo_.size() > kUndoLimit) undo_.erase(undo_.begin());
    redo_.clear();
}

void TextBox::highlightSuggestion(std::optional<size_t> row) {
    SuggestionList& list = *list_;
    if (row == list.highlight) return;
    if (!list.highlight) list.typed = {text_, caret_, anchor_}; // Leaving what was typed
    pushSuggestionUndo();
    list.highlight = row;
    if (row) {
        text_  = singleLine(list.rows[*row].text);
        ++textVersion_;
        caret_ = anchor_ = text_.size();
        const size_t visible = static_cast<size_t>(std::max(list.visible, 1));
        if (*row < list.top) {
            list.top = *row;
        } else if (*row >= list.top + visible) {
            list.top = *row + 1 - visible;
        }
    } else {
        text_   = list.typed.text;
        ++textVersion_;
        caret_  = list.typed.caret;
        anchor_ = list.typed.anchor;
    }
    lastEdit_ = Edit::Suggesting;
    wrapLines();
    scrollToCaret();
    restartBlink();
    invalidate(false);
}

void TextBox::chooseSuggestion(size_t row) {
    const std::string text = singleLine(list_->rows[row].text);
    if (text != text_) pushSuggestionUndo();
    text_     = text;
    ++textVersion_;
    caret_    = anchor_ = text_.size();
    lastEdit_ = Edit::None;
    wrapLines();
    scrollToCaret();
    restartBlink();
    closeSuggestions(); // First: the callbacks see the list closed
    if (const auto callback = onSuggestionChosen) callback(row); // A copy: it may set another
    suggestionChosen(row, text);
}

bool TextBox::handleSuggestionKey(const SDL_KeyboardEvent& key) {
    if (!key.down || !list_ || !list_->open) return false;
    SuggestionList& list = *list_;
    const bool others    = (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) != 0;
    if (key.key == SDLK_TAB) {
        if (!others) closeSuggestions(); // Keeping the text; the window moves the focus on
        return false;
    }
    if (others || (key.mod & SDL_KMOD_SHIFT)) return false;

    using Row          = std::optional<size_t>;
    const size_t count = list.rows.size();
    const size_t page  = static_cast<size_t>(std::max(list.visible - 1, 1));
    const Row at       = list.highlight;
    switch (key.key) {
    case SDLK_DOWN: // Past the last row, none again
        highlightSuggestion(!at ? Row(0) : *at + 1 < count ? Row(*at + 1) : std::nullopt);
        return true;
    case SDLK_UP: // Before the first row, none again
        highlightSuggestion(!at ? Row(count - 1) : *at > 0 ? Row(*at - 1) : std::nullopt);
        return true;
    case SDLK_PAGEDOWN: // Stopping at the last row
        highlightSuggestion(std::min(at ? *at + page : page, count - 1));
        return true;
    case SDLK_PAGEUP: { // Stopping at the first row
        const size_t from = at ? *at : count - 1;
        highlightSuggestion(from > page ? from - page : 0);
        return true;
    }
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (at) {
            chooseSuggestion(*at);
            return true;
        }
        closeSuggestions();
        return false; // Goes on as with no list
    case SDLK_ESCAPE:
        if (at) highlightSuggestion(std::nullopt); // Back to what was typed
        closeSuggestions();
        return true; // Only closes the list, clicking no cancel button
    default:
        return false;
    }
}

bool TextBox::suggestionMouse(const SDL_Event& e, bool& dirty) {
    SuggestionList& list = *list_;
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const std::optional<size_t> at = suggestionAt(toPixel(e.motion.x), toPixel(e.motion.y));
        if (at != list.hover) {
            list.hover = at;
            dirty      = true;
        }
        return false; // The box too: its pointer, a drag
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (!contains(list.rect, toPixel(e.button.x), toPixel(e.button.y))) {
            closeSuggestions(); // Then the press goes on, as with no list
            dirty = true;
            return false;
        }
        if (e.button.button == SDL_BUTTON_LEFT) list.pressed = true; // Chosen on the release
        return true; // Other buttons do nothing on a row
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (e.button.button != SDL_BUTTON_LEFT) return contains(list.rect, toPixel(e.button.x), toPixel(e.button.y));
        if (!std::exchange(list.pressed, false)) return false;
        const std::optional<size_t> at = suggestionAt(toPixel(e.button.x), toPixel(e.button.y));
        if (at) {
            chooseSuggestion(*at);
            dirty = true;
        }
        return true;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
        const int notches   = e.wheel.integer_y;
        const size_t before = list.top;
        const long long top = static_cast<long long>(list.top) - static_cast<long long>(notches) * kSuggestionWheel;
        scrollSuggestionsTo(static_cast<size_t>(std::max(top, 0LL)));
        if (list.top != before) {
            list.hover = suggestionAt(toPixel(e.wheel.mouse_x), toPixel(e.wheel.mouse_y)); // Another row is under it
            dirty      = true;
        }
        return true;
    }
    default:
        return false;
    }
}

void TextBox::renderPopup(RenderContext& ctx, SDL_Point origin) {
    if (!list_ || !list_->open) return;
    SuggestionList& list   = *list_;
    const Theme& theme     = ctx.theme;
    SDL_Renderer* renderer = ctx.renderer;

    // Window coordinates to target coordinates
    auto toTarget = [&origin](SDL_Rect r) {
        r.x -= origin.x;
        r.y -= origin.y;
        return r;
    };
    // Drawn as a combo box's open list
    const SDL_Rect box = toTarget(list.rect);
    const int border   = px(1);
    setDrawColor(renderer, theme.menuBg);
    fillRect(renderer, box);
    strokeRoundedRect(renderer, box, 0, theme.menuBorder, border);

    const size_t count  = list.rows.size();
    const size_t end    = std::min(list.top + static_cast<size_t>(std::max(list.visible, 0)), count);
    const bool scrolls  = count > static_cast<size_t>(list.visible);
    const int scrollbar = px(kScrollbarWidth), radius = px(theme.cornerRadius), padding = px(ComboBox::kPaddingX);
    list.drawn.resize(count);
    for (size_t i = list.top; i < end; ++i) {
        const SDL_Rect slot = toTarget(suggestionRect(i));
        const SDL_Rect hot  = {slot.x + px(3), slot.y + px(2), slot.w - px(6) - (scrolls ? scrollbar : 0), slot.h - px(4)};
        const int cy        = slot.y + slot.h / 2;

        // The highlighted row, whose text is in the box, is shaded and marked
        // as a combo box's selected item; the row under the pointer is shaded
        if (list.highlight == i) fillRoundedRect(renderer, hot, radius, theme.menuHighlight);
        if (list.hover == i) fillRoundedRect(renderer, hot, radius, theme.menuHighlight);
        if (list.highlight == i) fillRoundedRect(renderer, {hot.x, cy - px(8), px(3), px(16)}, px(1), theme.accentNormal);

        int x = box.x + padding;
        if (const Image* icon = list.rows[i].icon.get()) {
            const int size = px(kSuggestionIconSize);
            icon->draw(renderer, {x, cy - size / 2, size, size});
            x += size + px(kSuggestionIconGap);
        }
        const int room = hot.x + hot.w - px(4) - x;
        if (room <= 0) continue;
        auto& drawn = list.drawn[i];
        if (!drawn) drawn = std::make_unique<SuggestionList::Drawn>();
        if (drawn->cutFor != room || drawn->font != ctx.font) {
            drawn->shown  = ellipsize(ctx.font, singleLine(list.rows[i].text), room);
            drawn->cutFor = room;
            drawn->font   = ctx.font;
        }
        drawn->text.update(ctx, drawn->shown, theme.menuText);
        if (drawn->text.texture) {
            const SDL_Rect dst = {x, cy - drawn->text.height / 2, drawn->text.width, drawn->text.height};
            if (drawn->text.width > room || drawn->text.height > slot.h) {
                ClipScope scope(renderer, {x, slot.y, room, slot.h});
                drawTexture(renderer, drawn->text.texture, dst);
            } else {
                drawTexture(renderer, drawn->text.texture, dst);
            }
        }
    }

    // A thin scroll thumb shows where the visible rows are in the list
    if (scrolls) {
        const int pad        = px(ComboBox::kListPadding);
        const int visible    = list.visible;
        const int total      = static_cast<int>(count);
        const SDL_Rect track = {box.x + box.w - border - scrollbar + px(2), box.y + border + pad, px(3),
                                box.h - border * 2 - pad * 2};
        const int thumbH     = std::max(track.h * visible / total, px(16));
        const int thumbY     = track.y + (track.h - thumbH) * static_cast<int>(list.top) / (total - visible);
        fillRoundedRect(renderer, {track.x, thumbY, track.w, thumbH}, px(1), theme.textSecondary);
    }
}

} // namespace velo
