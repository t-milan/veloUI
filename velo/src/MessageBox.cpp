#include "velo/MessageBox.h"

#include "velo/Application.h"
#include "velo/Widgets.h"

#include <memory>
#include <utility>

namespace velo {

namespace {

constexpr int kPadding       = 20;
constexpr int kMinWidth      = 320; // Content width, so short messages don't make a sliver
constexpr int kButtonHeight  = 32;
constexpr int kButtonMinimum = 88;

} // namespace

Window& showMessageBox(Window& parent, const std::string& title, const std::string& message,
                       const std::vector<std::string>& buttons, std::function<void(int)> onClosed) {
    const std::vector<std::string> labels = buttons.empty() ? std::vector<std::string>{"OK"} : buttons;

    // Built in code rather than markup, so the message needs no escaping
    UIDocument doc;
    doc.title        = title;
    doc.width        = 0; // Sized to its content
    doc.height       = 0;
    doc.resizable    = false;
    doc.customChrome = parent.document().customChrome;
    doc.bgColor      = parent.document().bgColor;

    auto root = std::make_unique<StackPanel>();
    root->setPadding(kPadding);
    root->setSpacing(kPadding);
    root->setMinWidth(kMinWidth);

    auto text = std::make_unique<StackPanel>();
    text->setPadding(0);
    text->setSpacing(0);
    for (size_t start = 0;;) {
        const size_t end = message.find('\n', start);
        text->addChild(std::make_unique<Label>(message.substr(start, end - start)));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    root->addChild(std::move(text));

    auto row = std::make_unique<StackPanel>();
    row->setOrientation(StackPanel::Orientation::Horizontal);
    row->setPadding(0);
    row->setSpacing(8);
    row->setHAlign(Align::End);
    for (size_t i = 0; i < labels.size(); ++i) {
        auto button = std::make_unique<Button>(labels[i], 0, kButtonHeight);
        button->setMinWidth(kButtonMinimum);
        button->setDefault(i == 0); // Enter picks it; the dialog also starts with it focused
        button->id = "button" + std::to_string(i);
        doc.idRegistry[button->id] = button.get();
        row->addChild(std::move(button));
    }
    root->addChild(std::move(row));
    doc.root = std::move(root);

    Window& box = parent.openDialog(std::move(doc));

    // The callbacks live in the dialog and its widgets, so they can't outlive it
    auto result = std::make_shared<int>(-1);
    for (size_t i = 0; i < labels.size(); ++i) {
        box.getById<Button>("button" + std::to_string(i))->onClick = [&box, result, i]() {
            *result = static_cast<int>(i);
            box.close();
        };
    }
    // Esc dismisses without picking a button (-1), so there is no cancel button
    box.onKeyDown = [&box](const SDL_KeyboardEvent& key) {
        if (key.key == SDLK_ESCAPE) {
            box.close();
            return true;
        }
        return false;
    };
    box.onClosed = [result, callback = std::move(onClosed)]() {
        if (callback) callback(*result);
    };
    return box;
}

void openFolderDialog(Window& parent, std::function<void(std::optional<std::string>)> onChosen,
                      const std::string& defaultLocation) {
    struct DialogState {
        Application* app;
        std::function<void(std::optional<std::string>)> callback;
    };
    auto* state = new DialogState{&parent.application(), std::move(onChosen)};
    auto cb     = [](void* userdata, const char* const* filelist, int) {
        std::unique_ptr<DialogState> st(static_cast<DialogState*>(userdata));
        std::optional<std::string> chosen;
        if (filelist && filelist[0] && filelist[0][0] != '\0') {
            chosen = std::string(filelist[0]);
        }
        if (st->callback) {
            st->app->post([fn = std::move(st->callback), chosen = std::move(chosen)]() { fn(chosen); });
        }
    };
    SDL_ShowOpenFolderDialog(cb, state, parent.sdlWindow(),
                             defaultLocation.empty() ? nullptr : defaultLocation.c_str(), false);
}

} // namespace velo
