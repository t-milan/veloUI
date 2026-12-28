# Zero-dependency test harness, shared with example test suites
add_library(velo_check INTERFACE)
target_include_directories(velo_check INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/support)

# Library tests: exercise markup, layout and input handling without a window
add_executable(velo_tests
    main.cpp
    test_application.cpp
    test_border.cpp
    test_breadcrumb.cpp

    test_combobox.cpp
    test_contextmenu.cpp
    test_custom_elements.cpp
    test_device_reset.cpp
    test_document.cpp
    test_dragdrop.cpp
    test_dualpane_features.cpp
    test_enabled.cpp
    test_focus.cpp
    test_fullscreen.cpp
    test_iconbutton.cpp
    test_image.cpp
    test_invalidate.cpp
    test_layout.cpp
    test_listview.cpp
    test_listview_editkeys.cpp
    test_listview_headermenu.cpp
    test_listview_inset.cpp
    test_listview_press.cpp
    test_listview_reorder.cpp
    test_listview_tree.cpp
    test_listview_views.cpp
    test_listview_zoom.cpp
    test_markup.cpp
    test_menu.cpp
    test_menuicons.cpp
    test_menuscroll.cpp

    test_mousebuttons.cpp
    test_moving.cpp
    test_overlap.cpp
    test_remove.cpp
    test_scale.cpp
    test_scroll.cpp
    test_selection_inactive.cpp
    test_single_instance.cpp
    test_slider.cpp
    test_splitter.cpp
    test_suggestions.cpp
    test_tabdrag.cpp
    test_tabs.cpp
    test_tabstrip.cpp
    test_textbox.cpp
    test_textstyles.cpp
    test_timechart.cpp
    test_titlebar.cpp
    test_titlebar_widgets.cpp
    test_toggles.cpp
    test_treeview.cpp
    test_tooltip.cpp
    test_visibility.cpp
    test_widgets.cpp
    test_windowicon.cpp
    test_wrap.cpp
)
if(WIN32)
    # An icon resource for icon="resource:..."
    enable_language(RC)
    target_sources(velo_tests PRIVATE support/test_icon.rc)
endif()
target_link_libraries(velo_tests PRIVATE velo::velo velo_check)
velo_copy_runtime_dlls(velo_tests)

add_test(NAME velo_tests COMMAND velo_tests)
