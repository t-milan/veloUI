#pragma once

#include "IDiagnosticsView.h"

#include <velo/Application.h>
#include <velo/Widgets.h>

#include <string_view>

// --- CONCRETE VIEW: Binds the declarative UI document to IDiagnosticsView ---
class DeclarativeDiagnosticsView : public IDiagnosticsView {
public:
    DeclarativeDiagnosticsView(velo::Application& app, std::string_view markup) : window_(app.createWindow(markup)) {
        lblStatus_ = window_.getById<velo::Label>("lblStatus");
        btnAction_ = window_.getById<velo::Button>("btnAction");
    }

    void setStatusText(const std::string& text) override {
        if (lblStatus_) {
            lblStatus_->setText(text);
            window_.markDirty();
        }
    }

    void setButtonText(const std::string& text) override {
        if (btnAction_) {
            btnAction_->setText(text);
            window_.markDirty();
        }
    }

    void onActionTriggered(std::function<void()> callback) override {
        if (btnAction_) {
            btnAction_->onClick = std::move(callback);
        }
    }

private:
    velo::Window& window_;
    velo::Label* lblStatus_  = nullptr;
    velo::Button* btnAction_ = nullptr;
};
