#pragma once

#include "velo/Document.h"
#include "velo/Theme.h"

#include <string>
#include <string_view>

namespace velo {

// ============================================================================
// APPLICATION HOST (SDL Lifetime + Demand-Driven Event Loop)
// ============================================================================
// Owns the UI document built from markup and runs the window. Views look up
// widgets with getById() before run(), and call markDirty() after changing
// widget state outside of input handling so the next loop iteration repaints.
class App {
public:
    explicit App(std::string_view markup, const Theme& theme = Theme{});
    App(const App&)            = delete;
    App& operator=(const App&) = delete;

    template <typename T>
    T* getById(const std::string& id) const {
        return doc_.getById<T>(id);
    }

    UIDocument& document() { return doc_; }
    const Theme& theme() const { return theme_; }

    void markDirty() { dirty_ = true; }

    // Opens the window and blocks until it is closed. A null fontPath uses
    // defaultFontPath(). Returns the process exit code.
    int run(const char* fontPath = nullptr);

    // A system TTF font that exists on a stock install of the current platform
    static const char* defaultFontPath();

private:
    void renderFrame(RenderContext& ctx);

    Theme theme_;
    UIDocument doc_;
    bool dirty_ = true;
};

} // namespace velo
