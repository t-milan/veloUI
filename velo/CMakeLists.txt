add_library(velo STATIC
    src/Application.cpp
    src/ComboBox.cpp
    src/Document.cpp
    src/Grid.cpp
    src/Icon.cpp
    src/Markup.cpp
    src/Menu.cpp
    src/MessageBox.cpp
    src/PlatformChrome.cpp
    src/ScrollViewer.cpp
    src/TabControl.cpp
    src/TextBox.cpp
    src/Theme.cpp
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
    target_link_libraries(velo PRIVATE dwmapi) # Rounded corners for windows and menu popups
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(velo PRIVATE -Wall -Wextra)
endif()
