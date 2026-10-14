# Micro-benchmarks for the library's hot paths (not run by CTest)
add_executable(velo_bench bench.cpp)
target_link_libraries(velo_bench PRIVATE SDL2::SDL2main velo::velo)
velo_copy_runtime_dlls(velo_bench)
