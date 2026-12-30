// TextBox: editing, caret movement, selection, undo, mouse, scrolling and caret
// blinking with fake 8 px per byte text metrics, then its integration with
// windows (text input routing, menus, clipboard, default buttons) on SDL's
// offscreen video driver.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/TextBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <string>

using velo::TextBox;
using velo::Window;
using namespace sdltest;

namespace {

constexpr int kCharWidth = 8; // Fake metrics: every byte is 8 px wide

// A text box laid out at (0, 0) without a font
struct BoxFixture {
    TextBox box;
    int changes = 0;

    explicit BoxFixture(std::string text = "", int width = 200) : box(std::move(text)) {
        velo::LayoutContext ctx;
        ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kCharWidth, 16}; };
        velo::layoutTree(box, {0, 0, width, 32}, ctx);
        box.onTextChanged = [this]() { ++changes; };
    }

    bool key(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_KeyboardEvent e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key  = code;
        e.mod  = mod;
        e.down = true;
        return box.handleKey(e);
    }

    void type(const char* text) { box.handleTextInput(text); }

    // x of the boundary before byte index, in window coordinates
    int xOf(size_t index) const { return TextBox::kPaddingX + static_cast<int>(index) * kCharWidth; }

    bool mouse(Uint32 type, int x, Uint8 clicks = 1) {
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) {
            e.motion.x = static_cast<float>(x);
            e.motion.y = 16.0f;
        } else {
            e.button.button = SDL_BUTTON_LEFT;
            e.button.clicks = clicks;
            e.button.x      = static_cast<float>(x);
            e.button.y      = 16.0f;
        }
        return box.handleEvent(e);
    }
};

std::string text(const TextBox& box) { return box.getText(); }

} // namespace

TEST_CASE(textbox_typing_inserts_at_the_caret) {
    BoxFixture f;
    f.type("hello");
    f.key(SDLK_LEFT);
    f.key(SDLK_LEFT);
    f.type("X");
    CHECK_EQ(text(f.box), std::string("helXlo"));
    CHECK_EQ(f.box.caret(), size_t(4));
    CHECK_EQ(f.changes, 2);
}

TEST_CASE(textbox_strips_line_breaks_and_control_characters) {
    BoxFixture f("first\nsecond");
    CHECK_EQ(text(f.box), std::string("first"));
    f.box.setText("a\tb\x01");
    CHECK_EQ(text(f.box), std::string("ab"));
    f.type("\r");
    CHECK_EQ(text(f.box), std::string("ab"));
    CHECK_EQ(f.changes, 0);
}

TEST_CASE(textbox_moves_and_deletes_whole_code_points) {
    BoxFixture f("a\xC3\xA9\xE2\x82\xAC" "b"); // a, é (2 bytes), € (3 bytes), b
    CHECK_EQ(f.box.caret(), size_t(7));
    f.key(SDLK_LEFT);
    CHECK_EQ(f.box.caret(), size_t(6));
    f.key(SDLK_LEFT);
    CHECK_EQ(f.box.caret(), size_t(3));
    f.key(SDLK_BACKSPACE); // é
    CHECK_EQ(text(f.box), std::string("a\xE2\x82\xAC" "b"));
    CHECK_EQ(f.box.caret(), size_t(1));
    f.key(SDLK_DELETE); // €
    CHECK_EQ(text(f.box), std::string("ab"));
    f.key(SDLK_RIGHT);
    CHECK_EQ(f.box.caret(), size_t(2));

    f.box.setText("\xE2\x82\xAC");
    f.box.select(0, 2); // Positions inside a code point move back to its start
    CHECK_EQ(f.box.caret(), size_t(0));
}

