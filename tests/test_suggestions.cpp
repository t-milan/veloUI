// TextBox suggestions: the list the app gives a text box, below it (or
// above), in windows on SDL's offscreen video driver: opening and closing,
// the keys and the mouse while it is open, replacing its rows, and the
// breadcrumb bar's text box, whose list is as wide as the bar and whose
// chosen row submits the edit.
#include <velo/Application.h>
#include <velo/BreadcrumbBar.h>
#include <velo/ComboBox.h>
#include <velo/Document.h>
#include <velo/Menu.h>
#include <velo/TextBox.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <optional>
#include <string>
#include <vector>

using velo::BreadcrumbBar;
using velo::ComboBox;
using velo::Suggestion;
using velo::TextBox;
using velo::Widget;
using velo::Window;
using namespace sdltest;

namespace {

using Row = std::optional<size_t>;

std::vector<Suggestion> rowsOf(std::initializer_list<const char*> texts) {
    std::vector<Suggestion> rows;
    for (const char* text : texts) rows.push_back({text, nullptr});
    return rows;
}

std::vector<Suggestion> numbered(int count) {
    std::vector<Suggestion> rows;
    for (int i = 0; i < count; ++i) rows.push_back({"Row " + std::to_string(i), nullptr});
    return rows;
}

SDL_Point center(const SDL_Rect& r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

constexpr const char* kForm = R"(
    <Window title="Suggestions" width="520" height="460">
        <Grid rows="auto,auto,*,auto" columns="*,auto" padding="10" spacing="10">
            <TextBox id="search" width="240" halign="left" />
            <TextBox id="other" row="1" width="240" halign="left" />
            <Button id="ok" column="1" text="OK" default="true" />
            <Button id="cancel" row="1" column="1" text="Cancel" cancel="true" />
            <Label id="blank" row="2" text="Nothing here takes the focus" />
            <TextBox id="bottom" row="3" width="240" halign="left" />
        </Grid>
    </Window>)";

struct Fixture {
    AppFixture f;
    Window& window = f.app.createWindow(kForm);
    TextBox* box    = window.getById<TextBox>("search");
    TextBox* other  = window.getById<TextBox>("other");
    TextBox* bottom = window.getById<TextBox>("bottom");
    int changes = 0, oks = 0, cancels = 0, downs = 0;
    std::vector<size_t> chosen;
    std::vector<std::string> chosenTexts;

    Fixture() {
        box->onTextChanged      = [this] { ++changes; };
        box->onSuggestionChosen = [this](size_t index) {
            chosen.push_back(index);
            chosenTexts.push_back(box->getText()); // Already in the box
        };
        window.getById<velo::Button>("ok")->onClick     = [this] { ++oks; };
        window.getById<velo::Button>("cancel")->onClick = [this] { ++cancels; };
        window.onKeyDown = [this](const SDL_KeyboardEvent& key) {
            if (key.key == SDLK_DOWN) ++downs;
            return false;
        };
        run();
        window.setFocus(box);
        run();
    }

    void run() { f.app.processEvents(); }
    void keys(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        tap(window, code, mod);
        run();
    }
    void type(const char* text) { // A literal: it must outlive the event
        typeText(window, text);
        run();
    }
    void clickAt(SDL_Point at) {
        click(window, at.x, at.y);
        run();
    }
    void moveTo(SDL_Point at) {
        mouseMove(window, at.x, at.y);
        run();
    }
    SDL_Point row(size_t index) const { return center(box->suggestionRect(index)); }
    size_t highlighted() const { return box->highlightedSuggestion().value_or(9999); }
};

} // namespace

