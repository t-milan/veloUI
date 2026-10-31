// nanosvg's implementation, compiled once here (without warnings: it is
// third-party C code). Only Svg.h's functions use it.
#include "Svg.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>

#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvg.h"
#include "nanosvgrast.h"

namespace velo::detail {

SvgDocument::~SvgDocument() {
    if (image) nsvgDelete(image);
}

std::unique_ptr<SvgDocument> parseSvg(std::string text) {
    // nanosvg doesn't know currentColor (it would draw it grey); icon sets use
    // it for their one color
    for (size_t at = text.find("currentColor"); at != std::string::npos; at = text.find("currentColor", at)) {
        text.replace(at, 12, "#000000");
    }
    NSVGimage* image = nsvgParse(text.data(), "px", 96.0f); // Parses in place
    if (!image) return nullptr;
    auto svg   = std::make_unique<SvgDocument>();
    svg->image = image;
    if (!(image->width > 0.0f) || !(image->height > 0.0f) || !image->shapes) return nullptr;
    return svg;
}

SDL_FPoint svgSize(const SvgDocument& svg) { return {svg.image->width, svg.image->height}; }

bool rasterizeSvg(const SvgDocument& svg, Uint8* rgba, int w, int h, int pitch) {
    NSVGrasterizer* rasterizer = nsvgCreateRasterizer();
    if (!rasterizer) return false;
    for (int y = 0; y < h; ++y) std::memset(rgba + y * pitch, 0, static_cast<size_t>(w) * 4);
    // nanosvg scales both axes alike: fit the longer one, center the other
    const float sx = w / svg.image->width, sy = h / svg.image->height;
    const float scale = sx < sy ? sx : sy;
    const float tx = (w - svg.image->width * scale) / 2, ty = (h - svg.image->height * scale) / 2;
    nsvgRasterize(rasterizer, svg.image, tx, ty, scale, rgba, w, h, pitch);
    nsvgDeleteRasterizer(rasterizer);
    return true;
}

} // namespace velo::detail