TEST_CASE(textbox_shift_extends_the_selection_and_typing_replaces_it) {
    BoxFixture f("hello world");
    f.key(SDLK_HOME);
    for (int i = 0; i < 5; ++i) f.key(SDLK_RIGHT, SDL_KMOD_LSHIFT);
    CHECK_EQ(f.box.selectedText(), std::string("hello"));
    f.type("bye");
    CHECK_EQ(text(f.box), std::string("bye world"));
    CHECK(!f.box.hasSelection());

    f.key(SDLK_END, SDL_KMOD_LSHIFT);
    CHECK_EQ(f.box.selectedText(), std::string(" world"));
    f.key(SDLK_HOME, SDL_KMOD_LSHIFT); // The anchor stays
    CHECK_EQ(f.box.selectedText(), std::string("bye"));
}

TEST_CASE(textbox_arrows_collapse_a_selection_to_its_ends) {
    BoxFixture f("abcdef");
    f.box.select(1, 4);
    f.key(SDLK_LEFT);
    CHECK_EQ(f.box.caret(), size_t(1));
    CHECK(!f.box.hasSelection());
    f.box.select(4, 1);
    f.key(SDLK_RIGHT);
    CHECK_EQ(f.box.caret(), size_t(4));
}

TEST_CASE(textbox_ctrl_moves_and_deletes_by_word) {
    BoxFixture f("one two, three");
    f.key(SDLK_HOME);
    f.key(SDLK_RIGHT, SDL_KMOD_LCTRL);
    CHECK_EQ(f.box.caret(), size_t(4)); // "two"
    f.key(SDLK_RIGHT, SDL_KMOD_LCTRL);
    CHECK_EQ(f.box.caret(), size_t(7)); // ","
    f.key(SDLK_RIGHT, SDL_KMOD_LCTRL);
    CHECK_EQ(f.box.caret(), size_t(9)); // "three"
    f.key(SDLK_LEFT, SDL_KMOD_LCTRL);
    CHECK_EQ(f.box.caret(), size_t(7));

    f.key(SDLK_END);
    f.key(SDLK_BACKSPACE, SDL_KMOD_LCTRL);
    CHECK_EQ(text(f.box), std::string("one two, "));
    f.key(SDLK_BACKSPACE, SDL_KMOD_LCTRL);
    CHECK_EQ(text(f.box), std::string("one two"));
    f.key(SDLK_HOME);
    f.key(SDLK_DELETE, SDL_KMOD_LCTRL);
    CHECK_EQ(text(f.box), std::string("two"));
}

TEST_CASE(textbox_undo_groups_typing_and_deleting) {
    BoxFixture f;
    f.type("a");
    f.type("b");
    f.type("c");
    f.key(SDLK_BACKSPACE);
    f.key(SDLK_BACKSPACE);
    CHECK_EQ(text(f.box), std::string("a"));

    f.key(SDLK_Z, SDL_KMOD_LCTRL); // Both backspaces
    CHECK_EQ(text(f.box), std::string("abc"));
    f.key(SDLK_Z, SDL_KMOD_LCTRL); // All the typing
    CHECK_EQ(text(f.box), std::string(""));
    f.key(SDLK_Z, SDL_KMOD_LCTRL); // Nothing left
    CHECK_EQ(text(f.box), std::string(""));
    f.key(SDLK_Y, SDL_KMOD_LCTRL);
    CHECK_EQ(text(f.box), std::string("abc"));
    f.key(SDLK_Z, SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT); // Redo, too
    CHECK_EQ(text(f.box), std::string("a"));
    CHECK_EQ(f.box.caret(), size_t(1));

    // Moving the caret starts a new step; a new edit clears the redo history
    f.key(SDLK_Z, SDL_KMOD_LCTRL);
    f.key(SDLK_END);
    f.type("d");
    f.key(SDLK_LEFT);
    f.type("e");
    CHECK_EQ(text(f.box), std::string("abced"));
    f.key(SDLK_Z, SDL_KMOD_LCTRL);
    CHECK_EQ(text(f.box), std::string("abcd"));
    f.key(SDLK_Y, SDL_KMOD_LCTRL);
    f.key(SDLK_Y, SDL_KMOD_LCTRL); // Nothing more to redo
    CHECK_EQ(text(f.box), std::string("abced"));
}

