cmake_minimum_required(VERSION 3.16)
project(VeloUI LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(VELO_BUILD_EXAMPLES "Build the example applications" ON)
option(VELO_BUILD_TESTS "Build the headless test suites" ON)
option(VELO_BUILD_BENCHMARKS "Build the velo_bench micro-benchmarks" OFF)

# All executables land in one folder so they share the runtime DLLs
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Bake the GCC runtime into MinGW binaries. Otherwise they load whichever
# libstdc++-6.dll comes first on PATH (e.g. Git for Windows ships an
# incompatible one) and fail with "entry point not found".
if(MINGW)
    add_link_options(-static-libgcc -static-libstdc++)
endif()

# On MinGW, download the official SDL2/SDL2_ttf MinGW dev packages into
# external/ (git-ignored) on first configure, verified against pinned hashes.
option(VELO_FETCH_SDL "Download SDL2/SDL2_ttf MinGW dev packages into external/" ${MINGW})

function(velo_fetch_mingw_package dirname url sha256)
    set(dir "${CMAKE_SOURCE_DIR}/external/${dirname}")
    if(NOT EXISTS "${dir}")
        get_filename_component(archiveName "${url}" NAME)
        set(archive "${CMAKE_BINARY_DIR}/${archiveName}")
        message(STATUS "Downloading ${archiveName}")
        file(DOWNLOAD "${url}" "${archive}" EXPECTED_HASH SHA256=${sha256} TLS_VERIFY ON)
        file(MAKE_DIRECTORY "${CMAKE_SOURCE_DIR}/external")
        execute_process(
            COMMAND ${CMAKE_COMMAND} -E tar xzf "${archive}"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/external"
            RESULT_VARIABLE result)
        file(REMOVE "${archive}")
        if(NOT result EQUAL 0 OR NOT EXISTS "${dir}")
            message(FATAL_ERROR "Failed to extract ${archiveName}")
        endif()
    endif()
    list(APPEND CMAKE_PREFIX_PATH "${dir}")
    set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH}" PARENT_SCOPE)
endfunction()

if(VELO_FETCH_SDL)
    velo_fetch_mingw_package(SDL2-2.32.10
        "https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-mingw.tar.gz"
        83a5d74012311edc3c0d40ea6faecbe57ad692aa033fa5dc273cc937e3938ff2)
    velo_fetch_mingw_package(SDL2_ttf-2.24.0
        "https://github.com/libsdl-org/SDL_ttf/releases/download/release-2.24.0/SDL2_ttf-devel-2.24.0-mingw.tar.gz"
        3a09e0a967ad53eca3ff2701de4d0df3369c0368739a1088a78d9d74908ef2c3)
endif()

find_package(SDL2 REQUIRED CONFIG)
find_package(SDL2_ttf REQUIRED CONFIG)

# Copy SDL runtime DLLs next to an executable on Windows
function(velo_copy_runtime_dlls target)
    if(WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE:SDL2_ttf::SDL2_ttf>
                $<TARGET_FILE_DIR:${target}>)
    endif()
endfunction()

add_subdirectory(velo)

if(VELO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(VELO_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(VELO_BUILD_BENCHMARKS)
    add_subdirectory(bench)
endif()
