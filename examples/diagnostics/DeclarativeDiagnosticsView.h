#pragma once

#include "IDiagnosticsView.h"

#include <velo/App.h>
#include <velo/Widgets.h>

#include <string_view>

// --- CONCRETE VIEW: Binds the declarative UI document to IDiagnosticsView ---
class DeclarativeDiagnosticsView : public IDiagnosticsView {
public:
    explicit DeclarativeDiagnosticsView(std::string_view markup) : app_(markup) {
        lblStatus_ = app_.getById<velo::Label>("lblStatus");
        btnAction_ = app_.getById<velo::Button>("btnAction");
    }

    void setStatusText(const std::string& text) override {
        if (lblStatus_) {
            lblStatus_->setText(text);
            app_.markDirty();
        }
    }

    void setButtonText(const std::string& text) override {
        if (btnAction_) {
            btnAction_->setText(text);
            app_.markDirty();
        }
    }

    void onActionTriggered(std::function<void()> callback) override {
        if (btnAction_) {
            btnAction_->onClick = std::move(callback);
        }
    }

    int run(const char* fontPath = nullptr) { return app_.run(fontPath); }

private:
    velo::App app_;
    velo::Label* lblStatus_  = nullptr;
    velo::Button* btnAction_ = nullptr;
};
