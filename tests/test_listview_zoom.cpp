// ListView::setZoom(): markup, the rows, header, columns and cells at a zoom,
// the first item staying at the top through many small steps; then in windows:
// texts drawn larger, icons asked for once the zoom settled, the edit box,
// and the slider's onDragEnded that goes with it.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Image.h>
#include <velo/ListView.h>
#include <velo/Slider.h>
#include <velo/TextBox.h>

#include <check.h>
#include <sdl_events.h>

#include <memory>
#include <string>
#include <vector>

using velo::ListView;
using velo::ListViewMode;
using velo::Window;
using namespace sdltest;

namespace {

velo::LayoutContext fakeMetrics(float scale = 1.0f) {
    velo::LayoutContext ctx;
    ctx.scale       = scale;
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * 8, 16}; };
    return ctx;
}

constexpr const char* kList = R"(
    <Window title="Zoom" width="600" height="400">
        <ListView id="list" compact="true" detailsinset="12">
            <ListViewColumn header="Name" width="200" />
            <ListViewColumn header="Size" width="100" align="right" />
        </ListView>
    </Window>)";

velo::UIDocument layOut(float scale = 1.0f) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(kList);
    auto* list           = doc.getById<ListView>("list");
    list->setItemCount(1000);
    velo::layoutTree(*doc.root, {0, 0, 600, 400}, fakeMetrics(scale));
    return doc;
}

// By value: CHECK_EQ binds a reference, not into a temporary
size_t firstShown(const ListView& list) { return list.visibleRows() ? list.visibleRows()->first : static_cast<size_t>(-1); }

// How far down and across the drawn ink of rect goes
SDL_Point inkOf(Window& window, const SDL_Rect& rect) {
    SDL_Surface* frame = SDL_RenderReadPixels(SDL_GetRenderer(window.sdlWindow()), &rect);
    if (!frame) return {0, 0};
    SDL_Color back{};
    SDL_ReadSurfacePixel(frame, 0, 0, &back.r, &back.g, &back.b, &back.a);
    int left = frame->w, right = 0, top = frame->h, bottom = 0;
    for (int y = 0; y < frame->h; ++y) {
        for (int x = 0; x < frame->w; ++x) {
            SDL_Color c{};
            SDL_ReadSurfacePixel(frame, x, y, &c.r, &c.g, &c.b, &c.a);
            if (std::abs(c.r - back.r) + std::abs(c.g - back.g) + std::abs(c.b - back.b) < 60) continue;
            left = std::min(left, x), right = std::max(right, x + 1);
            top = std::min(top, y), bottom = std::max(bottom, y + 1);
        }
    }
    SDL_DestroySurface(frame);
    return {std::max(right - left, 0), std::max(bottom - top, 0)};
}

} // namespace

TEST_CASE(list_view_zoom_from_markup_and_its_limits) {
    auto doc = velo::UIFactory::loadFromMarkup(R"(<Window><ListView id="list" zoom="1.25" /></Window>)");
    auto* list = doc.getById<ListView>("list");
    CHECK_EQ(list->zoom(), 1.25);
    list->setZoom(100);
    CHECK_EQ(list->zoom(), ListView::kMaxZoom);
    list->setZoom(0.01);
    CHECK_EQ(list->zoom(), ListView::kMinZoom);
    list->setZoom(0);
    list->setZoom(-1);
    CHECK_EQ(list->zoom(), ListView::kMinZoom);
    CHECK_EQ(ListView().zoom(), 1.0);
    bool failed = false;
    try {
        velo::UIFactory::loadFromMarkup(R"(<Window><ListView zoom="9" /></Window>)");
    } catch (const velo::MarkupError&) {
        failed = true;
    }
    CHECK(failed);
}

TEST_CASE(list_view_zoom_scales_rows_header_and_columns) {
    auto doc   = layOut();
    auto* list = doc.getById<ListView>("list");
    CHECK_EQ(list->rowRect(0).h, 20);
    CHECK_EQ(list->headerRect(0).h, 24);
    list->setZoom(1.5);
    velo::layoutTree(*doc.root, {0, 0, 600, 400}, fakeMetrics());
    CHECK_EQ(list->rowRect(0).h, 30);
    CHECK_EQ(list->headerRect(0).h, 36);
    CHECK_EQ(list->headerRect(0).x, 18); // The strip before the columns
    CHECK_EQ(list->headerRect(0).w, 300);
    CHECK_EQ(list->headerRect(1).x, 318);
    CHECK_EQ(list->column(0)->width(), 200); // As set
    CHECK_EQ(list->viewport().w, 600 - ListView::kBarSize); // The bar's own size
    CHECK_EQ(list->itemScale(), 1.5f);

    // On top of the window's scale
    auto at150 = layOut(1.5f);
    list       = at150.getById<ListView>("list");
    list->setZoom(2);
    velo::layoutTree(*at150.root, {0, 0, 600, 400}, fakeMetrics(1.5f));
    CHECK_EQ(list->rowRect(0).h, 60);
    CHECK_EQ(list->itemScale(), 3.0f);

    // The other views' cells
    auto tiles = layOut();
    list       = tiles.getById<ListView>("list");
    list->setViewMode(ListViewMode::Tiles);
    CHECK_EQ(list->rowRect(0).w, 256);
    list->setZoom(0.5);
    velo::layoutTree(*tiles.root, {0, 0, 600, 400}, fakeMetrics());
    CHECK_EQ(list->rowRect(0).w, 128);
}

