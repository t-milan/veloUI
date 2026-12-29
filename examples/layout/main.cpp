// Layout showcase: Grid, horizontal StackPanel, alignment, margins, tabs that
// can be dragged and renamed (double-click), a ScrollViewer (the system
// summary, whose slider sets how smoothly it and the device tree scroll, or
// turns that off) and wrapped text (the About tab, which
// wraps again as the window is resized), plus a menu bar, message boxes, keyboard
// focus (Tab, and Enter for the default button), tabs like Windows 11's or a web
// browser's (View > Tab Style) and compact ones (View > Compact Tabs), a dialog with a
// text box (File > Rename Window...) and one with vertical tabs holding a combo
// box, check box and radio buttons (View > Options...). Tooltips explain the
// buttons and tabs; right-clicking a tab offers to rename or move it, the system
// summary to copy it, and the note's text box has its standard Cut/Copy/Paste menu.
// The Devices tab holds a tree view whose USB devices load when first expanded;
// right-clicking it offers its compact rows. The Files tab holds a list view
// of 100,000 rows that are made up as they scroll into view: click a header
// to sort, drag a header's border to resize its column, type to find a name,
// press F2 to rename a file in place, and drag from beside the rows to select
// them with a rectangle (Ctrl toggles them, Shift adds them). Above the tabs, a
// breadcrumb bar walks a made-up folder hierarchy: click a crumb to go up, a
// chevron for a folder's subfolders (WinSxS has 20,000, and Network takes a
// moment to answer), and beside the crumbs, or press F4, Ctrl+L or Alt+D, to
// type a path.
#include <velo/Application.h>
#include <velo/BreadcrumbBar.h>
#include <velo/ComboBox.h>
#include <velo/Grid.h>
#include <velo/Image.h>
#include <velo/ListView.h>
#include <velo/Menu.h>
#include <velo/MessageBox.h>
#include <velo/ScrollViewer.h>
#include <velo/Slider.h>
#include <velo/TabControl.h>
#include <velo/TextBox.h>
#include <velo/ToggleButton.h>
#include <velo/TreeView.h>
#include <velo/Widgets.h>

#include <SDL3/SDL_main.h> // Entry point: WinMain on Windows
#include <SDL3/SDL_messagebox.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <exception>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

// A made-up hierarchy of folders for the breadcrumb bar: a few real-looking
// ones at the top, and under any other folder some made up from its name
using Path = std::vector<std::string>;

std::vector<std::string> subfolders(const Path& path) {
    const std::string& folder = path.empty() ? std::string() : path.back();
    if (path.empty()) return {"This PC"};
    if (folder == "This PC") return {"Local Disk (C:)", "Data (D:)", "Network"};
    if (folder == "Local Disk (C:)") return {"Program Files", "Users", "Windows"};
    if (folder == "Users") return {"Public", "tom"};
    if (folder == "tom") return {"Desktop", "Documents", "Downloads", "Music", "Pictures", "my_notes"};
    if (folder == "Windows") return {"Fonts", "System32", "WinSxS"};
    if (folder == "Network") return {"ATTIC-NAS", "LIVINGROOM-TV", "PRINTER-2F"};
    std::vector<std::string> names;
    if (folder == "WinSxS") {
        // As many as the real one: its menu scrolls, and typing finds a name
        names.reserve(20000);
        char name[64];
        for (unsigned i = 0; i < 20000; ++i) {
            std::snprintf(name, sizeof name, "amd64_component-%05u_31bf3856ad364e35_10.0.%u", i, 19041 + i % 7000);
            names.emplace_back(name);
        }
        return names;
    }
    if (path.size() >= 7) return names; // Deep enough
    unsigned hash = 2166136261u;
    for (const char c : folder) hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    static const char* const kWords[] = {"Archive", "Backup", "Drafts", "Invoices", "Photos", "Projects", "Reports", "Scans"};
    for (unsigned i = 0, count = hash % 6; i < count; ++i) {
        names.push_back(std::string(kWords[((hash >> 3) + i) % 8]) + " " + std::to_string(2019 + (hash >> 8) % 6));
    }
    return names;
}

std::string joined(const Path& path) {
    std::string text;
    for (const std::string& name : path) text += (text.empty() ? "" : "\\") + name;
    return text;
}

bool sameName(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
               return std::tolower(x) == std::tolower(y);
           });
}

// The folders text names, separated by \ or /, as far as they exist; whole is false if some didn't
Path resolve(const std::string& text, bool& whole) {
    Path path;
    whole = true;
    for (size_t start = 0; start <= text.size();) {
        const size_t end       = std::min(text.find_first_of("\\/", start), text.size());
        const std::string name = text.substr(start, end - start);
        start                  = end + 1;
        if (name.empty()) continue;
        const std::vector<std::string> names = subfolders(path);
        const auto found = std::find_if(names.begin(), names.end(), [&](const std::string& n) { return sameName(n, name); });
        if (found == names.end()) {
            whole = false;
            break;
        }
        path.push_back(*found);
    }
    return path;
}

} // namespace