TEST_CASE(textbox_set_text_clears_the_undo_history) {
    BoxFixture f;
    f.type("draft");
    f.box.setText("loaded");
    f.key(SDLK_Z, SDL_KMOD_LCTRL);
    CHECK_EQ(text(f.box), std::string("loaded"));
    CHECK_EQ(f.box.caret(), size_t(6));
}

TEST_CASE(textbox_takes_editing_keys_and_leaves_the_rest) {
    BoxFixture f("text");
    CHECK(f.key(SDLK_A));
    CHECK(f.key(SDLK_SPACE));
    CHECK(f.key(SDLK_A, SDL_KMOD_LSHIFT));
    CHECK(f.key(SDLK_Q, SDL_KMOD_RALT));                  // AltGr types characters
    CHECK(f.key(SDLK_Z, SDL_KMOD_LCTRL | SDL_KMOD_RALT)); // ...also as Windows reports it
    CHECK(f.key(SDLK_HOME));
    CHECK(f.key(SDLK_A, SDL_KMOD_LCTRL));
    CHECK(f.key(SDLK_INSERT, SDL_KMOD_LCTRL));

    CHECK(!f.key(SDLK_RETURN));
    CHECK(!f.key(SDLK_ESCAPE));
    CHECK(!f.key(SDLK_TAB));
    CHECK(!f.key(SDLK_UP));
    CHECK(!f.key(SDLK_F5));
    CHECK(!f.key(SDLK_S, SDL_KMOD_LCTRL));
    CHECK(!f.key(SDLK_F, SDL_KMOD_LALT)); // Menu access key
    CHECK(!f.key(SDLK_INSERT));

    SDL_KeyboardEvent up{};
    up.type = SDL_EVENT_KEY_UP;
    up.key  = SDLK_A;
    CHECK(!f.box.handleKey(up));
}

TEST_CASE(textbox_click_places_the_caret_at_the_nearest_boundary) {
    BoxFixture f("abcdef");
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(2) + 3);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, f.xOf(2) + 3);
    CHECK_EQ(f.box.caret(), size_t(2));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(2) + 5);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, f.xOf(2) + 5);
    CHECK_EQ(f.box.caret(), size_t(3));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 190); // Past the end
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, 190);
    CHECK_EQ(f.box.caret(), size_t(6));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 2); // In the padding
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, 2);
    CHECK_EQ(f.box.caret(), size_t(0));
    CHECK(!f.box.hasSelection());

    CHECK(!f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 250)); // Outside
}

TEST_CASE(textbox_drag_and_shift_click_select) {
    BoxFixture f("abcdef");
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(1));
    CHECK(f.mouse(SDL_EVENT_MOUSE_MOTION, f.xOf(4)));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, f.xOf(4));
    CHECK_EQ(f.box.selectedText(), std::string("bcd"));
    CHECK(!f.mouse(SDL_EVENT_MOUSE_MOTION, f.xOf(5))); // No longer dragging

    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(1));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, f.xOf(1));
    SDL_SetModState(SDL_KMOD_LSHIFT);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(5));
    SDL_SetModState(SDL_KMOD_NONE);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, f.xOf(5));
    CHECK_EQ(f.box.selectedText(), std::string("bcde"));
}

TEST_CASE(textbox_double_click_selects_a_word_and_triple_click_all) {
    BoxFixture f("hello big world");
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(7), 2); // Inside "big"
    CHECK_EQ(f.box.selectedText(), std::string("big"));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(7), 3);
    CHECK_EQ(f.box.selectedText(), std::string("hello big world"));

    // Clicking on goes round again: the caret, a word, everything
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(7), 4);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, f.xOf(7), 4);
    CHECK(!f.box.hasSelection());
    CHECK_EQ(f.box.caret(), size_t(7));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(7), 5);
    CHECK_EQ(f.box.selectedText(), std::string("big"));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, f.xOf(7), 6);
    CHECK_EQ(f.box.selectedText(), std::string("hello big world"));
}