TEST_CASE(suggestions_open_below_the_box_or_above_it_and_close_when_emptied) {
    Fixture t;
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(t.box->popup() == nullptr);
    t.box->setSuggestions(rowsOf({"C:\\Windows", "C:\\WinSxS"}));
    t.run();
    CHECK(t.box->areSuggestionsOpen());
    CHECK(t.box->popup() != nullptr);
    CHECK(t.window.focusedWidget() == t.box); // The focus stays in the box
    CHECK(t.box->isFocused());
    CHECK(!t.box->highlightedSuggestion());

    // Below the box, from its left edge, at least as wide, a combo box's rows
    const SDL_Rect list = t.box->suggestionListRect();
    const SDL_Rect b    = t.box->bounds;
    CHECK_EQ(list.x, b.x);
    CHECK_EQ(list.y, b.y + b.h + ComboBox::kListGap);
    CHECK(list.w >= b.w);
    CHECK_EQ(list.h, 2 * ComboBox::kItemHeight + 2 + 2 * ComboBox::kListPadding);
    const SDL_Rect first = t.box->suggestionRect(0);
    CHECK_EQ(first.y, list.y + 1 + ComboBox::kListPadding);
    CHECK_EQ(first.h, ComboBox::kItemHeight);
    CHECK_EQ(t.box->suggestionRect(1).y, first.y + ComboBox::kItemHeight);
    CHECK_EQ(t.box->suggestionRect(2).w, 0); // No such row
    CHECK_EQ(t.box->visibleSuggestionCount(), 2);

    // An empty list closes it
    t.box->setSuggestions({});
    t.run();
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(t.box->popup() == nullptr);
    CHECK(t.box->suggestions().empty());
    CHECK_EQ(t.box->suggestionListRect().w, 0);
    CHECK_EQ(t.box->suggestionRect(0).w, 0);

    // A box without the focus ignores rows
    t.other->setSuggestions(rowsOf({"Ignored"}));
    t.run();
    CHECK(!t.other->areSuggestionsOpen());
    CHECK(t.other->suggestions().empty());
    CHECK(t.window.focusedWidget() == t.box);

    // So does the focused box of a deactivated window
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    t.box->setSuggestions(rowsOf({"Ignored"}));
    CHECK(!t.box->areSuggestionsOpen());
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.run();

    // Near the bottom of the work area (here the window), above the box;
    // ten rows show at most, then the list scrolls
    t.window.setFocus(t.bottom);
    t.run();
    t.bottom->setSuggestions(numbered(12));
    t.run();
    CHECK(t.bottom->areSuggestionsOpen());
    const SDL_Rect above = t.bottom->suggestionListRect();
    CHECK_EQ(above.y + above.h, t.bottom->bounds.y - ComboBox::kListGap);
    CHECK_EQ(above.x, t.bottom->bounds.x);
    CHECK_EQ(t.bottom->visibleSuggestionCount(), ComboBox::kMaxVisibleItems);
    CHECK_EQ(above.h, ComboBox::kMaxVisibleItems * ComboBox::kItemHeight + 2 + 2 * ComboBox::kListPadding);
    CHECK_EQ(t.bottom->suggestionRect(10).w, 0); // Scrolled out of view
}

TEST_CASE(suggestions_typing_edits_the_text_and_keeps_the_list_open) {
    Fixture t;
    std::vector<std::string> seen;
    t.box->onTextChanged = [&] {
        ++t.changes;
        seen.push_back(t.box->getText());
    };
    t.type("C:");
    t.box->setSuggestions(rowsOf({"C:\\Windows", "C:\\Users"}));
    t.run();
    t.type("\\W");
    CHECK(t.box->areSuggestionsOpen());
    CHECK_EQ(t.box->getText(), std::string("C:\\W"));
    CHECK_EQ(t.changes, 2);
    t.keys(SDLK_BACKSPACE);
    t.keys(SDLK_LEFT);
    t.keys(SDLK_HOME);
    t.keys(SDLK_END);
    CHECK(t.box->areSuggestionsOpen());
    CHECK_EQ(t.box->getText(), std::string("C:\\"));
    CHECK_EQ(t.changes, 3);
    t.keys(SDLK_Z, SDL_KMOD_LCTRL); // Undo is an edit too
    CHECK(t.box->areSuggestionsOpen());
    CHECK_EQ(t.changes, 4);
    // The rows stay until the app gives others
    CHECK_EQ(t.box->suggestions().size(), size_t{2});

    // setText() from code leaves the list alone
    t.box->setText("D:");
    CHECK(t.box->areSuggestionsOpen());
    CHECK_EQ(t.changes, 4);
}

