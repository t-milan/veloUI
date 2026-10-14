// Layout showcase: Grid, horizontal StackPanel and alignment, plus a menu bar,
// message boxes and keyboard focus (Tab, and Enter for the default button)
#include <velo/Application.h>
#include <velo/Menu.h>
#include <velo/MessageBox.h>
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
                    <Button id="btnRefresh" text="Refresh" width="120" height="36" default="true" />
                    <Button id="btnClose" text="Close" width="120" height="36" />
                </StackPanel>
            </Grid>
        </Window>
    )xaml";

    velo::Application app(argc > 1 ? argv[1] : nullptr);
    velo::Window& window = app.createWindow(kMarkup);

    int refreshes = 0;
    auto* status  = window.getById<velo::Label>("lblStatus");
    auto* reset   = window.getById<velo::MenuItem>("mnuReset");
    auto refresh  = [&]() {
        ++refreshes;
        status->setText("Refreshed " + std::to_string(refreshes) + (refreshes == 1 ? " time" : " times"));
        reset->enabled = true;
        window.markDirty(); // Re-runs layout, so the longer text stays centered
    };
    window.getById<velo::Button>("btnRefresh")->onClick   = refresh;
    window.getById<velo::MenuItem>("mnuRefresh")->onClick = refresh;

    // Closing the last window ends app.run()
    auto close = [&]() { window.close(); };
    window.getById<velo::Button>("btnClose")->onClick  = close;
    window.getById<velo::MenuItem>("mnuExit")->onClick = close;

    // Asks first; the answer arrives in the callback once the box closes
    reset->onClick = [&]() {
        velo::showMessageBox(window, "Reset Counter", "Reset the refresh counter to zero?", {"Reset", "Cancel"},
                             [&](int button) {
                                 if (button != 0) return;
                                 refreshes = 0;
                                 status->setText("Not refreshed yet");
                                 reset->enabled = false;
                                 window.markDirty();
                             });
    };

    window.getById<velo::MenuItem>("mnuAbout")->onClick = [&]() {
        velo::showMessageBox(window, "About VeloUI", "VeloUI layout demo\nA small retained-mode GUI library on SDL3.");
    };

    // View > Status Line is checkable: its check mark is toggled before onClick runs
    auto* showStatus    = window.getById<velo::MenuItem>("mnuStatus");
    showStatus->onClick = [&]() {
        status->setText(showStatus->checked ? "Status line shown" : "");
        window.markDirty();
    };

    return app.run();
}
