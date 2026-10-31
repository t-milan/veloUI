# WIN32: a GUI program without a console window; SDL_main.h supplies WinMain
add_executable(toolbar_demo WIN32 main.cpp)
target_link_libraries(toolbar_demo PRIVATE velo::velo)
velo_copy_runtime_dlls(toolbar_demo)

# The icons go next to the program, where markup finds icons="icons/..." from any directory
add_custom_command(TARGET toolbar_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/icons $<TARGET_FILE_DIR:toolbar_demo>/icons)