TEST_CASE(list_view_zoom_keeps_the_first_row_at_the_top) {
    auto doc   = layOut();
    auto* list = doc.getById<ListView>("list");
    list->scrollTo(0, 500 * 20 + 7); // Part of row 500
    for (int percent = 100; percent <= 200; ++percent) {
        list->setZoom(percent / 100.0);
        CHECK_EQ(firstShown(*list), size_t{500});
    }
    CHECK_EQ(list->rowRect(500).h, 40);
    for (int percent = 199; percent >= 75; --percent) {
        list->setZoom(percent / 100.0);
        CHECK_EQ(firstShown(*list), size_t{500});
    }
    list->setZoom(1);
    CHECK_EQ(list->offset().y, 500 * 20 + 7); // Where it was, to the pixel

    // The other views: the line it is in
    list->setViewMode(ListViewMode::Icons);
    list->scrollToRow(700);
    const size_t first = list->visibleRows()->first;
    list->setZoom(1.4);
    const auto shown = *list->visibleRows();
    CHECK(shown.first <= first && first <= shown.last);
}

TEST_CASE(list_view_zoom_draws_its_texts_larger) {
    AppFixture f;
    Window& window = f.app.createWindow(kList);
    auto& list     = *window.getById<ListView>("list");
    list.cellText  = [](size_t, int column) { return column == 0 ? std::string_view("Hamburg") : std::string_view(); };
    list.setItemCount(50);
    const auto ink = [&] {
        f.app.processEvents();
        SDL_Rect cell = list.cellRect(3, 0);
        cell.y += 2, cell.h -= 4;
        return inkOf(window, cell);
    };
    const SDL_Point usual = ink();
    CHECK(usual.x > 20 && usual.y > 5);
    // Each size after the other, also back to one it had: nothing of another size is left
    for (const double zoom : {2.0, 1.5, 2.0, 0.75, 2.0}) {
        list.setZoom(zoom);
        const SDL_Point now = ink();
        CHECK(std::abs(now.x - usual.x * zoom) <= 4 && std::abs(now.y - usual.y * zoom) <= 3);
        CHECK_EQ(ink().x, now.x); // Drawn again as it is
    }
    list.setZoom(1);
    CHECK(ink().x == usual.x);

    // Two at sizes of their own in one application, and one that goes
    Window& other = f.app.createWindow(kList);
    auto& second  = *other.getById<ListView>("list");
    second.cellText = list.cellText;
    second.setItemCount(50);
    second.setZoom(1.5);
    list.setZoom(2);
    const SDL_Point large = ink();
    CHECK(std::abs(large.x - usual.x * 2) <= 4);
    other.close();
    f.app.processEvents();
    CHECK_EQ(ink().x, large.x);
}

TEST_CASE(list_view_zoom_asks_for_icons_once_it_settled) {
    AppFixture f;
    Window& window = f.app.createWindow(kList);
    auto& list     = *window.getById<ListView>("list");
    std::vector<int> asked, told;
    const auto icon = velo::Image::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><rect width="16" height="16"/></svg>)");
    list.rowIcon           = [&](size_t, int pixels) {
        asked.push_back(pixels);
        return icon;
    };
    list.onIconSizeChanged = [&](int pixels) { told.push_back(pixels); };
    list.setItemCount(5);
    f.app.processEvents();
    CHECK_EQ(asked.size(), size_t{5});
    CHECK_EQ(list.iconPixels(), 16);
    asked.clear();
    for (int percent = 101; percent <= 200; ++percent) {
        list.setZoom(percent / 100.0);
        if (percent % 20 == 0) f.app.processEvents();
    }
    CHECK(asked.empty() && told.empty() && list.iconPixels() == 16); // Drawn scaled meanwhile
    list.tick(list.nextTick());
    f.app.processEvents();
    CHECK(told == std::vector<int>{32});
    CHECK_EQ(asked.size(), size_t{5});
    CHECK(!asked.empty() && asked.back() == 32 && list.iconPixels() == 32);
}

TEST_CASE(list_view_zoom_while_editing) {
    AppFixture f;
    Window& window = f.app.createWindow(kList);
    auto& list     = *window.getById<ListView>("list");
    list.cellText  = [](size_t, int) { return std::string_view("name"); };
    list.setItemCount(50);
    f.app.processEvents();
    window.setFocus(&list);
    CHECK(list.beginEdit(2, 0));
    f.app.processEvents();
    const SDL_Rect before = list.editBox().bounds;
    list.setZoom(2);
    f.app.processEvents();
    const SDL_Rect after = list.editBox().bounds;
    CHECK(list.isEditing() && list.editBox().getText() == "name");
    CHECK(after.h >= before.h * 2 - 4 && after.h <= list.rowRect(2).h);
    CHECK(velo::contains(list.rowRect(2), after.x + 2, after.y + after.h / 2));
}

TEST_CASE(slider_tells_when_a_drag_ended) {
    AppFixture f;
    Window& window = f.app.createWindow(
        R"(<Window width="300" height="100"><Slider id="s" width="220" height="32" /></Window>)");
    auto& slider = *window.getById<velo::Slider>("s");
    int changes = 0, ended = 0;
    slider.onValueChanged = [&] {
        ++changes;
        CHECK(slider.isDragging());
    };
    slider.onDragEnded = [&] {
        ++ended;
        CHECK(!slider.isDragging());
    };
    f.app.processEvents();
    const int y = slider.bounds.y + 16;
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_DOWN, slider.positionOf(20), y);
    mouseMove(window, slider.positionOf(40), y);
    mouseMove(window, slider.positionOf(60), y);
    f.app.processEvents();
    CHECK(changes == 3 && ended == 0);
    mouseButton(window, SDL_EVENT_MOUSE_BUTTON_UP, slider.positionOf(60), y);
    f.app.processEvents();
    CHECK(changes == 3 && ended == 1);
}