TEST_CASE(suggestions_down_and_up_go_through_the_rows_and_back_to_the_typed_text) {
    Fixture t;
    t.type("C:\\Win");
    t.keys(SDLK_LEFT, SDL_KMOD_LSHIFT); // The typed text has a selection: "n"
    CHECK_EQ(t.box->caret(), size_t{5});
    t.box->setSuggestions(rowsOf({"C:\\Windows", "C:\\WinSxS", "C:\\Winnt"}));
    t.run();
    const int changes = t.changes;

    t.keys(SDLK_DOWN);
    CHECK_EQ(t.highlighted(), size_t{0});
    CHECK_EQ(t.box->getText(), std::string("C:\\Windows"));
    CHECK_EQ(t.box->caret(), size_t{10});
    CHECK(!t.box->hasSelection());
    t.keys(SDLK_DOWN);
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.highlighted(), size_t{2});
    CHECK_EQ(t.box->getText(), std::string("C:\\Winnt"));
    t.keys(SDLK_DOWN); // Past the last row: none, and the typed text back as it was
    CHECK(!t.box->highlightedSuggestion());
    CHECK_EQ(t.box->getText(), std::string("C:\\Win"));
    CHECK_EQ(t.box->caret(), size_t{5});
    CHECK_EQ(t.box->selectionEnd(), size_t{6});
    CHECK_EQ(t.box->selectedText(), std::string("n"));

    t.keys(SDLK_UP); // From none, the last row
    CHECK_EQ(t.highlighted(), size_t{2});
    t.keys(SDLK_UP);
    t.keys(SDLK_UP);
    CHECK_EQ(t.highlighted(), size_t{0});
    t.keys(SDLK_UP); // Before the first: none again
    CHECK(!t.box->highlightedSuggestion());
    CHECK_EQ(t.box->getText(), std::string("C:\\Win"));
    CHECK_EQ(t.box->selectedText(), std::string("n"));
    CHECK_EQ(t.changes, changes); // None of it was typing
    CHECK(t.box->areSuggestionsOpen());
    CHECK_EQ(t.downs, 0); // The list took Down

    // Left and Right stay with the text; an edit drops the highlight and edits the row's text
    t.keys(SDLK_DOWN);
    t.keys(SDLK_LEFT);
    CHECK_EQ(t.highlighted(), size_t{0});
    CHECK_EQ(t.box->caret(), size_t{9});
    t.type("X");
    CHECK(!t.box->highlightedSuggestion());
    CHECK_EQ(t.box->getText(), std::string("C:\\WindowXs"));
    CHECK_EQ(t.changes, changes + 1);
    CHECK(t.box->areSuggestionsOpen());

    // Undo goes back to before the moves through the list, then before the typing
    t.box->setSuggestions(rowsOf({"C:\\Windows", "C:\\WinSxS"}));
    t.run();
    t.keys(SDLK_A, SDL_KMOD_LCTRL);
    t.type("D:");
    t.keys(SDLK_DOWN);
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.box->getText(), std::string("C:\\WinSxS"));
    t.keys(SDLK_Z, SDL_KMOD_LCTRL);
    CHECK_EQ(t.box->getText(), std::string("D:"));
    CHECK(!t.box->highlightedSuggestion());
    t.keys(SDLK_Z, SDL_KMOD_LCTRL);
    CHECK_EQ(t.box->getText(), std::string("C:\\WindowXs"));

    // Closed, Down goes on to the window, so the app can open a history
    t.box->closeSuggestions();
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.downs, 1);
    CHECK(!t.box->areSuggestionsOpen());
}

TEST_CASE(suggestions_page_keys_move_a_page_and_the_list_scrolls_to_the_highlight) {
    Fixture t;
    t.box->setSuggestions(numbered(25));
    t.run();
    CHECK_EQ(t.box->visibleSuggestionCount(), 10);
    t.keys(SDLK_PAGEDOWN);
    CHECK_EQ(t.highlighted(), size_t{9});
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{0});
    t.keys(SDLK_PAGEDOWN);
    CHECK_EQ(t.highlighted(), size_t{18});
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{9});
    CHECK_EQ(t.box->getText(), std::string("Row 18"));
    t.keys(SDLK_PAGEDOWN);
    CHECK_EQ(t.highlighted(), size_t{24});
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{15});
    t.keys(SDLK_PAGEDOWN); // Stops at the end
    CHECK_EQ(t.highlighted(), size_t{24});
    CHECK(t.box->suggestionRect(24).w > 0);
    CHECK_EQ(t.box->suggestionRect(14).w, 0);

    t.keys(SDLK_PAGEUP);
    CHECK_EQ(t.highlighted(), size_t{15});
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{15});
    t.keys(SDLK_PAGEUP);
    CHECK_EQ(t.highlighted(), size_t{6});
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{6});
    t.keys(SDLK_PAGEUP);
    t.keys(SDLK_PAGEUP); // Stops at the start
    CHECK_EQ(t.highlighted(), size_t{0});
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{0});

    t.keys(SDLK_UP); // None
    t.keys(SDLK_UP); // The last row, scrolled into view
    CHECK_EQ(t.highlighted(), size_t{24});
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{15});

    // The wheel scrolls the list, not the highlight
    const SDL_Point at = t.row(20);
    wheelAt(t.window, 2, at.x, at.y);
    t.run();
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{9});
    CHECK_EQ(t.highlighted(), size_t{24});
    wheelAt(t.window, -10, at.x, at.y);
    t.run();
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{15});
    // Natural scrolling: the system has turned the amount around already
    wheelAt(t.window, 2, at.x, at.y, SDL_MOUSEWHEEL_FLIPPED);
    t.run();
    CHECK_EQ(t.box->firstVisibleSuggestion(), size_t{9});
}

