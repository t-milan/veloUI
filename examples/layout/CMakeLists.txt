add_executable(layout_demo main.cpp)
target_link_libraries(layout_demo PRIVATE SDL2::SDL2main velo::velo)
velo_copy_runtime_dlls(layout_demo)
