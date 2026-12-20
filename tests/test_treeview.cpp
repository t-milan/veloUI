// TreeView: markup and its errors, rows and their layout, expanding and
// collapsing from code and by the user, selection, keys, mouse, lazy items,
// removal, then in windows scrolling the selected row into view, the focus
// and context menus of items.
#include <velo/Application.h>
#include <velo/Document.h>
#include <velo/Menu.h>
#include <velo/ScrollViewer.h>
#include <velo/TreeView.h>
#include <velo/Widgets.h>

#include <check.h>
#include <sdl_events.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using velo::TreeView;
using velo::TreeViewItem;
using velo::Window;
using namespace sdltest;

namespace {

constexpr int kCharWidth = 8; // Fake metrics: every byte is 8 px wide, 16 px tall
constexpr TreeView::Sizes kSize = TreeView::kRegular;
constexpr int kRow              = kSize.rowHeight;

velo::LayoutContext fakeMetrics() {
    velo::LayoutContext ctx;
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * kCharWidth, 16}; };
    return ctx;
}

// Documents
//   Letters
//     Draft
//   Reports
// Music        (disabled)
//   Jazz
// Pictures
//
// laid out at (10, 100), 300 wide, as tall as it wants
struct TreeFixture {
    TreeView tree;
    TreeViewItem *documents, *letters, *draft, *reports, *music, *jazz, *pictures;
    int selections = 0;
    std::vector<std::string> log; // Expanded/collapsed/invoked items

    TreeFixture() {
        documents = &tree.addItem("Documents");
        letters   = &documents->addItem("Letters");
        draft     = &letters->addItem("Draft");
        reports   = &documents->addItem("Reports");
        music     = &tree.addItem("Music");
        jazz      = &music->addItem("Jazz");
        pictures  = &tree.addItem("Pictures");
        music->setEnabled(false);
        tree.onSelectionChanged = [this] { ++selections; };
        tree.onExpandedChanged  = [this](TreeViewItem& item) {
            log.push_back((item.isExpanded() ? "+" : "-") + item.text());
        };
        tree.onItemInvoked = [this](TreeViewItem& item) { log.push_back("!" + item.text()); };
        layOut();
    }

    void layOut() {
        const SDL_Point size = tree.measure(fakeMetrics());
        tree.arrange({10, 100, 300, size.y});
    }

    bool key(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
        SDL_KeyboardEvent e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key  = code;
        e.mod  = mod;
        e.down = true;
        return tree.handleKey(e);
    }

    bool press(int x, int y, int clicks = 1) {
        SDL_Event e{};
        e.type          = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down   = true;
        e.button.clicks = static_cast<Uint8>(clicks);
        e.button.x      = static_cast<float>(x);
        e.button.y      = static_cast<float>(y);
        return tree.handleEvent(e);
    }

    // Presses an item's row past its chevron, or its chevron
    bool pressRow(TreeViewItem& item, int clicks = 1) {
        const SDL_Rect r = tree.rowRect(item);
        return press(r.x + r.w - 10, r.y + r.h / 2, clicks);
    }
    bool pressChevron(TreeViewItem& item) {
        const SDL_Rect r = tree.chevronRect(item);
        return press(r.x + r.w / 2, r.y + r.h / 2);
    }

    std::string rows() const {
        std::string out;
        for (int i = 0; i < tree.rowCount(); ++i) out += (i ? "," : "") + tree.rowItem(i)->text();
        return out;
    }
    std::string selected() const { return tree.selectedItem() ? tree.selectedItem()->text() : "(none)"; }
};

std::string joined(const std::vector<std::string>& parts) {
    std::string out;
    for (const auto& part : parts) out += (out.empty() ? "" : " ") + part;
    return out;
}

} // namespace

// --- Markup ---

TEST_CASE(tree_view_is_built_from_markup) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window title="T">
            <TreeView id="tree" monochromeicons="true" compact="true">
                <TreeViewItem id="docs" text="Documents" expanded="true" tooltip="Your files">
                    <TreeViewItem text="Letters" />
                    <TreeViewItem id="reports" text="Reports" selected="true" enabled="false">
                        <ContextMenu><MenuItem header="Open" /></ContextMenu>
                    </TreeViewItem>
                </TreeViewItem>
                <TreeViewItem id="lazy" text="Network" hasunrealizedchildren="true" />
            </TreeView>
        </Window>)");
    auto* tree = doc.getById<TreeView>("tree");
    CHECK(tree != nullptr);
    if (!tree) return;
    CHECK(tree->monochromeIcons());
    CHECK(tree->isCompact());
    CHECK_EQ(tree->itemCount(), 2);
    auto* docs = doc.getById<TreeViewItem>("docs");
    CHECK(docs == tree->item(0));
    CHECK(docs->isExpanded());
    CHECK_EQ(docs->toolTip(), std::string("Your files"));
    CHECK_EQ(docs->itemCount(), 2);
    CHECK(docs->treeView() == tree);
    auto* reports = doc.getById<TreeViewItem>("reports");
    CHECK(tree->selectedItem() == reports);
    CHECK(!reports->isEnabled());
    CHECK(reports->contextMenu() != nullptr);
    CHECK(reports->parentItem() == docs);
    CHECK_EQ(reports->depth(), 1);
    CHECK(doc.getById<TreeViewItem>("lazy")->hasUnrealizedChildren());
    CHECK(doc.getById<TreeViewItem>("lazy")->isExpandable());
    CHECK(!docs->item(0)->isExpandable());
}