TEST_CASE(suggestions_replaced_while_open_keep_the_highlight_on_the_same_text) {
    Fixture t;
    t.type("B");
    t.box->setSuggestions(rowsOf({"A", "B", "C"}));
    t.run();
    t.keys(SDLK_DOWN);
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.box->getText(), std::string("B"));

    t.box->setSuggestions(rowsOf({"X", "Y", "B", "Z"})); // Background results arriving
    t.run();
    CHECK_EQ(t.highlighted(), size_t{2});
    CHECK_EQ(t.box->getText(), std::string("B"));

    t.box->setSuggestions(rowsOf({"P", "Q"})); // No "B": no highlight, the box keeps its text
    t.run();
    CHECK(t.box->areSuggestionsOpen());
    CHECK(!t.box->highlightedSuggestion());
    CHECK_EQ(t.box->getText(), std::string("B"));
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.box->getText(), std::string("P"));
    t.keys(SDLK_UP); // Back to the text the box had
    CHECK_EQ(t.box->getText(), std::string("B"));
    CHECK_EQ(t.changes, 1);
}

TEST_CASE(suggestions_enter_and_a_click_choose_a_row) {
    Fixture t;
    const auto rows = rowsOf({"C:\\Windows", "C:\\WinSxS", "C:\\Winnt"});
    t.type("C:\\Win");
    const int changes = t.changes;
    t.box->setSuggestions(rows);
    t.run();
    t.keys(SDLK_DOWN);
    t.keys(SDLK_DOWN);
    t.keys(SDLK_RETURN);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.chosen.size(), size_t{1});
    if (!t.chosen.empty()) CHECK_EQ(t.chosen[0], size_t{1});
    if (!t.chosenTexts.empty()) CHECK_EQ(t.chosenTexts[0], std::string("C:\\WinSxS"));
    CHECK_EQ(t.box->getText(), std::string("C:\\WinSxS"));
    CHECK_EQ(t.box->caret(), size_t{9});
    CHECK_EQ(t.oks, 0); // Enter went no further
    CHECK_EQ(t.changes, changes);
    CHECK_EQ(t.box->suggestions().size(), size_t{3}); // Closing keeps the rows

    // The pointer over a row shades it without highlighting it; a click chooses it
    t.box->setSuggestions(rows);
    t.run();
    t.moveTo(t.row(0));
    CHECK(!t.box->highlightedSuggestion());
    CHECK_EQ(t.box->getText(), std::string("C:\\WinSxS"));
    rightClick(t.window, t.row(0).x, t.row(0).y); // Does nothing
    t.run();
    CHECK(t.box->areSuggestionsOpen());
    CHECK(t.window.openContextMenu() == nullptr);
    t.clickAt(t.row(2));
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.chosen.size(), size_t{2});
    if (t.chosen.size() == 2) CHECK_EQ(t.chosen[1], size_t{2});
    CHECK_EQ(t.box->getText(), std::string("C:\\Winnt"));
    CHECK(t.window.focusedWidget() == t.box);
    CHECK_EQ(t.changes, changes);

    // A press on a row and a release elsewhere chooses nothing
    t.box->setSuggestions(rows);
    t.run();
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_DOWN, t.row(0).x, t.row(0).y);
    mouseButton(t.window, SDL_EVENT_MOUSE_BUTTON_UP, t.box->bounds.x + 5, t.box->bounds.y + 5);
    t.run();
    CHECK_EQ(t.chosen.size(), size_t{2});
    CHECK(t.box->areSuggestionsOpen());

    // Enter without a highlight closes the list and goes on to the window
    t.keys(SDLK_RETURN);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.chosen.size(), size_t{2});
    CHECK_EQ(t.oks, 1);
}

