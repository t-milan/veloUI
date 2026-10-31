#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <string>

struct NSVGimage;

namespace velo::detail {

// A parsed SVG document (nanosvg's), rendered at any size by rasterizeSvg()
struct SvgDocument {
    NSVGimage* image = nullptr;
    ~SvgDocument();
};

// Parses svg text; null if it isn't SVG with a size or viewBox and something
// to draw. "currentColor" is taken as black.
std::unique_ptr<SvgDocument> parseSvg(std::string text);

// Its width and height in pixels at 96 DPI
SDL_FPoint svgSize(const SvgDocument& svg);

// Draws svg scaled to w x h into rgba (RGBA32, pitch bytes a row, cleared first)
bool rasterizeSvg(const SvgDocument& svg, Uint8* rgba, int w, int h, int pitch);

} // namespace velo::detail
