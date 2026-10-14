add_executable(diagnostics_demo main.cpp)
target_link_libraries(diagnostics_demo PRIVATE SDL2::SDL2main velo::velo)
velo_copy_runtime_dlls(diagnostics_demo)

if(VELO_BUILD_TESTS)
    # Presenter tests link neither velo nor SDL: the MVP split keeps logic headless
    add_executable(diagnostics_tests DiagnosticsPresenter_test.cpp)
    target_link_libraries(diagnostics_tests PRIVATE velo_check)
    add_test(NAME diagnostics_tests COMMAND diagnostics_tests)
endif()