TEST_CASE(tree_view_markup_errors) {
    auto error = [](const char* markup) {
        try {
            velo::UIFactory::loadFromMarkup(markup);
        } catch (const velo::MarkupError& e) {
            return std::string(e.what());
        }
        return std::string("no error");
    };
    CHECK_EQ(error(R"(<Window><TreeViewItem text="A" /></Window>)"),
             std::string("line 1, column 9: <TreeViewItem> must be inside a <TreeView>"));
    CHECK_EQ(error(R"(<Window><StackPanel><TreeViewItem text="A" /></StackPanel></Window>)"),
             std::string("line 1, column 21: <TreeViewItem> must be inside a <TreeView>"));
    CHECK_EQ(error(R"(<Window><TreeView><Label text="A" /></TreeView></Window>)"),
             std::string("line 1, column 19: <TreeView> can contain only <TreeViewItem>s, found <Label>"));
    CHECK_EQ(error(R"(<Window><TreeView><TreeViewItem><Button /></TreeViewItem></TreeView></Window>)"),
             std::string("line 1, column 33: <TreeViewItem> can contain only <TreeViewItem>s, found <Button>"));
    CHECK_EQ(error(R"(<Window><TreeView><TreeViewItem selected="true" /><TreeViewItem selected="true" /></TreeView></Window>)"),
             std::string("line 1, column 51: only one <TreeViewItem> of a <TreeView> can be selected"));
    CHECK_EQ(error(R"(<Window><TreeView><TreeViewItem width="20" /></TreeView></Window>)"),
             std::string("line 1, column 19: unknown attribute 'width' on <TreeViewItem>"));
    CHECK_EQ(error(R"(<Window><TreeView><TreeViewItem expanded="yes" /></TreeView></Window>)"),
             std::string("line 1, column 19: invalid expanded=\"yes\" on <TreeViewItem>: expected 'true' or 'false'"));
    CHECK_EQ(error(R"(<Window><TabItem header="A" /></Window>)"),
             std::string("line 1, column 9: <TabItem> must be inside a <TabControl>"));
}

// --- Rows and layout ---

TEST_CASE(tree_view_lists_the_shown_rows) {
    TreeFixture f;
    CHECK_EQ(f.rows(), std::string("Documents,Music,Pictures"));
    f.documents->setExpanded(true);
    CHECK_EQ(f.rows(), std::string("Documents,Letters,Reports,Music,Pictures")); // At once, before a layout
    f.tree.expandAll();
    CHECK_EQ(f.rows(), std::string("Documents,Letters,Draft,Reports,Music,Jazz,Pictures"));
    CHECK(!f.draft->isExpanded()); // Only items with items expand
    f.tree.collapseAll();
    CHECK_EQ(f.rows(), std::string("Documents,Music,Pictures"));
    CHECK(!f.letters->isExpanded());
    CHECK(f.tree.rowItem(3) == nullptr);
    CHECK_EQ(f.log.size(), size_t{0}); // From code: no callbacks
}

TEST_CASE(tree_view_sizes_to_its_rows) {
    TreeFixture f;
    // "Documents": padding, chevron, 9 characters, padding
    const int top = kSize.paddingX + kSize.chevronWidth + 9 * kCharWidth + kSize.paddingX;
    CHECK_EQ(f.tree.measure(fakeMetrics()).x, top);
    CHECK_EQ(f.tree.measure(fakeMetrics()).y, 3 * kRow);
    f.tree.expandAll();
    // The widest row is now "Draft", two levels in
    const int draft = kSize.paddingX + 2 * kSize.indent + kSize.chevronWidth + 5 * kCharWidth + kSize.paddingX;
    CHECK(draft > top);
    CHECK_EQ(f.tree.measure(fakeMetrics()).x, draft);
    CHECK_EQ(f.tree.measure(fakeMetrics()).y, 7 * kRow);
}

TEST_CASE(compact_tree_view_has_smaller_rows) {
    constexpr TreeView::Sizes kSmall = TreeView::kCompact;
    TreeFixture f;
    CHECK(!f.tree.isCompact());
    f.tree.setCompact(true);
    f.tree.expandAll();
    f.layOut();
    CHECK(kSmall.rowHeight < kRow);
    CHECK_EQ(f.tree.bounds.h, 7 * kSmall.rowHeight);
    // Documents, Letters, Draft, Reports, Music, Jazz, Pictures
    const SDL_Rect row = f.tree.rowRect(*f.reports);
    CHECK_EQ(row.y, 100 + 3 * kSmall.rowHeight);
    CHECK_EQ(row.h, kSmall.rowHeight);
    CHECK_EQ(f.letters->bounds.h, 2 * kSmall.rowHeight);
    CHECK(f.tree.itemAt(20, 100 + 2 * kSmall.rowHeight + 5) == f.draft);
    const SDL_Rect chevron = f.tree.chevronRect(*f.letters);
    CHECK_EQ(chevron.x, 10 + kSmall.paddingX + kSmall.indent);
    CHECK_EQ(chevron.w, kSmall.chevronWidth);

    // "Documents": padding, chevron, 9 characters, padding; an icon adds itself and its gap
    TreeView tree;
    tree.setCompact(true);
    TreeViewItem& documents = tree.addItem("Documents");
    const int width         = kSmall.paddingX + kSmall.chevronWidth + 9 * kCharWidth + kSmall.paddingX;
    CHECK_EQ(tree.measure(fakeMetrics()).x, width);
    SDL_Surface* pixels = SDL_CreateSurface(4, 4, SDL_PIXELFORMAT_RGBA32);
    documents.setIcon(velo::Image::fromSurface(pixels));
    SDL_DestroySurface(pixels);
    CHECK_EQ(tree.measure(fakeMetrics()).x, width + TreeView::kIconSize + kSmall.iconGap);

    // Back to the regular sizes
    f.tree.setCompact(false);
    f.layOut();
    CHECK_EQ(f.tree.bounds.h, 7 * kRow);
}

