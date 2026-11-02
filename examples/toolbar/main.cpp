// Toolbar showcase: a document viewer's bottom bar built from icon buttons and
// a slider. The page buttons step through the pages (and grey out at either
// end), the view buttons are a group (one checked at a time; the arrow keys
// move between them), typing a page number goes to it, and the zoom slider
// and its - and + buttons change the zoom. The icons are SVG files from the icons
// folder next to the program, drawn monochrome so they follow the theme
// (View > Dark Theme).
#include <velo/Application.h>
#include <velo/IconButton.h>
#include <velo/Menu.h>
#include <velo/Slider.h>
#include <velo/TextBox.h>
#include <velo/Widgets.h>

#include <SDL3/SDL_main.h> // Entry point: WinMain on Windows
#include <SDL3/SDL_messagebox.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <string>
#include <string_view>

int main(int argc, char* argv[]) try {
    constexpr std::string_view kMarkup = R"xaml(
        <Window title="VeloUI - Toolbar" width="760" height="300">
            <Menu>
                <MenuItem header="_View">
                    <MenuItem header="_Theme">
                        <MenuItem id="mnuThemeSystem" header="Follow _System" group="theme" checked="true" />
                        <Separator />
                        <MenuItem id="mnuThemeLight" header="_Light" group="theme" />
                        <MenuItem id="mnuThemeDark" header="_Dark" group="theme" />
                        <MenuItem id="mnuThemeClassic" header="_Classic" group="theme" />
                        <MenuItem id="mnuThemeNord" header="_Nord" group="theme" />
                    </MenuItem>
                </MenuItem>
            </Menu>
            <Grid rows="*,auto">
                <Label id="lblPage" halign="center" valign="center" style="subtitle" />

                <Grid row="1" columns="auto,*,auto,auto" columnspacing="16" padding="4" margin="8,0,8,4">
                    <StackPanel orientation="horizontal" padding="0" spacing="2">
                        <IconButton id="btnFirst" icon="icons/first.svg" monochrome="true" tooltip="First page" />
                        <IconButton id="btnPrevious" icon="icons/previous.svg" monochrome="true" tooltip="Previous page" />
                        <TextBox id="txtPage" width="56" height="28" margin="4,0" valign="center" />
                        <Label id="lblPages" color="secondary" valign="center" />
                        <IconButton id="btnNext" icon="icons/next.svg" monochrome="true" tooltip="Next page" margin="4,0,0,0" />
                        <IconButton id="btnLast" icon="icons/last.svg" monochrome="true" tooltip="Last page" />
                    </StackPanel>

                    <StackPanel column="2" orientation="horizontal" padding="0" spacing="2">
                        <IconButton id="btnSingle" icon="icons/single-page.svg" monochrome="true" group="view"
                                    tooltip="Single page" />
                        <IconButton id="btnContinuous" icon="icons/continuous.svg" monochrome="true" group="view"
                                    checked="true" tooltip="Continuous" />
                        <IconButton id="btnTwo" icon="icons/two-pages.svg" monochrome="true" group="view"
                                    tooltip="Two pages" />
                        <IconButton id="btnTwoContinuous" icon="icons/two-pages-continuous.svg" monochrome="true"
                                    group="view" tooltip="Two pages, continuous" />
                    </StackPanel>

                    <StackPanel column="3" orientation="horizontal" padding="0" spacing="2">
                        <Label id="lblZoom" width="48" valign="center" />
                        <IconButton id="btnZoomOut" icon="icons/zoom-out.svg" monochrome="true" tooltip="Zoom out" />
                        <Slider id="sldZoom" width="120" height="24" valign="center" minimum="10" maximum="400"
                                value="150" step="5" pagestep="50" ticks="100" tooltip="Zoom" />
                        <IconButton id="btnZoomIn" icon="icons/zoom-in.svg" monochrome="true" tooltip="Zoom in" />
                    </StackPanel>
                </Grid>
            </Grid>
        </Window>
    )xaml";

    velo::Application app(argc > 1 ? argv[1] : nullptr);
    velo::Window& window = app.createWindow(kMarkup);

    constexpr int kPages = 271;
    int page             = 9;
    std::string view     = "Continuous";

    auto* label    = window.getById<velo::Label>("lblPage");
    auto* pageBox  = window.getById<velo::TextBox>("txtPage");
    auto* zoom     = window.getById<velo::Slider>("sldZoom");
    auto* zoomText = window.getById<velo::Label>("lblZoom");
    auto* first    = window.getById<velo::IconButton>("btnFirst");
    auto* previous = window.getById<velo::IconButton>("btnPrevious");
    auto* next     = window.getById<velo::IconButton>("btnNext");
    auto* last     = window.getById<velo::IconButton>("btnLast");
    window.getById<velo::Label>("lblPages")->setText("/ " + std::to_string(kPages));

    auto update = [&](bool showPage = true) { // False while the page number is being typed
        const int percent = static_cast<int>(std::lround(zoom->value()));
        label->setText("Page " + std::to_string(page) + " of " + std::to_string(kPages) + "  \xC2\xB7  " + view +
                       "  \xC2\xB7  " + std::to_string(percent) + "%");
        if (showPage) pageBox->setText(std::to_string(page));
        zoomText->setText(std::to_string(percent) + "%");
        first->setEnabled(page > 1);
        previous->setEnabled(page > 1);
        next->setEnabled(page < kPages);
        last->setEnabled(page < kPages);
    };
    auto goTo = [&](int to) {
        page = std::clamp(to, 1, kPages);
        update();
    };
    first->onClick    = [&]() { goTo(1); };
    previous->onClick = [&]() { goTo(page - 1); };
    next->onClick     = [&]() { goTo(page + 1); };
    last->onClick     = [&]() { goTo(kPages); };
    pageBox->onTextChanged = [&]() {
        const std::string& text = pageBox->getText();
        if (text.empty() || text.size() > 6 || text.find_first_not_of("0123456789") != std::string::npos) return;
        const int typed = std::stoi(text);
        if (typed < 1 || typed > kPages) return;
        page = typed;
        update(false);
    };

    // The view buttons form a group: onClick runs once one is checked
    for (const char* id : {"btnSingle", "btnContinuous", "btnTwo", "btnTwoContinuous"}) {
        auto* button    = window.getById<velo::IconButton>(id);
        button->onClick = [&, button]() {
            view = button->toolTip();
            update();
        };
    }

    // The buttons step through common zoom levels; the slider goes anywhere between
    constexpr int kLevels[] = {10, 25, 50, 75, 100, 125, 150, 200, 300, 400};
    window.getById<velo::IconButton>("btnZoomOut")->onClick = [&]() {
        const auto below = std::find_if(std::rbegin(kLevels), std::rend(kLevels),
                                        [&](int level) { return level < zoom->value() - 0.5; });
        if (below != std::rend(kLevels)) zoom->setValue(*below);
        update();
    };
    window.getById<velo::IconButton>("btnZoomIn")->onClick = [&]() {
        const auto above = std::find_if(std::begin(kLevels), std::end(kLevels),
                                        [&](int level) { return level > zoom->value() + 0.5; });
        if (above != std::end(kLevels)) zoom->setValue(*above);
        update();
    };
    zoom->onValueChanged = [&]() { update(); };

    // A group: onClick runs only when the choice changes
    window.getById<velo::MenuItem>("mnuThemeSystem")->onClick = [&app]() { app.followSystemTheme(); };
    window.getById<velo::MenuItem>("mnuThemeLight")->onClick  = [&app]() { app.setTheme(velo::Theme::light()); };
    window.getById<velo::MenuItem>("mnuThemeDark")->onClick   = [&app]() { app.setTheme(velo::Theme::dark()); };
    window.getById<velo::MenuItem>("mnuThemeClassic")->onClick = [&app]() { app.setTheme(velo::Theme::classic()); };
    window.getById<velo::MenuItem>("mnuThemeNord")->onClick    = [&app]() { app.setTheme(velo::Theme::nord()); };

    update();
    return app.run();
} catch (const std::exception& e) {
    // A GUI app has no console for the message: a mistake in the markup, a
    // missing icon or SDL failing to start would otherwise just end the program
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "VeloUI - Toolbar", e.what(), nullptr);
    return 1;
}
