// Headless Presenter tests: no SDL, no window, no velo — just Model + a fake View
#include "DiagnosticsModel.h"
#include "DiagnosticsPresenter.h"
#include "IDiagnosticsView.h"

#include <check.h>

namespace {

class FakeDiagnosticsView : public IDiagnosticsView {
public:
    void setStatusText(const std::string& text) override { status = text; }
    void setButtonText(const std::string& text) override { button = text; }
    void onActionTriggered(std::function<void()> callback) override { action = std::move(callback); }

    void click() { action(); }

    std::string status;
    std::string button;
    std::function<void()> action;
};

} // namespace

TEST_CASE(presenter_subscribes_to_action_without_touching_view) {
    DiagnosticsModel model;
    FakeDiagnosticsView view;
    DiagnosticsPresenter presenter(model, view);

    CHECK(static_cast<bool>(view.action));
    CHECK_EQ(view.status, std::string());
    CHECK_EQ(view.button, std::string());
    CHECK_EQ(model.getCheckCount(), 0);
}

TEST_CASE(first_click_records_check_and_uses_singular) {
    DiagnosticsModel model;
    FakeDiagnosticsView view;
    DiagnosticsPresenter presenter(model, view);

    view.click();

    CHECK_EQ(model.getCheckCount(), 1);
    CHECK_EQ(view.status, std::string("Status: Healthy (1 cycle completed)"));
    CHECK_EQ(view.button, std::string("Run Again"));
}

TEST_CASE(repeated_clicks_use_plural) {
    DiagnosticsModel model;
    FakeDiagnosticsView view;
    DiagnosticsPresenter presenter(model, view);

    view.click();
    view.click();
    view.click();

    CHECK_EQ(model.getCheckCount(), 3);
    CHECK_EQ(view.status, std::string("Status: Healthy (3 cycles completed)"));
}

int main() { return check::runAll(); }