TEST_CASE(textbox_scrolls_to_keep_the_caret_visible) {
    // 84 px of text are visible (100 minus 2 x 8 padding); the text is 160 px
    BoxFixture f(std::string(20, 'x'), 100);
    CHECK_EQ(f.box.scrollOffset(), 160 - 84 + 1);
    f.key(SDLK_HOME);
    CHECK_EQ(f.box.scrollOffset(), 0);
    for (int i = 0; i < 11; ++i) f.key(SDLK_RIGHT); // Caret at 88 px
    CHECK_EQ(f.box.scrollOffset(), 88 - 84 + 1);
    f.key(SDLK_END);
    f.box.setText("short");
    CHECK_EQ(f.box.scrollOffset(), 0); // Never scrolled past the end of the text

    // Clicking maps through the scroll offset
    f.box.setText(std::string(20, 'x'));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, TextBox::kPaddingX + 3);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, TextBox::kPaddingX + 3);
    CHECK_EQ(f.box.caret(), size_t(10)); // 77 + 3 px is nearest to 80 px
}

TEST_CASE(textbox_is_built_from_markup) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window><StackPanel><TextBox id="name" text="Ada" placeholder="Your name" /></StackPanel></Window>)");
    auto* box = doc.getById<TextBox>("name");
    CHECK(box != nullptr);
    if (box) {
        CHECK_EQ(box->getText(), std::string("Ada"));
        CHECK_EQ(box->placeholder(), std::string("Your name"));
        CHECK(box->acceptsFocus());
    }
}

// --- In a window ---

namespace {

constexpr const char* kForm = R"(
    <Window title="Form" width="400" height="300">
        <Menu>
            <MenuItem header="_File">
                <MenuItem id="save" header="_Save" shortcut="Ctrl+S" />
                <MenuItem id="all" header="Select _All" shortcut="Ctrl+A" />
            </MenuItem>
        </Menu>
        <StackPanel>
            <TextBox id="name" placeholder="Name" />
            <Button id="ok" text="OK" default="true" />
        </StackPanel>
    </Window>)";

TextBox& nameBox(Window& window) { return *window.getById<TextBox>("name"); }

// A key press with the text SDL sends after it
void typeKey(Window& window, SDL_Keycode code, const char* text, SDL_Keymod mod = SDL_KMOD_NONE) {
    press(window, code, mod);
    typeText(window, text);
    key(window, code, false, mod);
}

void countMenuItem(Window& window, const char* id, int& counter) {
    window.getById<velo::MenuItem>(id)->onClick = [&counter]() { ++counter; };
}

} // namespace

TEST_CASE(textbox_receives_text_input_while_focused) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int keys = 0, ok = 0;
    window.onKeyDown = [&keys](const SDL_KeyboardEvent&) {
        ++keys;
        return true;
    };
    window.getById<velo::Button>("ok")->onClick = [&ok]() { ++ok; };

    typeText(window, "ignored"); // Nothing focused
    f.app.processEvents();
    CHECK_EQ(nameBox(window).getText(), std::string(""));
    CHECK(!SDL_TextInputActive(window.sdlWindow()));

    clickCenter(window, "name");
    f.app.processEvents();
    CHECK(window.focusedWidget() == &nameBox(window));
    CHECK(SDL_TextInputActive(window.sdlWindow()));

    typeKey(window, SDLK_H, "h");
    typeKey(window, SDLK_I, "i");
    typeText(window, "\xE2\x82\xAC"); // E.g. from an input method
    f.app.processEvents();
    CHECK_EQ(nameBox(window).getText(), std::string("hi\xE2\x82\xAC"));
    CHECK_EQ(keys, 0); // Typing doesn't reach onKeyDown

    tap(window, SDLK_RETURN); // The text box leaves Enter to the default button
    f.app.processEvents();
    CHECK_EQ(ok, 1);

    tap(window, SDLK_TAB);
    f.app.processEvents();
    CHECK(window.focusedWidget() == window.getById<velo::Widget>("ok"));
    CHECK(!SDL_TextInputActive(window.sdlWindow()));
}

