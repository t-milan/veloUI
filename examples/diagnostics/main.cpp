#include "DeclarativeDiagnosticsView.h"
#include "DiagnosticsModel.h"
#include "DiagnosticsPresenter.h"

#include <SDL3/SDL_main.h> // Entry point: WinMain on Windows
#include <SDL3/SDL_messagebox.h>

#include <exception>
#include <string_view>

int main(int argc, char* argv[]) try {
    // Declarative UI specification (XAML-Lite)
    constexpr std::string_view kMainWindowMarkup = R"xaml(
        <Window title="VeloUI - System Diagnostics" width="440" height="230">
            <StackPanel id="root" padding="28" spacing="16">
                <Label id="lblTitle" text="VeloUI Telemetry Engine" style="subtitle" />
                <Label id="lblStatus" text="Status: Idle (0 cycles completed)" color="secondary" />
                <Button id="btnAction" text="Run Diagnostic" width="165" height="40" />
            </StackPanel>
        </Window>
    )xaml";

    // Font: argv[1] if given, else the platform default system TTF
    velo::Application app(argc > 1 ? argv[1] : nullptr);

    // Assemble MVP triad
    DiagnosticsModel model;
    DeclarativeDiagnosticsView view(app, kMainWindowMarkup);
    DiagnosticsPresenter presenter(model, view);

    return app.run();
} catch (const std::exception& e) {
    // A GUI app has no console for the message: a mistake in the markup, or
    // SDL failing to start, would otherwise just end the program. SDL's own
    // box needs no window or font, so it works even then.
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "VeloUI - System Diagnostics", e.what(), nullptr);
    return 1;
}
