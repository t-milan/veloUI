#pragma once

#include "velo/Window.h"

#include <functional>
#include <string>
#include <vector>

namespace velo {

// ============================================================================
// MESSAGE BOX (Modal Dialog in VeloUI's Style)
// ============================================================================
// Opens a modal message box over parent and returns at once. The message may
// span several lines ('\n'; lines don't wrap). onClosed receives the index of
// the chosen button, or -1 if the box was dismissed with Esc or its close
// button. The first button is the default and starts focused, so Enter chooses
// it; Tab moves the focus, and Enter then chooses the focused button. The
// buttons have the ids "button0", "button1", ... Returns the dialog window.
Window& showMessageBox(Window& parent, const std::string& title, const std::string& message,
                       const std::vector<std::string>& buttons = {"OK"},
                       std::function<void(int)> onClosed = {});

// Opens the OS native folder picker without blocking the event loop.
// Calls onChosen on the UI thread (via Application::post()) with the selected
// UTF-8 folder path, or std::nullopt if cancelled or unavailable.
void openFolderDialog(Window& parent, std::function<void(std::optional<std::string>)> onChosen,
                      const std::string& defaultLocation = "");

} // namespace velo