TEST_CASE(tree_view_lays_out_rows_and_item_bounds) {
    TreeFixture f;
    f.documents->setExpanded(true);
    f.letters->setExpanded(true);
    f.layOut();
    // Documents, Letters, Draft, Reports, Music, Pictures
    const SDL_Rect row = f.tree.rowRect(*f.reports);
    CHECK_EQ(row.x, 10);
    CHECK_EQ(row.y, 100 + 3 * kRow);
    CHECK_EQ(row.w, 300);
    CHECK_EQ(row.h, kRow);
    // An item's bounds cover its row and the rows under it
    CHECK_EQ(f.documents->bounds.y, 100);
    CHECK_EQ(f.documents->bounds.h, 4 * kRow);
    CHECK_EQ(f.letters->bounds.h, 2 * kRow);
    CHECK_EQ(f.pictures->bounds.y, 100 + 5 * kRow);
    CHECK_EQ(f.jazz->bounds.w, 0); // Hidden: no size
    CHECK_EQ(f.tree.rowRect(*f.jazz).h, 0);
    CHECK(f.tree.itemAt(20, 100 + 2 * kRow + 5) == f.draft);
    CHECK(f.tree.itemAt(20, 100 + 6 * kRow + 5) == nullptr);

    // Chevrons, indented per level; none for items without items
    const SDL_Rect chevron = f.tree.chevronRect(*f.letters);
    CHECK_EQ(chevron.x, 10 + kSize.paddingX + kSize.indent);
    CHECK_EQ(chevron.w, kSize.chevronWidth);
    CHECK_EQ(f.tree.chevronRect(*f.draft).w, 0);

    // Collapsing takes the size of the items under it at once
    f.documents->setExpanded(false);
    CHECK_EQ(f.letters->bounds.w, 0);
    CHECK_EQ(f.draft->bounds.w, 0);
    f.layOut();
    CHECK_EQ(f.music->bounds.y, 100 + kRow);
}

// --- Selection, expanding and collapsing ---

TEST_CASE(tree_view_selection_from_code) {
    TreeFixture f;
    f.tree.setSelectedItem(f.draft); // Expands the items around it
    CHECK(f.tree.selectedItem() == f.draft);
    CHECK(f.documents->isExpanded());
    CHECK(f.letters->isExpanded());
    TreeView other;
    TreeViewItem& stray = other.addItem("Stray");
    f.tree.setSelectedItem(&stray); // Not one of its items: selects nothing
    CHECK(f.tree.selectedItem() == nullptr);
    f.tree.setSelectedItem(f.draft);
    f.documents->setExpanded(false); // Collapsing around the selection selects the collapsed item
    CHECK(f.tree.selectedItem() == f.documents);
    CHECK_EQ(f.selections, 0);
}

TEST_CASE(tree_view_arrow_keys_move_the_selection) {
    TreeFixture f;
    CHECK(f.key(SDLK_DOWN)); // Nothing selected: the first row
    CHECK_EQ(f.selected(), std::string("Documents"));
    CHECK(f.key(SDLK_DOWN)); // Skips the disabled Music
    CHECK_EQ(f.selected(), std::string("Pictures"));
    CHECK(f.key(SDLK_DOWN)); // At the end: stays, but keeps the key from the scroll viewers
    CHECK_EQ(f.selected(), std::string("Pictures"));
    CHECK(f.key(SDLK_UP));
    CHECK_EQ(f.selected(), std::string("Documents"));
    CHECK(f.key(SDLK_END));
    CHECK_EQ(f.selected(), std::string("Pictures"));
    CHECK(f.key(SDLK_HOME));
    CHECK_EQ(f.selected(), std::string("Documents"));
    CHECK_EQ(f.selections, 5);
    CHECK(!f.key(SDLK_DOWN, SDL_KMOD_CTRL)); // Ctrl+arrows are left to the scroll viewers
}

TEST_CASE(tree_view_right_and_left_expand_collapse_and_move) {
    TreeFixture f;
    f.tree.setSelectedItem(f.documents);
    CHECK(f.key(SDLK_RIGHT)); // Expands
    CHECK(f.documents->isExpanded());
    CHECK_EQ(f.selected(), std::string("Documents"));
    CHECK(f.key(SDLK_RIGHT)); // Into its first item
    CHECK_EQ(f.selected(), std::string("Letters"));
    CHECK(f.key(SDLK_RIGHT));
    CHECK(f.key(SDLK_RIGHT));
    CHECK_EQ(f.selected(), std::string("Draft"));
    CHECK(f.key(SDLK_RIGHT)); // A leaf: nothing
    CHECK_EQ(f.selected(), std::string("Draft"));
    CHECK(f.key(SDLK_LEFT)); // To its parent
    CHECK_EQ(f.selected(), std::string("Letters"));
    CHECK(f.key(SDLK_LEFT)); // Collapses
    CHECK(!f.letters->isExpanded());
    CHECK_EQ(f.selected(), std::string("Letters"));
    CHECK(f.key(SDLK_LEFT));
    CHECK_EQ(f.selected(), std::string("Documents"));
    CHECK_EQ(joined(f.log), std::string("+Documents +Letters -Letters"));
}

TEST_CASE(tree_view_plus_minus_and_star_keys) {
    TreeFixture f;
    f.tree.setSelectedItem(f.documents);
    CHECK(f.key(SDLK_KP_MULTIPLY)); // Everything under it
    CHECK(f.documents->isExpanded());
    CHECK(f.letters->isExpanded());
    CHECK(f.key(SDLK_KP_MINUS));
    CHECK(!f.documents->isExpanded());
    CHECK(f.letters->isExpanded()); // Kept for next time
    CHECK(f.key(SDLK_KP_PLUS));
    CHECK_EQ(f.rows(), std::string("Documents,Letters,Draft,Reports,Music,Pictures"));
    CHECK(f.key(SDLK_MINUS)); // The main keyboard's, + typed as Shift+= on US keyboards
    CHECK(!f.key(SDLK_EQUALS));
    CHECK(f.key(SDLK_EQUALS, SDL_KMOD_LSHIFT));
    CHECK_EQ(joined(f.log), std::string("+Documents +Letters -Documents +Documents -Documents +Documents"));
}

