// Widget setters invalidate their window: it lays out again or repaints
// without Window::markDirty(), and nothing happens outside a window.
#include <velo/ComboBox.h>
#include <velo/Grid.h>
#include <velo/Menu.h>
#include <velo/ScrollViewer.h>
#include <velo/TabControl.h>
#include <velo/TextBox.h>
#include <velo/ToggleButton.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <memory>
#include <string>

using velo::Window;
using namespace sdltest;

namespace {

constexpr const char* kWindow = R"(
    <Window title="Invalidate" chrome="system" width="600" height="400">
        <Menu>
            <MenuItem id="mnuFile" header="_File">
                <MenuItem id="mnuOpen" header="_Open" />
            </MenuItem>
        </Menu>
        <StackPanel id="panel" padding="0" spacing="4">
            <Label id="lbl" text="Short" halign="left" />
            <ComboBox id="cmb" halign="left" />
            <CheckBox id="chk" text="Check" />
            <Button id="btn" text="OK" />
            <TextBox id="txt" />
            <TabControl id="tabs">
                <TabItem header="One" />
                <TabItem header="Two" />
            </TabControl>
        </StackPanel>
    </Window>)";

constexpr const char* kPanels = R"(
    <Window title="Panels" chrome="system" width="400" height="300">
        <Grid id="grid" columns="100,*">
            <ScrollViewer id="scroll" column="1">
                <Label text="Content" />
            </ScrollViewer>
        </Grid>
    </Window>)";

// Counts measure passes: each layout of its window measures it once
class MeasureCounter : public velo::Widget {
public:
    int measured = 0;

protected:
    SDL_Point measureContent(const velo::LayoutContext&, SDL_Point) override {
        ++measured;
        return {0, 0};
    }
};

MeasureCounter* addCounter(Window& window) {
    auto counter  = std::make_unique<MeasureCounter>();
    auto* pointer = counter.get();
    window.getById<velo::StackPanel>("panel")->addChild(std::move(counter));
    return pointer;
}

} // namespace

TEST_CASE(invalidate_set_text_lays_out_again) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    auto* label    = window.getById<velo::Label>("lbl");
    const int before = label->bounds.w;
    label->setText("A much longer label text");
    f.app.processEvents();
    CHECK(label->bounds.w > before);
}

TEST_CASE(invalidate_skips_unchanged_values_and_repaint_only_setters) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    auto* counter  = addCounter(window);
    f.app.processEvents();
    CHECK_EQ(counter->measured, 1);
    counter->measured = 0;

    // Neither unchanged values nor a check mark, a default button or a text
    // box's placeholder need layout
    auto* label = window.getById<velo::Label>("lbl");
    label->setText("Short");
    label->setWidth(label->width());
    label->setMargin(label->margin());
    label->setTextStyle(label->textStyle());
    window.getById<velo::StackPanel>("panel")->setSpacing(4);
    window.getById<velo::CheckBox>("chk")->setChecked(true);
    window.getById<velo::Button>("btn")->setDefault(true);
    window.getById<velo::TextBox>("txt")->setPlaceholder("Name");
    f.app.processEvents();
    CHECK_EQ(counter->measured, 0);

    label->setText("Longer");
    f.app.processEvents();
    CHECK_EQ(counter->measured, 1);
}

TEST_CASE(invalidate_size_margin_and_alignment_setters_lay_out_again) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    f.app.processEvents();
    auto* label = window.getById<velo::Label>("lbl");

    label->setWidth(300);
    f.app.processEvents();
    CHECK_EQ(label->bounds.w, 300);

    label->setMargin({10, 0, 0, 0});
    f.app.processEvents();
    CHECK_EQ(label->bounds.x, 10);

    label->setHAlign(velo::Align::End);
    f.app.processEvents();
    CHECK_EQ(label->bounds.x + label->bounds.w, 600);

    const int top = label->bounds.y; // Below the menu bar
    window.getById<velo::StackPanel>("panel")->setPadding(20);
    f.app.processEvents();
    CHECK_EQ(label->bounds.x + label->bounds.w, 580);
    CHECK_EQ(label->bounds.y, top + 20);

    label->setMinHeight(60);
    f.app.processEvents();
    CHECK_EQ(label->bounds.h, 60);
}

