# WIN32: a GUI program without a console window; SDL_main.h supplies WinMain
add_executable(chart_demo WIN32 main.cpp)
target_link_libraries(chart_demo PRIVATE velo::velo)
velo_copy_runtime_dlls(chart_demo)