TEST_CASE(tree_view_page_keys_and_typing) {
    TreeView tree;
    for (int i = 0; i < 20; ++i) tree.addItem((i % 2 ? "Beta " : "Alpha ") + std::to_string(i));
    const SDL_Point size = tree.measure(fakeMetrics());
    tree.arrange({0, 0, 200, size.y});
    SDL_KeyboardEvent e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.down = true;
    auto key = [&](SDL_Keycode code) {
        e.key = code;
        return tree.handleKey(e);
    };
    auto selected = [&] { return tree.selectedItem() ? tree.selectedItem()->text() : std::string("(none)"); };

    // Not in a scroll viewer: the whole tree is a page
    CHECK(key(SDLK_PAGEDOWN));
    CHECK_EQ(selected(), std::string("Beta 19"));
    CHECK(key(SDLK_PAGEUP));
    CHECK_EQ(selected(), std::string("Alpha 0"));

    // A letter selects the next row starting with it, wrapping
    CHECK(key(SDLK_B));
    CHECK_EQ(selected(), std::string("Beta 1"));
    CHECK(key(SDLK_B));
    CHECK_EQ(selected(), std::string("Beta 3"));
    CHECK(key(SDLK_A));
    CHECK_EQ(selected(), std::string("Alpha 4"));
    CHECK(!key(SDLK_Z)); // None: not used
    CHECK_EQ(selected(), std::string("Alpha 4"));
}

TEST_CASE(tree_view_enter_invokes_only_with_a_handler) {
    TreeFixture f;
    CHECK(!f.key(SDLK_RETURN)); // Nothing selected
    f.tree.setSelectedItem(f.reports);
    CHECK(f.key(SDLK_RETURN));
    CHECK_EQ(joined(f.log), std::string("!Reports"));
    f.tree.onItemInvoked = nullptr;
    CHECK(!f.key(SDLK_RETURN)); // Left for the default button
}

TEST_CASE(tree_view_mouse_selects_toggles_and_invokes) {
    TreeFixture f;
    CHECK(f.pressChevron(*f.documents)); // Expands without selecting
    CHECK(f.documents->isExpanded());
    CHECK(f.tree.selectedItem() == nullptr);
    f.layOut();
    CHECK(f.pressRow(*f.reports));
    CHECK_EQ(f.selected(), std::string("Reports"));
    CHECK_EQ(f.selections, 1);
    CHECK(!f.pressRow(*f.music)); // Disabled
    CHECK_EQ(f.selected(), std::string("Reports"));
    CHECK(!f.press(20, 100 + 10 * kRow)); // Below the rows

    // Double-click: toggles and invokes
    CHECK(f.pressRow(*f.letters, 1));
    CHECK(f.pressRow(*f.letters, 2));
    CHECK(f.letters->isExpanded());
    CHECK_EQ(joined(f.log), std::string("+Documents +Letters !Letters"));

    // The chevron of an expanded item around the selection collapses it and selects it
    f.layOut();
    f.tree.setSelectedItem(f.draft);
    const int before = f.selections;
    CHECK(f.pressChevron(*f.documents));
    CHECK_EQ(f.selected(), std::string("Documents"));
    CHECK_EQ(f.selections, before + 1);
}

TEST_CASE(tree_view_hover_follows_the_pointer_and_the_rows) {
    TreeFixture f;
    SDL_Event e{};
    e.type     = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = 50;
    e.motion.y = static_cast<float>(100 + kRow + 5); // Music, disabled: no hover
    CHECK(!f.tree.handleEvent(e));
    e.motion.y = static_cast<float>(100 + 2 * kRow + 5); // Pictures
    CHECK(f.tree.handleEvent(e));
    CHECK(!f.tree.handleEvent(e)); // Same row: no repaint
}

TEST_CASE(tree_view_lazy_items_load_on_expanding) {
    TreeView tree;
    TreeViewItem& folder = tree.addItem("Folder");
    TreeViewItem& empty  = tree.addItem("Empty");
    folder.setHasUnrealizedChildren(true);
    empty.setHasUnrealizedChildren(true);
    int loads = 0;
    tree.onExpanding = [&](TreeViewItem& item) {
        ++loads;
        if (&item == &folder) {
            item.addItem("a.txt");
            item.addItem("b.txt");
        }
    };
    const SDL_Point size = tree.measure(fakeMetrics());
    tree.arrange({0, 0, 200, size.y});
    CHECK(tree.chevronRect(folder).w > 0);

    tree.setSelectedItem(&folder);
    SDL_KeyboardEvent e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.down = true;
    e.key  = SDLK_RIGHT;
    CHECK(tree.handleKey(e));
    CHECK_EQ(loads, 1);
    CHECK(folder.isExpanded());
    CHECK(!folder.hasUnrealizedChildren());
    CHECK_EQ(tree.rowCount(), 4);

    tree.setSelectedItem(&empty); // Nothing comes: the chevron goes
    CHECK(tree.handleKey(e));
    CHECK_EQ(loads, 2);
    CHECK(!empty.isExpanded());
    CHECK(!empty.isExpandable());

    folder.setExpanded(false); // Collapsing and expanding again doesn't load again
    folder.setExpanded(true);
    CHECK_EQ(loads, 2);
}

TEST_CASE(tree_view_removing_items_moves_the_selection) {
    TreeFixture f;
    f.tree.setSelectedItem(f.letters);
    std::unique_ptr<TreeViewItem> letters = f.documents->removeItem(0); // The next item at its level
    CHECK(letters.get() == f.letters);
    CHECK(letters->treeView() == nullptr);
    CHECK(letters->item(0)->treeView() == nullptr);
    CHECK_EQ(f.selected(), std::string("Reports"));
    f.documents->removeItem(0); // Then its parent
    CHECK_EQ(f.selected(), std::string("Documents"));
    f.tree.setSelectedItem(f.pictures);
    f.tree.removeItem(2); // The one before
    CHECK_EQ(f.selected(), std::string("Music"));
    f.tree.clearItems();
    CHECK(f.tree.selectedItem() == nullptr);
    CHECK_EQ(f.tree.rowCount(), 0);
    CHECK(f.tree.removeItem(0) == nullptr);
    CHECK_EQ(f.selections, 0); // No callbacks

    // Put back elsewhere
    TreeViewItem& back = f.tree.insertItem(5, std::move(letters)); // Clamped
    CHECK(back.treeView() == &f.tree);
    CHECK(back.item(0)->treeView() == &f.tree);
    f.tree.insertItem(0, std::make_unique<TreeViewItem>("First"));
    CHECK_EQ(f.rows(), std::string("First,Letters"));
    CHECK_EQ(f.tree.indexOf(back), 1);
}

