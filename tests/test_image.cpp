// Images: loading PNG, BMP and SVG files (told apart by their contents), SVG
// text and surfaces, the errors for anything else, and rendering at other
// sizes: SVG sharp at any size, bitmaps averaged without color bleeding from
// transparent pixels, and masks.
#include <velo/Image.h>

#include <check.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using velo::Image;
using velo::ImageError;

namespace {

// A file in the temp directory, removed again when the test is done
struct TempFile {
    std::string path;

    explicit TempFile(const char* name) : path((std::filesystem::temp_directory_path() / name).string()) {}
    ~TempFile() { std::remove(path.c_str()); }

    void write(const std::string& contents) const { std::ofstream(path, std::ios::binary) << contents; }
};

// The red, green, blue and alpha of a pixel of an RGBA32 surface
const Uint8* pixel(const SDL_Surface* surface, int x, int y) {
    return static_cast<const Uint8*>(surface->pixels) + y * surface->pitch + x * 4;
}

// 4x4: the left half opaque red, the right half transparent green
SDL_Surface* halfRed() {
    SDL_Surface* surface = SDL_CreateSurface(4, 4, SDL_PIXELFORMAT_RGBA32);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            Uint8* p = static_cast<Uint8*>(surface->pixels) + y * surface->pitch + x * 4;
            p[0] = x < 2 ? 255 : 0;
            p[1] = x < 2 ? 0 : 255;
            p[2] = 0;
            p[3] = x < 2 ? 255 : 0;
        }
    }
    return surface;
}

constexpr const char* kSquare = R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">
    <rect x="4" y="4" width="8" height="8" fill="currentColor" /></svg>)";

std::string thrown(const std::string& path) {
    try {
        Image::load(path);
    } catch (const ImageError& e) {
        return e.what();
    }
    return "none";
}

} // namespace

TEST_CASE(svg_takes_its_size_from_width_and_height_or_its_view_box) {
    auto sized = Image::fromSvg(kSquare);
    CHECK(sized->isSvg());
    CHECK_EQ(sized->size().x, 16);
    CHECK_EQ(sized->size().y, 16);

    auto boxed = Image::fromSvg(R"(<svg viewBox="0 0 24 20"><circle cx="12" cy="10" r="8" /></svg>)");
    CHECK_EQ(boxed->size().x, 24);
    CHECK_EQ(boxed->size().y, 20);
}

TEST_CASE(svg_renders_sharp_at_any_size_and_current_color_is_black) {
    auto image = Image::fromSvg(kSquare);
    SDL_Surface* big = image->render(64, 64);
    CHECK(big != nullptr);
    if (!big) return;
    // The square covers 16..48 at 4x: opaque black inside, nothing outside
    const Uint8* inside = pixel(big, 32, 32);
    CHECK_EQ(int(inside[3]), 255);
    CHECK_EQ(int(inside[0]), 0);
    CHECK_EQ(int(pixel(big, 8, 8)[3]), 0);
    CHECK_EQ(int(pixel(big, 17, 17)[3]), 255);
    CHECK_EQ(int(pixel(big, 14, 32)[3]), 0);
    SDL_DestroySurface(big);

    SDL_Surface* mask = image->render(16, 16, true);
    CHECK_EQ(int(pixel(mask, 8, 8)[0]), 255); // White, for drawing in any color
    CHECK_EQ(int(pixel(mask, 8, 8)[3]), 255);
    SDL_DestroySurface(mask);
}

TEST_CASE(svg_without_a_size_or_shapes_is_rejected) {
    bool threw = false;
    try {
        Image::fromSvg("<svg xmlns=\"http://www.w3.org/2000/svg\"></svg>");
    } catch (const ImageError&) {
        threw = true;
    }
    CHECK(threw);
    threw = false;
    try {
        Image::fromSvg("just text");
    } catch (const ImageError&) {
        threw = true;
    }
    CHECK(threw);
}