TEST_CASE(suggestions_first_esc_closes_the_list_and_puts_back_the_typed_text) {
    Fixture t;
    t.type("C:\\W");
    t.box->setSuggestions(rowsOf({"C:\\Windows", "C:\\WinSxS"}));
    t.run();
    t.keys(SDLK_DOWN);
    CHECK_EQ(t.box->getText(), std::string("C:\\Windows"));
    t.keys(SDLK_ESCAPE);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.box->getText(), std::string("C:\\W"));
    CHECK_EQ(t.cancels, 0);
    CHECK_EQ(t.changes, 1);
    t.keys(SDLK_ESCAPE); // The list closed: as ever
    CHECK_EQ(t.cancels, 1);

    // Without a move, Esc closes and keeps the text
    t.box->setSuggestions(rowsOf({"C:\\Windows"}));
    t.run();
    t.keys(SDLK_ESCAPE);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.box->getText(), std::string("C:\\W"));
    CHECK_EQ(t.cancels, 1);
}

TEST_CASE(suggestions_tab_closes_the_list_and_moves_the_focus) {
    Fixture t;
    t.box->setSuggestions(rowsOf({"Alpha", "Beta"}));
    t.run();
    t.keys(SDLK_DOWN);
    t.keys(SDLK_TAB);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.box->getText(), std::string("Alpha"));
    CHECK(t.window.focusedWidget() == t.other);

    t.window.setFocus(t.box);
    t.run();
    t.box->setSuggestions(rowsOf({"Alpha", "Beta"}));
    t.run();
    t.keys(SDLK_TAB, SDL_KMOD_LSHIFT);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(t.window.focusedWidget() != t.box);
}

TEST_CASE(suggestions_press_outside_the_list_closes_it_and_goes_on) {
    Fixture t;
    t.type("Some text");
    const auto rows = rowsOf({"Alpha", "Beta"});

    // On the box: places the caret
    t.box->setSuggestions(rows);
    t.run();
    t.clickAt({t.box->bounds.x + 2, t.box->bounds.y + t.box->bounds.h / 2});
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(t.window.focusedWidget() == t.box);
    CHECK_EQ(t.box->caret(), size_t{0});

    // On a button: clicks it
    t.box->setSuggestions(rows);
    t.run();
    const SDL_Rect ok = t.window.getById<Widget>("ok")->bounds;
    const SDL_Point onOk = {ok.x + ok.w / 2, ok.y + ok.h / 2};
    CHECK(!SDL_PointInRect(&onOk, t.box->popup())); // Right of the list
    t.clickAt(onOk);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.oks, 1);

    // On another text box: focuses it
    t.window.setFocus(t.box);
    t.run();
    t.box->setSuggestions(rows);
    t.run();
    const SDL_Point onBottom = center(t.bottom->bounds);
    CHECK(!SDL_PointInRect(&onBottom, t.box->popup()));
    t.clickAt(onBottom);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(t.window.focusedWidget() == t.bottom);
    CHECK_EQ(t.box->getText(), std::string("Some text"));
}

TEST_CASE(suggestions_close_on_focus_loss_deactivation_and_menus) {
    Fixture t;
    const auto rows = rowsOf({"Alpha", "Beta"});

    // Focus moving away
    t.box->setSuggestions(rows);
    t.run();
    t.window.setFocus(t.other);
    t.run();
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.box->suggestions().size(), size_t{2}); // Kept, closed

    // Deactivating the window: the box keeps the focus and the text
    t.window.setFocus(t.box);
    t.run();
    t.box->setSuggestions(rows);
    t.run();
    t.keys(SDLK_DOWN);
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_LOST);
    t.run();
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(t.window.focusedWidget() == t.box);
    CHECK_EQ(t.box->getText(), std::string("Alpha"));
    windowEvent(t.window, SDL_EVENT_WINDOW_FOCUS_GAINED);
    t.run();
    CHECK(!t.box->areSuggestionsOpen()); // Only the app opens it again

    // The box's context menu, by the keyboard
    t.box->setSuggestions(rows);
    t.run();
    t.keys(SDLK_F10, SDL_KMOD_LSHIFT);
    CHECK(t.window.openContextMenu() != nullptr);
    CHECK(!t.box->areSuggestionsOpen());
    t.keys(SDLK_ESCAPE);
    CHECK(t.window.openContextMenu() == nullptr);

    // And by the mouse, on the box
    t.box->setSuggestions(rows);
    t.run();
    rightClick(t.window, t.box->bounds.x + 10, t.box->bounds.y + 10);
    t.run();
    CHECK(t.window.openContextMenu() != nullptr);
    CHECK(!t.box->areSuggestionsOpen());
    t.keys(SDLK_ESCAPE);

    // Hidden or disabled
    t.box->setSuggestions(rows);
    t.run();
    t.box->setEnabled(false);
    t.run();
    CHECK(!t.box->areSuggestionsOpen());
    t.box->setEnabled(true);
    t.window.setFocus(t.box);
    t.run();
    t.box->setSuggestions(rows);
    t.run();
    t.box->setVisible(false);
    t.run();
    CHECK(!t.box->areSuggestionsOpen());
    t.box->setVisible(true);
    t.run();

    // Closed by the app
    t.window.setFocus(t.box);
    t.run();
    t.box->setSuggestions(rows);
    t.run();
    t.box->closeSuggestions();
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(!t.box->highlightedSuggestion());
}