// --- In windows ---

namespace {

constexpr const char* kScrollingTree = R"(
    <Window title="Tree" width="300" height="200" chrome="system">
        <ScrollViewer id="sv">
            <TreeView id="tree">
                <TreeViewItem id="i0" text="Item 0" />
                <TreeViewItem id="i1" text="Item 1" />
                <TreeViewItem id="i2" text="Item 2" />
                <TreeViewItem id="i3" text="Item 3" />
                <TreeViewItem id="i4" text="Item 4" />
                <TreeViewItem id="i5" text="Item 5" />
                <TreeViewItem id="i6" text="Item 6" />
                <TreeViewItem id="folder" text="Folder">
                    <TreeViewItem id="f0" text="File 0" />
                    <TreeViewItem id="f1" text="File 1" />
                    <TreeViewItem id="f2" text="File 2">
                        <ContextMenu><MenuItem header="Open" /></ContextMenu>
                    </TreeViewItem>
                </TreeViewItem>
                <ContextMenu><MenuItem header="Refresh" /></ContextMenu>
            </TreeView>
        </ScrollViewer>
    </Window>)";

} // namespace

TEST_CASE(tree_view_keys_scroll_the_selected_row_into_view) {
    AppFixture f;
    Window& window          = f.app.createWindow(kScrollingTree);
    auto& sv                = *window.getById<velo::ScrollViewer>("sv");
    auto& tree              = *window.getById<TreeView>("tree");
    window.setFocus(&tree);
    tap(window, SDLK_END); // Folder, row 7: 224..256 in a 200 px viewport
    f.app.processEvents();
    CHECK(tree.selectedItem() == window.getById<TreeViewItem>("folder"));
    CHECK_EQ(sv.offset().y, 8 * kRow - 200);

    // Expanding makes room below; Down then scrolls to the new row after the layout
    tap(window, SDLK_RIGHT);
    tap(window, SDLK_DOWN);
    f.app.processEvents();
    CHECK(tree.selectedItem() == window.getById<TreeViewItem>("f0"));
    CHECK_EQ(sv.offset().y, 9 * kRow - 200);

    tap(window, SDLK_HOME);
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 0);

    // From code, an item under a collapsed one: expanded, then scrolled to once laid out
    window.getById<TreeViewItem>("folder")->setExpanded(false);
    tree.setSelectedItem(window.getById<TreeViewItem>("f2"));
    window.updateLayout();
    CHECK_EQ(sv.offset().y, 11 * kRow - 200);
}

TEST_CASE(tree_view_page_keys_move_by_the_rows_in_view) {
    AppFixture f;
    Window& window = f.app.createWindow(kScrollingTree);
    auto& tree     = *window.getById<TreeView>("tree");
    window.setFocus(&tree);
    tap(window, SDLK_HOME);
    tap(window, SDLK_PAGEDOWN); // 200 px show 6 rows: 5 down
    f.app.processEvents();
    CHECK(tree.selectedItem() == window.getById<TreeViewItem>("i5"));
}

TEST_CASE(tree_view_tab_scrolls_to_the_selected_row_not_the_top) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Tree" width="300" height="200" chrome="system">
            <StackPanel padding="0" spacing="0">
                <Button id="before" text="Before" height="40" />
                <ScrollViewer id="sv" height="120">
                    <TreeView id="tree">
                        <TreeViewItem text="Item 0" />
                        <TreeViewItem text="Item 1" />
                        <TreeViewItem text="Item 2" />
                        <TreeViewItem text="Item 3" />
                        <TreeViewItem id="last" text="Item 4" selected="true" />
                    </TreeView>
                </ScrollViewer>
            </StackPanel>
        </Window>)");
    auto& sv = *window.getById<velo::ScrollViewer>("sv");
    f.app.processEvents();
    CHECK_EQ(sv.offset().y, 5 * kRow - 120); // Selected in markup: scrolled to on the first layout
    sv.scrollTo(0, 0);
    window.setFocus(window.getById<velo::Widget>("before"));
    tap(window, SDLK_TAB);
    f.app.processEvents();
    CHECK(window.focusedWidget() == window.getById<velo::Widget>("tree"));
    CHECK_EQ(sv.offset().y, 5 * kRow - 120);
}

TEST_CASE(tree_view_context_menus_of_items) {
    AppFixture f;
    Window& window = f.app.createWindow(kScrollingTree);
    auto& tree     = *window.getById<TreeView>("tree");
    auto* f2       = window.getById<TreeViewItem>("f2");
    tree.setSelectedItem(f2);
    window.setFocus(&tree);
    tap(window, SDLK_F10, SDL_KMOD_LSHIFT); // The selected item's own menu
    f.app.processEvents();
    CHECK(f2->contextMenu()->isOpen());
    CHECK(f2->contextMenu()->target() == f2);
    tap(window, SDLK_ESCAPE);
    f.app.processEvents();

    // An item without one: the tree view's, for that item
    auto* f1 = window.getById<TreeViewItem>("f1");
    tree.setSelectedItem(f1);
    tap(window, SDLK_F10, SDL_KMOD_LSHIFT);
    f.app.processEvents();
    CHECK(tree.contextMenu()->isOpen());
    CHECK(tree.contextMenu()->target() == f1);
    tap(window, SDLK_ESCAPE);
    f.app.processEvents();

    // Right-clicking a row: its menu, without selecting it
    const SDL_Rect row = tree.rowRect(*f2);
    rightClick(window, row.x + 40, row.y + row.h / 2);
    f.app.processEvents();
    CHECK(f2->contextMenu()->isOpen());
    CHECK(tree.selectedItem() == f1);
    tap(window, SDLK_ESCAPE);
    f.app.processEvents();

    // Collapsing the folder closes a menu open for an item in it
    rightClick(window, row.x + 40, row.y + row.h / 2);
    f.app.processEvents();
    CHECK(f2->contextMenu()->isOpen());
    window.getById<TreeViewItem>("folder")->setExpanded(false);
    f.app.processEvents();
    CHECK(!f2->contextMenu()->isOpen());
}