TEST_CASE(textbox_text_input_follows_window_activation) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    window.setFocus(&nameBox(window));
    CHECK(SDL_TextInputActive(window.sdlWindow()));
    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_LOST);
    f.app.processEvents();
    CHECK(!SDL_TextInputActive(window.sdlWindow()));
    windowEvent(window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    f.app.processEvents();
    CHECK(SDL_TextInputActive(window.sdlWindow()));
    window.close();
    CHECK(!SDL_TextInputActive(window.sdlWindow()));
}

TEST_CASE(textbox_menu_shortcuts_pass_through_but_editing_keys_dont) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int saves = 0, all = 0;
    countMenuItem(window, "save", saves);
    countMenuItem(window, "all", all);
    window.setFocus(&nameBox(window));
    nameBox(window).setText("abc");

    tap(window, SDLK_S, SDL_KMOD_LCTRL);
    tap(window, SDLK_A, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(saves, 1);
    CHECK_EQ(all, 0); // Ctrl+A selected the text instead
    CHECK_EQ(nameBox(window).selectedText(), std::string("abc"));
}

TEST_CASE(textbox_text_of_keys_the_menu_used_is_not_typed) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    int saves      = 0;
    countMenuItem(window, "save", saves);
    window.setFocus(&nameBox(window));

    // Alt tap focuses the bar, F opens File, S chooses Save and closes the menu
    press(window, SDLK_LALT, SDL_KMOD_LALT);
    key(window, SDLK_LALT, false);
    typeKey(window, SDLK_F, "f");
    typeKey(window, SDLK_S, "s");
    f.app.processEvents();
    CHECK_EQ(saves, 1);
    CHECK(!window.document().menu->capturesInput());
    CHECK_EQ(nameBox(window).getText(), std::string(""));

    typeKey(window, SDLK_A, "a"); // Typing works again
    f.app.processEvents();
    CHECK_EQ(nameBox(window).getText(), std::string("a"));
}

TEST_CASE(textbox_copies_cuts_and_pastes_with_the_clipboard) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    window.setFocus(&nameBox(window));
    nameBox(window).setText("hello");

    tap(window, SDLK_A, SDL_KMOD_LCTRL);
    tap(window, SDLK_C, SDL_KMOD_LCTRL);
    f.app.processEvents();
    char* copied = SDL_GetClipboardText();
    CHECK_EQ(std::string(copied ? copied : ""), std::string("hello"));
    SDL_free(copied);

    SDL_SetClipboardText("one\r\ntwo");
    tap(window, SDLK_END);
    tap(window, SDLK_V, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(nameBox(window).getText(), std::string("helloone")); // Only the first line

    tap(window, SDLK_HOME, SDL_KMOD_LSHIFT);
    tap(window, SDLK_X, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(nameBox(window).getText(), std::string(""));
    tap(window, SDLK_INSERT, SDL_KMOD_LSHIFT);
    f.app.processEvents();
    CHECK_EQ(nameBox(window).getText(), std::string("helloone"));
}

TEST_CASE(textbox_caret_blinks_then_stays_on) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    TextBox& box   = nameBox(window);
    CHECK_EQ(box.nextTick(), Uint64(0)); // Not focused: no timer

    window.setFocus(&box);
    CHECK(box.caretVisible());
    const Uint64 first = box.nextTick();
    CHECK(first > 0);
    CHECK(!box.tick(first - 1)); // Not yet due
    CHECK(box.tick(first));
    CHECK(!box.caretVisible());
    CHECK_EQ(box.nextTick(), first + TextBox::kBlinkMs);
    CHECK(box.tick(box.nextTick()));
    CHECK(box.caretVisible());

    int blinks = 0;
    while (box.nextTick() && blinks < 100) {
        box.tick(box.nextTick());
        ++blinks;
    }
    CHECK(blinks < 100);
    CHECK(box.caretVisible()); // Stopped with the caret on
    CHECK_EQ(box.nextTick(), Uint64(0));

    box.handleTextInput("x"); // Input starts it again
    CHECK(box.nextTick() > 0);
    window.setFocus(nullptr);
    CHECK_EQ(box.nextTick(), Uint64(0));
}

