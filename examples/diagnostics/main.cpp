#include "DeclarativeDiagnosticsView.h"
#include "DiagnosticsModel.h"
#include "DiagnosticsPresenter.h"

#include <SDL3/SDL_main.h> // Entry point: WinMain on Windows

#include <string_view>

int main(int argc, char* argv[]) {
    // Declarative UI specification (XAML-Lite)
    constexpr std::string_view kMainWindowMarkup = R"xaml(
        <Window title="VeloUI - System Diagnostics" width="440" height="230" bg="#18181B">
            <StackPanel id="root" padding="28" spacing="16">
                <Label id="lblTitle" text="VeloUI Telemetry Engine" color="#F4F4F5" />
                <Label id="lblStatus" text="Status: Idle (0 cycles completed)" color="#A1A1AA" />
                <Button id="btnAction" text="Run Diagnostic" width="165" height="40" />
            </StackPanel>
        </Window>
    )xaml";

    // Assemble MVP triad
    DiagnosticsModel model;
    DeclarativeDiagnosticsView view(kMainWindowMarkup);
    DiagnosticsPresenter presenter(model, view);

    // Font: argv[1] if given, else the platform default system TTF
    return view.run(argc > 1 ? argv[1] : nullptr);
}