int main(int argc, char* argv[]) try {
    constexpr std::string_view kMarkup = R"xaml(
        <Window title="VeloUI - Layout" width="520" height="360">
            <Menu>
                <MenuItem header="_File">
                    <MenuItem id="mnuRefresh" header="_Refresh" shortcut="F5" />
                    <MenuItem id="mnuReset" header="Re_set Counter" shortcut="Ctrl+Shift+R" enabled="false" />
                    <MenuItem id="mnuRename" header="Re_name Window..." shortcut="F2" />
                    <Separator />
                    <MenuItem id="mnuExit" header="E_xit" />
                </MenuItem>
                <MenuItem header="_View">
                    <MenuItem id="mnuStatus" header="_Status Line" checked="true" />
                    <MenuItem header="Tab St_yle">
                        <MenuItem id="mnuFolderTabs" header="_Folder" group="tabstyle" checked="true" />
                        <MenuItem id="mnuSelectorTabs" header="_Selector" group="tabstyle" />
                        <MenuItem id="mnuJoinedTabs" header="_Joined" group="tabstyle" />
                    </MenuItem>
                    <MenuItem id="mnuCompactTabs" header="_Compact Tabs" checkable="true" />
                    <MenuItem id="mnuAlwaysOnTop" header="Always on _Top" checkable="true" />
                    <Separator />
                    <MenuItem id="mnuOptions" header="_Options..." shortcut="F9" />
                </MenuItem>
                <MenuItem header="_Help">
                    <MenuItem id="mnuAbout" header="_About VeloUI" shortcut="F1" />
                </MenuItem>
            </Menu>
            <Grid rows="auto,*,auto,auto" padding="16" spacing="12">
                <BreadcrumbBar id="address" tooltip="Click beside the folders, or press F4, to type a path">
                    <ContextMenu>
                        <MenuItem id="mnuCopyAddress" header="_Copy address" />
                        <MenuItem id="mnuEditAddress" header="_Edit address" />
                    </ContextMenu>
                </BreadcrumbBar>
                <TabControl id="tabs" row="1" allowreorder="true" allowrename="true">
                    <TabItem header="System Summary" tooltip="The parts of this PC">
                        <Grid rows="auto,*" rowspacing="8" margin="0,12,0,0">
                            <StackPanel orientation="horizontal" padding="0" spacing="12">
                                <Label text="Scroll smoothness" color="secondary" valign="center" />
                                <Slider id="sldSmooth" width="160" height="24" valign="center" minimum="0" maximum="600"
                                        step="10" pagestep="50" value="120" tickfrequency="100"
                                        tooltip="About how long a wheel notch takes to glide; all the way left jumps" />
                                <Label id="lblSmooth" text="120 ms a notch" valign="center" />
                            </StackPanel>
                            <ScrollViewer id="svSummary" row="1" smoothscroll="true">
                                <ContextMenu>
                                    <MenuItem id="mnuCopySummary" header="_Copy Summary" />
                                </ContextMenu>
                                <Grid id="gridSummary" columns="auto,*"
                                      rows="auto,auto,auto,auto,auto,auto,auto,auto,auto,auto,auto,auto,auto,auto,auto,auto"
                                      columnspacing="24" rowspacing="6" margin="0,0,8,0">
                                    <Label text="Processor" color="secondary" />
                                    <Label text="Core 2 Duo E8400" column="1" halign="right" />
                                    <Label text="Memory" color="secondary" row="1" />
                                    <Label text="4 GB DDR2" row="1" column="1" halign="right" />
                                    <Label text="Graphics" color="secondary" row="2" />
                                    <Label text="GeForce 9600 GT" row="2" column="1" halign="right" />
                                    <Label text="Storage" color="secondary" row="3" />
                                    <Label text="250 GB SATA" row="3" column="1" halign="right" />
                                    <Label text="Display" color="secondary" row="4" />
                                    <Label text="1680 x 1050" row="4" column="1" halign="right" />
                                    <Label text="Network" color="secondary" row="5" />
                                    <Label text="Gigabit Ethernet" row="5" column="1" halign="right" />
                                    <Label text="Audio" color="secondary" row="6" />
                                    <Label text="Realtek HD Audio" row="6" column="1" halign="right" />
                                    <Label text="System" color="secondary" row="7" />
                                    <Label text="Windows XP SP3" row="7" column="1" halign="right" />
                                    <Label text="Motherboard" color="secondary" row="8" />
                                    <Label text="ASUS P5Q" row="8" column="1" halign="right" />
                                    <Label text="BIOS" color="secondary" row="9" />
                                    <Label text="AMI 2101" row="9" column="1" halign="right" />
                                    <Label text="Optical drive" color="secondary" row="10" />
                                    <Label text="DVD-RW SATA" row="10" column="1" halign="right" />
                                    <Label text="Power supply" color="secondary" row="11" />
                                    <Label text="450 W" row="11" column="1" halign="right" />
                                    <Label text="Keyboard" color="secondary" row="12" />
                                    <Label text="PS/2 Keyboard" row="12" column="1" halign="right" />
                                    <Label text="Mouse" color="secondary" row="13" />
                                    <Label text="USB Optical Mouse" row="13" column="1" halign="right" />
                                    <Label text="Monitor" color="secondary" row="14" />
                                    <Label text="22 inch LCD" row="14" column="1" halign="right" />
                                    <Label text="Printer" color="secondary" row="15" />
                                    <Label text="LaserJet 1020" row="15" column="1" halign="right" />
                                </Grid>
                            </ScrollViewer>
                        </Grid>
                    </TabItem>
                    <TabItem header="Notes" tooltip="A place for a note">
                        <StackPanel padding="0" spacing="8" margin="0,12,0,0">
                            <Label text="Drag a tab to move it." color="secondary" />
                            <Label text="Double-click a tab to rename it, or right-click it." color="secondary" />
                            <TextBox placeholder="Type a note" tooltip="Right-click for Cut, Copy and Paste" />
                        </StackPanel>
                    </TabItem>
                    <TabItem header="Devices" tooltip="The devices of this PC, as a tree">
                        <ScrollViewer id="svDevices" margin="0,12,0,0" smoothscroll="true">
                            <TreeView id="treeDevices">
                                <ContextMenu>
                                    <MenuItem id="mnuCompactTree" header="_Compact" checkable="true" />
                                    <MenuItem id="mnuCloseButtonsTree" header="Close _Buttons" checkable="true" />
                                </ContextMenu>
                                <TreeViewItem text="Computer" expanded="true" closable="false">
                                    <TreeViewItem text="Display adapters" expanded="true">
                                        <TreeViewItem text="GeForce 9600 GT" tooltip="Driver 340.52" />
                                    </TreeViewItem>
                                    <TreeViewItem text="Disk drives">
                                        <TreeViewItem text="250 GB SATA" />
                                    </TreeViewItem>
                                    <TreeViewItem text="Network adapters">
                                        <TreeViewItem text="Gigabit Ethernet" />
                                    </TreeViewItem>
                                    <TreeViewItem text="Sound devices">
                                        <TreeViewItem text="Realtek HD Audio" />
                                    </TreeViewItem>
                                    <TreeViewItem id="usbDevices" text="USB devices" hasunrealizedchildren="true"
                                                  tooltip="Looked for when expanded" />
                                </TreeViewItem>
                            </TreeView>
                        </ScrollViewer>
                    </TabItem>
                    <TabItem header="Folders" tooltip="A tree with columns: a list view whose rows have levels">
                        <ListView id="lstFolders" compact="true" singleselect="true" margin="0,12,0,0">
                            <ListViewColumn header="Folder" width="220" minwidth="80" />
                            <ListViewColumn header="Files" width="70" align="right" />
                            <ListViewColumn header="Size" width="80" align="right" />
                        </ListView>
                    </TabItem>
                    <TabItem header="Files" tooltip="A list view of 100,000 rows: Ctrl+wheel changes the view">
                        <ListView id="lstFiles" compact="true" margin="0,12,0,0" smoothscroll="true" tilecolumns="2,3"
                                  reorderablecolumns="true">
                            <ListViewColumn header="Name" width="190" minwidth="80" />
                            <ListViewColumn header="Date modified" width="120" />
                            <ListViewColumn header="Type" width="110" />
                            <ListViewColumn header="Size" width="80" align="right" />
                            <ContextMenu>
                                <MenuItem id="mnuOpenFile" header="_Open" />
                                <MenuItem id="mnuRenameFile" header="Rena_me" shortcut="F2" />
                                <MenuItem id="mnuSelectAllFiles" header="Select _All" shortcut="Ctrl+A" />
                                <Separator />
                                <MenuItem header="_View">
                                    <MenuItem id="mnuViewXL" header="E_xtra large icons" group="view" />
                                    <MenuItem id="mnuViewLarge" header="_Large icons" group="view" />
                                    <MenuItem id="mnuViewMedium" header="_Medium icons" group="view" />
                                    <MenuItem id="mnuViewSmall" header="_Small icons" group="view" />
                                    <MenuItem id="mnuViewList" header="L_ist" group="view" />
                                    <MenuItem id="mnuViewDetails" header="_Details" group="view" checked="true" />
                                    <MenuItem id="mnuViewTiles" header="_Tiles" group="view" />
                                </MenuItem>
                                <MenuItem id="mnuCompactFiles" header="_Compact" checked="true" />
                            </ContextMenu>
                        </ListView>
                    </TabItem>
                    <TabItem header="About">
                        <ScrollViewer margin="0,12,0,0">
                            <StackPanel padding="0" spacing="4" margin="0,0,8,0">
                                <Label text="VeloUI" style="title" />
                                <Label text="Layout showcase" style="subtitle" />
                                <Label wrap="true" margin="0,8,0,0"
                                       text="A small retained-mode GUI library for C++17 on SDL3 that sleeps until something happens and stays light on old hardware." />
                                <Grid columns="auto,*" columnspacing="12" margin="0,8,0,0">
                                    <Label text="Tip" style="bodystrong" valign="top" />
                                    <Label column="1" wrap="true" style="caption" color="secondary"
                                           text="These lines wrap to the window's width: make it narrower and they break again. Ctrl+Tab switches tabs." />
                                </Grid>
                            </StackPanel>
                        </ScrollViewer>
                    </TabItem>
                </TabControl>

                <Label id="lblStatus" row="2" text="Not refreshed yet" color="secondary" halign="center" />

                <StackPanel row="3" orientation="horizontal" padding="0" spacing="12" halign="center">
                    <Button id="btnRefresh" text="Refresh" width="120" height="36" default="true"
                            tooltip="Counts one more refresh (F5)" />
                    <Button id="btnClose" text="Close" width="120" height="36" tooltip="Closes the window" />
                </StackPanel>
            </Grid>
        </Window>
    )xaml";

    velo::Application app(argc > 1 ? argv[1] : nullptr);
    velo::Window& window = app.createWindow(kMarkup);

    int refreshes = 0;
    int step      = 1; // View > Options: count by ones or tens
    auto* status  = window.getById<velo::Label>("lblStatus");
    auto* reset   = window.getById<velo::MenuItem>("mnuReset");
    auto refresh  = [&]() {
        refreshes += step;
        status->setText("Refreshed " + std::to_string(refreshes) + (refreshes == 1 ? " time" : " times"));
        reset->setEnabled(true);
    };
    window.getById<velo::Button>("btnRefresh")->onClick   = refresh;

    // The breadcrumb bar shows where `location` is in the made-up folders.
    // The bar knows nothing of folders: the app gives it the crumbs, fills the
    // chevrons' menus and makes sense of what is typed.
    auto* address = window.getById<velo::BreadcrumbBar>("address");
    Path location = {"This PC", "Local Disk (C:)", "Users", "tom"}; // One folder further, the first crumb overflows

    const std::shared_ptr<velo::Image> pcIcon = velo::Image::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16"><path d="M2 3h12v8H2z" fill="none" stroke="currentColor"/><path d="M5.5 13.5h5M8 11v2.5" fill="none" stroke="currentColor"/></svg>)");
    address->setMonochromeIcons(true);
    SDL_TimerID networkTimer = 0; // Stands in for a worker thread reading a slow folder
    auto go = [&, address, pcIcon](Path to) {
        location = std::move(to);
        std::vector<velo::Crumb> crumbs;
        for (size_t i = 0; i < location.size(); ++i) {
            const Path here(location.begin(), location.begin() + static_cast<std::ptrdiff_t>(i) + 1);
            crumbs.push_back({location[i], i == 0 ? pcIcon : nullptr, !subfolders(here).empty()});
        }
        address->setCrumbs(std::move(crumbs));
        address->setEditText(joined(location));
        status->setText("In " + location.back());
    };
    go(location);
    status->setText("Not refreshed yet");
    address->onCrumbClicked = [&, go](size_t index) {
        go(Path(location.begin(), location.begin() + static_cast<std::ptrdiff_t>(index) + 1));
    };
    // A chevron's menu: the folder's subfolders, the one on the path in bold.
    // setText() takes the names as they are (my_notes keeps its underscore),
    // so typing finds one. The network answers late: its menu opens saying
    // so, and gets its items while it is open.
    auto folderItems = [&, go](const Path& folder, const std::string& onPath) {
        std::vector<std::unique_ptr<velo::MenuItem>> items;
        for (const std::string& name : subfolders(folder)) {
            auto item = std::make_unique<velo::MenuItem>("");
            item->setText(name);
            item->setBold(name == onPath);
            Path to = folder;
            to.push_back(name);
            item->onClick = [go, to]() { go(to); };
            items.push_back(std::move(item));
        }
        return items;
    };
    address->onCrumbMenuOpening = [&, address, folderItems](size_t index, velo::ContextMenu& menu) {
        const Path folder(location.begin(), location.begin() + static_cast<std::ptrdiff_t>(index) + 1);
        const std::string onPath = index + 1 < location.size() ? location[index + 1] : std::string();
        if (folder.back() != "Network") {
            menu.setItems(folderItems(folder, onPath));
            return;
        }
        auto loading = std::make_unique<velo::MenuItem>("Looking for computers...");
        loading->setEnabled(false);
        menu.addItem(std::move(loading));
        struct Answer {
            velo::Application* app;
            std::function<void()> fill;
        };
        auto* answer = new Answer{&app, [address, folderItems, folder, onPath, index]() {
            // Still the same menu, open for the same crumb
            if (address->openMenuCrumb() == std::optional<size_t>(index)) {
                address->dropdownMenu()->setItems(folderItems(folder, onPath));
            }
        }};
        // A worker thread would read the folder; a timer stands in for it, and hands the result to the UI thread
        networkTimer = SDL_AddTimer(700, [](void* data, SDL_TimerID, Uint32) -> Uint32 {
            std::unique_ptr<Answer> answer(static_cast<Answer*>(data));
            answer->app->post(std::move(answer->fill));
            return 0;
        }, answer);
    };
    address->onEditSubmitted = [&, address, go](const std::string& text) {
        bool whole      = false;
        const Path path = resolve(text, whole);
        if (whole && !path.empty()) {
            go(path);
            address->endEdit();
        } else {
            // Refused: the text stays, selected, to be corrected
            status->setText("Windows can't find '" + text + "'");
            address->editBox()->selectAll();
        }
    };
    address->onEditCancelled = [&]() { status->setText("Still in " + location.back()); };
    window.getById<velo::MenuItem>("mnuCopyAddress")->onClick = [&, address]() {
        // The crumb that was right-clicked, or beside the crumbs, all of the path
        const size_t upTo = address->contextCrumb().value_or(location.size() - 1);
        const std::string text = joined(Path(location.begin(), location.begin() + static_cast<std::ptrdiff_t>(upTo) + 1));
        SDL_SetClipboardText(text.c_str());
        status->setText("Copied " + text);
    };
    window.getById<velo::MenuItem>("mnuEditAddress")->onClick = [address]() { address->beginEdit(); };
    // F4, Ctrl+L and Alt+D edit the address, as in Explorer
    window.onKeyDown = [address](const SDL_KeyboardEvent& key) {
        const bool ctrl = (key.mod & SDL_KMOD_CTRL) != 0, alt = (key.mod & SDL_KMOD_ALT) != 0;
        if ((key.key == SDLK_F4 && !ctrl && !alt) || (key.key == SDLK_L && ctrl && !alt) ||
            (key.key == SDLK_D && alt && !ctrl)) {
            address->beginEdit();
            return true;
        }
        return false;
    };


    // The tabs can be dragged and renamed: report it on the status line
    auto* tabs         = window.getById<velo::TabControl>("tabs");
    tabs->onTabRenamed = [&, tabs](int index) {
        status->setText("Renamed a tab to \"" + tabs->tab(index)->header() + "\"");
    };
    tabs->onTabMoved = [&, tabs](int, int to) {
        status->setText("Moved \"" + tabs->tab(to)->header() + "\" to position " + std::to_string(to + 1));
    };
    // Each tab gets a context menu of its own, made here rather than in markup:
    // right-click a tab, or press Shift+F10 while the tab strip has focus
    for (int i = 0; i < tabs->tabCount(); ++i) {
        velo::TabItem* tab = tabs->tab(i);
        auto menu          = std::make_unique<velo::ContextMenu>();
        auto* renameTab    = menu->addItem(std::make_unique<velo::MenuItem>("Re_name"));
        menu->addItem(velo::MenuItem::separator());
        auto* moveLeft  = menu->addItem(std::make_unique<velo::MenuItem>("Move _Left"));
        auto* moveRight = menu->addItem(std::make_unique<velo::MenuItem>("Move _Right"));
        renameTab->setShortcut("F2");
        moveLeft->setShortcut("Ctrl+Shift+PgUp");
        moveRight->setShortcut("Ctrl+Shift+PgDn");
        menu->onOpening = [tabs, tab, moveLeft, moveRight](velo::Widget&) {
            const int index = tabs->indexOf(*tab);
            moveLeft->setEnabled(index > 0);
            moveRight->setEnabled(index < tabs->tabCount() - 1);
        };
        renameTab->onClick = [&window, tabs, tab]() {
            window.setFocus(tabs); // The header is edited in place, with the keyboard
            tabs->startRename(tabs->indexOf(*tab));
        };
        auto move = [&, tabs, tab](int step) {
            const int index = tabs->indexOf(*tab);
            tabs->moveTab(index, index + step);
            status->setText("Moved \"" + tab->header() + "\" to position " + std::to_string(index + step + 1));
        };
        moveLeft->onClick  = [move]() { move(-1); };
        moveRight->onClick = [move]() { move(1); };
        tab->setContextMenu(std::move(menu));
    }

    // The summary's slider sets how smoothly the summary and the device tree
    // scroll: about how long a wheel notch takes to glide, or 0 to jump
    auto* smoothness  = window.getById<velo::Slider>("sldSmooth");
    auto* smoothLabel = window.getById<velo::Label>("lblSmooth");
    auto* summaryView = window.getById<velo::ScrollViewer>("svSummary");
    auto* devicesView = window.getById<velo::ScrollViewer>("svDevices");
    smoothness->onValueChanged = [&app, smoothness, smoothLabel, summaryView, devicesView]() {
        const int ms = static_cast<int>(smoothness->value());
        for (velo::ScrollViewer* view : {summaryView, devicesView}) {
            view->setSmoothScrolling(ms > 0);
            if (ms > 0) view->setSmoothScrollTime(ms);
        }
        std::string text = ms > 0 ? std::to_string(summaryView->smoothScrollTime()) + " ms a notch" : "Off: jumps";
        if (ms > 0 && !app.animations()) text += " (animations are off in Windows)";
        smoothLabel->setText(text);
    };
    smoothness->onValueChanged(); // The label, and the system's animation setting

    // The device tree reports the selection and double-clicks (or Enter) on the
    // status line, and finds the USB devices when they are first expanded
    auto* devices               = window.getById<velo::TreeView>("treeDevices");
    devices->onSelectionChanged = [&, devices]() { status->setText("Selected " + devices->selectedItem()->text()); };
    devices->onItemInvoked      = [&](velo::TreeViewItem& item) { status->setText("Opened " + item.text()); };
    devices->onExpanding        = [](velo::TreeViewItem& item) {
        if (item.id != "usbDevices" || item.itemCount() > 0) return;
        item.addItem("USB keyboard");
        item.addItem("USB optical mouse");
        item.addItem("USB flash drive");
    };
    // Its context menu switches it to smaller rows in the caption font and back
    auto* compactTree    = window.getById<velo::MenuItem>("mnuCompactTree");
    compactTree->onClick = [devices, compactTree]() { devices->setCompact(compactTree->isChecked()); };
    auto* closeButtonsTree    = window.getById<velo::MenuItem>("mnuCloseButtonsTree");
    closeButtonsTree->onClick = [devices, closeButtonsTree]() {
        devices->setCloseButtons(closeButtonsTree->isChecked());
    };
    devices->onItemCloseRequested = [&, devices](velo::TreeViewItem& item) {
        status->setText("Removed " + item.text());
        if (velo::TreeViewItem* parent = item.parentItem()) {
            parent->removeItem(parent->indexOf(item));
        } else {
            devices->removeItem(devices->indexOf(item));
        }
    };
    auto* alwaysOnTop    = window.getById<velo::MenuItem>("mnuAlwaysOnTop");
    alwaysOnTop->onClick = [&window, alwaysOnTop]() { window.setAlwaysOnTop(alwaysOnTop->isChecked()); };

    // The file list holds no rows: it asks for the texts of the rows in view,
    // which are made up from the row's number. Sorting orders the numbers.
    constexpr size_t kFiles = 100000;
    struct Files {
        std::vector<Uint32> order; // The file shown in each row
        std::unordered_map<Uint32, std::string> renamed; // The names the user gave some files
        int sortColumn = 0;
        bool ascending = true;
        char text[48]  = "";

        static Uint32 mix(Uint32 n) { return (n * 2654435761u) ^ (n >> 7); } // Looks random, stays the same
        static const char* type(Uint32 file) {
            static const char* const kTypes[] = {"Text document", "PNG image", "PDF document", "Spreadsheet"};
            return kTypes[mix(file) % 4];
        }
        static Uint32 size(Uint32 file) { return 1 + mix(file + 17) % 250000; } // KB
        static Uint32 day(Uint32 file) { return mix(file + 3) % 3650; }          // Days since 2015-01-01
        std::string_view cell(size_t row, int column) {
            static const char* const kExtensions[] = {"txt", "png", "pdf", "xlsx"};
            const Uint32 file = order[row];
            if (column == 0) {
                if (const auto name = renamed.find(file); name != renamed.end()) return name->second;
            }
            switch (column) {
            case 0:  std::snprintf(text, sizeof text, "File %06u.%s", static_cast<unsigned>(file + 1), kExtensions[mix(file) % 4]); break;
            case 1: {
                const Uint32 d = day(file);
                std::snprintf(text, sizeof text, "%04u-%02u-%02u", 2015 + d / 365, 1 + d % 365 / 31, 1 + d % 365 % 31 % 28);
                break;
            }
            case 2:  return type(file);
            default: std::snprintf(text, sizeof text, "%u KB", static_cast<unsigned>(size(file))); break;
            }
            return text;
        }
        void sort() {
            std::iota(order.begin(), order.end(), 0u);
            auto key = [this](Uint32 file) -> Uint32 {
                return sortColumn == 1 ? day(file) : sortColumn == 2 ? mix(file) % 4 : sortColumn == 3 ? size(file) : file;
            };
            if (sortColumn != 0) std::stable_sort(order.begin(), order.end(), [&](Uint32 a, Uint32 b) { return key(a) < key(b); });
            if (!ascending) std::reverse(order.begin(), order.end());
        }
    } fileModel;
    fileModel.order.resize(kFiles);
    fileModel.sort();
    const std::shared_ptr<velo::Image> fileIcon = velo::Image::fromSvg(
        R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16"><path d="M3.5 1.5h6l3 3v10h-9z" fill="#fff" stroke="#7a7a7a"/><path d="M9.5 1.5v3h3" fill="none" stroke="#7a7a7a"/></svg>)");
    // The PNG images have thumbnails, made up from the file's number at the
    // size asked for. The list view holds them while it shows them; the demo
    // keeps only a weak reference, so they go when the list view lets go.
    struct Thumbnails {
        std::unordered_map<Uint32, std::weak_ptr<const velo::Image>> made; // By file
        int pixels = 0; // The size they were made at

        std::shared_ptr<const velo::Image> get(Uint32 file, int size) {
            if (size != pixels) {
                made.clear();
                pixels = size;
            }
            if (auto image = made[file].lock()) return image;
            const Uint32 hash = Files::mix(file + 101);
            const bool tall   = hash % 3 == 0; // A portrait now and then
            const int w = tall ? size * 3 / 4 : size, h = tall ? size : size * 2 / 3;
            SDL_Surface* surface = SDL_CreateSurface(std::max(w, 1), std::max(h, 1), SDL_PIXELFORMAT_RGBA32);
            if (!surface) return nullptr;
            // A sky over hills, in the file's own colors
            const Uint8 r = static_cast<Uint8>(hash), g = static_cast<Uint8>(hash >> 8), b = static_cast<Uint8>(hash >> 16);
            for (int y = 0; y < surface->h; ++y) {
                Uint32* row = reinterpret_cast<Uint32*>(static_cast<Uint8*>(surface->pixels) + y * surface->pitch);
                for (int x = 0; x < surface->w; ++x) {
                    const int hill = surface->h * 2 / 3 + static_cast<int>(surface->h / 8 * SDL_sin(x * 6.28 / surface->w + hash % 7));
                    const int t    = 255 * y / std::max(surface->h, 1);
                    row[x] = y < hill ? SDL_MapSurfaceRGBA(surface, static_cast<Uint8>((r + 2 * 140) / 3), static_cast<Uint8>((g + 2 * 190) / 3), static_cast<Uint8>(255 - t / 4), 255)
                                      : SDL_MapSurfaceRGBA(surface, static_cast<Uint8>(r / 2), static_cast<Uint8>(120 + g / 3), static_cast<Uint8>(b / 4), 255);
                }
            }
            std::shared_ptr<const velo::Image> image = velo::Image::fromSurface(surface);
            SDL_DestroySurface(surface);
            made[file] = image;
            if (made.size() > 4096) { // Forget the ones gone
                for (auto it = made.begin(); it != made.end();) it = it->second.expired() ? made.erase(it) : std::next(it);
            }
            return image;
        }
    };
    // A tree with columns: the app keeps the rows that show, and the list view asks for their levels
    struct Folder {
        const char* name;
        int level; // Each is followed by the folders in it
        const char* files;
        const char* size;
        bool expanded;
    };
    static std::vector<Folder> folders = {
        {"Documents", 0, "1,204", "1.8 GB", true}, {"Letters", 1, "310", "24 MB", false},
        {"Reports", 1, "894", "1.7 GB", false},    {"2008", 2, "402", "610 MB", false},
        {"2009", 2, "492", "1.1 GB", false},       {"Music", 0, "5,310", "31 GB", false},
        {"Jazz", 1, "2,100", "12 GB", false},      {"Blues", 1, "3,210", "19 GB", false},
        {"Pictures", 0, "8,752", "14 GB", false}};
    static std::vector<size_t> folderRows; // Indexes of the folders that show
    auto* folderList = window.getById<velo::ListView>("lstFolders");
    auto hasFolders  = [](size_t i) { return i + 1 < folders.size() && folders[i + 1].level > folders[i].level; };
    auto showFolders = [folderList]() {
        folderRows.clear();
        for (size_t i = 0; i < folders.size();) {
            folderRows.push_back(i);
            const Folder& folder = folders[i++];
            while (!folder.expanded && i < folders.size() && folders[i].level > folder.level) ++i;
        }
        folderList->setItemCount(folderRows.size());
    };
    folderList->cellText = [](size_t row, int column) -> std::string_view {
        const Folder& folder = folders[folderRows[row]];
        return column == 0 ? folder.name : column == 1 ? folder.files : folder.size;
    };
    folderList->rowNode = [hasFolders](size_t row) {
        velo::ListView::RowNode node;
        node.level      = folders[folderRows[row]].level;
        node.expandable = hasFolders(folderRows[row]);
        node.expanded   = folders[folderRows[row]].expanded;
        return node;
    };
    folderList->onExpandRequested = [&, folderList, showFolders](size_t row, bool expand) {
        // The selection stays on its folder, or goes to the one collapsed over it
        const auto& ranges = folderList->selectedRanges();
        size_t selected    = ranges.empty() ? folders.size() : folderRows[ranges[0].first];
        folders[folderRows[row]].expanded = expand;
        const size_t toggled = folderRows[row];
        showFolders();
        for (size_t at = folderRows.size(); selected < folders.size() && at-- > 0;) {
            if (folderRows[at] > selected) continue; // The last row at or before it
            const size_t to = folderRows[at] == selected ? at : row;
            folderList->setSelection({{to, to}});
            folderList->setFocusedRow(to);
            break;
        }
        status->setText(std::string(expand ? "Expanded " : "Collapsed ") + folders[toggled].name);
    };
    showFolders();

    auto thumbnails = std::make_shared<Thumbnails>();
    auto* files     = window.getById<velo::ListView>("lstFiles");
    files->cellText = [&fileModel](size_t row, int column) { return fileModel.cell(row, column); };
    auto isPicture  = [&fileModel](size_t row) { return Files::mix(fileModel.order[row]) % 4 == 1; }; // The PNG images
    files->rowIcon  = [&fileModel, fileIcon, thumbnails, isPicture](size_t row, int pixels) -> std::shared_ptr<const velo::Image> {
        if (pixels < 32 || !isPicture(row)) return fileIcon; // Thumbnails only show from 32 px
        return thumbnails->get(fileModel.order[row], pixels);
    };
    files->rowStyle = [&fileModel, files, isPicture](size_t row) {
        velo::ListView::RowStyle style;
        style.dimmed    = fileModel.order[row] % 23 == 22; // A "hidden" file now and then
        style.thumbnail = isPicture(row) && files->iconPixels() >= 32;
        return style;
    };
    // A new size: the thumbnails made for the old one go once the list view lets go of them
    files->onIconSizeChanged = [&](int pixels) {
        status->setText("Icons are " + std::to_string(pixels) + " px now");
    };
    files->setItemCount(kFiles);
    files->setSortIndicator(0, true);
    files->onHeaderClicked = [&fileModel, files](int column) {
        fileModel.ascending  = column == fileModel.sortColumn ? !fileModel.ascending : true;
        fileModel.sortColumn = column;
        fileModel.sort();
        files->setSortIndicator(column, fileModel.ascending);
        files->refresh();
    };
    files->onSelectionChanged = [&, files]() {
        const size_t count = files->selectedCount();
        status->setText(count == 1 ? "Selected " + std::string(fileModel.cell(files->selectedRanges()[0].first, 0))
                                   : "Selected " + std::to_string(count) + " files");
    };
    // A rectangle dragged from the background selects as it goes (onSelectionChanged); this is when it is done
    files->onSelectionRectEnded = [&, files]() {
        status->setText("Selected " + std::to_string(files->selectedCount()) + " files with a rectangle");
    };
    files->onItemInvoked   = [&](size_t row) { status->setText("Opened " + std::string(fileModel.cell(row, 0))); };
    files->onColumnResized = [&, files](int column, int width) {
        status->setText(files->column(column)->header() + " is " + std::to_string(width) + " px wide");
    };
    // Its context menu is for the row under the pointer, or for none on the background
    auto* openFile = window.getById<velo::MenuItem>("mnuOpenFile");
    files->contextMenu()->onOpening = [&window, files, openFile](velo::Widget&) {
        openFile->setEnabled(files->contextRow().has_value());
        window.getById<velo::MenuItem>("mnuRenameFile")->setEnabled(files->contextRow().has_value());
    };
    openFile->onClick = [&, files]() {
        if (files->contextRow()) status->setText("Opened " + std::string(fileModel.cell(*files->contextRow(), 0)));
    };
    // F2, or Rename in its menu, edits the name in place as Explorer does:
    // with the name selected up to its extension, so typing keeps that
    auto* renameFile    = window.getById<velo::MenuItem>("mnuRenameFile");
    auto beginRename    = [&fileModel, files](size_t row, std::optional<std::string> text = std::nullopt) {
        velo::ListView::EditOptions edit;
        const std::string_view name = text ? std::string_view(*text) : fileModel.cell(row, 0);
        const size_t dot            = name.rfind('.');
        if (dot != std::string_view::npos && dot > 0) edit.selection = {0, dot};
        edit.text = std::move(text);
        files->beginEdit(row, 0, edit);
    };
    renameFile->onClick = [files, beginRename]() {
        if (files->contextRow()) beginRename(*files->contextRow());
    };
    // So does a slow second click on the name; Tab and Shift+Tab go on to the
    // next one's and the one before. The rows stay where they are here: an
    // app that sorts them finds the next one again after commitEdit().
    files->onEditRequested = [beginRename](size_t row, int column) {
        if (column == 0) beginRename(row);
    };
    files->onEditTabbed = [files, beginRename](size_t row, int, int step) {
        files->commitEdit();
        if (files->isEditing()) return; // Refused: see onEditCommitted
        if (step > 0 ? row + 1 >= files->itemCount() : row == 0) return;
        const size_t next = step > 0 ? row + 1 : row - 1;
        files->selectRow(next);
        beginRename(next);
    };
    files->onEditCommitted = [&, files, beginRename](size_t row, int, std::string_view text) {
        if (text.empty() || text.find_first_of("\\/:*?\"<>|") != std::string_view::npos) {
            // Refused: the user goes on from what they typed
            status->setText(text.empty() ? "A file needs a name" : "A file name can't contain \\ / : * ? \" < > |");
            beginRename(row, std::string(text));
            return;
        }
        status->setText("Renamed " + std::string(fileModel.cell(row, 0)) + " to " + std::string(text));
        fileModel.renamed[fileModel.order[row]] = std::string(text);
        files->refreshRow(row);
    };
    files->onEditCancelled = [&](size_t row, int) {
        status->setText("Kept the name of " + std::string(fileModel.cell(row, 0)));
    };
    window.getById<velo::MenuItem>("mnuSelectAllFiles")->onClick = [&, files]() {
        files->selectAll();
        status->setText("Selected " + std::to_string(files->selectedCount()) + " files");
    };
    auto* compactFiles    = window.getById<velo::MenuItem>("mnuCompactFiles");
    compactFiles->onClick = [files, compactFiles]() { files->setCompact(compactFiles->isChecked()); };

    // Views, as Explorer's View menu, and Ctrl+wheel through them: details,
    // list, small icons, then icons growing to 256 px, and tiles last
    struct View {
        const char* item;
        velo::ListViewMode mode;
        int size;
    };
    static const View kViews[] = {
        {"mnuViewDetails", velo::ListViewMode::Details, 16}, {"mnuViewList", velo::ListViewMode::List, 16},
        {"mnuViewTiles", velo::ListViewMode::Tiles, 48},     {"mnuViewSmall", velo::ListViewMode::Icons, 16},
        {"mnuViewMedium", velo::ListViewMode::Icons, 48},    {"mnuViewLarge", velo::ListViewMode::Icons, 96},
        {"mnuViewXL", velo::ListViewMode::Icons, 256},
    };
    auto showView = [&window, files](velo::ListViewMode mode, int size) {
        files->setViewMode(mode);
        if (mode == velo::ListViewMode::Icons) files->setIconSize(size);
        for (const View& view : kViews) { // The menu shows the view, or none between the named sizes
            const bool shown = view.mode == mode && (mode != velo::ListViewMode::Icons || view.size == size);
            window.getById<velo::MenuItem>(view.item)->setChecked(shown);
        }
    };
    for (const View& view : kViews) {
        window.getById<velo::MenuItem>(view.item)->onClick = [showView, view]() { showView(view.mode, view.size); };
    }
    files->onZoom = [files, showView](float notches, SDL_Point) {
        // Larger icons away from you: through tiles, list and details below 16 px, as Explorer
        using Mode    = velo::ListViewMode;
        const int dir = notches > 0 ? 1 : notches < 0 ? -1 : 0;
        if (dir == 0) return;
        if (files->viewMode() == Mode::Icons) {
            const int size = files->iconSize();
            const int step = size < 48 ? 8 : size < 96 ? 16 : 32; // Finer steps at small sizes
            if (dir < 0 && size <= velo::ListView::kMinIconSize) {
                showView(Mode::List, 16);
            } else {
                showView(Mode::Icons, std::clamp(size + dir * step, velo::ListView::kMinIconSize, velo::ListView::kMaxIconSize));
            }
            return;
        }
        static const Mode kSmaller[] = {Mode::Details, Mode::List, Mode::Tiles}; // Up to small icons
        int at = 0;
        while (at < 3 && kSmaller[at] != files->viewMode()) ++at;
        if (dir > 0) {
            if (at + 1 < 3) {
                showView(kSmaller[at + 1], 16);
            } else {
                showView(Mode::Icons, velo::ListView::kMinIconSize);
            }
        } else if (at > 0) {
            showView(kSmaller[at - 1], 16);
        }
    };

    // The system summary's context menu copies it, a line per row of its grid
    window.getById<velo::MenuItem>("mnuCopySummary")->onClick = [&]() {
        std::string summary;
        const auto& cells = window.getById<velo::Grid>("gridSummary")->getChildren();
        for (size_t i = 0; i < cells.size(); ++i) {
            if (auto* label = dynamic_cast<velo::Label*>(cells[i].get())) {
                summary += label->getText() + (i % 2 == 0 ? ": " : "\n");
            }
        }
        SDL_SetClipboardText(summary.c_str());
        status->setText("Copied the system summary");
    };

    // View > Tab Style switches between the Qt-like look, Windows 11's and a browser's
    using TabStyle = velo::TabControl::TabStyle;
    for (const auto& [id, style] : {std::pair{"mnuFolderTabs", TabStyle::Folder},
                                    std::pair{"mnuSelectorTabs", TabStyle::Selector},
                                    std::pair{"mnuJoinedTabs", TabStyle::Joined}}) {
        window.getById<velo::MenuItem>(id)->onClick = [tabs, style = style]() { tabs->setTabStyle(style); };
    }
    auto* compactTabs    = window.getById<velo::MenuItem>("mnuCompactTabs");
    compactTabs->onClick = [tabs, compactTabs]() { tabs->setCompact(compactTabs->isChecked()); };
    window.getById<velo::MenuItem>("mnuRefresh")->onClick = refresh;

    // Closing the last window ends app.run()
    auto close = [&]() { window.close(); };
    window.getById<velo::Button>("btnClose")->onClick  = close;
    window.getById<velo::MenuItem>("mnuExit")->onClick = close;

    // Asks first; the answer arrives in the callback once the box closes
    reset->onClick = [&]() {
        velo::showMessageBox(window, "Reset Counter", "Reset the refresh counter to zero?", {"Reset", "Cancel"},
                             [&](int button) {
                                 if (button != 0) return;
                                 refreshes = 0;
                                 status->setText("Not refreshed yet");
                                 reset->setEnabled(false);
                             });
    };

    // A dialog with a text box: Enter accepts (the default button), Esc cancels
    window.getById<velo::MenuItem>("mnuRename")->onClick = [&]() {
        velo::Window& dialog = window.openDialog(R"xaml(
            <Window title="Rename Window" width="auto" height="auto" resizable="false">
                <StackPanel padding="20" spacing="12" minwidth="340">
                    <Label text="Window title" color="secondary" />
                    <TextBox id="txtTitle" placeholder="Enter a title" />
                    <StackPanel orientation="horizontal" padding="0" spacing="8" halign="right">
                        <Button id="btnRename" text="Rename" width="96" height="32" default="true" />
                        <Button id="btnCancel" text="Cancel" width="96" height="32" cancel="true" />
                    </StackPanel>
                </StackPanel>
            </Window>
        )xaml");
        auto* title  = dialog.getById<velo::TextBox>("txtTitle");
        auto* rename = dialog.getById<velo::Button>("btnRename");
        title->setText(window.title());
        title->selectAll(); // Typing replaces the old title
        title->onTextChanged = [title, rename]() { rename->setEnabled(!title->getText().empty()); };
        rename->onClick      = [&window, &dialog, title]() {
            window.setTitle(title->getText()); // Never empty: the button is disabled then
            dialog.close();
        };
        dialog.getById<velo::Button>("btnCancel")->onClick = [&dialog]() { dialog.close(); };
    };

    window.getById<velo::MenuItem>("mnuAbout")->onClick = [&]() {
        velo::showMessageBox(window, "About VeloUI", "VeloUI layout demo\nA small retained-mode GUI library on SDL3.");
    };

    // View > Status Line is checkable: its check mark is toggled before onClick runs
    auto* showStatus    = window.getById<velo::MenuItem>("mnuStatus");
    showStatus->onClick = [&]() {
        status->setText(showStatus->isChecked() ? "Status line shown" : "");
    };

    // A dialog with vertical tabs: a combo box and a check box on one, radio
    // buttons on the other; OK applies them
    int theme = 0; // Index into the combo box's items
    window.getById<velo::MenuItem>("mnuOptions")->onClick = [&]() {
        velo::Window& dialog = window.openDialog(R"xaml(
            <Window title="Options" width="auto" height="auto" resizable="false">
                <StackPanel padding="20" spacing="16" minwidth="420">
                    <TabControl placement="left">
                        <TabItem header="Appearance">
                            <StackPanel padding="0" spacing="8" margin="16,0,0,0">
                                <Label text="Theme" color="secondary" />
                                <ComboBox id="cmbTheme">
                                    <Item text="Follow the system" />
                                    <Item text="Light" />
                                    <Item text="Dark" />
                                    <Item text="Classic" />
                                    <Item text="Nord" />
                                </ComboBox>
                                <CheckBox id="chkStatus" text="Show the status line" switch="true" />
                            </StackPanel>
                        </TabItem>
                        <TabItem header="Counter">
                            <StackPanel padding="0" spacing="8" margin="16,0,0,0">
                                <Label text="Count refreshes" color="secondary" />
                                <RadioButton id="optOnes" text="By ones" />
                                <RadioButton id="optTens" text="By tens" />
                            </StackPanel>
                        </TabItem>
                    </TabControl>
                    <StackPanel orientation="horizontal" padding="0" spacing="8" halign="right">
                        <Button id="btnOk" text="OK" width="96" height="32" default="true" />
                        <Button id="btnCancel" text="Cancel" width="96" height="32" cancel="true" />
                    </StackPanel>
                </StackPanel>
            </Window>
        )xaml");
        auto* themes  = dialog.getById<velo::ComboBox>("cmbTheme");
        auto* showBox = dialog.getById<velo::CheckBox>("chkStatus");
        auto* tens    = dialog.getById<velo::RadioButton>("optTens");
        themes->setSelectedIndex(theme);
        showBox->setChecked(showStatus->isChecked());
        (step == 10 ? tens : dialog.getById<velo::RadioButton>("optOnes"))->setChecked(true);

        auto* ok    = dialog.getById<velo::Button>("btnOk");
        ok->onClick = [&app, &dialog, &theme, &step, showStatus, themes, showBox, tens]() {
            theme = themes->selectedIndex();
            switch (theme) {
            case 1:  app.setTheme(velo::Theme::light()); break;
            case 2:  app.setTheme(velo::Theme::dark()); break;
            case 3:  app.setTheme(velo::Theme::classic()); break;
            case 4:  app.setTheme(velo::Theme::nord()); break;
            default: app.followSystemTheme(); break;
            }
            if (showBox->isChecked() != showStatus->isChecked()) showStatus->activate(); // Toggles, as the menu does
            step = tens->isChecked() ? 10 : 1;
            dialog.close();
        };
        dialog.getById<velo::Button>("btnCancel")->onClick = [&dialog]() { dialog.close(); };
    };

    const int result = app.run();
    SDL_RemoveTimer(networkTimer); // One still due must not reach an application that is gone
    return result;
} catch (const std::exception& e) {

    // A GUI app has no console for the message: a mistake in the markup, or
    // SDL failing to start, would otherwise just end the program. SDL's own
    // box needs no window or font, so it works even then.
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "VeloUI - Layout", e.what(), nullptr);
    return 1;
}