TEST_CASE(textbox_dialog_starts_with_text_input_and_enter_accepts) {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    Window& dialog = window.openDialog(R"(
        <Window title="Rename" width="auto" height="auto" resizable="false">
            <StackPanel>
                <TextBox id="newName" text="Old" />
                <StackPanel orientation="horizontal" padding="0" halign="right">
                    <Button id="ok" text="OK" default="true" />
                    <Button id="cancel" text="Cancel" cancel="true" />
                </StackPanel>
            </StackPanel>
        </Window>)");
    auto* box = dialog.getById<TextBox>("newName");
    CHECK(dialog.focusedWidget() == box);
    CHECK(SDL_TextInputActive(dialog.sdlWindow()));

    std::string accepted;
    dialog.getById<velo::Button>("ok")->onClick = [&]() {
        accepted = box->getText();
        dialog.close();
    };
    tap(dialog, SDLK_A, SDL_KMOD_LCTRL);
    typeKey(dialog, SDLK_N, "N");
    typeKey(dialog, SDLK_E, "e");
    typeKey(dialog, SDLK_W, "w");
    tap(dialog, SDLK_RETURN);
    f.app.processEvents();
    CHECK_EQ(accepted, std::string("New"));
    CHECK(!window.hasDialog());
}

// --- Wrapping, as the box that renames an item under its icon ---

namespace {

// A wrapping box 96 px wide, with 80 px for text: ten 8 px characters a line
struct WrapFixture {
    TextBox box;
    velo::LayoutContext ctx;

    explicit WrapFixture(std::string text) : box(std::move(text)) {
        ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kCharWidth, 16}; };
        box.setWrapping(true);
        box.measure(ctx);
        place();
    }
    void place() { box.arrange({0, 0, 96, box.heightFor(96)}); }

    bool key(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_KeyboardEvent e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key  = code;
        e.mod  = mod;
        e.down = true;
        return box.handleKey(e);
    }
    void clickAt(int x, int y) {
        SDL_Event e{};
        e.type          = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.clicks = 1;
        e.button.x      = static_cast<float>(x);
        e.button.y      = static_cast<float>(y);
        box.handleEvent(e);
        e.type = SDL_EVENT_MOUSE_BUTTON_UP;
        box.handleEvent(e);
    }
};

} // namespace

TEST_CASE(textbox_wraps_its_text_into_centered_lines) {
    WrapFixture f("one two three four");
    // "one two" (56 px) and "three four" (80 px): the space at the break is on neither
    CHECK_EQ(f.box.lineCount(), 2);
    // Its border (1 px each side), 2 px of padding each side, a line and a line skip
    CHECK_EQ(f.box.heightFor(96), 2 + 4 + 16 + 16);
    CHECK_EQ(f.box.heightFor(200), 2 + 4 + 16); // All on one line
    CHECK_EQ(f.box.heightFor(56), 2 + 4 + 16 + 16 * 3); // "one", "two", "three", "four"
    CHECK_EQ(f.box.heightFor(40), 2 + 4 + 16 + 16 * 5); // "thr", "ee", "fou", "r" too
    CHECK_EQ(f.box.scrollOffset(), 0);

    // Typing adds lines; the text stays one line of text
    f.box.select(18, 18);
    f.box.handleTextInput(" five");
    CHECK_EQ(f.box.lineCount(), 3);
    CHECK_EQ(f.box.getText(), std::string("one two three four five"));
    f.box.handleTextInput("\nsix");
    CHECK_EQ(f.box.getText(), std::string("one two three four five"));

    // A word too wide for a line breaks between its characters
    WrapFixture word("abcdefghijklmnopqrstuvwxy");
    CHECK_EQ(word.box.lineCount(), 3);

    // Off, it is one line, scrolled to the caret
    f.box.setWrapping(false);
    CHECK_EQ(f.box.lineCount(), 1);
}

