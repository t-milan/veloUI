// Layout showcase: Grid, horizontal StackPanel and alignment
#include <velo/App.h>
#include <velo/Widgets.h>

#include <string>
#include <string_view>

int main(int argc, char* argv[]) {
    constexpr std::string_view kMarkup = R"xaml(
        <Window title="VeloUI - Layout" width="480" height="300">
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
    app.getById<velo::Button>("btnRefresh")->onClick = [&]() {
        ++refreshes;
        status->setText("Refreshed " + std::to_string(refreshes) + (refreshes == 1 ? " time" : " times"));
        app.markDirty(); // Re-runs layout, so the longer text stays centered
    };
    app.getById<velo::Button>("btnClose")->onClick = []() {
        SDL_Event quit{};
        quit.type = SDL_QUIT;
        SDL_PushEvent(&quit);
    };

    return app.run(argc > 1 ? argv[1] : nullptr);
}
