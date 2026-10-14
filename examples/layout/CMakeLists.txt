# WIN32: a GUI program without a console window; SDL_main.h supplies WinMain
add_executable(layout_demo WIN32 main.cpp)
target_link_libraries(layout_demo PRIVATE velo::velo)
velo_copy_runtime_dlls(layout_demo)