TEST_CASE(tree_view_clicks_in_a_window) {
    AppFixture f;
    Window& window = f.app.createWindow(kScrollingTree);
    auto& tree     = *window.getById<TreeView>("tree");
    f.app.processEvents();
    const SDL_Rect row = tree.rowRect(*window.getById<TreeViewItem>("i2"));
    click(window, row.x + 80, row.y + row.h / 2);
    f.app.processEvents();
    CHECK(window.focusedWidget() == &tree); // Items don't take the focus; the tree view does
    CHECK(tree.selectedItem() == window.getById<TreeViewItem>("i2"));

    // Removing the selected item while the window shows it
    window.getById<TreeView>("tree")->removeItem(2);
    f.app.processEvents();
    CHECK(tree.selectedItem() == window.getById<TreeViewItem>("i3"));
    CHECK(window.getById<TreeViewItem>("i2") == nullptr);
}

// --- Clicks, ellipsis and text styles ---

TEST_CASE(tree_view_calls_on_item_clicked_for_every_press_on_a_row) {
    TreeFixture t;
    std::vector<std::string> clicked;
    t.tree.onItemClicked = [&](TreeViewItem& item) {
        clicked.push_back(item.text() + (t.tree.selectedItem() == &item ? "" : "(unselected)"));
    };
    t.pressRow(*t.documents);
    t.pressRow(*t.documents); // Already selected: no selection change, but a click
    CHECK_EQ(joined(clicked), std::string("Documents Documents"));
    CHECK_EQ(t.selections, 1);

    // Not for the chevron, the arrow keys, Enter or a disabled row
    t.pressChevron(*t.documents);
    t.key(SDLK_DOWN);
    t.key(SDLK_RETURN);
    t.pressRow(*t.music);
    CHECK_EQ(joined(clicked), std::string("Documents Documents"));

    // A double-click: two clicks, then the toggle and invoke
    t.layOut(); // Documents expanded
    clicked.clear();
    t.log.clear();
    t.pressRow(*t.pictures);
    t.pressRow(*t.pictures, 2);
    CHECK_EQ(joined(clicked), std::string("Pictures Pictures"));
    CHECK_EQ(joined(t.log), std::string("!Pictures"));

    // A click that selects another item skips the double-click
    t.log.clear();
    t.tree.onItemClicked = [&](TreeViewItem&) { t.tree.setSelectedItem(t.documents); };
    t.pressRow(*t.pictures, 1);
    t.pressRow(*t.pictures, 2);
    CHECK(t.log.empty());
}

// SDL counts on past 2 while the presses come fast: Windows pairs them, 1 and 2, 3 and 4...
TEST_CASE(tree_view_double_clicks_pair_the_presses_of_a_run) {
    TreeFixture t;
    std::string invoked;
    for (int clicks = 1; clicks <= 4; ++clicks) {
        t.pressRow(*t.documents, clicks);
        invoked += std::to_string(std::count(t.log.begin(), t.log.end(), "!Documents"));
    }
    CHECK_EQ(invoked, std::string("0112"));
    CHECK_EQ(joined(t.log), std::string("+Documents !Documents -Documents !Documents"));
    t.log.clear();
    for (int clicks = 1; clicks <= 6; ++clicks) t.pressRow(*t.documents, clicks);
    CHECK_EQ(static_cast<int>(std::count(t.log.begin(), t.log.end(), "!Documents")), 3);

    // On another item it starts again: 1 on Documents, 2 and 3 on Pictures
    t.layOut(); // Documents expanded
    t.log.clear();
    t.pressRow(*t.documents, 1);
    t.pressRow(*t.pictures, 2);
    CHECK(t.log.empty());
    t.pressRow(*t.pictures, 3);
    CHECK_EQ(joined(t.log), std::string("!Pictures"));

    // So does a press on a chevron between
    t.log.clear();
    t.pressRow(*t.letters, 1);
    t.pressChevron(*t.letters); // Its own count: 2
    t.pressRow(*t.letters, 3);
    CHECK_EQ(joined(t.log), std::string("+Letters"));
    t.layOut();
    t.pressRow(*t.letters, 4);
    CHECK_EQ(joined(t.log), std::string("+Letters -Letters !Letters"));
}

TEST_CASE(tree_view_double_click_second_presses_alone_skip_the_drag) {
    TreeFixture t;
    t.tree.onDragStarting = [](TreeViewItem&, bool) -> std::optional<velo::DragData> { return std::nullopt; };
    // The first press of each pair may become a drag (it waits for the release);
    // the second acts on the press
    CHECK(!t.pressRow(*t.pictures, 1));
    CHECK(t.pressRow(*t.pictures, 2));
    CHECK(!t.pressRow(*t.pictures, 3));
    CHECK(t.pressRow(*t.pictures, 4));
    CHECK_EQ(joined(t.log), std::string("!Pictures !Pictures"));
}

// Going down through folders by double-clicking one after another, however fast
TEST_CASE(tree_view_double_clicks_one_after_another_while_the_items_are_replaced) {
    TreeFixture t;
    int folder = 0;
    t.tree.onItemInvoked = [&](TreeViewItem& item) {
        t.log.push_back("!" + item.text());
        t.tree.clearItems(); // Another folder's
        for (int i = 0; i < 3; ++i) t.tree.addItem("Folder " + std::to_string(++folder));
        t.layOut();
    };
    t.pressRow(*t.pictures, 1);
    t.pressRow(*t.pictures, 2);
    t.pressRow(*t.tree.item(1), 3); // The first press of the next was the second of a double-click
    t.pressRow(*t.tree.item(1), 4);
    CHECK_EQ(joined(t.log), std::string("!Pictures !Folder 2"));

    // An item removed between the two presses: the second, on what has its place now, starts again
    t.log.clear();
    t.pressRow(*t.tree.item(0), 1);
    t.tree.removeItem(0);
    t.tree.insertItem(0, std::make_unique<TreeViewItem>("Folder 7"));
    t.layOut();
    t.pressRow(*t.tree.item(0), 2);
    CHECK(t.log.empty());
    t.pressRow(*t.tree.item(0), 3);
    CHECK_EQ(joined(t.log), std::string("!Folder 7"));
}

