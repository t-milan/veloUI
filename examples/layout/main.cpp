// Layout showcase: Grid, horizontal StackPanel and alignment, plus a menu bar
#include <velo/App.h>
#include <velo/Menu.h>
#include <velo/Widgets.h>

#include <SDL3/SDL_main.h> // Entry point: WinMain on Windows

#include <string>
#include <string_view>

int main(int argc, char* argv[]) {
    constexpr std::string_view kMarkup = R"xaml(
        <Window title="VeloUI - Layout" width="480" height="300">
            <Menu>
                <MenuItem header="_File">
                    <MenuItem id="mnuRefresh" header="_Refresh" shortcut="F5" />
                    <MenuItem id="mnuReset" header="Re_set Counter" shortcut="Ctrl+Shift+R" enabled="false" />
                    <Separator />
                    <MenuItem id="mnuExit" header="E_xit" />
                </MenuItem>
                <MenuItem header="_View">
                    <MenuItem id="mnuStatus" header="_Status Line" checked="true" />
                </MenuItem>
                <MenuItem header="_Help">
                    <MenuItem id="mnuAbout" header="_About VeloUI" shortcut="F1" />
                </MenuItem>
            </Menu>
            <Grid rows="auto,*,auto,auto" padding="24" spacing="16">
                <Label text="System Summary" color="#F4F4F5" halign="center" />

                <Grid row="1" columns="auto,*" rows="auto,auto,auto" columnspacing="24" rowspacing="6">
                    <Label text="Processor" color="#A1A1AA" />
                    <Label text="Core 2 Duo E8400" column="1" halign="right" />
                    <Label text="Memory" color="#A1A1AA" row="1" />
                    <Label text="4 GB DDR2" row="1" column="1" halign="right" />
                    <Label text="Graphics" color="#A1A1AA" row="2" />
                    <Label text="GeForce 9600 GT" row="2" column="1" halign="right" />
                </Grid>

                <Label id="lblStatus" row="2" text="Not refreshed yet" color="#A1A1AA" halign="center" />

                <StackPanel row="3" orientation="horizontal" padding="0" spacing="12" halign="center">
                    <Button id="btnRefresh" text="Refresh" width="120" height="36" />
                    <Button id="btnClose" text="Close" width="120" height="36" />
                </StackPanel>
            </Grid>
        </Window>
    )xaml";

    velo::App app(kMarkup);

    int refreshes = 0;
    auto* status  = app.getById<velo::Label>("lblStatus");
    auto* reset   = app.getById<velo::MenuItem>("mnuReset");
    auto refresh  = [&]() {
        ++refreshes;
        status->setText("Refreshed " + std::to_string(refreshes) + (refreshes == 1 ? " time" : " times"));
        reset->enabled = true;
        app.markDirty(); // Re-runs layout, so the longer text stays centered
    };
    app.getById<velo::Button>("btnRefresh")->onClick   = refresh;
    app.getById<velo::MenuItem>("mnuRefresh")->onClick = refresh;
    app.getById<velo::Button>("btnClose")->onClick     = &velo::App::quit;
    app.getById<velo::MenuItem>("mnuExit")->onClick    = &velo::App::quit;

    reset->onClick = [&]() {
        refreshes = 0;
        status->setText("Not refreshed yet");
        reset->enabled = false;
        app.markDirty();
    };

    app.getById<velo::MenuItem>("mnuAbout")->onClick = [&]() {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "About VeloUI",
                                 "VeloUI layout demo\nA small retained-mode GUI library on SDL3.", app.window());
    };

    // View > Status Line is checkable: its check mark is toggled before onClick runs
    auto* showStatus    = app.getById<velo::MenuItem>("mnuStatus");
    showStatus->onClick = [&]() {
        status->setText(showStatus->checked ? "Status line shown" : "");
        app.markDirty();
    };

    return app.run(argc > 1 ? argv[1] : nullptr);
}
