add_library(velo STATIC
    src/App.cpp
    src/Document.cpp
    src/Grid.cpp
    src/Icon.cpp
    src/Markup.cpp
    src/Menu.cpp
    src/PlatformChrome.cpp
    src/TitleBar.cpp
    src/Widget.cpp
    src/Widgets.cpp
)
add_library(velo::velo ALIAS velo)

target_include_directories(velo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(velo PUBLIC cxx_std_17)
target_link_libraries(velo PUBLIC SDL2::SDL2 SDL2_ttf::SDL2_ttf)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(velo PRIVATE -Wall -Wextra)
endif()
