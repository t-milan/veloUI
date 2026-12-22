add_library(velo STATIC
    src/Application.cpp
    src/Border.cpp
    src/BreadcrumbBar.cpp
    src/ComboBox.cpp

    src/Document.cpp
    src/DragSession.cpp
    src/FilterChip.cpp
    src/Grid.cpp
    src/GridSplitter.cpp
    src/Icon.cpp
    src/IconButton.cpp
    src/Image.cpp
    src/ListView.cpp
    src/ListViewViews.cpp
    src/Markup.cpp
    src/Menu.cpp
    src/MessageBox.cpp
    src/OleDragDrop.cpp
    src/PlatformChrome.cpp
    src/ProgressBar.cpp
    src/ScrollViewer.cpp
    src/SingleInstance.cpp
    src/Slider.cpp
    src/Svg.cpp
    src/TabControl.cpp
    src/TabDrag.cpp
    src/TreeView.cpp
    src/TextBox.cpp
    src/Theme.cpp
    src/TimeChart.cpp
    src/TitleBar.cpp
    src/ToolTip.cpp
    src/ToggleButton.cpp
    src/Widget.cpp
    src/Widgets.cpp
    src/Window.cpp
)
add_library(velo::velo ALIAS velo)

target_include_directories(velo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(velo PUBLIC cxx_std_17)
target_link_libraries(velo PUBLIC SDL3::SDL3 SDL3_ttf::SDL3_ttf)
if(WIN32)
    target_link_libraries(velo PRIVATE dwmapi comctl32) # Rounded corners, safe window subclassing
    target_link_libraries(velo PRIVATE ole32 shell32 uuid) # Drag and drop between programs
endif()

# Programs that link velo, in other projects too, bake in the GCC runtime
# as VeloUI's own do (see the top-level CMakeLists.txt)
if(MINGW)
    target_link_options(velo INTERFACE -static-libgcc -static-libstdc++)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(velo PRIVATE -Wall -Wextra)
    # Strip unused functions/data in Release/MinSizeRel builds for smaller binaries
    target_compile_options(velo PRIVATE $<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-ffunction-sections -fdata-sections>)
    if(NOT APPLE)
        target_link_options(velo INTERFACE $<$<OR:$<CONFIG:Release>,$<CONFIG:MinSizeRel>>:-Wl,--gc-sections>)
    endif()
endif()

# nanosvg (third-party C code) renders SVG images; only Svg.cpp includes it
set_source_files_properties(src/Svg.cpp PROPERTIES
    INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/third_party/nanosvg
    COMPILE_OPTIONS -w)