TEST_CASE(bitmap_shrinks_by_averaging_without_bleeding_transparent_colors) {
    SDL_Surface* source = halfRed();
    auto image          = Image::fromSurface(source);
    SDL_DestroySurface(source);
    CHECK(!image->isSvg());
    CHECK_EQ(image->size().x, 4);

    // To 1x1: half covered, and red (the transparent green adds nothing)
    SDL_Surface* one = image->render(1, 1);
    const Uint8* p   = pixel(one, 0, 0);
    CHECK(p[3] > 120 && p[3] < 136);
    CHECK_EQ(int(p[0]), 255);
    CHECK_EQ(int(p[1]), 0);
    SDL_DestroySurface(one);

    // To 2x2: the left column red, the right one transparent
    SDL_Surface* two = image->render(2, 2);
    CHECK_EQ(int(pixel(two, 0, 1)[3]), 255);
    CHECK_EQ(int(pixel(two, 0, 1)[0]), 255);
    CHECK_EQ(int(pixel(two, 1, 1)[3]), 0);
    SDL_DestroySurface(two);

    // At its own size: the same pixels
    SDL_Surface* same = image->render(4, 4);
    CHECK_EQ(int(pixel(same, 3, 3)[1]), 255);
    CHECK_EQ(int(pixel(same, 3, 3)[3]), 0);
    SDL_DestroySurface(same);
}

TEST_CASE(png_bmp_and_svg_files_load_by_their_contents) {
    SDL_Surface* source = halfRed();
    TempFile png("velo_test_image.png"), bmp("velo_test_image.bmp"), svg("velo_test_image.icon");
    CHECK(SDL_SavePNG(source, png.path.c_str()));
    CHECK(SDL_SaveBMP(source, bmp.path.c_str()));
    svg.write(kSquare); // The extension doesn't matter
    SDL_DestroySurface(source);

    for (const std::string& path : {png.path, bmp.path}) {
        auto image = Image::load(path);
        CHECK_EQ(image->size().x, 4);
        CHECK(!image->isSvg());
        SDL_Surface* pixels = image->render(4, 4);
        CHECK_EQ(int(pixel(pixels, 0, 0)[0]), 255);
        CHECK_EQ(int(pixel(pixels, 0, 0)[3]), 255);
        SDL_DestroySurface(pixels);
    }
    CHECK(Image::load(svg.path)->isSvg());
}

TEST_CASE(loading_reports_missing_and_unknown_files) {
    TempFile text("velo_test_image.txt");
    text.write("not an image");
    CHECK(thrown(text.path).find("not a PNG, BMP or SVG image") != std::string::npos);
    CHECK(thrown(text.path).find(text.path) != std::string::npos);
    CHECK(thrown("no/such/icon.svg").find("couldn't read 'no/such/icon.svg'") != std::string::npos);

    bool threw = false;
    try {
        Image::fromSurface(nullptr);
    } catch (const ImageError&) {
        threw = true;
    }
    CHECK(threw);
}

TEST_CASE(image_draws_and_caches_a_texture_per_size) {
    SDL_Surface* target    = SDL_CreateSurface(32, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(target);
    CHECK(renderer != nullptr);
    if (!renderer) return;
    {
        auto image = Image::fromSvg(kSquare);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderClear(renderer);
        image->drawMask(renderer, {0, 0, 32, 32}, {0, 0, 255, 255}); // Blue square at 8..24
        image->draw(renderer, {0, 0, 16, 16});                       // Black square at 4..12, over it
        SDL_RenderPresent(renderer);
        SDL_FlushRenderer(renderer);
        CHECK_EQ(int(pixel(target, 20, 20)[2]), 255); // Blue
        CHECK_EQ(int(pixel(target, 20, 20)[0]), 0);
        CHECK_EQ(int(pixel(target, 9, 9)[2]), 0); // Black
        CHECK_EQ(int(pixel(target, 2, 2)[0]), 255); // White background
    } // The image destroys its textures; the renderer outlives it
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(target);

    // And an image may outlive the renderer it was drawn with
    target   = SDL_CreateSurface(16, 16, SDL_PIXELFORMAT_RGBA32);
    renderer = SDL_CreateSoftwareRenderer(target);
    auto image = Image::fromSvg(kSquare);
    image->draw(renderer, {0, 0, 16, 16});
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(target);
    image.reset();
    CHECK(true);
}