TEST_CASE(invalidate_widget_setters_lay_out_again) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    f.app.processEvents();

    auto* combo      = window.getById<velo::ComboBox>("cmb");
    const int before = combo->bounds.w;
    combo->setPlaceholder("A placeholder much wider than the empty box");
    f.app.processEvents();
    CHECK(combo->bounds.w > before);

    auto* tabs = window.getById<velo::TabControl>("tabs");
    CHECK_EQ(tabs->stripRect().w, tabs->bounds.w); // Tabs along the top, the page below
    tabs->setPlacement(velo::TabControl::Placement::Left);
    f.app.processEvents();
    CHECK(tabs->stripRect().w < tabs->bounds.w);
    CHECK(tabs->pageRect().x > tabs->stripRect().x + tabs->stripRect().w);
    CHECK_EQ(tabs->stripRect().x, tabs->bounds.x);

    const SDL_Rect inPane = tabs->pageRect();
    tabs->setTabStyle(velo::TabControl::TabStyle::Selector);
    f.app.processEvents();
    CHECK(tabs->pageRect().w > inPane.w); // Without the pane's border and padding
}

TEST_CASE(invalidate_grid_and_scroll_viewer_setters_lay_out_again) {
    AppFixture f;
    Window& window = f.app.createWindow(kPanels);
    f.app.processEvents();
    auto* grid   = window.getById<velo::Grid>("grid");
    auto* scroll = window.getById<velo::ScrollViewer>("scroll");
    CHECK_EQ(scroll->bounds.x, 100);

    grid->setColumns({velo::GridLength::pixels(150), velo::GridLength::star()});
    f.app.processEvents();
    CHECK_EQ(scroll->bounds.x, 150);

    grid->setPadding(10);
    grid->setColumnSpacing(5);
    f.app.processEvents();
    CHECK_EQ(scroll->bounds.x, 165);

    CHECK_EQ(scroll->viewport().w, scroll->bounds.w); // The content fits: no bar
    scroll->setVerticalScrollBar(velo::ScrollViewer::ScrollBar::Visible);
    f.app.processEvents();
    CHECK(scroll->viewport().w < scroll->bounds.w);
}

TEST_CASE(invalidate_combo_box_items_size_it) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    auto* combo    = window.getById<velo::ComboBox>("cmb");
    const int before = combo->bounds.w;
    combo->addItem("An item much wider than the empty box");
    f.app.processEvents();
    CHECK(combo->bounds.w > before);
}

TEST_CASE(invalidate_tab_header_resizes_its_tab) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    auto* tabs     = window.getById<velo::TabControl>("tabs");
    const int before = tabs->tabRect(0).w;
    tabs->tab(0)->setHeader("A much longer header");
    f.app.processEvents();
    CHECK(tabs->tabRect(0).w > before);
}

TEST_CASE(invalidate_reaches_the_window_from_menu_items) {
    AppFixture f;
    Window& window = f.app.createWindow(kWindow);
    auto* file     = window.getById<velo::MenuItem>("mnuFile");
    auto* open     = window.getById<velo::MenuItem>("mnuOpen");
    const int fileWidth = file->bounds.w;
    const int openWidth = open->bounds.w;

    file->setHeader("_File and more");
    open->setHeader("_Open a file with a long name");
    f.app.processEvents();
    CHECK(file->bounds.w > fileWidth);
    CHECK(open->bounds.w > openWidth); // A dropdown item, outside the bar's children

    auto added = std::make_unique<velo::MenuItem>("_Save");
    auto* save = file->addItem(std::move(added));
    f.app.processEvents();
    CHECK(save->bounds.w > 0);
}

TEST_CASE(invalidate_does_nothing_outside_a_window) {
    velo::StackPanel panel;
    auto* label = new velo::Label("Text");
    panel.addChild(std::unique_ptr<velo::Widget>(label));
    label->setText("Other text"); // No window to tell: must not crash
    CHECK_EQ(label->getText(), std::string("Other text"));
}
