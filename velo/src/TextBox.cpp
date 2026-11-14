#include "velo/TextBox.h"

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

} // namespace

TextBox::TextBox(std::string txt) : text_(singleLine(txt)) {
    caret_ = anchor_ = text_.size();
}

TextBox::~TextBox() {
    if (ibeam_) {
        if (SDL_GetCursor() == ibeam_) SDL_SetCursor(SDL_GetDefaultCursor());
        SDL_DestroyCursor(ibeam_);
    }
}

void TextBox::setText(std::string_view newText) {
    std::string text   = singleLine(newText);
    const bool changed = text != text_ || caret_ != text.size() || anchor_ != text.size();
    text_  = std::move(text);
    caret_ = anchor_ = text_.size();
    undo_.clear();
    redo_.clear();
    lastEdit_ = Edit::None;
    wrapLines();
    scrollToCaret();
    if (changed) invalidate(false); // The text doesn't size the box
}

void TextBox::setWrapping(bool wrap) {
    if (wrap == wrapping_) return;
    wrapping_ = wrap;
    scrollX_  = 0;
    wrapLines();
    scrollToCaret();
    invalidate(false);
}

int TextBox::heightFor(int width) const {
    std::vector<Line> lines;
    breakLines(width - 2 * px(paddingX_), lines);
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
        return;
    }
    breakLines(bounds.w - 2 * px(paddingX_), lines_);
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
    if (target <= 0) return on.start;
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
    if (measureText_) return measureText_(text_.substr(0, bytes)).x;
    int w = 0, h = 0;
    if (font_) TTF_GetStringSize(font_, text_.c_str(), bytes, &w, &h);
    return w;
}

size_t TextBox::indexAt(int x) const {
    const int target = x - (bounds.x + px(paddingX_)) + scrollX_;
    if (target <= 0 || text_.empty()) return 0;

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
    const int view   = std::max(bounds.w - px(paddingX_) * 2, 1);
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
    dragging_ = false;
    lastEdit_ = Edit::None;
    if (focused) restartBlink();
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
    caret_ = anchor_ = start + replacement.size();
}

void TextBox::textEdited() {
    wrapLines();
    scrollToCaret();
    restartBlink();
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
    if (hasSelection()) SDL_SetClipboardText(selectedText().c_str());
}

void TextBox::cut() {
    if (!hasSelection()) return;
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
        cutItem->setEnabled(hasSelection());
        copyItem->setEnabled(hasSelection());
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
    caret_  = state.caret;
    anchor_ = state.anchor;
    from.pop_back();
    lastEdit_ = Edit::None;
    textEdited();
}

void TextBox::undo() { restore(undo_, redo_); }
void TextBox::redo() { restore(redo_, undo_); }

size_t TextBox::wordLeft(size_t from) const {
    size_t i = from;
    while (i > 0 && classOf(text_[i - 1]) == CharClass::Space) --i;
    if (i > 0) {
        const CharClass run = classOf(text_[i - 1]);
        while (i > 0 && classOf(text_[i - 1]) == run) --i;
    }
    return i;
}

size_t TextBox::wordRight(size_t from) const {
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
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: {
        const int x = toPixel(e.motion.x), y = toPixel(e.motion.y);
        const bool inside = x >= bounds.x && x < bounds.x + bounds.w && y >= bounds.y && y < bounds.y + bounds.h;
        if (inside != hovered_) {
            hovered_ = inside;
            updateCursor();
        }
        if (!dragging_) return false;
        const size_t to = hitIndex(x, y);
        if (to == caret_) return false;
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
        if (e.button.button == SDL_BUTTON_LEFT) dragging_ = false;
        return false;
    default:
        return false;
    }
}

void TextBox::updateCursor() {
    if (hovered_) {
        if (!ibeam_) ibeam_ = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_TEXT);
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

    const int border = px(1), padding = px(paddingX_);
    const SDL_Color& edge = focused ? theme.inputBorderFocus : (enabled ? theme.inputBorder : theme.borderDisabled);
    fillRoundedRectWithBorder(renderer, bounds, px(theme.cornerRadius), enabled ? theme.inputBg : theme.controlDisabled,
                              edge, border);

    const SDL_Rect view = {bounds.x + padding, bounds.y + border, std::max(bounds.w - padding * 2, 0),
                           std::max(bounds.h - border * 2, 0)};
    if (view.w <= 0 || view.h <= 0) return;
    ClipScope scope(renderer, view);
    if (scope.empty()) return;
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
        textCache_.update(ctx, text_, enabled ? theme.textPrimary : theme.textDisabled, font);
        if (textCache_.texture) {
            drawTexture(renderer, textCache_.texture, {originX, bounds.y + (bounds.h - textCache_.height) / 2,
                                                       textCache_.width, textCache_.height});
        }
    } else if (!placeholder_.empty()) {
        placeholderCache_.update(ctx, placeholder_, enabled ? theme.inputPlaceholder : theme.textDisabled,
                                 font);
        if (placeholderCache_.texture) {
            drawTexture(renderer, placeholderCache_.texture,
                        {view.x, bounds.y + (bounds.h - placeholderCache_.height) / 2, placeholderCache_.width,
                         placeholderCache_.height});
        }
    }

    if (focused && caretOn_) {
        setDrawColor(renderer, theme.caret);
        fillRect(renderer, {originX + textWidth(caret_), lineY, px(1), lineH});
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
            placeholderCache_.update(ctx, placeholder_, enabled ? theme.inputPlaceholder : theme.textDisabled, font);
            if (placeholderCache_.texture) {
                drawTexture(renderer, placeholderCache_.texture,
                            {view.x + (view.w - placeholderCache_.width) / 2, top, placeholderCache_.width,
                             placeholderCache_.height});
            }
        }
    }
    while (lineTexts_.size() < lines_.size()) lineTexts_.push_back(std::make_unique<CachedText>());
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
        CachedText& text = *lineTexts_[i];
        text.update(ctx, text_.substr(line.start, line.end - line.start), enabled ? theme.textPrimary : theme.textDisabled,
                    font);
        if (text.texture) drawTexture(renderer, text.texture, {left, y + (lineH - text.height) / 2, text.width, text.height});
    }
    if (focused && caretOn_) {
        setDrawColor(renderer, theme.caret);
        fillRect(renderer, {lineX(caret_), top + static_cast<int>(lineOf(caret_)) * skip, px(1), lineH});
    }
}

} // namespace velo
