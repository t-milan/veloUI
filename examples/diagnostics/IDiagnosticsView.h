#pragma once

#include <functional>
#include <string>

// --- VIEW INTERFACE: Abstract contract between View and Presenter ---
class IDiagnosticsView {
public:
    virtual ~IDiagnosticsView() = default;
    virtual void setStatusText(const std::string& text) = 0;
    virtual void setButtonText(const std::string& text) = 0;
    virtual void onActionTriggered(std::function<void()> callback) = 0;
};
