#pragma once

#include "DiagnosticsModel.h"
#include "IDiagnosticsView.h"

#include <string>

// --- PRESENTER: Mediates between Model and View ---
class DiagnosticsPresenter {
public:
    DiagnosticsPresenter(DiagnosticsModel& model, IDiagnosticsView& view)
        : model_(model), view_(view) {
        view_.onActionTriggered([this]() { handleActionClicked(); });
    }

private:
    void handleActionClicked() {
        model_.recordCheck();
        int count = model_.getCheckCount();
        view_.setStatusText("Status: Healthy (" + std::to_string(count) +
                            (count == 1 ? " cycle completed)" : " cycles completed)"));
        view_.setButtonText("Run Again");
    }

    DiagnosticsModel& model_;
    IDiagnosticsView& view_;
};
