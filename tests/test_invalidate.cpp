// Widget setters invalidate their window: it lays out again or repaints
// without Window::markDirty(), and nothing happens outside a window.
#include <velo/ComboBox.h>
#include <velo/Menu.h>
#include <velo/TabControl.h>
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
        <StackPanel padding="0" spacing="4">
            <Label id="lbl" text="Short" halign="left" />
            <ComboBox id="cmb" halign="left" />
            <CheckBox id="chk" text="Check" />
            <TabControl id="tabs">
                <TabItem header="One" />
                <TabItem header="Two" />
            </TabControl>
        </StackPanel>
    </Window>)";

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
    auto* label    = window.getById<velo::Label>("lbl");
    const int before = label->bounds.w;
    label->width     = 300; // A public field: invalidates nothing on its own

    // Neither the same text nor a check mark needs layout
    label->setText("Short");
    window.getById<velo::CheckBox>("chk")->setChecked(true);
    f.app.processEvents();
    CHECK_EQ(label->bounds.w, before);

    label->setText("Longer");
    f.app.processEvents();
    CHECK_EQ(label->bounds.w, 300);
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