TEST_CASE(suggestions_render_in_every_theme_and_at_150_percent) {
    Fixture t;
    std::vector<Suggestion> rows = numbered(14);
    rows[0].icon = velo::Image::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16"><path d="M2 3h12v8H2z" fill="#c90"/></svg>)");
    rows[1].text = "A row whose text is far too long for the list, so it is cut with an ellipsis at its end";
    t.box->setSuggestions(rows);
    t.run();
    t.keys(SDLK_DOWN);
    t.moveTo(t.row(1));
    for (const velo::Theme& theme : {velo::Theme::light(), velo::Theme::dark(), velo::Theme::classic(),
                                     velo::Theme::nord()}) {
        t.f.app.setTheme(theme);
        t.run(); // Draws the list without crashing
    }

    t.f.app.setScaleFactor(1.5f);
    t.run();
    t.box->setSuggestions(rows);
    t.run();
    CHECK(t.box->areSuggestionsOpen());
    const SDL_Rect list = t.box->suggestionListRect();
    CHECK_EQ(t.box->suggestionRect(0).h, 48);
    CHECK_EQ(list.x, t.box->bounds.x);
    CHECK_EQ(list.y, t.box->bounds.y + t.box->bounds.h + 3);
    CHECK(list.w >= t.box->bounds.w);
    t.keys(SDLK_DOWN);
    t.clickAt(t.row(0));
    CHECK_EQ(t.chosen.size(), size_t{1});
}

// --- In a breadcrumb bar ---
namespace {

constexpr const char* kBarMarkup = R"(
    <Window title="Crumbs" width="640" height="460">
        <Grid rows="auto,auto,*" columns="*,auto" padding="8" spacing="8">
            <BreadcrumbBar id="address" edittext="C:\Users\tom" />
            <Button id="go" text="Go" column="1" width="60" height="32" />
            <TextBox id="other" row="1" />
            <Label id="blank" row="2" text="Nothing here takes the focus" />
        </Grid>
    </Window>)";

struct BarFixture {
    AppFixture f;
    Window& window     = f.app.createWindow(kBarMarkup);
    BreadcrumbBar* bar = window.getById<BreadcrumbBar>("address");
    TextBox* box       = bar->editBox();
    std::vector<std::string> submitted;
    std::vector<size_t> chosen;
    int cancelled = 0;

    BarFixture() {
        bar->setCrumbs({{"C:", nullptr, true}, {"Users", nullptr, true}, {"tom", nullptr, true}});
        bar->onEditSubmitted    = [this](const std::string& text) { submitted.push_back(text); };
        bar->onEditCancelled    = [this] { ++cancelled; };
        box->onSuggestionChosen = [this](size_t index) { chosen.push_back(index); };
        run();
        bar->beginEdit();
        run();
    }

    void run() { f.app.processEvents(); }
    void keys(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        tap(window, code, mod);
        run();
    }
    void suggest() {
        box->setSuggestions(rowsOf({"C:\\Users\\tom\\Desktop", "C:\\Users\\tom\\Documents", "C:\\Users\\tom\\Downloads"}));
        run();
    }
};

} // namespace

