#include <velo/Document.h>
#include <velo/FilterChip.h>
#include <velo/ListView.h>
#include <velo/ProgressBar.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

TEST_CASE(button_checkable_and_icon_markup) {
    sdltest::AppFixture fx;
    velo::Window& win = fx.app.createWindow(R"xaml(
        <Window title="Button Features" width="320" height="140">
            <StackPanel padding="12" spacing="8">
                <Button id="btnToggle" text="Filter" checkable="true" checked="false" width="120" height="32" />
                <ProgressBar id="prog" value="0.5" color="#107C10" height="8" />
            </StackPanel>
        </Window>
    )xaml");
    fx.app.processEvents();

    auto* btn  = win.getById<velo::Button>("btnToggle");
    auto* prog = win.getById<velo::ProgressBar>("prog");
    CHECK(btn != nullptr);
    CHECK(prog != nullptr);
    CHECK(btn->isCheckable());
    CHECK(!btn->isChecked());
    CHECK(prog->value() == 0.5);
    CHECK(prog->fillColor().has_value());

    int clicks   = 0;
    btn->onClick = [&] { ++clicks; };
    sdltest::clickCenter(win, "btnToggle");
    fx.app.processEvents();
    CHECK(clicks == 1);
    CHECK(btn->isChecked());

    sdltest::clickCenter(win, "btnToggle");
    fx.app.processEvents();
    CHECK(clicks == 2);
    CHECK(!btn->isChecked());

    prog->setValue(1.5);
    CHECK(prog->value() == 1.0);
    prog->setValue(-0.5);
    CHECK(prog->value() == 0.0);
}

TEST_CASE(listview_gridlines_cellstyle_and_custom_render) {
    sdltest::AppFixture fx;
    velo::Window& win = fx.app.createWindow(R"xaml(
        <Window title="Spreadsheet" width="420" height="240">
            <Grid columns="*,*">
                <ListView id="lvLeft" column="0" gridlines="true" compact="true" vscroll="hidden">
                    <ListViewColumn header="File" width="140" />
                </ListView>
                <ListView id="lvRight" column="1" gridlines="true" compact="true" vscroll="auto">
                    <ListViewColumn header="Action" width="140" />
                </ListView>
            </Grid>
        </Window>
    )xaml");

    auto* left  = win.getById<velo::ListView>("lvLeft");
    auto* right = win.getById<velo::ListView>("lvRight");
    CHECK(left != nullptr && right != nullptr);
    CHECK(left->gridLines());
    CHECK(right->gridLines());

    int customCalls = 0;
    int styleCalls  = 0;
    left->cellText  = [](size_t, int) -> std::string_view { return "item.txt"; };
    left->cellStyle = [&](size_t, int) {
        ++styleCalls;
        velo::ListView::CellStyle s;
        s.background = SDL_Color{0, 120, 0, 20};
        return s;
    };
    right->cellRender = [&](const velo::ListView::CellDraw& draw) {
        ++customCalls;
        velo::fillRoundedRect(draw.ctx.renderer,
                              {draw.rect.x + 4, draw.rect.y + 2, draw.rect.w - 8, draw.rect.h - 4}, 3,
                              draw.ctx.theme.accentNormal);
        return true;
    };

    // Synchronized vertical scroll between left and right panes
    bool syncing = false;
    right->onScrolled = [&] {
        if (syncing) return;
        syncing = true;
        left->scrollTo(left->offset().x, right->offset().y, velo::ScrollViewer::Scroll::Jump);
        syncing = false;
    };

    left->setItemCount(100);
    right->setItemCount(100);
    fx.app.processEvents();

    CHECK(styleCalls > 0);
    CHECK(customCalls > 0);

    right->scrollTo(0, 200, velo::ScrollViewer::Scroll::Jump);
    fx.app.processEvents();
    CHECK(left->offset().y == right->offset().y);
    CHECK(left->offset().y > 0);
}

TEST_CASE(filter_chip_markup_and_toggle) {
    sdltest::AppFixture fx;
    velo::Window& win = fx.app.createWindow(R"xaml(
        <Window title="Filter Chips" width="420" height="120">
            <StackPanel orientation="horizontal" padding="12" spacing="8">
                <FilterChip id="chipA" text="To Right" checked="true" count="5"
                            color="#107C10" darkcolor="#6CCB5F" valign="center" />
                <FilterChip id="chipB" text="Equal" checked="false" count="0"
                            color="#555C68" darkcolor="#9CA4B0" valign="center" />
            </StackPanel>
        </Window>
    )xaml");
    fx.app.processEvents();

    auto* chipA = win.getById<velo::FilterChip>("chipA");
    auto* chipB = win.getById<velo::FilterChip>("chipB");
    CHECK(chipA != nullptr && chipB != nullptr);
    CHECK(chipA->isChecked());
    CHECK(chipA->badge() == "5");
    CHECK(!chipA->isBadgeMuted());
    CHECK(!chipB->isChecked());
    CHECK(chipB->badge() == "0");
    CHECK(chipB->isBadgeMuted());

    int clicks = 0;
    chipA->onClick = [&] { ++clicks; };
    sdltest::clickCenter(win, "chipA");
    fx.app.processEvents();
    CHECK(clicks == 1);
    CHECK(!chipA->isChecked());

    chipB->setCount(3);
    CHECK(chipB->badge() == "3");
    CHECK(!chipB->isBadgeMuted());

    // Render in both dark and light themes with custom vector icon callback
    int iconDraws = 0;
    chipA->iconRender = [&](velo::RenderContext& ctx, const SDL_Rect& r, SDL_Color col) {
        ++iconDraws;
        SDL_SetRenderDrawColor(ctx.renderer, col.r, col.g, col.b, col.a);
        velo::fillRect(ctx.renderer, r);
    };
    fx.app.setTheme(velo::Theme::dark());
    fx.app.processEvents();
    CHECK(iconDraws > 0);
    fx.app.setTheme(velo::Theme::light());
    fx.app.processEvents();
}
