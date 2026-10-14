# WIN32: a GUI program without a console window; SDL_main.h supplies WinMain
add_executable(diagnostics_demo WIN32 main.cpp)
target_link_libraries(diagnostics_demo PRIVATE velo::velo)
velo_copy_runtime_dlls(diagnostics_demo)

if(VELO_BUILD_TESTS)
    # Presenter tests link neither velo nor SDL: the MVP split keeps logic headless
    add_executable(diagnostics_tests DiagnosticsPresenter_test.cpp)
    target_link_libraries(diagnostics_tests PRIVATE velo_check)
    add_test(NAME diagnostics_tests COMMAND diagnostics_tests)
endif()