TEST_CASE(tree_view_item_text_styles) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window title="T">
            <TreeView id="tree">
                <TreeViewItem id="a" text="Bold" bold="true" />
                <TreeViewItem id="b" text="Italic" italic="true" color="#C42B1C" />
                <TreeViewItem id="c" text="Plain" />
            </TreeView>
        </Window>)");
    auto* a = doc.getById<TreeViewItem>("a");
    auto* b = doc.getById<TreeViewItem>("b");
    auto* c = doc.getById<TreeViewItem>("c");
    CHECK(a->isBold() && !a->isItalic() && !a->textColor());
    CHECK(!b->isBold() && b->isItalic());
    CHECK(b->textColor() && b->textColor()->r == 0xC4 && b->textColor()->g == 0x2B && b->textColor()->b == 0x1C);
    CHECK(!c->isBold() && !c->isItalic() && !c->textColor());
    c->setTextColor(SDL_Color{1, 2, 3, 255});
    CHECK(c->textColor()->b == 3);
    c->setTextColor(std::nullopt);
    CHECK(!c->textColor());

    bool failed = false;
    try {
        velo::UIFactory::loadFromMarkup(R"(<Window><TreeView><TreeViewItem color="red" /></TreeView></Window>)");
    } catch (const velo::MarkupError& e) {
        failed = std::string(e.what()).find("invalid color=\"red\"") != std::string::npos;
    }
    CHECK(failed);

    // Bold and italic rows measure with their own fonts
    TreeView tree;
    TreeViewItem& plain = tree.addItem("Same text");
    TreeViewItem& bold  = tree.addItem("Same text");
    bold.setBold(true);
    velo::LayoutContext ctx;
    TTF_Font* const kBody   = reinterpret_cast<TTF_Font*>(1); // Never dereferenced: measureText measures
    TTF_Font* const kStrong = reinterpret_cast<TTF_Font*>(2);
    std::vector<TTF_Font*> asked;
    ctx.font       = kBody;
    ctx.styleFonts = [&](velo::TextStyle style) {
        asked.push_back(style == velo::TextStyle::BodyStrong ? kStrong : nullptr);
        return style == velo::TextStyle::BodyStrong ? kStrong : nullptr;
    };
    ctx.measureText = [](const std::string& s) { return SDL_Point{static_cast<int>(s.size()) * 8, 16}; };
    tree.measure(ctx);
    CHECK_EQ(asked.size(), size_t{1}); // Only for the bold row

    // A compact tree view's in the caption fonts
    std::vector<velo::TextStyle> styles;
    ctx.styleFonts = [&](velo::TextStyle style) {
        styles.push_back(style);
        return nullptr;
    };
    tree.setCompact(true);
    tree.measure(ctx);
    CHECK_EQ(styles.size(), size_t{2});
    CHECK(styles[0] == velo::TextStyle::Caption && styles[1] == velo::TextStyle::CaptionStrong);
    (void)plain;
}

TEST_CASE(ellipsize_cuts_text_short_to_fit) {
    const char* path = SDL_GetPathInfo("C:/Windows/Fonts/segoeui.ttf", nullptr) ? "C:/Windows/Fonts/segoeui.ttf" : nullptr;
    if (!path) return;
    AppFixture f; // Initializes SDL_ttf
    TTF_Font* font = TTF_OpenFont(path, 16);
    CHECK(font != nullptr);
    if (!font) return;
    auto width = [&](const std::string& s) {
        int w = 0;
        TTF_GetStringSize(font, s.c_str(), s.size(), &w, nullptr);
        return w;
    };
    const std::string title = "Chapter 3: The rather long title of a bookmark";
    const std::string kEllipsis = "\xE2\x80\xA6";
    CHECK_EQ(velo::ellipsize(font, title, width(title)), title); // Fits
    CHECK_EQ(velo::ellipsize(nullptr, title, 10), title);        // No font: nothing to measure

    const std::string cut = velo::ellipsize(font, title, 120);
    CHECK(cut.size() > kEllipsis.size() && cut.size() < title.size());
    CHECK_EQ(cut.substr(cut.size() - kEllipsis.size()), kEllipsis);
    CHECK_EQ(title.compare(0, cut.size() - kEllipsis.size(), cut, 0, cut.size() - kEllipsis.size()), 0);
    CHECK(width(cut) <= 120);
    CHECK(cut[cut.size() - kEllipsis.size() - 1] != ' '); // No space before the ellipsis

    CHECK_EQ(velo::ellipsize(font, title, 2), kEllipsis); // Not even that fits

    // Never inside a character: "é" is two bytes
    const std::string accents = "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9";
    for (int w = width(kEllipsis); w < width(accents); ++w) {
        const std::string fitted = velo::ellipsize(font, accents, w);
        CHECK_EQ((fitted.size() - kEllipsis.size()) % 2, size_t{0});
    }
    TTF_CloseFont(font);
}