TEST_CASE(textbox_wrapping_moves_the_caret_by_lines) {
    WrapFixture f("one two three four");
    f.box.select(18, 18); // At the end of "three four"
    CHECK(f.key(SDLK_HOME));
    CHECK_EQ(f.box.caret(), size_t(8)); // The start of its line
    CHECK(f.key(SDLK_END));
    CHECK_EQ(f.box.caret(), size_t(18));

    // Up keeps where it is across: "four" ends at x 88; "one two" is
    // centered, from 20 to 76, so its end is nearest
    CHECK(f.key(SDLK_UP));
    CHECK_EQ(f.box.caret(), size_t(7));
    CHECK(f.key(SDLK_UP)); // The first line: taken, and nothing happens
    CHECK_EQ(f.box.caret(), size_t(7));
    // Down from x 76: 68 px into "three four", between "thre|e" and "three| four"
    CHECK(f.key(SDLK_DOWN));
    CHECK_EQ(f.box.caret(), size_t(16));
    CHECK(f.key(SDLK_DOWN));
    CHECK_EQ(f.box.caret(), size_t(16));

    // Shift extends; Ctrl+Home and Ctrl+End go to the ends of the text
    CHECK(f.key(SDLK_UP, SDL_KMOD_LSHIFT));
    CHECK_EQ(f.box.selectedText(), std::string("o three fo"));
    CHECK(f.key(SDLK_HOME, SDL_KMOD_LCTRL));
    CHECK_EQ(f.box.caret(), size_t(0));
    CHECK(f.key(SDLK_END, SDL_KMOD_LCTRL));
    CHECK_EQ(f.box.caret(), size_t(18));

    // Without wrapping, Up and Down are left to the window
    f.box.setWrapping(false);
    CHECK(!f.key(SDLK_UP));
}

TEST_CASE(textbox_wrapping_clicks_find_the_line) {
    WrapFixture f("one two three four");
    // The lines start 3 px down (38 px tall box, 32 px of lines), 16 px apart.
    // "three four" starts at x 8: 28 px in is between "thr" and "thre".
    f.clickAt(8 + 28, 3 + 16 + 5);
    CHECK_EQ(f.box.caret(), size_t(8 + 3));
    // "one two" starts at x 20
    f.clickAt(20 + 8, 3 + 5);
    CHECK_EQ(f.box.caret(), size_t(1));
    f.clickAt(8, 36); // Below the lines, still in the box: the last line
    CHECK_EQ(f.box.caret(), size_t(8));
}

