#include "velo/App.h"

#include <iostream>

namespace velo {

App::App(std::string_view markup, const Theme& theme) : theme_(theme) {
    doc_ = UIFactory::loadFromMarkup(markup, theme_);
    if (doc_.root) {
        doc_.root->layout({0, 0, doc_.width, doc_.height});
    }
}

const char* App::defaultFontPath() {
#if defined(_WIN32)
    return "C:/Windows/Fonts/segoeui.ttf";
#elif defined(__APPLE__)
    return "/System/Library/Fonts/Supplemental/Arial.ttf";
#else
    return "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
}

// Event-driven SDL application loop
int App::run(const char* fontPath) {
    if (!fontPath) fontPath = defaultFontPath();

    if (SDL_Init(SDL_INIT_VIDEO) != 0 || TTF_Init() != 0) {
        std::cerr << "SDL/TTF Init Error: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        doc_.title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        doc_.width, doc_.height, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE
    );

    // Hardware-accelerated with automatic fallback to software for very old PCs
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    TTF_Font* font = TTF_OpenFont(fontPath, 16);
    if (!font) {
        std::cerr << "Warning: Could not load font at '" << fontPath
                  << "'. Text will not render (" << TTF_GetError() << ").\n";
    }

    RenderContext ctx{renderer, font, theme_};
    bool running = true;

    // Initial paint
    renderFrame(ctx);
    dirty_ = false;

    // Demand-driven loop: sleeps at 0% CPU until an input or window event arrives
    SDL_Event event;
    while (running && SDL_WaitEvent(&event)) {
        do {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_WINDOWEVENT) {
                if (event.window.event == SDL_WINDOWEVENT_EXPOSED ||
                    event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    if (doc_.root) {
                        int w, h;
                        SDL_GetWindowSize(window, &w, &h);
                        doc_.root->layout({0, 0, w, h});
                    }
                    dirty_ = true;
                }
            } else if (doc_.root) {
                dirty_ |= doc_.root->handleEvent(event);
            }
        } while (SDL_PollEvent(&event)); // Drain queued events before rendering once

        if (dirty_ && running) {
            renderFrame(ctx);
            dirty_ = false;
        }
    }

    // Destroy widgets (and their cached SDL_Textures) BEFORE destroying the renderer
    doc_.root.reset();
    doc_.idRegistry.clear();
    if (font) TTF_CloseFont(font);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    TTF_Quit();
    SDL_Quit();
    return 0;
}

void App::renderFrame(RenderContext& ctx) {
    SDL_SetRenderDrawColor(ctx.renderer, doc_.bgColor.r, doc_.bgColor.g, doc_.bgColor.b, 255);
    SDL_RenderClear(ctx.renderer);
    if (doc_.root) {
        doc_.root->render(ctx);
    }
    SDL_RenderPresent(ctx.renderer);
}

} // namespace velo