TEST_CASE(tree_view_close_buttons_markup_and_layout) {
    velo::UIDocument doc = velo::UIFactory::loadFromMarkup(R"(
        <Window title="Close">
            <TreeView id="tree" closebuttons="true">
                <TreeViewItem id="root" text="Root" expanded="true" closable="false">
                    <TreeViewItem id="child" text="Child" />
                </TreeViewItem>
                <TreeViewItem id="other" text="Other" />
            </TreeView>
        </Window>)");
    auto* tree  = doc.getById<TreeView>("tree");
    auto* root  = doc.getById<TreeViewItem>("root");
    auto* child = doc.getById<TreeViewItem>("child");
    auto* other = doc.getById<TreeViewItem>("other");
    CHECK(tree->hasCloseButtons());
    CHECK(!root->isClosable());
    CHECK(child->isClosable());
    CHECK(other->isClosable());

    const SDL_Point withClose = tree->measure(fakeMetrics());
    tree->setCloseButtons(false);
    const SDL_Point withoutClose = tree->measure(fakeMetrics());
    CHECK(withClose.x > withoutClose.x);

    tree->setCloseButtons(true);
    tree->arrange({0, 0, 240, withClose.y});
    CHECK_EQ(tree->closeButtonRect(*root).w, 0);
    const SDL_Rect btn = tree->closeButtonRect(*child);
    CHECK_EQ(btn.w, TreeView::kRegular.closeButton);
    CHECK_EQ(btn.h, TreeView::kRegular.closeButton);
    CHECK(tree->closeButtonAt(btn.x + btn.w / 2, btn.y + btn.h / 2) == child);
    CHECK(tree->closeButtonAt(btn.x - 4, btn.y + btn.h / 2) == nullptr);
    CHECK(!tree->takesFocusAt(btn.x + btn.w / 2, btn.y + btn.h / 2));
    CHECK(tree->takesFocusAt(btn.x - 10, btn.y + btn.h / 2));

    // Compact sizes use the smaller close button
    tree->setCompact(true);
    tree->arrange({0, 0, 240, tree->measure(fakeMetrics()).y});
    CHECK_EQ(tree->closeButtonRect(*child).w, TreeView::kCompact.closeButton);

    // Hidden child has an empty close button rect
    root->setExpanded(false);
    tree->arrange({0, 0, 240, tree->measure(fakeMetrics()).y});
    CHECK_EQ(tree->closeButtonRect(*child).w, 0);
}

TEST_CASE(tree_view_close_button_and_middle_click_request_close_without_selecting) {
    AppFixture f;
    Window& window = f.app.createWindow(R"(
        <Window title="Tree" width="300" height="200" chrome="system">
            <StackPanel padding="0" spacing="0">
                <Button id="btn" text="Focus" height="32" />
                <TreeView id="tree" closebuttons="true">
                    <TreeViewItem id="a" text="Alpha" expanded="true" closable="false">
                        <TreeViewItem id="a1" text="One" />
                        <TreeViewItem id="a2" text="Two" enabled="false" />
                    </TreeViewItem>
                    <TreeViewItem id="b" text="Beta" />
                </TreeView>
            </StackPanel>
        </Window>)");
    auto& tree = *window.getById<TreeView>("tree");
    auto* a1   = window.getById<TreeViewItem>("a1");
    auto* a2   = window.getById<TreeViewItem>("a2");
    auto* b    = window.getById<TreeViewItem>("b");
    auto* btn  = window.getById<velo::Button>("btn");
    window.setFocus(btn);
    f.app.processEvents();

    std::vector<std::string> closed;
    int clicks = 0;
    tree.onItemClicked        = [&](TreeViewItem&) { ++clicks; };
    tree.onItemCloseRequested = [&](TreeViewItem& item) { closed.push_back(item.text()); };

    // Clicking the close button does not select, click, or steal focus
    const SDL_Rect closeA1 = tree.closeButtonRect(*a1);
    CHECK(closeA1.w > 0);
    click(window, closeA1.x + closeA1.w / 2, closeA1.y + closeA1.h / 2);
    f.app.processEvents();
    CHECK_EQ(closed.size(), size_t{1});
    if (!closed.empty()) CHECK_EQ(closed[0], std::string("One"));
    CHECK(tree.selectedItem() == nullptr);
    CHECK_EQ(clicks, 0);
    CHECK(window.focusedWidget() == btn);

    // Pressing on the close button and releasing outside cancels
    const SDL_Rect closeB = tree.closeButtonRect(*b);
    SDL_Event down{};
    down.type            = SDL_EVENT_MOUSE_BUTTON_DOWN;
    down.button.windowID = idOf(window);
    down.button.button   = SDL_BUTTON_LEFT;
    down.button.down     = true;
    down.button.clicks   = 1;
    down.button.x        = static_cast<float>(closeB.x + closeB.w / 2);
    down.button.y        = static_cast<float>(closeB.y + closeB.h / 2);
    push(down);
    SDL_Event up   = down;
    up.type        = SDL_EVENT_MOUSE_BUTTON_UP;
    up.button.down = false;
    up.button.x    = static_cast<float>(closeB.x - 20);
    push(up);
    f.app.processEvents();
    CHECK_EQ(closed.size(), size_t{1});

    // Disabled item's close button is ignored
    const SDL_Rect closeA2 = tree.closeButtonRect(*a2);
    click(window, closeA2.x + closeA2.w / 2, closeA2.y + closeA2.h / 2);
    f.app.processEvents();
    CHECK_EQ(closed.size(), size_t{1});

    // Middle-clicking a closable row also requests close, without selecting
    const SDL_Rect rowB = tree.rowRect(*b);
    SDL_Event midDown{};
    midDown.type            = SDL_EVENT_MOUSE_BUTTON_DOWN;
    midDown.button.windowID = idOf(window);
    midDown.button.button   = SDL_BUTTON_MIDDLE;
    midDown.button.down     = true;
    midDown.button.clicks   = 1;
    midDown.button.x        = static_cast<float>(rowB.x + 40);
    midDown.button.y        = static_cast<float>(rowB.y + rowB.h / 2);
    push(midDown);
    SDL_Event midUp   = midDown;
    midUp.type        = SDL_EVENT_MOUSE_BUTTON_UP;
    midUp.button.down = false;
    push(midUp);
    f.app.processEvents();
    CHECK_EQ(closed.size(), size_t{2});
    if (closed.size() == 2) CHECK_EQ(closed[1], std::string("Beta"));
    CHECK(tree.selectedItem() == nullptr);

    // Removing the item inside onItemCloseRequested stays safe
    tree.onItemCloseRequested = [&](TreeViewItem& item) {
        if (TreeViewItem* p = item.parentItem()) p->removeItem(p->indexOf(item));
    };
    click(window, closeA1.x + closeA1.w / 2, closeA1.y + closeA1.h / 2);
    f.app.processEvents();
    CHECK(window.getById<TreeViewItem>("a1") == nullptr);
}