TEST_CASE(suggestions_in_a_breadcrumb_bar_are_as_wide_as_the_bar) {
    BarFixture t;
    CHECK(t.bar->isEditing());
    CHECK(t.window.focusedWidget() == t.box);
    t.suggest();
    CHECK(t.box->areSuggestionsOpen());
    const SDL_Rect list = t.box->suggestionListRect();
    CHECK_EQ(list.x, t.bar->bounds.x);
    CHECK_EQ(list.w, t.bar->bounds.w);
    CHECK_EQ(list.y, t.bar->bounds.y + t.bar->bounds.h + ComboBox::kListGap);
}

TEST_CASE(suggestions_in_a_breadcrumb_bar_choosing_a_row_submits_the_edit) {
    BarFixture t;
    std::vector<std::string> order;
    t.box->onSuggestionChosen = [&](size_t index) {
        t.chosen.push_back(index);
        order.push_back("chosen");
    };
    t.bar->onEditSubmitted = [&](const std::string& text) {
        t.submitted.push_back(text);
        order.push_back("submitted");
    };

    // Enter on a highlighted row
    t.suggest();
    t.keys(SDLK_DOWN);
    t.keys(SDLK_DOWN);
    t.keys(SDLK_RETURN);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.submitted.size(), size_t{1});
    if (!t.submitted.empty()) CHECK_EQ(t.submitted[0], std::string("C:\\Users\\tom\\Documents"));
    CHECK_EQ(t.chosen.size(), size_t{1});
    CHECK_EQ(order.size(), size_t{2});
    if (order.size() == 2) CHECK_EQ(order[0], std::string("chosen"));
    CHECK(t.bar->isEditing()); // Until the app calls endEdit()

    // A click on a row
    t.suggest();
    const SDL_Rect row = t.box->suggestionRect(2);
    click(t.window, row.x + row.w / 2, row.y + row.h / 2);
    t.run();
    CHECK_EQ(t.submitted.size(), size_t{2});
    if (t.submitted.size() == 2) CHECK_EQ(t.submitted[1], std::string("C:\\Users\\tom\\Downloads"));
    CHECK(t.bar->isEditing());

    // Enter without a highlight closes the list and submits what is in the box
    t.suggest();
    t.keys(SDLK_RETURN);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK_EQ(t.submitted.size(), size_t{3});
    if (t.submitted.size() == 3) CHECK_EQ(t.submitted[2], std::string("C:\\Users\\tom\\Downloads"));
    CHECK_EQ(t.chosen.size(), size_t{2});

    // The app ending the edit when a row is chosen: no submit after it
    t.box->onSuggestionChosen = [&](size_t) { t.bar->endEdit(); };
    t.suggest();
    t.keys(SDLK_DOWN);
    t.keys(SDLK_RETURN);
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.submitted.size(), size_t{3});
    CHECK_EQ(t.cancelled, 0);
}

TEST_CASE(suggestions_in_a_breadcrumb_bar_esc_endedit_and_a_press_outside) {
    BarFixture t;
    // Esc with the list open closes only the list
    t.suggest();
    t.keys(SDLK_DOWN);
    t.keys(SDLK_ESCAPE);
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(t.bar->isEditing());
    CHECK_EQ(t.box->getText(), std::string("C:\\Users\\tom"));
    CHECK_EQ(t.cancelled, 0);
    t.keys(SDLK_ESCAPE); // Then the edit
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 1);

    // endEdit() closes the list
    t.bar->beginEdit();
    t.run();
    t.suggest();
    t.bar->endEdit();
    t.run();
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 1);

    // A press outside the bar, where nothing takes the focus, ends the edit
    t.bar->beginEdit();
    t.run();
    t.suggest();
    const SDL_Rect blank = t.window.getById<Widget>("blank")->bounds;
    const SDL_Point at   = {blank.x + blank.w - 5, blank.y + blank.h - 5};
    CHECK(!SDL_PointInRect(&at, t.box->popup()));
    click(t.window, at.x, at.y);
    t.run();
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(!t.bar->isEditing());
    CHECK_EQ(t.cancelled, 2);

    // A press on the bar's own text box only closes the list and places the caret
    t.bar->beginEdit();
    t.run();
    t.suggest();
    click(t.window, t.bar->bounds.x + 3, t.bar->bounds.y + t.bar->bounds.h / 2);
    t.run();
    CHECK(!t.box->areSuggestionsOpen());
    CHECK(t.bar->isEditing());
    CHECK_EQ(t.box->caret(), size_t{0});
    CHECK_EQ(t.cancelled, 2);
}