TEST_CASE(textbox_clear_button_shows_with_text_and_clears_on_click) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Clear" width="320" height="120">
            <StackPanel>
                <TextBox id="search" width="200" placeholder="Search" clearbutton="true" />
            </StackPanel>
        </Window>)");
    f.app.processEvents();
    auto* box = window.getById<TextBox>("search");
    CHECK(box->hasClearButton());
    // Empty: no clear button
    CHECK_EQ(box->clearButtonRect().w, 0);

    int changes = 0;
    box->onTextChanged = [&] { ++changes; };

    // Typing text reveals the clear button inside the right edge
    window.setFocus(box);
    typeKey(window, SDLK_A, "a");
    typeKey(window, SDLK_B, "b");
    f.app.processEvents();
    const SDL_Rect btn = box->clearButtonRect();
    CHECK(btn.w > 0 && btn.h > 0);
    CHECK(btn.x > box->bounds.x && btn.x + btn.w < box->bounds.x + box->bounds.w);
    CHECK_EQ(changes, 2);

    // Pressing on the button and releasing outside cancels without clearing
    const int cx = btn.x + btn.w / 2, cy = btn.y + btn.h / 2;
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, cx, cy);
    mouseMove(window, box->bounds.x + 4, cy);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, box->bounds.x + 4, cy);
    f.app.processEvents();
    CHECK_EQ(box->getText(), std::string("ab"));
    CHECK_EQ(changes, 2);

    // Clicking the clear button empties the box, fires onTextChanged, and hides the button
    mouseMove(window, cx, cy);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, cx, cy);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, cx, cy);
    f.app.processEvents();
    CHECK(box->getText().empty());
    CHECK_EQ(changes, 3);
    CHECK_EQ(box->clearButtonRect().w, 0);

    // Ctrl+Z undoes the clear and brings the button back
    tap(window, SDLK_Z, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(box->getText(), std::string("ab"));
    CHECK(box->clearButtonRect().w > 0);

    // Disabled or turned off hides the button
    box->setEnabled(false);
    CHECK_EQ(box->clearButtonRect().w, 0);
    box->setEnabled(true);
    CHECK(box->clearButtonRect().w > 0);
    box->setClearButton(false);
    CHECK_EQ(box->clearButtonRect().w, 0);
}

TEST_CASE(textbox_masked_shows_dots_and_keeps_its_text) {
    BoxFixture f("a b\xc3\xa9"); // Four characters in five bytes
    f.box.setMasked(true);
    CHECK_EQ(text(f.box), std::string("a b\xc3\xa9"));
    // Each character is a dot, of three bytes in the fake metrics
    const int dot = 3 * kCharWidth;
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, TextBox::kPaddingX + 2 * dot + 2);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, TextBox::kPaddingX + 2 * dot + 2);
    CHECK_EQ(f.box.caret(), size_t(2));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, TextBox::kPaddingX + 4 * dot + 2);
    f.mouse(SDL_EVENT_MOUSE_BUTTON_UP, TextBox::kPaddingX + 4 * dot + 2);
    CHECK_EQ(f.box.caret(), size_t(5));

    // Nothing says where its words end
    f.key(SDLK_LEFT, SDL_KMOD_LCTRL);
    CHECK_EQ(f.box.caret(), size_t(0));
    f.key(SDLK_RIGHT, SDL_KMOD_LCTRL);
    CHECK_EQ(f.box.caret(), size_t(5));
    f.mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, TextBox::kPaddingX + 2, 2);
    CHECK_EQ(f.box.selectionEnd() - f.box.selectionStart(), size_t(5));

    f.box.setWrapping(true);
    CHECK(!f.box.isWrapping());
    f.box.setMasked(false);
    f.box.setWrapping(true);
    f.box.setMasked(true);
    CHECK(!f.box.isWrapping());
}

TEST_CASE(textbox_masked_is_not_copied) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window width="320" height="120"><StackPanel><TextBox id="name" masked="true" /></StackPanel></Window>)");
    CHECK(nameBox(window).isMasked());
    window.setFocus(&nameBox(window));
    SDL_SetClipboardText("before");
    typeKey(window, SDLK_A, "a");
    tap(window, SDLK_A, SDL_KMOD_LCTRL);
    tap(window, SDLK_C, SDL_KMOD_LCTRL);
    tap(window, SDLK_X, SDL_KMOD_LCTRL);
    f.app.processEvents();
    CHECK_EQ(text(nameBox(window)), std::string("a"));
    char* copied = SDL_GetClipboardText();
    CHECK_EQ(std::string(copied ? copied : ""), std::string("before"));
    SDL_free(copied);
    tap(window, SDLK_V, SDL_KMOD_LCTRL); // Over the selection
    f.app.processEvents();
    CHECK_EQ(text(nameBox(window)), std::string("before"));
}
